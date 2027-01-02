// ==============================================================================
// Factory presets and v1 state streams load (regression, Gradus 1.10.5)
// ==============================================================================
// The factory .vstpreset files carried state version 1, the version Gradus 1.0-1.5 wrote; its body is the v2 arp
// block. (Since the state-path audit they are Processor::getState output, version 3; the v1 case below keeps old
// projects covered.) Until 1.8.0 every loader ignored the version word. Spec 142 (1.8.0) made the
// processor accept only 2 and 3, and the audit remediation (1.10.x) gave the controller the same gate, so no factory
// preset loaded and neither did a project saved by Gradus 1.0-1.5. No test loaded a shipped preset, so nothing
// noticed. These cases drive every shipped preset through each load path a host or the preset browser uses.

#include "controller/controller.h"
#include "parameters/arpeggiator_params.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include <public.sdk/source/common/memorystream.h>
#include <public.sdk/source/vst/hosting/hostclasses.h>
#include <public.sdk/source/vst/vstpresetfile.h>

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

[[nodiscard]] std::vector<std::filesystem::path> factoryPresets() {
    std::vector<std::filesystem::path> files;
    const std::filesystem::path root = std::filesystem::path(GRADUS_RESOURCES_DIR) / "presets";
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.is_regular_file() && entry.path().extension() == ".vstpreset") {
            files.push_back(entry.path());
        }
    }
    return files;
}

[[nodiscard]] IPtr<IBStream> openPreset(const std::filesystem::path& file) {
    return owned(FileStream::open(file.string().c_str(), "rb"));
}

/// A v1 stream as Gradus 1.0-1.5 wrote it: version 1, then the arp block.
[[nodiscard]] IPtr<MemoryStream> v1Stream(const Gradus::ArpeggiatorParams& params) {
    auto stream = owned(new MemoryStream());
    IBStreamer writer(stream, kLittleEndian);
    writer.writeInt32(1);
    Gradus::saveArpParams(params, writer);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    return stream;
}

}  // namespace

TEST_CASE("Gradus factory presets load in the processor and the controller", "[gradus][vst][state][preset]") {
    const std::vector<std::filesystem::path> presets = factoryPresets();
    REQUIRE(presets.size() == 60u);

    for (const std::filesystem::path& file : presets) {
        INFO(file.lexically_relative(GRADUS_RESOURCES_DIR).string());

        Gradus::Processor processor;
        REQUIRE(processor.initialize(nullptr) == kResultOk);
        {
            IPtr<IBStream> stream = openPreset(file);
            REQUIRE(stream != nullptr);
            PresetFile preset(stream);
            REQUIRE(preset.readChunkList());
            CHECK(preset.restoreComponentState(&processor));
        }
        REQUIRE(processor.terminate() == kResultOk);

        // The preset browser's load reaches the processor first (state-path-audit T5): a host context and a
        // connected processor.
        HostApplication host;
        Gradus::Processor browserProcessor;
        REQUIRE(browserProcessor.initialize(&host) == kResultOk);
        Gradus::Controller controller;
        REQUIRE(controller.initialize(&host) == kResultOk);
        auto* procConn = static_cast<IConnectionPoint*>(static_cast<AudioEffect*>(&browserProcessor));
        auto* ctrlConn = static_cast<IConnectionPoint*>(static_cast<EditControllerEx1*>(&controller));
        REQUIRE(controller.connect(procConn) == kResultOk);
        REQUIRE(browserProcessor.connect(ctrlConn) == kResultOk);
        {
            IPtr<IBStream> stream = openPreset(file);
            REQUIRE(stream != nullptr);
            PresetFile preset(stream);
            REQUIRE(preset.readChunkList());
            CHECK(preset.restoreComponentState(&controller));

            // The preset browser's path: the component chunk handed to loadComponentStateWithNotify.
            const PresetFile::Entry* entry = preset.getEntry(kComponentState);
            REQUIRE(entry != nullptr);
            auto chunk = owned(new ReadOnlyBStream(stream, entry->offset, entry->size));
            CHECK(controller.loadComponentStateWithNotify(chunk));
        }
        browserProcessor.disconnect(ctrlConn);
        controller.disconnect(procConn);
        REQUIRE(controller.terminate() == kResultOk);
        REQUIRE(browserProcessor.terminate() == kResultOk);
    }
}

