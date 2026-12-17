#pragma once

// ==============================================================================
// Process allocation probe: Processor::process() allocates nothing
// ==============================================================================
// The audio thread must not allocate. This probe proves it for a plugin's REAL
// Processor (and its real Controller, for the parameter list and the MIDI
// mapping), driven as a host drives it. Allocations are counted on the calling
// thread only (TestHelpers::ThreadScopedAllocationScope), and only inside
// process(); setupProcessing, setActive and setState run between the counted
// calls and may allocate.
//
// Per sample rate (44.1 kHz and 96 kHz by default; the second rate runs with
// every audio bus active, the first with the plugin's default activation):
//   - block sizes: runs of 1, 64 and 512 samples and a varying sequence, with
//     transport start / stop and tempo changes;
//   - events (a plugin with an event input bus): chords, velocity extremes,
//     more notes than voices, note on and off in one block, sustain, pitch bend,
//     mod wheel and channel pressure through the controller's IMidiMapping;
//   - parameters: every writable parameter to min, max and default through the
//     process data's IParameterChanges (all at once, then one at a time), with
//     a chord held and the transport running;
//   - factory presets: each preset's Comp chunk through setState between
//     blocks, then blocksPerPreset counted blocks.
// The probe's own IParameterChanges / IEventList (input and output) are sized
// before the first counted call and never grow, so every counted allocation is
// the plugin's. A failure names the sample rate, the section, the block and the
// parameter or preset. The detector's non-vacuity is checked first
// (TestHelpers::allocateObservably), so a binary without
// allocation_operator_overrides.h fails instead of passing vacuously.
//
// The binary needs <allocation_operator_overrides.h> in exactly one TU.
// tools/lint-process-allocation-probe.js requires every plugin to call
// checkProcessAllocatesNothing from a test its CMakeLists registers.
//
// Usage, in a plugin's test TU:
//   Krate::TestSupport::ProcessAllocationHooks<MyPlugin::Controller, MyPlugin::Processor> hooks;
//   hooks.factoryPresetDir = MY_RESOURCES_DIR "/presets";
//   Krate::TestSupport::checkProcessAllocatesNothing(hooks);
// ==============================================================================

