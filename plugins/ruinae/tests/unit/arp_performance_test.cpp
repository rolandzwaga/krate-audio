// ==============================================================================
// Arpeggiator Performance & Stress Tests (082-presets-polish)
// ==============================================================================
// Tests for CPU overhead measurement, stress testing under worst-case conditions,
// and note-on/note-off matching under extreme load.
//
// Phase 5 (US3): T054, T055, T056
//
// Reference: specs/082-presets-polish/spec.md FR-016 to FR-019, SC-002, SC-003
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"

#include <krate/dsp/processors/arpeggiator_core.h>

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <vector>
#include "vst_param_changes.h"
#include "vst_event_list.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

// =============================================================================
// Mock Infrastructure (same pattern as arp_integration_test.cpp)
// =============================================================================

namespace {

// IEventList mock consolidated into tests/test_helpers/vst_event_list.h
using PerfTestEventList = Krate::Test::EventList;


// Parameter-change mocks consolidated into tests/test_helpers/vst_param_changes.h
using PerfTestParamQueue = Krate::Test::ParamValueQueue;
using PerfTestParamChanges = Krate::Test::ParameterChanges;
using PerfEmptyParamChanges = Krate::Test::ParameterChanges;






// =============================================================================
// Performance Test Fixture
// =============================================================================

struct PerfTestFixture {
    Ruinae::Processor processor;
    PerfTestEventList events;
    PerfEmptyParamChanges emptyParams;
    std::vector<float> outL;
    std::vector<float> outR;
    float* channelBuffers[2];
    Steinberg::Vst::AudioBusBuffers outputBus{};
    Steinberg::Vst::ProcessData data{};
    Steinberg::Vst::ProcessContext processContext{};
    static constexpr size_t kBlockSize = 512;
    static constexpr double kSampleRate = 44100.0;

    PerfTestFixture() : outL(kBlockSize, 0.0f), outR(kBlockSize, 0.0f) {
        channelBuffers[0] = outL.data();
        channelBuffers[1] = outR.data();
        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channelBuffers;

        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = static_cast<Steinberg::int32>(kBlockSize);
        data.numInputs = 0;
        data.inputs = nullptr;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.inputParameterChanges = &emptyParams;
        data.inputEvents = &events;

        processContext.state = Steinberg::Vst::ProcessContext::kPlaying
                            | Steinberg::Vst::ProcessContext::kTempoValid
                            | Steinberg::Vst::ProcessContext::kTimeSigValid;
        processContext.tempo = 120.0;
        processContext.timeSigNumerator = 4;
        processContext.timeSigDenominator = 4;
        processContext.sampleRate = kSampleRate;
        processContext.projectTimeMusic = 0.0;
        processContext.projectTimeSamples = 0;
        data.processContext = &processContext;

        processor.initialize(nullptr);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = static_cast<Steinberg::int32>(kBlockSize);
        processor.setupProcessing(setup);
        processor.setActive(true);
    }

    ~PerfTestFixture() {
        processor.setActive(false);
        processor.terminate();
    }

    void processBlock() {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        processor.process(data);
        processContext.projectTimeSamples += static_cast<Steinberg::int64>(kBlockSize);
        processContext.projectTimeMusic +=
            static_cast<double>(kBlockSize) / kSampleRate
            * (processContext.tempo / 60.0);
    }

    void processBlockWithParams(PerfTestParamChanges& params) {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        data.inputParameterChanges = &params;
        processor.process(data);
        data.inputParameterChanges = &emptyParams;
        processContext.projectTimeSamples += static_cast<Steinberg::int64>(kBlockSize);
        processContext.projectTimeMusic +=
            static_cast<double>(kBlockSize) / kSampleRate
            * (processContext.tempo / 60.0);
    }

    void clearEvents() {
        events.clear();
    }

    void enableArp() {
        PerfTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
        processBlockWithParams(params);
    }

    void disableArp() {
        PerfTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 0.0);
        processBlockWithParams(params);
    }

    void setTransportPlaying(bool playing) {
        if (playing) {
            processContext.state |= Steinberg::Vst::ProcessContext::kPlaying;
        } else {
            processContext.state &= ~static_cast<Steinberg::uint32>(
                Steinberg::Vst::ProcessContext::kPlaying);
        }
    }
};