TEST_CASE("Gradus loads a v1 state stream into both components", "[gradus][vst][state][migration]") {
    Gradus::ArpeggiatorParams src;
    src.mode.store(3, std::memory_order_relaxed);
    src.velocityLaneLength.store(7, std::memory_order_relaxed);

    SECTION("processor applies the arp block") {
        Gradus::Processor processor;
        REQUIRE(processor.initialize(nullptr) == kResultOk);
        REQUIRE(processor.setState(v1Stream(src)) == kResultOk);

        auto saved = owned(new MemoryStream());
        REQUIRE(processor.getState(saved) == kResultOk);
        saved->seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(saved, kLittleEndian);
        int32 version = 0;
        REQUIRE(reader.readInt32(version));
        CHECK(version == Gradus::kCurrentStateVersion);
        Gradus::ArpeggiatorParams back;
        REQUIRE(Gradus::loadArpParams(back, reader));
        CHECK(back.mode.load() == 3);
        CHECK(back.velocityLaneLength.load() == 7);
        REQUIRE(processor.terminate() == kResultOk);
    }

    SECTION("controller applies the arp block") {
        Gradus::Controller controller;
        REQUIRE(controller.initialize(nullptr) == kResultOk);
        const ParamValue before = controller.getParamNormalized(Gradus::kArpVelocityLaneLengthId);
        REQUIRE(controller.setComponentState(v1Stream(src)) == kResultOk);
        CHECK(controller.getParamNormalized(Gradus::kArpVelocityLaneLengthId) != before);
        REQUIRE(controller.terminate() == kResultOk);
    }

    SECTION("version 0 is still refused") {
        auto stream = owned(new MemoryStream());
        {
            IBStreamer writer(stream, kLittleEndian);
            writer.writeInt32(0);
            Gradus::saveArpParams(src, writer);
        }
        stream->seek(0, IBStream::kIBSeekSet, nullptr);
        Gradus::Processor processor;
        REQUIRE(processor.initialize(nullptr) == kResultOk);
        CHECK(processor.setState(stream) == kResultFalse);
        REQUIRE(processor.terminate() == kResultOk);
    }
}

