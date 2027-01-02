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

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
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

}} // namespace KRATE_UNITY_ID