/// Normalised value of note-value dropdown index i: the handler reads
/// value * (kNoteValueDropdownCount - 1) (arpeggiator_params.h).
constexpr double kNoteValueSteps = static_cast<double>(Krate::DSP::kNoteValueDropdownCount - 1);

} // anonymous namespace

// =============================================================================
// T054: CPU overhead of arp is less than 0.1%
// =============================================================================

TEST_CASE("Arp CPU overhead is less than 0.5% of a single core at 44.1kHz",
          "[arp][performance][wallclock]") {
    // Measure the difference in processing time between arp disabled vs enabled.
    // The overhead is expressed as a percentage of the real-time budget:
    //   budget_per_block_ms = (512 / 44100) * 1000 = ~11.6ms
    //   overhead% = (arp_time - noarp_time) / (N * budget_per_block_ms) * 100
    //
    // [performance] keeps it out of the sharded gate (tools/run-cpu-tests.js runs
    // it alone); it can fail there (R-127).

    constexpr int N = 10000;
    constexpr double budgetPerBlockMs = (512.0 / 44100.0) * 1000.0;

    // --- Measure with arp DISABLED ---
    {
        PerfTestFixture f;
        // Send a chord so the synth engine has work to do
        f.events.addNoteOn(60, 0.8f);
        f.events.addNoteOn(64, 0.8f);
        f.events.addNoteOn(67, 0.8f);
        f.processBlock();
        f.clearEvents();

        // Warm up
        for (int i = 0; i < 100; ++i) {
            f.processBlock();
        }
    }

    double noArpTimeMs = 0.0;
    {
        PerfTestFixture f;
        // Arp disabled (default)
        f.events.addNoteOn(60, 0.8f);
        f.events.addNoteOn(64, 0.8f);
        f.events.addNoteOn(67, 0.8f);
        f.processBlock();
        f.clearEvents();

        auto start = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < N; ++i) {
            f.processBlock();
        }
        auto end = std::chrono::high_resolution_clock::now();
        noArpTimeMs = std::chrono::duration<double, std::milli>(end - start).count();
    }

    double arpTimeMs = 0.0;
    {
        PerfTestFixture f;
        // Enable arp with a moderate pattern (Basic Up 1/16)
        {
            PerfTestParamChanges params;
            params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
            params.addChange(Ruinae::kArpModeId, 0.0);              // Up
            params.addChange(Ruinae::kArpNoteValueId, 7.0 / kNoteValueSteps);  // 1/16 (index 7)
            f.processBlockWithParams(params);
        }

        // Send a chord
        f.events.addNoteOn(60, 0.8f);
        f.events.addNoteOn(64, 0.8f);
        f.events.addNoteOn(67, 0.8f);
        f.processBlock();
        f.clearEvents();

        auto start = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < N; ++i) {
            f.processBlock();
        }
        auto end = std::chrono::high_resolution_clock::now();
        arpTimeMs = std::chrono::duration<double, std::milli>(end - start).count();
    }

    double overheadPct = (arpTimeMs - noArpTimeMs) / (N * budgetPerBlockMs) * 100.0;

    INFO("No-arp total time: " << noArpTimeMs << " ms");
    INFO("Arp total time: " << arpTimeMs << " ms");
    INFO("Delta: " << (arpTimeMs - noArpTimeMs) << " ms");
    INFO("Budget per block: " << budgetPerBlockMs << " ms");
    INFO("Overhead: " << overheadPct << "%");

    // The arp overhead should be negligible -- well under 0.5% of real-time budget.
    // (0.5% threshold tolerates system load variance while still catching regressions.)
    CHECK(overheadPct < 0.5);
}

// =============================================================================
// T055: Stress test -- worst-case scenario
// =============================================================================