// Gradus audit GRA-015: the preset generator wrote the normalized gate scale into the field that holds the multiplier,
// so "1.0x" played as 0.474x, once more at every repeat, and the echoes shrank to clicks. An echo is as long as the
// note it repeats, times the gate scale (GRA-058).
TEST_CASE("Gradus MIDI Delay presets keep their written gate scale", "[gradus][preset][delay]") {
    constexpr double kSampleRate = 48000.0;
    constexpr double kTempo = 120.0;
    constexpr int32 kBlockSize = 480;  // 10 ms
    constexpr int kBlocks = 250;

    struct PlayedNote {
        int pitch;
        double onMs;
        double lengthMs;
    };
    /// Taps middle C for 50 ms, less than one arp step, and returns what sounds: one arp note and its echoes, which
    /// then meet no other note.
    const auto tapOneKey = [&](const char* presetFile) {
        Gradus::Processor processor;
        REQUIRE(processor.initialize(nullptr) == kResultOk);
        {
            IPtr<IBStream> stream =
                openPreset(std::filesystem::path(GRADUS_RESOURCES_DIR) / "presets" / "Arp v1.7" / presetFile);
            REQUIRE(stream != nullptr);
            PresetFile preset(stream);
            REQUIRE(preset.readChunkList());
            REQUIRE(preset.restoreComponentState(&processor));
        }
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = kBlockSize;
        REQUIRE(processor.setupProcessing(setup) == kResultOk);
        REQUIRE(processor.setActive(static_cast<TBool>(true)) == kResultOk);

        std::vector<float> outL(static_cast<size_t>(kBlockSize), 0.0f);
        std::vector<float> outR(static_cast<size_t>(kBlockSize), 0.0f);
        std::array<float*, 2> channels{outL.data(), outR.data()};
        AudioBusBuffers outputBus{};
        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channels.data();
        Krate::Test::EventList inEvents;
        Krate::Test::EventList outEvents;
        ProcessContext context{};
        context.state = ProcessContext::kPlaying | ProcessContext::kTempoValid | ProcessContext::kTimeSigValid |
                        ProcessContext::kProjectTimeMusicValid;
        context.tempo = kTempo;
        context.timeSigNumerator = 4;
        context.timeSigDenominator = 4;
        context.sampleRate = kSampleRate;
        ProcessData data{};
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlockSize;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &context;

        std::vector<PlayedNote> notes;
        for (int block = 0; block < kBlocks; ++block) {
            const double blockMs = block * kBlockSize * 1000.0 / kSampleRate;
            context.projectTimeSamples = static_cast<TSamples>(block) * kBlockSize;
            context.projectTimeMusic = blockMs / 1000.0 * kTempo / 60.0;
            inEvents.clear();
            outEvents.clear();
            if (block == 0) inEvents.addNoteOn(60, 1.0f);
            if (block == 5) inEvents.addNoteOff(60);
            REQUIRE(processor.process(data) == kResultOk);
            for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
                Event e{};
                if (outEvents.getEvent(i, e) != kResultOk) continue;
                const double ms = blockMs + e.sampleOffset * 1000.0 / kSampleRate;
                if (e.type == Event::kNoteOnEvent) {
                    notes.push_back({e.noteOn.pitch, ms, -1.0});
                } else if (e.type == Event::kNoteOffEvent) {
                    for (PlayedNote& note : notes) {
                        if (note.pitch == e.noteOff.pitch && note.lengthMs < 0.0) note.lengthMs = ms - note.onMs;
                    }
                }
            }
        }
        REQUIRE(processor.setActive(static_cast<TBool>(false)) == kResultOk);
        REQUIRE(processor.terminate() == kResultOk);
        return notes;
    };

    SECTION("Dotted Echo, 1.0x: three echoes as long as the note") {
        const auto notes = tapOneKey("Dotted_Echo.vstpreset");
        REQUIRE(notes.size() == 4u);
        CHECK(notes.front().lengthMs > 0.0);  // the arp note has ended before its echoes come
        for (size_t echo = 1; echo < notes.size(); ++echo) {
            INFO("echo " << echo);
            CHECK(notes[echo].pitch == 60);
            CHECK(std::abs(notes[echo].onMs - static_cast<double>(echo) * 375.0) <= 1.0);
            CHECK(std::abs(notes[echo].lengthMs - notes.front().lengthMs) <= 1.0);
        }
    }

    SECTION("Octave Rain, 0.6x: each echo an octave higher and shorter, as written") {
        const auto notes = tapOneKey("Octave_Rain.vstpreset");
        REQUIRE(notes.size() == 4u);
        CHECK(notes.front().lengthMs > 0.0);  // the arp note has ended before its echoes come
        const double keyMs = notes.front().lengthMs;
        const std::array<double, 4> lengthMs{keyMs, 0.6 * keyMs, 0.36 * keyMs, 0.216 * keyMs};
        for (size_t echo = 1; echo < notes.size(); ++echo) {
            INFO("echo " << echo);
            CHECK(notes[echo].pitch == 60 + 12 * static_cast<int>(echo));
            CHECK(std::abs(notes[echo].onMs - static_cast<double>(echo) * 125.0) <= 1.0);
            CHECK(std::abs(notes[echo].lengthMs - lengthMs[echo]) <= 1.0);
        }
    }
}