#include <allocation_detector.h>

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/vstpresetfile.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace Krate::TestSupport {

/// What checkProcessAllocatesNothing runs; a slow plugin splits its presets into several test cases.
enum ProcessAllocationSection : unsigned {
    kAllocBlockSizes = 1u,
    kAllocEvents = 2u,
    kAllocParameters = 4u,
    kAllocPresets = 8u,
    kAllocAllSections = 15u,
};

template <typename Controller, typename Processor>
struct ProcessAllocationHooks {
    /// The factory preset directory (every .vstpreset below it, sorted by path). Empty: no preset section.
    std::filesystem::path factoryPresetDir;
    /// Optional: the presets whose Comp chunk is a component state (a sub-preset format is not).
    std::function<bool(const std::filesystem::path&)> isComponentPreset;
    /// The sections to run (ProcessAllocationSection bits).
    unsigned sections = kAllocAllSections;
    /// The preset batch this call runs: preset i runs when i % presetBatchCount == presetBatch.
    std::size_t presetBatch = 0;
    std::size_t presetBatchCount = 1;
    /// Optional: parameters the sweep leaves alone.
    std::function<bool(Steinberg::Vst::ParamID)> skipParam;
    std::vector<double> sampleRates{44100.0, 96000.0};
    Steinberg::int32 maxBlockSize = 512;
    int blocksPerPreset = 8;
};

namespace ProcessAllocationDetail {

// ---- Fixed-capacity process-data containers: sized before the first counted call, never grown ----

class Queue final : public Steinberg::Vst::IParamValueQueue {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::Vst::ParamID PLUGIN_API getParameterId() override { return id; }
    Steinberg::int32 PLUGIN_API getPointCount() override { return count; }
    Steinberg::tresult PLUGIN_API getPoint(Steinberg::int32 index, Steinberg::int32& offset,
                                           Steinberg::Vst::ParamValue& value) override {
        if (index < 0 || index >= count) return Steinberg::kResultFalse;
        offset = points[static_cast<std::size_t>(index)].first;
        value = points[static_cast<std::size_t>(index)].second;
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API addPoint(Steinberg::int32 offset, Steinberg::Vst::ParamValue value,
                                           Steinberg::int32& index) override {
        if (count >= static_cast<Steinberg::int32>(points.size())) return Steinberg::kResultFalse;
        index = count;
        points[static_cast<std::size_t>(count++)] = {offset, value};
        return Steinberg::kResultTrue;
    }

    Steinberg::Vst::ParamID id = 0;
    Steinberg::int32 count = 0;
    std::array<std::pair<Steinberg::int32, Steinberg::Vst::ParamValue>, 16> points{};
};

class Changes final : public Steinberg::Vst::IParameterChanges {
public:
    explicit Changes(std::size_t capacity) : queues_(capacity) {}
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::int32 PLUGIN_API getParameterCount() override { return count_; }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API getParameterData(Steinberg::int32 index) override {
        return index >= 0 && index < count_ ? &queues_[static_cast<std::size_t>(index)] : nullptr;
    }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API addParameterData(const Steinberg::Vst::ParamID& id,
                                                                  Steinberg::int32& index) override {
        for (Steinberg::int32 i = 0; i < count_; ++i) {
            if (queues_[static_cast<std::size_t>(i)].id == id) {
                index = i;
                return &queues_[static_cast<std::size_t>(i)];
            }
        }
        if (count_ >= static_cast<Steinberg::int32>(queues_.size())) return nullptr;
        index = count_;
        Queue& q = queues_[static_cast<std::size_t>(count_++)];
        q.id = id;
        q.count = 0;
        return &q;
    }
    /// Test side, between counted calls.
    void add(Steinberg::Vst::ParamID id, Steinberg::int32 offset, double value) {
        Steinberg::int32 index = 0;
        if (auto* q = addParameterData(id, index)) {
            Steinberg::int32 point = 0;
            q->addPoint(offset, value, point);
        }
    }
    void clear() { count_ = 0; }

private:
    std::vector<Queue> queues_;
    Steinberg::int32 count_ = 0;
};

class Events final : public Steinberg::Vst::IEventList {
public:
    explicit Events(std::size_t capacity) : events_(capacity) {}
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::int32 PLUGIN_API getEventCount() override { return count_; }
    Steinberg::tresult PLUGIN_API getEvent(Steinberg::int32 index, Steinberg::Vst::Event& e) override {
        if (index < 0 || index >= count_) return Steinberg::kResultFalse;
        e = events_[static_cast<std::size_t>(index)];
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API addEvent(Steinberg::Vst::Event& e) override {
        if (count_ >= static_cast<Steinberg::int32>(events_.size())) return Steinberg::kResultFalse;
        events_[static_cast<std::size_t>(count_++)] = e;
        return Steinberg::kResultTrue;
    }
    /// Test side, between counted calls.
    void noteOn(Steinberg::int16 pitch, float velocity, Steinberg::int32 offset) {
        Steinberg::Vst::Event e{};
        e.type = Steinberg::Vst::Event::kNoteOnEvent;
        e.sampleOffset = offset;
        e.noteOn.pitch = pitch;
        e.noteOn.velocity = velocity;
        e.noteOn.noteId = -1;
        addEvent(e);
    }
    void noteOff(Steinberg::int16 pitch, Steinberg::int32 offset) {
        Steinberg::Vst::Event e{};
        e.type = Steinberg::Vst::Event::kNoteOffEvent;
        e.sampleOffset = offset;
        e.noteOff.pitch = pitch;
        e.noteOff.noteId = -1;
        addEvent(e);
    }
    void clear() { count_ = 0; }

private:
    std::vector<Steinberg::Vst::Event> events_;
    Steinberg::int32 count_ = 0;
};

/// A connected peer that drops every message: the processor sees a controller, so a message sent from process()
/// allocates as it would in a host, and that allocation is counted.
class SinkConnection final : public Steinberg::Vst::IConnectionPoint {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override {
        if (Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::Vst::IConnectionPoint::iid) ||
            Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::FUnknown::iid)) {
            *obj = this;
            return Steinberg::kResultOk;
        }
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint* /*other*/) override {
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API disconnect(Steinberg::Vst::IConnectionPoint* /*other*/) override {
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* /*message*/) override {
        return Steinberg::kResultOk;
    }
};

/// The Comp chunk of a .vstpreset file (empty when it has none).
inline std::string componentChunkOf(const std::filesystem::path& path) {
    auto* stream = Steinberg::Vst::FileStream::open(path.string().c_str(), "rb");
    if (stream == nullptr) return {};
    std::string bytes;
    {
        Steinberg::Vst::PresetFile file(stream);
        if (file.readChunkList() && file.seekToComponentState()) {
            if (const auto* entry = file.getEntry(Steinberg::Vst::kComponentState)) {
                bytes.resize(static_cast<std::size_t>(entry->size));
                Steinberg::int32 got = 0;
                stream->read(bytes.data(), static_cast<Steinberg::int32>(entry->size), &got);
                bytes.resize(static_cast<std::size_t>(got < 0 ? 0 : got));
            }
        }
    }
    stream->release();
    return bytes;
}

struct ParamRow {
    Steinberg::Vst::ParamID id = 0;
    double defaultValue = 0.0;
    std::string title;
};

struct AudioBus {
    std::vector<std::vector<float>> channels;
    std::vector<float*> pointers;
};

}  // namespace ProcessAllocationDetail

/// Runs the sections of `hooks.sections` on the plugin's real Processor; fails with every counted allocation.
template <typename Controller, typename Processor>
void checkProcessAllocatesNothing(const ProcessAllocationHooks<Controller, Processor>& hooks) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    namespace D = ProcessAllocationDetail;

    // Non-vacuity: the detector counts in this binary (allocation_operator_overrides.h is linked in).
    {
        TestHelpers::ThreadScopedAllocationScope probe;
        TestHelpers::allocateObservably();
        REQUIRE(probe.getAllocationCount() > 0u);
    }

    HostApplication host;
    auto controller = Steinberg::owned(new Controller());
    REQUIRE(controller->initialize(&host) == kResultOk);
    std::vector<D::ParamRow> params;
    for (int32 i = 0; i < controller->getParameterCount(); ++i) {
        ParameterInfo info{};
        REQUIRE(controller->getParameterInfo(i, info) == kResultOk);
        if ((info.flags & ParameterInfo::kIsReadOnly) != 0) continue;
        if (hooks.skipParam && hooks.skipParam(info.id)) continue;
        std::string title;
        for (const char16 c : info.title) {
            if (c == 0) break;
            title.push_back(c < 128 ? static_cast<char>(c) : '?');
        }
        params.push_back({info.id, info.defaultNormalizedValue, title});
    }
    // The MIDI controllers a host routes through the controller's IMidiMapping (bus 0, channel 0).
    std::vector<std::pair<std::string, ParamID>> midiParams;
    if (FUnknownPtr<IMidiMapping> mapping(controller->unknownCast()); mapping) {
        const std::array<std::pair<const char*, CtrlNumber>, 4> wanted{{
            {"sustain", ControllerNumbers::kCtrlSustainOnOff},
            {"pitch bend", ControllerNumbers::kPitchBend},
            {"mod wheel", ControllerNumbers::kCtrlModWheel},
            {"channel pressure", ControllerNumbers::kAfterTouch},
        }};
        for (const auto& [name, cc] : wanted) {
            ParamID id = 0;
            if (mapping->getMidiControllerAssignment(0, 0, cc, id) == kResultTrue) midiParams.emplace_back(name, id);
        }
    }

    auto processor = Steinberg::owned(new Processor());
    REQUIRE(processor->initialize(&host) == kResultOk);
    D::SinkConnection sink;
    FUnknownPtr<IConnectionPoint> processorConnection(processor->unknownCast());
    if (processorConnection) processorConnection->connect(&sink);
    FUnknownPtr<IAudioProcessor> audio(processor->unknownCast());
    REQUIRE(audio);

    const bool instrument = processor->getBusCount(kEvent, kInput) > 0;

    // Presets: their Comp chunks, read before any counted call.
    std::vector<std::pair<std::filesystem::path, std::string>> presets;
    if ((hooks.sections & kAllocPresets) != 0 && !hooks.factoryPresetDir.empty()) {
        std::vector<std::filesystem::path> files;
        REQUIRE(std::filesystem::is_directory(hooks.factoryPresetDir));
        for (const auto& entry : std::filesystem::recursive_directory_iterator(hooks.factoryPresetDir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".vstpreset") files.push_back(entry.path());
        }
        std::sort(files.begin(), files.end());
        REQUIRE_FALSE(files.empty());
        for (std::size_t i = 0; i < files.size(); ++i) {
            if (i % hooks.presetBatchCount != hooks.presetBatch) continue;
            if (hooks.isComponentPreset && !hooks.isComponentPreset(files[i])) continue;
            std::string chunk = D::componentChunkOf(files[i]);
            INFO("preset " << files[i].string());
            REQUIRE_FALSE(chunk.empty());
            presets.emplace_back(files[i], std::move(chunk));
        }
    }

    // Process data, sized for the largest block before the first counted call.
    const int32 maxBlock = hooks.maxBlockSize;
    D::Changes inChanges(params.size() + 16);
    D::Changes outChanges(256);
    D::Events inEvents(512);
    D::Events outEvents(4096);
    std::vector<D::AudioBus> inBuses;
    std::vector<D::AudioBus> outBuses;
    std::vector<AudioBusBuffers> inBuffers;
    std::vector<AudioBusBuffers> outBuffers;
    ProcessContext context{};
    ProcessData data{};
    std::vector<std::string> findings;
    std::size_t blocksRun = 0;
    std::size_t presetsRun = 0;
    double phase = 0.0;

    const auto buildBuses = [&](BusDirection dir, std::vector<D::AudioBus>& buses,
                                std::vector<AudioBusBuffers>& buffers) {
        const int32 count = processor->getBusCount(kAudio, dir);
        buses.assign(static_cast<std::size_t>(count), {});
        buffers.assign(static_cast<std::size_t>(count), {});
        for (int32 b = 0; b < count; ++b) {
            SpeakerArrangement arrangement = 0;
            audio->getBusArrangement(dir, b, arrangement);
            const int32 channels = SpeakerArr::getChannelCount(arrangement);
            auto& bus = buses[static_cast<std::size_t>(b)];
            bus.channels.assign(static_cast<std::size_t>(channels), std::vector<float>(static_cast<std::size_t>(maxBlock)));
            bus.pointers.clear();
            for (auto& ch : bus.channels) bus.pointers.push_back(ch.data());
            auto& buf = buffers[static_cast<std::size_t>(b)];
            buf.numChannels = channels;
            buf.silenceFlags = 0;
            buf.channelBuffers32 = bus.pointers.empty() ? nullptr : bus.pointers.data();
        }
    };

    // One counted process() call of `samples` samples. `where` builds the finding's label only when one is needed.
    const auto runBlock = [&](int32 samples, const std::function<std::string()>& where) {
        for (auto& bus : inBuses) {
            for (std::size_t c = 0; c < bus.channels.size(); ++c) {
                for (int32 i = 0; i < samples; ++i) {
                    bus.channels[c][static_cast<std::size_t>(i)] =
                        static_cast<float>(0.5 * std::sin(phase + 0.37 * static_cast<double>(i)));
                }
            }
        }
        phase += 0.37 * samples;
        outChanges.clear();
        outEvents.clear();
        data.numSamples = samples;
        tresult result = kResultOk;
        std::size_t allocations = 0;
        {
            TestHelpers::ThreadScopedAllocationScope counted;
            result = audio->process(data);
            allocations = counted.getAllocationCount();
        }
        ++blocksRun;
        if ((context.state & ProcessContext::kPlaying) != 0) {
            context.projectTimeMusic += static_cast<double>(samples) / context.sampleRate * context.tempo / 60.0;
            context.barPositionMusic = std::floor(context.projectTimeMusic / 4.0) * 4.0;
            context.projectTimeSamples += samples;
        }
        context.continousTimeSamples += samples;
        inChanges.clear();
        inEvents.clear();
        if (allocations > 0 || result != kResultOk) {
            std::ostringstream out;
            out << context.sampleRate << " Hz, " << where() << ", block of " << samples << " samples: ";
            if (allocations > 0) out << allocations << " allocation(s)";
            if (result != kResultOk) out << (allocations > 0 ? ", " : "") << "process() returned " << result;
            findings.push_back(out.str());
        }
    };
    const auto label = [](std::string text) { return [text = std::move(text)] { return text; }; };
    const auto setPlaying = [&](bool playing) {
        context.state = playing ? (context.state | ProcessContext::kPlaying) : (context.state & ~ProcessContext::kPlaying);
    };
    const auto chordOn = [&](int32 offset) {
        if (!instrument) return;
        for (const int16 pitch : {48, 55, 60, 64}) inEvents.noteOn(pitch, 0.8f, offset);
    };
    const auto chordOff = [&](int32 offset) {
        if (!instrument) return;
        for (const int16 pitch : {48, 55, 60, 64}) inEvents.noteOff(pitch, offset);
    };

    for (std::size_t r = 0; r < hooks.sampleRates.size(); ++r) {
        const double sampleRate = hooks.sampleRates[r];
        const bool allBusesActive = r % 2 == 1;
        for (const BusDirection dir : {kInput, kOutput}) {
            for (int32 b = 0; b < processor->getBusCount(kAudio, dir); ++b) {
                BusInfo info{};
                processor->getBusInfo(kAudio, dir, b, info);
                processor->activateBus(kAudio, dir, b,
                                       allBusesActive || (info.flags & BusInfo::kDefaultActive) != 0);
            }
            for (int32 b = 0; b < processor->getBusCount(kEvent, dir); ++b) processor->activateBus(kEvent, dir, b, true);
        }
        ProcessSetup setup{kRealtime, kSample32, maxBlock, sampleRate};
        REQUIRE(audio->setupProcessing(setup) == kResultOk);
        buildBuses(kInput, inBuses, inBuffers);
        buildBuses(kOutput, outBuses, outBuffers);
        REQUIRE(processor->setActive(true) == kResultOk);
        audio->setProcessing(true);

        context = {};
        context.sampleRate = sampleRate;
        context.tempo = 120.0;
        context.timeSigNumerator = 4;
        context.timeSigDenominator = 4;
        context.state = ProcessContext::kTempoValid | ProcessContext::kTimeSigValid |
                        ProcessContext::kProjectTimeMusicValid | ProcessContext::kBarPositionValid |
                        ProcessContext::kContTimeValid | ProcessContext::kPlaying;
        data = {};
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numInputs = static_cast<int32>(inBuffers.size());
        data.numOutputs = static_cast<int32>(outBuffers.size());
        data.inputs = inBuffers.empty() ? nullptr : inBuffers.data();
        data.outputs = outBuffers.empty() ? nullptr : outBuffers.data();
        data.inputParameterChanges = &inChanges;
        data.outputParameterChanges = &outChanges;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &context;

        if ((hooks.sections & kAllocBlockSizes) != 0) {
            chordOn(0);
            int n = 0;
            for (const auto& [size, blocks] : std::array<std::pair<int32, int>, 3>{{{1, 256}, {64, 16}, {512, 8}}}) {
                for (int b = 0; b < blocks; ++b, ++n) {
                    if (n % 7 == 3) setPlaying((context.state & ProcessContext::kPlaying) == 0);  // start / stop
                    if (n % 11 == 5) context.tempo = context.tempo > 100.0 ? 74.0 : 174.0;        // tempo change
                    runBlock(std::min(size, maxBlock), label("block sizes, run of " + std::to_string(size) + ", block " +
                                                             std::to_string(b)));
                }
            }
            const std::array<int32, 12> varying{1, 7, 64, 33, 512, 128, 300, 2, 511, 17, 256, 3};
            for (int pass = 0; pass < 2; ++pass) {
                for (std::size_t i = 0; i < varying.size(); ++i) {
                    if (i == 4) setPlaying(pass == 0);
                    runBlock(std::min(varying[i], maxBlock),
                             label("block sizes, varying sequence pass " + std::to_string(pass) + ", step " +
                                   std::to_string(i)));
                }
            }
            setPlaying(true);
            context.tempo = 120.0;
            chordOff(0);
            runBlock(std::min<int32>(64, maxBlock), label("block sizes, chord off"));
        }

        if ((hooks.sections & kAllocEvents) != 0 && instrument) {
            const int32 big = maxBlock;
            const int32 smallBlock = std::min<int32>(64, maxBlock);
            chordOn(0);
            runBlock(big, label("events, chord on"));
            chordOff(big / 2);
            runBlock(big, label("events, chord off mid-block"));
            for (const float velocity : {1.0f / 127.0f, 1.0f}) {
                inEvents.noteOn(60, velocity, 0);
                runBlock(smallBlock, label("events, note on at velocity " + std::to_string(velocity)));
                inEvents.noteOff(60, 0);
                runBlock(smallBlock, label("events, note off after velocity " + std::to_string(velocity)));
            }
            for (int16 p = 0; p < 32; ++p) inEvents.noteOn(static_cast<int16>(36 + p), 0.9f, (p * 7) % big);
            runBlock(big, label("events, 32 notes in one block (more than the voices)"));
            for (int b = 0; b < 4; ++b) runBlock(big, label("events, 32 notes held, block " + std::to_string(b)));
            for (int16 p = 0; p < 32; ++p) inEvents.noteOff(static_cast<int16>(36 + p), (p * 5) % big);
            runBlock(big, label("events, 32 notes off"));
            inEvents.noteOn(62, 0.7f, 3);
            inEvents.noteOff(62, big - 2);
            runBlock(big, label("events, note on and off in one block"));
            for (int b = 0; b < 2; ++b) runBlock(big, label("events, release tail " + std::to_string(b)));
            for (const auto& [name, id] : midiParams) {
                chordOn(0);
                inChanges.add(id, 0, 1.0);
                runBlock(smallBlock, label("events, " + name + " to max with a chord"));
                if (name == "sustain") {
                    chordOff(0);
                    runBlock(smallBlock, label("events, note offs under sustain"));
                }
                inChanges.add(id, 0, 0.0);
                inChanges.add(id, smallBlock / 2, 0.5);
                runBlock(smallBlock, label("events, " + name + " to min then centre"));
                chordOff(0);
                inChanges.add(id, 0, 0.0);
                runBlock(smallBlock, label("events, " + name + " released"));
            }
        }

        if ((hooks.sections & kAllocParameters) != 0) {
            chordOn(0);
            runBlock(maxBlock, label("parameters, chord on"));
            for (const auto& [name, value] : std::array<std::pair<const char*, int>, 3>{{{"min", 0}, {"max", 1}, {"default", 2}}}) {
                for (const auto& p : params) inChanges.add(p.id, 0, value == 2 ? p.defaultValue : value);
                runBlock(maxBlock, label(std::string("parameters, every parameter to ") + name + " in one block"));
            }
            const std::array<int32, 3> sizes{std::min<int32>(64, maxBlock), maxBlock, std::min<int32>(33, maxBlock)};
            std::size_t k = 0;
            for (const auto& p : params) {
                const auto where = [&p](const char* what) {
                    return [&p, what] { return "parameter " + std::to_string(p.id) + " (" + p.title + ") to " + what; };
                };
                const int32 n = sizes[k++ % sizes.size()];
                inChanges.add(p.id, 0, 0.0);
                runBlock(n, where("min"));
                inChanges.add(p.id, n / 2, 1.0);
                runBlock(n, where("max (mid-block)"));
                inChanges.add(p.id, 0, p.defaultValue);
                runBlock(n, where("default"));
            }
            chordOff(0);
            runBlock(maxBlock, label("parameters, chord off"));
        }

        if ((hooks.sections & kAllocPresets) != 0) {
            for (const auto& [path, chunk] : presets) {
                Steinberg::MemoryStream stream;
                int32 written = 0;
                stream.write(const_cast<char*>(chunk.data()), static_cast<int32>(chunk.size()), &written);
                stream.seek(0, IBStream::kIBSeekSet, nullptr);
                const std::string name = path.filename().string();
                if (processor->setState(&stream) != kResultOk) {
                    findings.push_back(std::to_string(sampleRate) + " Hz, preset " + name + ": setState refused it");
                    continue;
                }
                ++presetsRun;
                chordOn(0);
                for (int b = 0; b < hooks.blocksPerPreset; ++b) {
                    runBlock(maxBlock, [&name, b] { return "preset " + name + ", block " + std::to_string(b); });
                }
                chordOff(0);
                runBlock(maxBlock, [&name] { return "preset " + name + ", chord off"; });
            }
        }

        audio->setProcessing(false);
        REQUIRE(processor->setActive(false) == kResultOk);
    }

    if (processorConnection) processorConnection->disconnect(&sink);
    processor->terminate();
    controller->terminate();

    INFO(params.size() << " writable parameters, " << midiParams.size() << " MIDI-mapped controllers, "
                       << (instrument ? "an instrument" : "an effect") << ", " << presets.size() << " presets ("
                       << presetsRun << " loads), " << blocksRun << " counted process() calls");
    REQUIRE(blocksRun > 0u);
    if ((hooks.sections & kAllocPresets) != 0 && !hooks.factoryPresetDir.empty()) REQUIRE(presetsRun > 0u);
    std::ostringstream report;
    for (std::size_t i = 0; i < findings.size() && i < 40; ++i) report << "\n  " << findings[i];
    if (findings.size() > 40) report << "\n  ... and " << findings.size() - 40 << " more";
    INFO(findings.size() << " process() call(s) allocated on the audio thread:" << report.str());
    CHECK(findings.empty());
}

}  // namespace Krate::TestSupport