TEST_CASE("Stress test: 10 notes, ratchet=4 all steps, all lanes active, "
          "spice=100%, 200 BPM, 1/32",
          "[arp][stress]") {
    PerfTestFixture f;
    PerfTestEventList out;
    f.data.outputEvents = &out;

    // Set tempo to 200 BPM
    f.processContext.tempo = 200.0;

    // Configure the arp with worst-case settings
    {
        PerfTestParamChanges params;
        // Enable arp, mode = Up, rate = 1/32 (index 4)
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
        params.addChange(Ruinae::kArpModeId, 0.0);              // Up
        params.addChange(Ruinae::kArpNoteValueId, 4.0 / kNoteValueSteps);  // 1/32 (index 4)
        params.addChange(Ruinae::kArpMidiOutId, 1.0);           // MIDI Out: the bus under test

        // All 6 lane lengths = 32
        params.addChange(Ruinae::kArpVelocityLaneLengthId, 31.0 / 31.0); // len=32
        params.addChange(Ruinae::kArpGateLaneLengthId, 31.0 / 31.0);     // len=32
        params.addChange(Ruinae::kArpPitchLaneLengthId, 31.0 / 31.0);    // len=32
        params.addChange(Ruinae::kArpModifierLaneLengthId, 31.0 / 31.0); // len=32
        params.addChange(Ruinae::kArpRatchetLaneLengthId, 31.0 / 31.0);  // len=32
        params.addChange(Ruinae::kArpConditionLaneLengthId, 31.0 / 31.0);// len=32

        // Ratchet = 4 on all 32 steps (normalized: (4-1)/3 = 1.0)
        for (int i = 0; i < 32; ++i) {
            params.addChange(
                static_cast<Steinberg::Vst::ParamID>(Ruinae::kArpRatchetLaneStep0Id + i),
                1.0);  // ratchet = 4
        }

        // Spice = 1.0 (100%)
        params.addChange(Ruinae::kArpSpiceId, 1.0);

        f.processBlockWithParams(params);
    }

    // Send 10 held MIDI notes (C3 to A3)
    for (int i = 0; i < 10; ++i) {
        f.events.addNoteOn(static_cast<int16_t>(48 + i), 0.8f);
    }
    f.processBlock();
    f.clearEvents();
    // `out` still holds the first step's events (it fires in the block that took the
    // key presses); the first tally() below counts them.

    // Run process() for 10 seconds worth of blocks at 44.1kHz with 512-sample blocks
    // 10 seconds = 441000 samples = 441000/512 = ~861 blocks
    constexpr int kBlocksFor10Seconds = static_cast<int>(
        (10.0 * 44100.0) / 512.0) + 1;  // ~862

    // The processor's per-block arp event buffer holds 128 events
    // (Processor::arpEvents_); a block that reaches it has dropped events.
    constexpr int kArpEventCap = 128;
    std::array<int, 128> noteOns{};
    std::array<int, 128> noteOffs{};
    int totalNoteOns = 0;
    int maxEventsInBlock = 0;
    auto tally = [&] {
        int inBlock = 0;
        for (Steinberg::int32 e = 0; e < out.getEventCount(); ++e) {
            Steinberg::Vst::Event ev{};
            if (out.getEvent(e, ev) != Steinberg::kResultTrue) continue;
            if (ev.type == Steinberg::Vst::Event::kNoteOnEvent && ev.noteOn.velocity > 0.0f) {
                ++noteOns[static_cast<size_t>(ev.noteOn.pitch & 0x7F)];
                ++totalNoteOns;
                ++inBlock;
            } else if (ev.type == Steinberg::Vst::Event::kNoteOnEvent) {
                ++noteOffs[static_cast<size_t>(ev.noteOn.pitch & 0x7F)];
                ++inBlock;
            } else if (ev.type == Steinberg::Vst::Event::kNoteOffEvent) {
                ++noteOffs[static_cast<size_t>(ev.noteOff.pitch & 0x7F)];
                ++inBlock;
            }
        }
        maxEventsInBlock = std::max(maxEventsInBlock, inBlock);
        out.clear();
    };

    for (int i = 0; i < kBlocksFor10Seconds; ++i) {
        f.processBlock();
        tally();
    }

    // Stop the transport: the arp ends every note it still sounds.
    f.setTransportPlaying(false);
    for (int i = 0; i < 20; ++i) {
        f.processBlock();
        tally();
    }

    INFO("Note-ons on the MIDI output: " << totalNoteOns);
    INFO("Largest event count in one block: " << maxEventsInBlock);

    // 10 notes at 1/32, 200 BPM, ratchet 4: the output must carry notes ...
    REQUIRE(totalNoteOns > 0);
    // ... balanced per pitch (no stuck note on the bus) ...
    for (size_t p = 0; p < noteOns.size(); ++p) {
        INFO("pitch " << p);
        CHECK(noteOns[p] == noteOffs[p]);
    }
    // ... and no block anywhere near the event cap.
    CHECK(maxEventsInBlock < kArpEventCap);
}