// The same mistake on the steps the generator does not write: turned on by the user, they played at 0.474x.
TEST_CASE("Gradus MIDI Delay presets: a delay step they leave unused plays at 1.0x", "[gradus][preset][delay]") {
    struct Written {
        const char* file;
        size_t steps;
        float gateScale;
    };
    constexpr std::array<Written, 5> kPresets{{{"Dotted_Echo.vstpreset", 8, 1.0f},
                                               {"Fifth_Cascade.vstpreset", 4, 0.8f},
                                               {"Scatter_Delay.vstpreset", 8, 1.0f},
                                               {"Fading_Canon.vstpreset", 8, 0.9f},
                                               {"Octave_Rain.vstpreset", 6, 0.6f}}};
    for (const Written& written : kPresets) {
        INFO(written.file);
        IPtr<IBStream> stream =
            openPreset(std::filesystem::path(GRADUS_RESOURCES_DIR) / "presets" / "Arp v1.7" / written.file);
        REQUIRE(stream != nullptr);
        PresetFile preset(stream);
        REQUIRE(preset.readChunkList());
        const PresetFile::Entry* entry = preset.getEntry(kComponentState);
        REQUIRE(entry != nullptr);
        auto chunk = owned(new ReadOnlyBStream(stream, entry->offset, entry->size));
        const auto params = std::make_unique<Gradus::ArpeggiatorParams>();
        REQUIRE(Gradus::readComponentState(chunk, *params));
        for (size_t step = 0; step < params->midiDelayGateScaleSteps.size(); ++step) {
            INFO("delay step " << step + 1);
            const float expected = step < written.steps ? written.gateScale : 1.0f;
            CHECK(std::abs(params->midiDelayGateScaleSteps[step].load() - expected) <= 0.0001f);
        }
    }
}

// Gradus audit T4.4 and T4.5: what the presets play. Each one is loaded, keys are held from the first sample of a bar,
// and the notes at the MIDI output are collected.
namespace {

constexpr double kPlayRate = 48000.0;
constexpr float kKeyVelocity = 100.0f / 127.0f;

struct SoundingNote {
    int pitch = 0;
    int velocity = 0;
    int64_t on = 0;
    int64_t off = -1;  ///< -1: still held at the end

    [[nodiscard]] double lengthMs() const { return static_cast<double>(off - on) * 1000.0 / kPlayRate; }
};

using Settings = std::vector<std::pair<ParamID, ParamValue>>;

/// Loads `presetFile` (under resources/presets), sets `settings` and holds `keys` for `bars` bars of 4/4 at `tempo`.
std::vector<SoundingNote> playPreset(const char* presetFile, const std::vector<int16>& keys, int bars,
                                     double tempo = 120.0, const Settings& settings = {})
{
    constexpr int32 kBlock = 480;
    Gradus::Processor processor;
    REQUIRE(processor.initialize(nullptr) == kResultOk);
    {
        IPtr<IBStream> stream = openPreset(std::filesystem::path(GRADUS_RESOURCES_DIR) / "presets" / presetFile);
        REQUIRE(stream != nullptr);
        PresetFile preset(stream);
        REQUIRE(preset.readChunkList());
        REQUIRE(preset.restoreComponentState(&processor));
    }
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.sampleRate = kPlayRate;
    setup.maxSamplesPerBlock = kBlock;
    REQUIRE(processor.setupProcessing(setup) == kResultOk);
    REQUIRE(processor.setActive(static_cast<TBool>(true)) == kResultOk);

    std::vector<float> outL(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlock), 0.0f);
    std::array<float*, 2> channels{outL.data(), outR.data()};
    AudioBusBuffers outputBus{};
    outputBus.numChannels = 2;
    outputBus.channelBuffers32 = channels.data();
    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    Krate::Test::ParameterChanges changes;
    for (const auto& [id, value] : settings) changes.add(id, value);
    ProcessContext context{};
    context.state = ProcessContext::kPlaying | ProcessContext::kTempoValid | ProcessContext::kTimeSigValid |
                    ProcessContext::kProjectTimeMusicValid | ProcessContext::kBarPositionValid;
    context.tempo = tempo;
    context.timeSigNumerator = 4;
    context.timeSigDenominator = 4;
    context.sampleRate = kPlayRate;
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kBlock;
    data.numOutputs = 1;
    data.outputs = &outputBus;
    data.inputEvents = &inEvents;
    data.outputEvents = &outEvents;
    data.inputParameterChanges = &changes;
    data.processContext = &context;

    for (const int16 key : keys) inEvents.addNoteOn(key, kKeyVelocity);
    std::vector<SoundingNote> notes;
    const auto total = static_cast<int64_t>(bars * 4.0 * 60.0 / tempo * kPlayRate);
    for (int64_t start = 0; start < total; start += kBlock) {
        context.projectTimeSamples = start;
        context.projectTimeMusic = static_cast<double>(start) / kPlayRate * tempo / 60.0;
        context.barPositionMusic = std::floor(context.projectTimeMusic / 4.0) * 4.0;
        outEvents.clear();
        REQUIRE(processor.process(data) == kResultOk);
        inEvents.clear();
        changes.clear();
        for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultOk || start + e.sampleOffset >= total) continue;
            if (e.type == Event::kNoteOnEvent) {
                notes.push_back({.pitch = e.noteOn.pitch,
                                 .velocity = static_cast<int>(std::lround(e.noteOn.velocity * 127.0f)),
                                 .on = start + e.sampleOffset});
            } else if (e.type == Event::kNoteOffEvent) {
                const auto open = std::find_if(notes.begin(), notes.end(), [&e](const SoundingNote& n) {
                    return n.pitch == e.noteOff.pitch && n.off < 0;
                });
                if (open != notes.end()) open->off = start + e.sampleOffset;
            }
        }
    }
    REQUIRE(processor.setActive(static_cast<TBool>(false)) == kResultOk);
    REQUIRE(processor.terminate() == kResultOk);
    return notes;
}

std::set<int> pitchesOf(const std::vector<SoundingNote>& notes)
{
    std::set<int> pitches;
    for (const SoundingNote& note : notes) pitches.insert(note.pitch);
    return pitches;
}

std::set<int> pitchClassesOf(const std::vector<SoundingNote>& notes)
{
    std::set<int> classes;
    for (const SoundingNote& note : notes) classes.insert(note.pitch % 12);
    return classes;
}

std::string listOf(const std::set<int>& values)
{
    std::string list;
    for (const int value : values) list += std::to_string(value) + " ";
    return list;
}

ParamID idAt(ParamID first, size_t step) { return static_cast<ParamID>(first + step); }

/// The length and the steps of the preset's pitch lane, as the controller shows them.
std::vector<int> pitchLaneOf(const char* presetFile)
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);
    {
        IPtr<IBStream> stream = openPreset(std::filesystem::path(GRADUS_RESOURCES_DIR) / "presets" / presetFile);
        REQUIRE(stream != nullptr);
        PresetFile preset(stream);
        REQUIRE(preset.readChunkList());
        REQUIRE(preset.restoreComponentState(&controller));
    }
    const auto length =
        static_cast<size_t>(std::lround(controller.getParamNormalized(Gradus::kArpPitchLaneLengthId) * 31.0) + 1);
    std::vector<int> steps;
    for (size_t step = 0; step < length; ++step) {
        const ParamValue value = controller.getParamNormalized(idAt(Gradus::kArpPitchLaneStep0Id, step));
        steps.push_back(static_cast<int>(std::lround(value * 48.0)) - 24);
    }
    REQUIRE(controller.terminate() == kResultOk);
    return steps;
}

}  // namespace