// =============================================================================
// T056: Stress test -- all note-on events have matching note-off events
// =============================================================================
// Uses ArpeggiatorCore directly to collect all output ArpEvents and verify that
// the cumulative note-on count equals the cumulative note-off count after
// transport is stopped. This ensures no stuck notes under worst-case load.

TEST_CASE("Stress test: all note-on events have matching note-off events",
          "[arp][stress]") {
    using namespace Krate::DSP;

    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;

    ArpeggiatorCore arp;
    arp.prepare(kSampleRate, kBlockSize);
    arp.reset();

    // Enable arp, mode = Up, rate = 1/32
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::ThirtySecond, NoteModifier::None);

    // All 6 lane lengths = 32
    arp.velocityLane().setLength(32);
    arp.gateLane().setLength(32);
    arp.pitchLane().setLength(32);
    arp.modifierLane().setLength(32);
    arp.ratchetLane().setLength(32);
    arp.conditionLane().setLength(32);

    // Set modifier lane: all steps active
    for (size_t i = 0; i < 32; ++i) {
        arp.modifierLane().setStep(i, static_cast<uint8_t>(kStepActive));
    }

    // Ratchet = 4 on all 32 steps
    for (size_t i = 0; i < 32; ++i) {
        arp.ratchetLane().setStep(i, static_cast<uint8_t>(4));
    }

    // Spice = 100%
    arp.setSpice(1.0f);

    // Feed 10 held notes (C3 to A3)
    for (uint8_t i = 0; i < 10; ++i) {
        arp.noteOn(static_cast<uint8_t>(48 + i), 100);
    }

    // Prepare block context: 200 BPM, transport playing
    BlockContext ctx;
    ctx.sampleRate = kSampleRate;
    ctx.blockSize = kBlockSize;
    ctx.tempoBPM = 200.0;
    ctx.timeSignatureNumerator = 4;
    ctx.timeSignatureDenominator = 4;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Collect all ArpEvents over 10 seconds of processing
    // 10 seconds at 44.1kHz / 512 samples per block = ~862 blocks
    constexpr int kBlocksFor10Seconds = static_cast<int>(
        (10.0 * kSampleRate) / static_cast<double>(kBlockSize)) + 1;

    size_t totalNoteOns = 0;
    size_t totalNoteOffs = 0;
    std::array<ArpEvent, 128> blockEvents{};

    for (int i = 0; i < kBlocksFor10Seconds; ++i) {
        size_t count = arp.processBlock(ctx, blockEvents);
        for (size_t j = 0; j < count; ++j) {
            if (blockEvents[j].type == ArpEvent::Type::NoteOn) {
                ++totalNoteOns;
            } else if (blockEvents[j].type == ArpEvent::Type::NoteOff) {
                ++totalNoteOffs;
            }
        }
        ctx.transportPositionSamples += static_cast<int64_t>(kBlockSize);
    }

    // Stop transport (not disable arp) -- this should trigger note-off flush
    // for all currently sounding arp notes (FR-031 transport stop handling)
    ctx.isPlaying = false;

    // Process additional blocks after transport stop to collect remaining note-offs.
    // A few blocks should be enough for all pending note-offs to be emitted.
    constexpr int kDrainBlocks = 20;
    for (int i = 0; i < kDrainBlocks; ++i) {
        size_t count = arp.processBlock(ctx, blockEvents);
        for (size_t j = 0; j < count; ++j) {
            if (blockEvents[j].type == ArpEvent::Type::NoteOn) {
                ++totalNoteOns;
            } else if (blockEvents[j].type == ArpEvent::Type::NoteOff) {
                ++totalNoteOffs;
            }
        }
        ctx.transportPositionSamples += static_cast<int64_t>(kBlockSize);
    }

    INFO("Total note-ons: " << totalNoteOns);
    INFO("Total note-offs: " << totalNoteOffs);

    // Under stress conditions (10 notes, ratchet=4, 1/32 at 200 BPM, spice=100%),
    // the arp must produce a matched note-on/note-off count. Any mismatch means
    // stuck notes (FR-024, FR-025).
    REQUIRE(totalNoteOns > 0);
    REQUIRE(totalNoteOns == totalNoteOffs);
}

}} // namespace KRATE_UNITY_ID