// GRA-F101: outside the Chromatic scale the engine reads a pitch step as scale degrees; these lanes held semitones.
TEST_CASE("Gradus factory presets: pitch lanes written for a scale hold scale degrees", "[gradus][vst][preset]")
{
    struct Lane {
        const char* file;
        std::vector<int> steps;
    };
    const std::vector<Lane> lanes{
        {"Arp Acid/Acid_Bass_303.vstpreset", {0, 0, 1, 0, -5, 0, 2, 0, 0, 1, 0, 3, -5, 0, 0, 2}},
        {"Arp Acid/Acid_Stab.vstpreset", {0, 0, 6, 0, -6, 0, 0, 6}},  // on the accented steps (GRA-F105)
        {"Arp Acid/Acid_Slide_Machine.vstpreset", {0, 1, 2, 3, 4, 3, 2, 1}},
        {"Arp Acid/Acid_Bubbles.vstpreset", {0, 4, -2, 1, 6, -1, 2, 0, 4, -4, 1, 5, -2, 0, 6, -6}},
        {"Arp Acid/Acid_Hypnotic.vstpreset", {0, 0, 0, -5, 0, 0, 0, 5}},
        {"Arp Polymetric/5x11_Hypnosis.vstpreset", {0, 1, 3, 4, 2, -1, 0, 3, 4, 6, 7}},
        {"Arp Polymetric/Prime_Cascade_3x7x11.vstpreset", {0, 2, 3, 4, 5, 6, 7, 5, 4, 3, 2}},
        {"Arp Generative/Spice_Evolver.vstpreset", {0, 1, 2, 3, 4}},
        {"Arp Generative/Chaos_Garden.vstpreset", {0, 3, -3, 6, -6, 2, 4, -2}},
        {"Arp Generative/Random_Walk_Drift.vstpreset", {0, 2, 4, 6, 4, 2, 1}},
        {"Arp Generative/Probability_Machine.vstpreset", {0, 1, 2, 4, 5, 6, 4, 2}},
        {"Arp Generative/Cosmic_Entropy.vstpreset", {0, -8, 4, 10, -5, 2, 8, -4, 6, -7, 16}},
        {"Arp Performance/Build_and_Drop.vstpreset", {0, 1, 2, 3, 0, 2, 3, 5}},
        {"Arp Advanced/Polyrhythmic_Cathedral.vstpreset", {0, 2, 4, 5, 0, -2, 2, 4, 6, 7, 5, 2, 0}},
        {"Arp Advanced/Chaos_Matrix.vstpreset", {0, -4, 2, 6, -2, 4, -6, 8, -8, 1}},  // ten steps (GRA-F104)
        {"Arp Advanced/Metamorphosis.vstpreset", {0, 2, 4, 6, -1}},
        {"Arp Advanced/Kitchen_Sink.vstpreset", {0, 1, 2, 3, 4, 5, 6, 7, 5, 3, 1}},
        {"Arp v1.5/Evolving_Haze.vstpreset", {0, 0, 3, 4, 7, 4, 3, 0, -3, 0, 3, 0}},
        {"Arp v1.5/Bass_Register_Lock.vstpreset", {0, 7, 0, 4, 0, 7, -7, 4, 0, 7, 0, 4, -3, 7, 0, 4}},
    };
    REQUIRE(lanes.size() == 19u);
    for (const Lane& lane : lanes) {
        INFO(lane.file);
        CHECK(pitchLaneOf(lane.file) == lane.steps);
    }

    // The octaves of Acid Hypnotic are octaves: 26 and 84 were two octaves and a fourth away.
    const auto pitches = pitchesOf(playPreset("Arp Acid/Acid_Hypnotic.vstpreset", {55}, 2));
    INFO("Acid Hypnotic on G3 plays " << listOf(pitches));
    CHECK(pitches == std::set<int>{43, 55, 67});
}

// GRA-F104: the lane and the Euclidean cycle had 11 steps each, so six pitch steps always fell on rests.
TEST_CASE("Gradus: Chaos Matrix plays every step of its pitch lane", "[gradus][preset]")
{
    using namespace Gradus;
    const auto lane = pitchLaneOf("Arp Advanced/Chaos_Matrix.vstpreset");
    const std::set<int> offsets(lane.begin(), lane.end());
    REQUIRE(offsets.size() == lane.size());

    // One key and one octave, without the settings that leave steps out by chance or add chord notes: each pitch step
    // that is played is a pitch of its own.
    const Settings plain{{kArpModeId, 0.0},
                         {kArpOctaveRangeId, 0.0},
                         {kArpSpiceId, 0.0},
                         {kArpConditionLaneLengthId, 0.0},
                         {kArpConditionLaneStep0Id, 0.0},
                         {kArpModifierLaneLengthId, 0.0},
                         {kArpModifierLaneStep0Id, 1.0 / 255.0},
                         {kArpChordLaneLengthId, 0.0},
                         {kArpChordLaneStep0Id, 0.0}};
    const auto pitches = pitchesOf(playPreset("Arp Advanced/Chaos_Matrix.vstpreset", {61}, 16, 120.0, plain));
    INFO("pitches: " << listOf(pitches));
    CHECK(pitches.size() == lane.size());
}

// GRA-F105: the octave jumps sat on the ghost steps, 7 to 9 ms long at under a third of the velocity.
TEST_CASE("Gradus: the octave jumps of Acid Stab are on its accented steps", "[gradus][preset]")
{
    constexpr int kKey = 65;
    constexpr int64_t kStep = 6000;  // 1/16 at 120 BPM
    struct Jump {
        int velocity = 0;
        double ms = 0.0;
    };
    std::map<int64_t, Jump> jumps;  // per step: a step with a ratchet strikes three times
    int loudest = 0;
    for (const SoundingNote& note : playPreset("Arp Acid/Acid_Stab.vstpreset", {kKey}, 4)) {
        loudest = std::max(loudest, note.velocity);
        if (note.pitch == kKey) continue;
        REQUIRE(note.off > note.on);
        Jump& jump = jumps[note.on / kStep];
        jump.velocity = std::max(jump.velocity, note.velocity);
        jump.ms += note.lengthMs();
    }
    REQUIRE(jumps.size() == 24u);  // three per half bar
    for (const auto& [step, jump] : jumps) {
        INFO("jump on step " << step % 8 << ", velocity " << jump.velocity << " of " << loudest << ", " << jump.ms << " ms");
        CHECK(jump.velocity == loudest);
        CHECK(jump.ms > 9.0);
    }
}

// GRA-045: the ties sat on the steps that should start the notes, so only every fourth arp note was struck.
TEST_CASE("Gradus: Falling Legato walks the whole chord", "[gradus][preset]")
{
    const auto notes = playPreset("Arp Classic/Falling_Legato.vstpreset", {48, 52, 55, 59}, 8);
    const auto classes = pitchClassesOf(notes);
    INFO("pitch classes: " << listOf(classes));
    CHECK(classes == std::set<int>{0, 4, 7, 11});
    // The keys have velocity 100 and no velocity step is above 1.0: only an accent is this loud.
    const auto accented =
        std::count_if(notes.begin(), notes.end(), [](const SoundingNote& n) { return n.velocity >= 110; });
    INFO(accented << " of " << notes.size() << " notes are accented");
    CHECK(accented >= 14);  // two per bar
}

// GRA-050: in Chord mode the chord lanes do nothing, one key played one note.
TEST_CASE("Gradus: the presets with a chord lane play chords from one key", "[gradus][preset][chord]")
{
    for (const char* file : {"Arp Advanced/Euclidean_Chord_Maze.vstpreset", "Arp v1.5/Guitar_Strum_Groove.vstpreset"}) {
        INFO(file);
        const auto classes = pitchClassesOf(playPreset(file, {67}, 4));
        INFO("pitch classes: " << listOf(classes));
        CHECK(classes.size() >= 4u);  // both lanes hold 7th chords
    }
}

// GRA-072: every fourth step sounds and the steps between use up an arp note, so four keys gave one of them.
TEST_CASE("Gradus: Build and Drop plays more than one note of a chord before Fill", "[gradus][preset]")
{
    const auto classes = pitchClassesOf(playPreset("Arp Performance/Build_and_Drop.vstpreset", {48, 52, 55, 59}, 8));
    INFO("pitch classes: " << listOf(classes));
    CHECK(classes.size() >= 3u);
}

// GRA-F102: the 8 notes of Up over two octaves ran in step with the 8 Euclidean steps.
TEST_CASE("Gradus: Tresillo plays all four keys of a chord and more than three notes", "[gradus][preset]")
{
    const auto notes = playPreset("Arp Euclidean/Tresillo_E(38).vstpreset", {48, 52, 55, 59}, 8);
    const auto pitches = pitchesOf(notes);
    INFO("pitches: " << listOf(pitches));
    CHECK(pitchClassesOf(notes) == std::set<int>{0, 4, 7, 11});
    CHECK(pitches.size() >= 6u);  // of the 8 that Up had in two octaves
}

// GRA-F103: a 5-step velocity lane under 8 Euclidean steps put its ghost values on the hits.
TEST_CASE("Gradus: the three hits of Tresillo are strong in every bar", "[gradus][preset]")
{
    constexpr int64_t kStep = 6000;  // 1/16 at 120 BPM
    std::map<int64_t, int> hits;     // the softest strike of each step; a ratchet strikes twice
    for (const SoundingNote& note : playPreset("Arp Euclidean/Tresillo_E(38).vstpreset", {48, 52, 55, 59}, 8)) {
        const auto [hit, first] = hits.try_emplace(note.on / kStep, note.velocity);
        if (!first) hit->second = std::min(hit->second, note.velocity);
    }
    REQUIRE(hits.size() == 48u);
    std::string ghosts;
    for (const auto& [step, velocity] : hits) {
        CHECK((step % 8 == 0 || step % 8 == 3 || step % 8 == 6));
        // The keys have velocity 100, the strong values of the lane are 0.85 to 1.0, its ghosts 0.35 and 0.4.
        if (velocity < 80) ghosts += "step " + std::to_string(step) + " at " + std::to_string(velocity) + ", ";
    }
    CHECK(ghosts == "");
}

// GRA-U08: the echoes came exactly when their pitch was played again, which drops them or cuts them to a click.
TEST_CASE("Gradus: Fading Canon plays its echoes", "[gradus][preset][delay]")
{
    Settings noDelay;
    for (size_t step = 0; step < 32; ++step) noDelay.emplace_back(idAt(Gradus::kArpMidiDelayActiveStep0Id, step), 0.0);
    for (const double tempo : {97.0, 120.0}) {
        for (const std::vector<int16>& keys : {std::vector<int16>{60}, std::vector<int16>{60, 64, 67}}) {
            const auto notes = playPreset("Arp v1.7/Fading_Canon.vstpreset", keys, 16, tempo);
            const auto played = playPreset("Arp v1.7/Fading_Canon.vstpreset", keys, 16, tempo, noDelay).size();
            REQUIRE(played >= 127u);  // 16 bars of 1/8 notes; Humanize can move the last one past the end
            REQUIRE(notes.size() >= played);
            const auto tooShort = std::count_if(notes.begin(), notes.end(), [](const SoundingNote& n) {
                return n.off >= 0 && n.lengthMs() < 3.0;
            });
            INFO(keys.size() << " keys at " << tempo << " BPM: " << played << " played notes, " << notes.size() - played
                             << " echoes");
            CHECK(tooShort == 0);
            CHECK(notes.size() - played > played);
        }
    }
}

}} // namespace KRATE_UNITY_ID
