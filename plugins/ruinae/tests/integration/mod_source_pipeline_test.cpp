// ==============================================================================
// Integration Test: Mod Source Pipeline - All Sources via Parameter Pipeline
// ==============================================================================
// Tests that EVERY mod source produces non-zero modulation when routed through
// the full parameter pipeline (normalized params → processor → engine → output).
//
// Bug report: Rungler and Macros don't modulate Global Filter Cutoff, but LFO1
// does. This test isolates whether the bug is in the parameter pipeline or
// the Controller/UI layer.
//
// Strategy:
// 1. For each ModSource, compute the SAME normalized values the Controller would
// 2. Send them to the Processor via mock IParameterChanges
// 3. Process audio blocks with global filter enabled
// 4. Verify modulation offset is non-zero (via output level difference)
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "parameters/dropdown_mappings.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <krate/dsp/core/modulation_types.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include "vst_param_changes.h"
#include "vst_event_list.h"
#include "test_helpers/reverb_metrics.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// Mock: Single Parameter Value Queue
// =============================================================================

// Parameter-change mocks consolidated into tests/test_helpers/vst_param_changes.h
using PipelineParamValueQueue = Krate::Test::ParamValueQueue;
using PipelineParamChanges = Krate::Test::ParameterChanges;


// =============================================================================
// Mock: Parameter Changes Container
// =============================================================================



// =============================================================================
// Mock: Empty Event List
// =============================================================================

// IEventList mock consolidated into tests/test_helpers/vst_event_list.h
using PipelineEmptyEventList = Krate::Test::EventList;


// =============================================================================
// Mock: NoteOn Event List (fires once)
// =============================================================================

class PipelineNoteOnEvents final : public Steinberg::Vst::IEventList {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void**) override {
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    // A pure read: the shared event cursor reads each event more than once
    // (block_event_cursor.h). The fixture swaps the list out after one call.
    Steinberg::int32 PLUGIN_API getEventCount() override { return 1; }
    Steinberg::tresult PLUGIN_API getEvent(Steinberg::int32 index,
                                            Steinberg::Vst::Event& e) override {
        if (index != 0) return Steinberg::kResultFalse;
        e = {};
        e.type = Steinberg::Vst::Event::kNoteOnEvent;
        e.sampleOffset = 0;
        e.noteOn.channel = 0;
        e.noteOn.pitch = 60;
        e.noteOn.velocity = 0.8f;
        e.noteOn.noteId = -1;
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API addEvent(Steinberg::Vst::Event&) override {
        return Steinberg::kResultTrue;
    }
};

// =============================================================================
// Helper: compute RMS of a buffer
// =============================================================================

float computeRMS(const float* buffer, size_t numSamples) {
    if (numSamples == 0) return 0.0f;
    double sumSq = 0.0;
    for (size_t i = 0; i < numSamples; ++i) {
        sumSq += static_cast<double>(buffer[i]) * static_cast<double>(buffer[i]);
    }
    return static_cast<float>(std::sqrt(sumSq / static_cast<double>(numSamples)));
}

// =============================================================================
// Helper: compute the same normalized source value the Controller would send
// =============================================================================
// The controller does:
//   int dspSrcIdx = uiGridIndex + 1;  (skip None at 0)
//   double srcNorm = dspSrcIdx / (kModSourceCount - 1);
//
// For our test, we use the DSP ModSource enum directly:
//   srcNorm = static_cast<int>(modSource) / 13.0

double sourceToNormalized(ModSource src) {
    return static_cast<double>(static_cast<int>(src)) /
           static_cast<double>(Ruinae::kModSourceCount - 1);
}

// Destination normalized: index / (kModDestCount - 1)
// Index 0 = GlobalFilterCutoff
double destToNormalized(int destIndex) {
    return static_cast<double>(destIndex) /
           static_cast<double>(Ruinae::kModDestCount - 1);
}

// Amount normalized: bipolar [-1,+1] mapped to [0,1]
// amount 1.0 → normalized 1.0
// amount 0.0 → normalized 0.5
// amount -1.0 → normalized 0.0
double amountToNormalized(float amount) {
    return static_cast<double>((amount + 1.0f) / 2.0f);
}

// =============================================================================
// Test fixture
// =============================================================================

// Exposes the read-only engine accessor for tests that assert on DSP state.
class PipelineTestProcessor : public Ruinae::Processor {
public:
    using Ruinae::Processor::engine;
};

struct ModSourcePipelineFixture {
    PipelineTestProcessor processor;
    PipelineEmptyEventList emptyEvents;
    std::vector<float> outL;
    std::vector<float> outR;
    float* channelBuffers[2] = {nullptr, nullptr};
    Steinberg::Vst::AudioBusBuffers outputBus{};
    Steinberg::Vst::ProcessData data{};
    static constexpr size_t kBlockSize = 512;
    static constexpr int kWarmUpBlocks = 20;

    ModSourcePipelineFixture() : outL(kBlockSize, 0.0f), outR(kBlockSize, 0.0f) {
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
        data.inputEvents = &emptyEvents;
        data.processContext = nullptr;

        processor.initialize(nullptr);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.sampleRate = 44100.0;
        setup.maxSamplesPerBlock = static_cast<Steinberg::int32>(kBlockSize);
        processor.setupProcessing(setup);
        processor.setActive(static_cast<Steinberg::TBool>(true));
    }

    ~ModSourcePipelineFixture() {
        processor.setActive(static_cast<Steinberg::TBool>(false));
        processor.terminate();
    }

    void processWithParams(PipelineParamChanges& params) {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        data.inputParameterChanges = &params;
        processor.process(data);
    }

    void processEmpty() {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        PipelineParamChanges empty;
        data.inputParameterChanges = &empty;
        processor.process(data);
    }

    // Measure total RMS over multiple blocks (after warm-up)
    float measureRms(int measureBlocks = 30) {
        float totalRms = 0.0f;
        int counted = 0;
        for (int i = 0; i < measureBlocks; ++i) {
            processEmpty();
            if (i >= 5) {  // skip warm-up
                totalRms += computeRMS(outL.data(), kBlockSize);
                counted++;
            }
        }
        return (counted > 0) ? totalRms / static_cast<float>(counted) : 0.0f;
    }
};

// =============================================================================
// DIAGNOSTIC TEST: Verify all mod sources produce modulation via param pipeline
// =============================================================================
// This is the main diagnostic test. It routes each source to GlobalFilterCutoff
// via the parameter pipeline and checks whether modulation actually occurs.

TEST_CASE("Mod source pipeline: each source produces modulation via param pipeline",
          "[mod-source-pipeline][integration][diagnostic]") {

    // Test each mod source by routing it through the parameter pipeline
    struct SourceTestCase {
        ModSource source;
        const char* name;
    };

    // All non-None sources
    const SourceTestCase sources[] = {
        {ModSource::LFO1,          "LFO1"},
        {ModSource::LFO2,          "LFO2"},
        {ModSource::EnvFollower,   "EnvFollower"},
        {ModSource::Random,        "Random"},
        {ModSource::Macro1,        "Macro1"},
        {ModSource::Macro2,        "Macro2"},
        {ModSource::Macro3,        "Macro3"},
        {ModSource::Macro4,        "Macro4"},
        {ModSource::Chaos,         "Chaos"},
        {ModSource::Rungler,       "Rungler"},
        {ModSource::SampleHold,    "SampleHold"},
        {ModSource::PitchFollower, "PitchFollower"},
        {ModSource::Transient,     "Transient"},
    };

    for (const auto& tc : sources) {
        DYNAMIC_SECTION("Source: " << tc.name) {
            // -----------------------------------------------------------
            // Setup: fresh processor with global filter enabled at 1kHz
            // -----------------------------------------------------------
            ModSourcePipelineFixture f;

            // Enable global filter (lowpass at 1kHz)
            PipelineParamChanges setupParams;
            setupParams.addChange(Ruinae::kGlobalFilterEnabledId, 1.0);
            setupParams.addChange(Ruinae::kGlobalFilterCutoffId, 0.3);  // ~1kHz
            setupParams.addChange(Ruinae::kGlobalFilterTypeId, 0.0);    // Lowpass
            setupParams.addChange(Ruinae::kGlobalFilterResonanceId, 0.2);
            // Disable effects to isolate filter behavior
            setupParams.addChange(Ruinae::kDelayEnabledId, 0.0);
            setupParams.addChange(Ruinae::kReverbEnabledId, 0.0);
            setupParams.addChange(Ruinae::kModulationTypeId, 0.0);  // None
            f.processWithParams(setupParams);

            // -----------------------------------------------------------
            // Step 1: Measure baseline RMS (no modulation)
            // -----------------------------------------------------------
            {
                PipelineNoteOnEvents noteOn;
                f.data.inputEvents = &noteOn;
                f.processEmpty();
                f.data.inputEvents = &f.emptyEvents;
            }

            // Warm up and measure baseline
            float baselineRms = f.measureRms(40);

            // -----------------------------------------------------------
            // Step 2: Set mod route via parameter pipeline
            // -----------------------------------------------------------
            // Use slot 0: Source → GlobalFilterCutoff, amount = +1.0

            double srcNorm = sourceToNormalized(tc.source);
            double dstNorm = destToNormalized(0);  // GlobalFilterCutoff
            double amtNorm = amountToNormalized(1.0f);  // Full positive

            PipelineParamChanges modParams;
            // Mod matrix slot 0: source, dest, amount
            modParams.addChange(Ruinae::kModMatrixSlot0SourceId, srcNorm);
            modParams.addChange(Ruinae::kModMatrixSlot0DestId, dstNorm);
            modParams.addChange(Ruinae::kModMatrixSlot0AmountId, amtNorm);

            // Source-specific setup: make the source produce a non-zero value
            switch (tc.source) {
                case ModSource::LFO1:
                    modParams.addChange(Ruinae::kLFO1RateId, 0.5);  // ~2Hz
                    modParams.addChange(Ruinae::kLFO1ShapeId, 0.0);  // Sine
                    break;
                case ModSource::LFO2:
                    modParams.addChange(Ruinae::kLFO2RateId, 0.5);
                    modParams.addChange(Ruinae::kLFO2ShapeId, 0.0);
                    break;
                case ModSource::Macro1:
                    modParams.addChange(Ruinae::kMacro1ValueId, 1.0);  // Full value
                    break;
                case ModSource::Macro2:
                    modParams.addChange(Ruinae::kMacro2ValueId, 1.0);
                    break;
                case ModSource::Macro3:
                    modParams.addChange(Ruinae::kMacro3ValueId, 1.0);
                    break;
                case ModSource::Macro4:
                    modParams.addChange(Ruinae::kMacro4ValueId, 1.0);
                    break;
                case ModSource::Rungler:
                    // Set fast oscillator freqs for quick CV generation
                    modParams.addChange(Ruinae::kRunglerOsc1FreqId, 0.8);  // ~25Hz
                    modParams.addChange(Ruinae::kRunglerOsc2FreqId, 0.9);  // ~50Hz
                    modParams.addChange(Ruinae::kRunglerDepthId, 0.5);
                    modParams.addChange(Ruinae::kRunglerBitsId, 0.33);  // 8 bits
                    break;
                case ModSource::Chaos:
                    modParams.addChange(Ruinae::kChaosModRateId, 0.5);
                    break;
                default:
                    // EnvFollower, Random, SampleHold, PitchFollower, Transient
                    // will either produce output from audio input or internal state
                    break;
            }

            f.processWithParams(modParams);

            // -----------------------------------------------------------
            // Step 3: Measure RMS with modulation active
            // -----------------------------------------------------------
            float modulatedRms = f.measureRms(40);

            // -----------------------------------------------------------
            // Step 4: Report and verify
            // -----------------------------------------------------------
            INFO("Source: " << tc.name);
            INFO("  srcNorm = " << srcNorm);
            INFO("  dstNorm = " << dstNorm);
            INFO("  amtNorm = " << amtNorm);
            INFO("  Denormalized source = " << static_cast<int>(srcNorm * 13 + 0.5));
            INFO("  Expected ModSource = " << static_cast<int>(tc.source));
            INFO("  Baseline RMS  = " << baselineRms);
            INFO("  Modulated RMS = " << modulatedRms);
            INFO("  RMS difference = " << std::abs(modulatedRms - baselineRms));

            // For sources that should produce DC or time-varying output,
            // the RMS should differ from baseline.
            // Note: some sources (EnvFollower, PitchFollower, Transient) need
            // audio input to produce output, so they might show zero change.
            // We'll still log them for diagnostics.
            bool isInputDependent = (tc.source == ModSource::EnvFollower ||
                                     tc.source == ModSource::PitchFollower ||
                                     tc.source == ModSource::Transient);

            if (!isInputDependent) {
                // These sources should definitely produce modulation
                float rmsDiff = std::abs(modulatedRms - baselineRms);
                INFO("FAIL: Source " << tc.name << " produced no modulation! "
                     "RMS diff = " << rmsDiff);
                REQUIRE(rmsDiff > 0.0001f);
            }
        }
    }
}

// =============================================================================
// FOCUSED TEST: Macro1 DC source via parameter pipeline
// =============================================================================
// Macro1 is the simplest case: set value to 1.0, route to GlobalFilterCutoff.
// If this fails, the parameter pipeline is broken for sources other than LFO.

TEST_CASE("Mod source pipeline: Macro1 DC source modulates global filter cutoff",
          "[mod-source-pipeline][integration][macro]") {

    ModSourcePipelineFixture f;

    // Enable global filter
    PipelineParamChanges setupParams;
    setupParams.addChange(Ruinae::kGlobalFilterEnabledId, 1.0);
    setupParams.addChange(Ruinae::kGlobalFilterCutoffId, 0.2);  // Low cutoff
    setupParams.addChange(Ruinae::kGlobalFilterTypeId, 0.0);     // Lowpass
    setupParams.addChange(Ruinae::kGlobalFilterResonanceId, 0.3);
    setupParams.addChange(Ruinae::kDelayEnabledId, 0.0);
    setupParams.addChange(Ruinae::kReverbEnabledId, 0.0);
    setupParams.addChange(Ruinae::kModulationTypeId, 0.0);  // None
    f.processWithParams(setupParams);

    // Play a note
    {
        PipelineNoteOnEvents noteOn;
        f.data.inputEvents = &noteOn;
        f.processEmpty();
        f.data.inputEvents = &f.emptyEvents;
    }

    // Measure baseline (no modulation, low cutoff → muffled)
    float baselineRms = f.measureRms(30);

    // Now route Macro1 → GlobalFilterCutoff with amount = +1.0
    // And set Macro1 value to 1.0 (should open the filter)
    PipelineParamChanges modParams;

    // Controller normalized values:
    // Macro1 = ModSource::Macro1 = 5
    // srcNorm = 5 / 13 = 0.384615...
    double srcNorm = sourceToNormalized(ModSource::Macro1);
    double dstNorm = destToNormalized(0);  // GlobalFilterCutoff
    double amtNorm = amountToNormalized(1.0f);  // Full positive

    modParams.addChange(Ruinae::kModMatrixSlot0SourceId, srcNorm);
    modParams.addChange(Ruinae::kModMatrixSlot0DestId, dstNorm);
    modParams.addChange(Ruinae::kModMatrixSlot0AmountId, amtNorm);
    modParams.addChange(Ruinae::kMacro1ValueId, 1.0);  // Full macro value

    // Log the exact values being sent
    INFO("srcNorm = " << srcNorm << " (should denorm to 5 = Macro1)");
    INFO("dstNorm = " << dstNorm << " (should denorm to 0 = GlobalFilterCutoff)");
    INFO("amtNorm = " << amtNorm << " (should denorm to +1.0)");
    INFO("Denormalized source = " << static_cast<int>(srcNorm * 13 + 0.5));
    INFO("Denormalized dest = " << static_cast<int>(dstNorm * 7 + 0.5));

    f.processWithParams(modParams);

    // Measure with modulation (Macro1=1.0 should push cutoff HIGH → brighter)
    float modulatedRms = f.measureRms(30);

    INFO("Baseline RMS (low cutoff, no mod):  " << baselineRms);
    INFO("Modulated RMS (Macro1 → high cutoff): " << modulatedRms);
    INFO("RMS difference: " << (modulatedRms - baselineRms));

    // With Macro1 at full value opening the filter, output should be louder
    REQUIRE(baselineRms > 0.0001f);  // Must have audio
    REQUIRE(modulatedRms > baselineRms * 1.05f);  // Modulation must have effect
}

// =============================================================================
// FOCUSED TEST: LFO1 via parameter pipeline (known working, control test)
// =============================================================================

TEST_CASE("Mod source pipeline: LFO1 modulates global filter cutoff (control test)",
          "[mod-source-pipeline][integration][lfo]") {

    ModSourcePipelineFixture f;

    // Enable global filter
    PipelineParamChanges setupParams;
    setupParams.addChange(Ruinae::kGlobalFilterEnabledId, 1.0);
    setupParams.addChange(Ruinae::kGlobalFilterCutoffId, 0.2);
    setupParams.addChange(Ruinae::kGlobalFilterTypeId, 0.0);
    setupParams.addChange(Ruinae::kGlobalFilterResonanceId, 0.3);
    setupParams.addChange(Ruinae::kDelayEnabledId, 0.0);
    setupParams.addChange(Ruinae::kReverbEnabledId, 0.0);
    setupParams.addChange(Ruinae::kModulationTypeId, 0.0);  // None
    f.processWithParams(setupParams);

    // Play a note
    {
        PipelineNoteOnEvents noteOn;
        f.data.inputEvents = &noteOn;
        f.processEmpty();
        f.data.inputEvents = &f.emptyEvents;
    }

    // Measure baseline
    float baselineRms = f.measureRms(30);

    // Route LFO1 → GlobalFilterCutoff
    double srcNorm = sourceToNormalized(ModSource::LFO1);
    double dstNorm = destToNormalized(0);
    double amtNorm = amountToNormalized(1.0f);

    PipelineParamChanges modParams;
    modParams.addChange(Ruinae::kModMatrixSlot0SourceId, srcNorm);
    modParams.addChange(Ruinae::kModMatrixSlot0DestId, dstNorm);
    modParams.addChange(Ruinae::kModMatrixSlot0AmountId, amtNorm);
    modParams.addChange(Ruinae::kLFO1RateId, 0.3);  // Slow enough to see effect

    INFO("srcNorm = " << srcNorm << " (should denorm to 1 = LFO1)");
    INFO("Denormalized source = " << static_cast<int>(srcNorm * 13 + 0.5));

    f.processWithParams(modParams);

    // LFO produces a time-varying signal. Measure variance across blocks.
    std::vector<float> blockRms;
    for (int i = 0; i < 40; ++i) {
        f.processEmpty();
        blockRms.push_back(computeRMS(f.outL.data(), ModSourcePipelineFixture::kBlockSize));
    }

    // Find min/max RMS to detect variation (LFO should cause filter sweep)
    float minRms = *std::min_element(blockRms.begin(), blockRms.end());
    float maxRms = *std::max_element(blockRms.begin(), blockRms.end());

    INFO("Baseline RMS: " << baselineRms);
    INFO("Min block RMS with LFO: " << minRms);
    INFO("Max block RMS with LFO: " << maxRms);
    INFO("RMS range (max-min): " << (maxRms - minRms));

    REQUIRE(baselineRms > 0.0001f);
    // LFO should cause filter sweep → RMS variation across blocks
    REQUIRE((maxRms - minRms) > 0.001f);
}

// =============================================================================
// DIAGNOSTIC: Print denormalized values for all sources
// =============================================================================
// Pure math test — no audio, just verify the normalization round-trip.

TEST_CASE("Mod source pipeline: normalization round-trip for all sources",
          "[mod-source-pipeline][unit][normalization]") {

    // Only test sources exposed in Ruinae's dropdown (0 to kModSourceCount-1)
    for (int srcEnum = 0; srcEnum < Ruinae::kModSourceCount; ++srcEnum) {
        [[maybe_unused]] auto src = static_cast<ModSource>(srcEnum);

        // What the controller would compute
        double srcNorm = static_cast<double>(srcEnum) /
                         static_cast<double>(Ruinae::kModSourceCount - 1);

        // What the processor would recover
        int recovered = std::clamp(
            static_cast<int>(srcNorm * (Ruinae::kModSourceCount - 1) + 0.5),
            0, Ruinae::kModSourceCount - 1);

        INFO("ModSource " << srcEnum << ": norm=" << srcNorm
             << ", recovered=" << recovered);
        REQUIRE(recovered == srcEnum);
    }
}

// =============================================================================
// DIAGNOSTIC: Print denormalized values for all destinations
// =============================================================================

TEST_CASE("Mod source pipeline: normalization round-trip for all destinations",
          "[mod-source-pipeline][unit][normalization]") {

    for (int dstIdx = 0; dstIdx < Ruinae::kModDestCount; ++dstIdx) {
        double dstNorm = static_cast<double>(dstIdx) /
                         static_cast<double>(Ruinae::kModDestCount - 1);

        int recovered = std::clamp(
            static_cast<int>(dstNorm * (Ruinae::kModDestCount - 1) + 0.5),
            0, Ruinae::kModDestCount - 1);

        INFO("Dest " << dstIdx << ": norm=" << dstNorm
             << ", recovered=" << recovered);
        REQUIRE(recovered == dstIdx);
    }
}

// =============================================================================
// DIAGNOSTIC: Inspect atomic values after handleModMatrixParamChange
// =============================================================================
// This test calls handleModMatrixParamChange directly with the normalized values
// the Controller would send, then reads back the atomic storage to verify.

TEST_CASE("Mod source pipeline: handleModMatrixParamChange stores correct values",
          "[mod-source-pipeline][unit][param-storage]") {

    Ruinae::ModMatrixParams params;

    // Simulate Controller setting slot 0: Macro1 → GlobalFilterCutoff, amount=+1.0
    double srcNorm = sourceToNormalized(ModSource::Macro1);  // 5/13
    double dstNorm = destToNormalized(0);                     // 0/7
    double amtNorm = amountToNormalized(1.0f);                // 1.0

    // These are the actual param IDs the controller would use
    Ruinae::handleModMatrixParamChange(params, Ruinae::kModMatrixSlot0SourceId, srcNorm);
    Ruinae::handleModMatrixParamChange(params, Ruinae::kModMatrixSlot0DestId, dstNorm);
    Ruinae::handleModMatrixParamChange(params, Ruinae::kModMatrixSlot0AmountId, amtNorm);

    int storedSrc = params.slots[0].source.load(std::memory_order_relaxed);
    int storedDst = params.slots[0].dest.load(std::memory_order_relaxed);
    float storedAmt = params.slots[0].amount.load(std::memory_order_relaxed);

    INFO("srcNorm = " << srcNorm);
    INFO("dstNorm = " << dstNorm);
    INFO("amtNorm = " << amtNorm);
    INFO("Stored source = " << storedSrc << " (expected " << static_cast<int>(ModSource::Macro1) << " = Macro1)");
    INFO("Stored dest = " << storedDst << " (expected 0 = GlobalFilterCutoff index)");
    INFO("Stored amount = " << storedAmt << " (expected 1.0)");

    REQUIRE(storedSrc == static_cast<int>(ModSource::Macro1));
    REQUIRE(storedDst == 0);
    REQUIRE(storedAmt == Approx(1.0f).margin(0.01f));

    // Now verify what the processor does with these values
    auto modSrc = static_cast<ModSource>(storedSrc);
    auto modDst = Ruinae::modDestFromIndex(storedDst);

    INFO("Reconstructed ModSource = " << static_cast<int>(modSrc)
         << " (Macro1=" << static_cast<int>(ModSource::Macro1) << ")");
    INFO("Reconstructed RuinaeModDest = " << static_cast<uint32_t>(modDst)
         << " (GlobalFilterCutoff=" << static_cast<uint32_t>(RuinaeModDest::GlobalFilterCutoff) << ")");

    REQUIRE(modSrc == ModSource::Macro1);
    REQUIRE(modDst == RuinaeModDest::GlobalFilterCutoff);
}

// =============================================================================
// DIAGNOSTIC: Test ALL sources through handleModMatrixParamChange
// =============================================================================

TEST_CASE("Mod source pipeline: all sources stored correctly via handleModMatrixParamChange",
          "[mod-source-pipeline][unit][param-storage]") {

    // Only test sources exposed in Ruinae's dropdown (1 to kModSourceCount-1)
    for (int srcEnum = 1; srcEnum < Ruinae::kModSourceCount; ++srcEnum) {
        auto expected = static_cast<ModSource>(srcEnum);
        DYNAMIC_SECTION("Source enum " << srcEnum) {
            Ruinae::ModMatrixParams params;

            double srcNorm = sourceToNormalized(expected);
            Ruinae::handleModMatrixParamChange(params, Ruinae::kModMatrixSlot0SourceId, srcNorm);

            int stored = params.slots[0].source.load(std::memory_order_relaxed);
            auto recovered = static_cast<ModSource>(stored);

            INFO("Enum=" << srcEnum << " norm=" << srcNorm << " stored=" << stored);
            // Print stderr for immediate console visibility
            fprintf(stderr, "  Source enum %d: norm=%.10f -> stored=%d (expected %d) %s\n",
                    srcEnum, srcNorm, stored, srcEnum,
                    (stored == srcEnum) ? "OK" : "MISMATCH!");

            REQUIRE(stored == srcEnum);
            REQUIRE(recovered == expected);
        }
    }
}

// =============================================================================
// R-050: the sidechain overrides self-analysis only while its bus is active
// =============================================================================

namespace {

class SidechainOutputQueue final : public Steinberg::Vst::IParamValueQueue {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void**) override {
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::Vst::ParamID PLUGIN_API getParameterId() override { return id; }
    Steinberg::int32 PLUGIN_API getPointCount() override { return 1; }
    Steinberg::tresult PLUGIN_API getPoint(Steinberg::int32, Steinberg::int32& offset,
                                           Steinberg::Vst::ParamValue& v) override {
        offset = 0;
        v = value;
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API addPoint(Steinberg::int32, Steinberg::Vst::ParamValue v,
                                           Steinberg::int32&) override {
        value = v;
        written = true;
        return Steinberg::kResultTrue;
    }
    Steinberg::Vst::ParamID id = 0;
    double value = 0.0;
    bool written = false;
};

class SidechainOutputChanges final : public Steinberg::Vst::IParameterChanges {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void**) override {
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::int32 PLUGIN_API getParameterCount() override { return 0; }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API getParameterData(Steinberg::int32) override {
        return nullptr;
    }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API addParameterData(
        const Steinberg::Vst::ParamID& id, Steinberg::int32& index) override {
        if (id != Ruinae::kSidechainActiveId) return nullptr;
        queue.id = id;
        index = 0;
        return &queue;
    }
    SidechainOutputQueue queue;
};

} // namespace

TEST_CASE("Inactive sidechain bus with buffers does not replace self-analysis",
          "[integration][sidechain]") {
    ModSourcePipelineFixture f;

    std::vector<float> scL(ModSourcePipelineFixture::kBlockSize, 0.0f);
    std::vector<float> scR(ModSourcePipelineFixture::kBlockSize, 0.0f);
    float* scChannels[2] = {scL.data(), scR.data()};
    Steinberg::Vst::AudioBusBuffers scBus{};
    scBus.numChannels = 2;
    scBus.channelBuffers32 = scChannels;
    f.data.numInputs = 1;
    f.data.inputs = &scBus;

    SECTION("bus not activated") {
        // keep default (inactive)
    }
    SECTION("bus activated") {
        REQUIRE(f.processor.activateBus(Steinberg::Vst::kAudio, Steinberg::Vst::kInput, 0,
                                        true) == Steinberg::kResultTrue);
    }
    const bool busActive = f.processor.getAudioInput(0)->isActive() != 0;

    // Transient -> Master Volume (destination dropdown index 2 = RuinaeModDest 66)
    PipelineParamChanges setup;
    setup.addChange(Ruinae::kModMatrixSlot0SourceId, sourceToNormalized(ModSource::Transient));
    setup.addChange(Ruinae::kModMatrixSlot0DestId, destToNormalized(2));
    setup.addChange(Ruinae::kModMatrixSlot0AmountId, amountToNormalized(1.0f));
    f.processWithParams(setup);

    SidechainOutputChanges outChanges;
    f.data.outputParameterChanges = &outChanges;

    PipelineNoteOnEvents noteOn;
    f.data.inputEvents = &noteOn;
    float maxOffset = 0.0f;
    f.processEmpty();
    maxOffset = std::max(maxOffset, f.processor.engine().getGlobalModOffset(
                                        Krate::DSP::RuinaeModDest::MasterVolume));
    f.data.inputEvents = &f.emptyEvents;
    for (int i = 0; i < 4; ++i) {
        f.processEmpty();
        maxOffset = std::max(maxOffset, f.processor.engine().getGlobalModOffset(
                                            Krate::DSP::RuinaeModDest::MasterVolume));
    }
    f.data.outputParameterChanges = nullptr;

    REQUIRE(outChanges.queue.written);
    if (busActive) {
        REQUIRE(outChanges.queue.value == 1.0);
        REQUIRE(maxOffset < 1e-6f);
    } else {
        REQUIRE(outChanges.queue.value == 0.0);
        REQUIRE(maxOffset > 0.0f);
    }
}

// =============================================================================
// R-048: the LFO Rate parameter spans 0.01-50 Hz and the DSP must honour it
// =============================================================================

namespace {

// Frequency of a signal sampled once per sub-block, from its rising zero
// crossings (mean removed, crossing time interpolated). 0 with < 2 crossings.
double risingCrossingFrequency(const std::vector<float>& v, double intervalSec) {
    if (v.empty()) return 0.0;
    double mean = 0.0;
    for (float x : v) mean += static_cast<double>(x);
    mean /= static_cast<double>(v.size());
    double first = 0.0;
    double last = 0.0;
    int count = 0;
    for (size_t i = 1; i < v.size(); ++i) {
        const double a = static_cast<double>(v[i - 1]) - mean;
        const double b = static_cast<double>(v[i]) - mean;
        if (a < 0.0 && b >= 0.0) {
            const double t = static_cast<double>(i - 1) + a / (a - b);
            if (count == 0) first = t;
            last = t;
            ++count;
        }
    }
    if (count < 2 || last <= first) return 0.0;
    return static_cast<double>(count - 1) / ((last - first) * intervalSec);
}

} // namespace

TEST_CASE("LFO1 rate at normalized 1.0 runs at 50 Hz", "[integration][lfo]") {
    constexpr double kSampleRate = 96000.0;
    constexpr Steinberg::int32 kSubBlock = 64;

    ModSourcePipelineFixture f;
    f.processor.setActive(static_cast<Steinberg::TBool>(false));
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = kSampleRate;
    setup.maxSamplesPerBlock = kSubBlock;
    REQUIRE(f.processor.setupProcessing(setup) == Steinberg::kResultTrue);
    f.processor.setActive(static_cast<Steinberg::TBool>(true));
    f.data.numSamples = kSubBlock;

    Steinberg::Vst::ProcessContext ctx{};
    ctx.state = Steinberg::Vst::ProcessContext::kTempoValid;
    ctx.tempo = 120.0;
    ctx.sampleRate = kSampleRate;
    f.data.processContext = &ctx;

    // LFO1 (sine) -> Global Filter Cutoff, amount +1
    PipelineParamChanges params;
    params.addChange(Ruinae::kModMatrixSlot0SourceId, sourceToNormalized(ModSource::LFO1));
    params.addChange(Ruinae::kModMatrixSlot0DestId, destToNormalized(0));
    params.addChange(Ruinae::kModMatrixSlot0AmountId, amountToNormalized(1.0f));
    params.addChange(Ruinae::kLFO1ShapeId, 0.0);

    double expectedHz = 0.0;
    SECTION("free rate, normalized 1.0 = 50 Hz") {
        params.addChange(Ruinae::kLFO1SyncId, 0.0);
        params.addChange(Ruinae::kLFO1RateId, 1.0);
        expectedHz = 50.0;
    }
    SECTION("sync 1/64 at 120 BPM = 32 Hz") {
        params.addChange(Ruinae::kLFO1SyncId, 1.0);
        // Dropdown index 1 is 1/64 (core/note_value.h)
        params.addChange(Ruinae::kLFO1NoteValueId,
                         1.0 / static_cast<double>(Krate::DSP::kNoteValueDropdownCount - 1));
        expectedHz = 32.0;
    }
    f.processWithParams(params);

    // Settle 0.25 s, then sample the routed offset once per 64-sample sub-block for 2 s
    for (int i = 0; i < 375; ++i) f.processEmpty();
    std::vector<float> offsets;
    offsets.reserve(3000);
    for (int i = 0; i < 3000; ++i) {
        f.processEmpty();
        offsets.push_back(f.processor.engine().getGlobalModOffset(
            Krate::DSP::RuinaeModDest::GlobalFilterCutoff));
    }
    f.data.processContext = nullptr;

    const double measuredHz =
        risingCrossingFrequency(offsets, static_cast<double>(kSubBlock) / kSampleRate);
    INFO("expected " << expectedHz << " Hz, measured " << measuredHz << " Hz");
    REQUIRE(measuredHz == Approx(expectedHz).epsilon(0.02));
}

// =============================================================================
// R-041 / R-183: LFO 1/2 Depth and Chaos Depth scale what the source routes
// =============================================================================

namespace {

/// Largest |Global Filter Cutoff offset| over 3 s (one read per 512-sample block, after
/// 0.25 s of settling) with `source` routed there at amount +1 and its depth at `depth`.
float peakRoutedCutoffOffset(ModSource source, Steinberg::Vst::ParamID depthId, double depth) {
    ModSourcePipelineFixture f;
    PipelineParamChanges params;
    params.addChange(Ruinae::kModMatrixSlot0SourceId, sourceToNormalized(source));
    params.addChange(Ruinae::kModMatrixSlot0DestId, destToNormalized(0));
    params.addChange(Ruinae::kModMatrixSlot0AmountId, amountToNormalized(1.0f));
    params.addChange(depthId, depth);
    f.processWithParams(params);

    for (int i = 0; i < 22; ++i) f.processEmpty();
    float peak = 0.0f;
    for (int i = 0; i < 258; ++i) {
        f.processEmpty();
        peak = std::max(peak, std::abs(f.processor.engine().getGlobalModOffset(
                                  Krate::DSP::RuinaeModDest::GlobalFilterCutoff)));
    }
    return peak;
}

} // namespace

TEST_CASE("LFO depth scales the routed modulation", "[integration][modmatrix][lfo]") {
    struct LfoCase {
        ModSource source;
        Steinberg::Vst::ParamID depthId;
        const char* name;
    };
    for (const auto& c : {LfoCase{ModSource::LFO1, Ruinae::kLFO1DepthId, "LFO1"},
                          LfoCase{ModSource::LFO2, Ruinae::kLFO2DepthId, "LFO2"}}) {
        DYNAMIC_SECTION(c.name) {
            const float peak0 = peakRoutedCutoffOffset(c.source, c.depthId, 0.0);
            const float peakHalf = peakRoutedCutoffOffset(c.source, c.depthId, 0.5);
            const float peak1 = peakRoutedCutoffOffset(c.source, c.depthId, 1.0);
            INFO("peak offset at depth 0 / 0.5 / 1: " << peak0 << " / " << peakHalf << " / " << peak1);
            CHECK(peak0 == 0.0f);
            CHECK(peakHalf == Approx(0.5f).margin(0.02f));
            CHECK(peak1 == Approx(1.0f).margin(0.02f));
        }
    }

    SECTION("Chaos") {
        // The attractor's peak is not a fixed 1.0, so depth 0.5 is checked against
        // half the depth-1 peak of the same (deterministic) trajectory.
        const float peak0 = peakRoutedCutoffOffset(ModSource::Chaos, Ruinae::kChaosModDepthId, 0.0);
        const float peakHalf = peakRoutedCutoffOffset(ModSource::Chaos, Ruinae::kChaosModDepthId, 0.5);
        const float peak1 = peakRoutedCutoffOffset(ModSource::Chaos, Ruinae::kChaosModDepthId, 1.0);
        INFO("peak offset at depth 0 / 0.5 / 1: " << peak0 << " / " << peakHalf << " / " << peak1);
        CHECK(peak0 == 0.0f);
        CHECK(peak1 > 0.1f);
        CHECK(peakHalf == Approx(0.5f * peak1).margin(0.02f));
    }
}

// =============================================================================
// Sidechain input path (R-126)
// =============================================================================
// Every other case in this suite runs with numInputs = 0. These cases drive the
// processor's sidechain extraction (stereo, mono duplicated), the per-segment
// pointer offset and the change-only kSidechainActiveId output.

namespace {

// Output parameter changes that record what the processor writes.
class CapturingOutputChanges final : public Steinberg::Vst::IParameterChanges {
public:
    struct Write { Steinberg::Vst::ParamID id; double value; };

    class Queue final : public Steinberg::Vst::IParamValueQueue {
    public:
        Queue(CapturingOutputChanges* owner, Steinberg::Vst::ParamID id) : owner_(owner), id_(id) {}
        Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void**) override {
            return Steinberg::kNoInterface;
        }
        Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
        Steinberg::uint32 PLUGIN_API release() override { return 1; }
        Steinberg::Vst::ParamID PLUGIN_API getParameterId() override { return id_; }
        Steinberg::int32 PLUGIN_API getPointCount() override { return 0; }
        Steinberg::tresult PLUGIN_API getPoint(Steinberg::int32, Steinberg::int32&,
                                               Steinberg::Vst::ParamValue&) override {
            return Steinberg::kResultFalse;
        }
        Steinberg::tresult PLUGIN_API addPoint(Steinberg::int32,
                                               Steinberg::Vst::ParamValue value,
                                               Steinberg::int32& index) override {
            owner_->writes.push_back({id_, value});
            index = 0;
            return Steinberg::kResultTrue;
        }
    private:
        CapturingOutputChanges* owner_;
        Steinberg::Vst::ParamID id_;
    };

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void**) override {
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::int32 PLUGIN_API getParameterCount() override { return 0; }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API getParameterData(Steinberg::int32) override {
        return nullptr;
    }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API addParameterData(
        const Steinberg::Vst::ParamID& id, Steinberg::int32& index) override {
        queues_.push_back(std::make_unique<Queue>(this, id));
        index = static_cast<Steinberg::int32>(queues_.size() - 1);
        return queues_.back().get();
    }

    [[nodiscard]] size_t countFor(Steinberg::Vst::ParamID id) const {
        size_t n = 0;
        for (const auto& w : writes) n += (w.id == id) ? 1u : 0u;
        return n;
    }

    [[nodiscard]] double lastFor(Steinberg::Vst::ParamID id) const {
        double v = -1.0;
        for (const auto& w : writes) {
            if (w.id == id) v = w.value;
        }
        return v;
    }

    std::vector<Write> writes;
private:
    std::vector<std::unique_ptr<Queue>> queues_;
};

// Fixture: global lowpass at a low cutoff, EnvFollower -> GlobalFilterCutoff +1,
// a sidechain bus (stereo or mono) the test can feed.
struct SidechainFixture : ModSourcePipelineFixture {
    std::vector<float> scL, scR;
    float* scChannels[2]{};
    Steinberg::Vst::AudioBusBuffers scBus{};
    CapturingOutputChanges outChanges;

    explicit SidechainFixture(bool monoBus = false) {
        using namespace Steinberg::Vst;
        SpeakerArrangement ins[1] = {monoBus ? SpeakerArr::kMono : SpeakerArr::kStereo};
        SpeakerArrangement outs[1] = {SpeakerArr::kStereo};
        REQUIRE(processor.setBusArrangements(ins, 1, outs, 1) == Steinberg::kResultTrue);
        REQUIRE(processor.activateBus(kAudio, kInput, 0, true) == Steinberg::kResultTrue);

        scL.assign(kBlockSize, 0.0f);
        scR.assign(kBlockSize, 0.0f);
        scChannels[0] = scL.data();
        scChannels[1] = scR.data();
        scBus.numChannels = monoBus ? 1 : 2;
        scBus.channelBuffers32 = scChannels;
        data.numInputs = 1;
        data.inputs = &scBus;
        data.outputParameterChanges = &outChanges;

        PipelineParamChanges setup;
        setup.addChange(Ruinae::kGlobalFilterEnabledId, 1.0);
        setup.addChange(Ruinae::kGlobalFilterCutoffId, 0.3);
        setup.addChange(Ruinae::kGlobalFilterTypeId, 0.0);
        setup.addChange(Ruinae::kDelayEnabledId, 0.0);
        setup.addChange(Ruinae::kReverbEnabledId, 0.0);
        setup.addChange(Ruinae::kModulationTypeId, 0.0);
        setup.addChange(Ruinae::kModMatrixSlot0SourceId, sourceToNormalized(ModSource::EnvFollower));
        setup.addChange(Ruinae::kModMatrixSlot0DestId, destToNormalized(0));
        setup.addChange(Ruinae::kModMatrixSlot0AmountId, amountToNormalized(1.0f));
        processWithParams(setup);
    }

    // 1 kHz sine from sample `from` to the end of the block, 0.8 peak.
    void fillBurst(size_t from = 0) {
        for (size_t i = 0; i < kBlockSize; ++i) {
            const float v = (i >= from)
                ? 0.8f * std::sin(6.2831853f * 1000.0f * static_cast<float>(i) / 44100.0f)
                : 0.0f;
            scL[i] = v;
            scR[i] = (scBus.numChannels == 2) ? v : 0.0f;
        }
    }
    void fillSilence() {
        std::fill(scL.begin(), scL.end(), 0.0f);
        std::fill(scR.begin(), scR.end(), 0.0f);
    }

    void run(Steinberg::Vst::IEventList* events = nullptr) {
        data.inputEvents = events ? events : &emptyEvents;
        processEmpty();
        data.inputEvents = &emptyEvents;
    }

    [[nodiscard]] float cutoffOffset() const {
        return processor.engine().getGlobalModOffset(Krate::DSP::RuinaeModDest::GlobalFilterCutoff);
    }
};

} // namespace

TEST_CASE("Processor_Sidechain_StereoDrivesEnvFollower",
          "[integration][sidechain]") {
    SidechainFixture f;

    // A held note through a low global lowpass; the sidechain is silent.
    Krate::Test::EventList on;
    on.addNoteOn(60, 0.8f);
    f.fillSilence();
    f.run(&on);
    for (int i = 0; i < 20; ++i) f.run();
    const float quietOffset = f.cutoffOffset();
    const double quietCentroid = Krate::DSP::TestUtils::spectralCentroidHz(
        std::span<const float>(f.outL.data(), f.outL.size()), 44100.0);

    // 1 kHz burst on input bus 0: the follower rises and opens the filter.
    f.fillBurst();
    for (int i = 0; i < 20; ++i) f.run();
    const float burstOffset = f.cutoffOffset();
    const double burstCentroid = Krate::DSP::TestUtils::spectralCentroidHz(
        std::span<const float>(f.outL.data(), f.outL.size()), 44100.0);

    INFO("offset quiet=" << quietOffset << " burst=" << burstOffset);
    INFO("centroid quiet=" << quietCentroid << " burst=" << burstCentroid);
    CHECK(quietOffset == Approx(0.0f).margin(1e-4f));
    CHECK(burstOffset > quietOffset + 0.05f);
    CHECK(burstCentroid > quietCentroid * 1.05);
}

TEST_CASE("Processor_Sidechain_MonoBusDuplicated",
          "[integration][sidechain]") {
    // The same 1 kHz burst on a stereo bus (L = R) and on a mono bus must
    // drive the follower identically: the mono channel feeds both sides.
    float stereoOffset = 0.0f;
    {
        SidechainFixture f(false);
        f.fillBurst();
        for (int i = 0; i < 20; ++i) f.run();
        stereoOffset = f.cutoffOffset();
    }
    SidechainFixture m(true);
    m.fillBurst();
    for (int i = 0; i < 20; ++i) m.run();
    const float monoOffset = m.cutoffOffset();

    INFO("stereo=" << stereoOffset << " mono=" << monoOffset);
    REQUIRE(stereoOffset > 0.05f);
    CHECK(monoOffset == Approx(stereoOffset).margin(1e-4f));
}

TEST_CASE("Processor_Sidechain_SegmentOffsetsAligned",
          "[integration][sidechain]") {
    // The burst is silent for the first 300 samples of the block. Note events
    // split the block at 100 and 200; a segment that read the sidechain from
    // the buffer start instead of its own offset would see silence where the
    // burst is, and the follower trace would differ from the unsplit render.
    constexpr size_t kBurstStart = 300;

    auto render = [&](bool split) {
        SidechainFixture f;
        f.fillBurst(kBurstStart);
        Krate::Test::EventList events;
        if (split) {
            events.addNoteOn(60, 0.8f, 100);
            events.addNoteOff(60, 200);
        }
        f.run(&events);
        std::vector<float> trace;
        trace.push_back(f.cutoffOffset());
        f.fillBurst(0);
        for (int i = 0; i < 4; ++i) {
            f.run();
            trace.push_back(f.cutoffOffset());
        }
        return trace;
    };

    const auto unsplit = render(false);
    const auto split = render(true);
    REQUIRE(unsplit.size() == split.size());
    REQUIRE(unsplit[0] > 0.0f);  // the burst reached the follower in block 1
    for (size_t i = 0; i < unsplit.size(); ++i) {
        INFO("block " << i << " unsplit=" << unsplit[i] << " split=" << split[i]);
        CHECK(split[i] == Approx(unsplit[i]).margin(1e-4f));
    }
}

TEST_CASE("Processor_SidechainActiveParam_WrittenOnFirstBlockAndOnChange",
          "[integration][sidechain]") {
    using namespace Steinberg::Vst;
    SidechainFixture f;
    // The fixture's setup block was the first block: active written once, as 1.
    REQUIRE(f.outChanges.countFor(Ruinae::kSidechainActiveId) == 1);
    CHECK(f.outChanges.lastFor(Ruinae::kSidechainActiveId) == Approx(1.0));

    // Unchanged state: no further write.
    f.fillBurst();
    f.run();
    f.run();
    CHECK(f.outChanges.countFor(Ruinae::kSidechainActiveId) == 1);

    // Bus deactivated: one write of 0, then silence again.
    REQUIRE(f.processor.activateBus(kAudio, kInput, 0, false) == Steinberg::kResultTrue);
    f.run();
    REQUIRE(f.outChanges.countFor(Ruinae::kSidechainActiveId) == 2);
    CHECK(f.outChanges.lastFor(Ruinae::kSidechainActiveId) == Approx(0.0));
    f.run();
    CHECK(f.outChanges.countFor(Ruinae::kSidechainActiveId) == 2);

    // Reactivated: one write of 1.
    REQUIRE(f.processor.activateBus(kAudio, kInput, 0, true) == Steinberg::kResultTrue);
    f.run();
    REQUIRE(f.outChanges.countFor(Ruinae::kSidechainActiveId) == 3);
    CHECK(f.outChanges.lastFor(Ruinae::kSidechainActiveId) == Approx(1.0));

    // First-block case on a fresh processor with no sidechain: written as 0.
    ModSourcePipelineFixture g;
    CapturingOutputChanges out;
    g.data.outputParameterChanges = &out;
    g.processEmpty();
    REQUIRE(out.countFor(Ruinae::kSidechainActiveId) == 1);
    CHECK(out.lastFor(Ruinae::kSidechainActiveId) == Approx(0.0));
}

// =============================================================================
// Sample & Hold and Random: on the beat, at every note value, from the first
// period (RUI-068, RUI-069, RUI-086)
// =============================================================================

namespace {

/// Sample & Hold or Random routed to Global Filter Cutoff at amount +1, under a host transport.
/// Every read of the routed offset follows one process() call of at most `callLength` samples.
struct SteppedSourceRig : ModSourcePipelineFixture {
    static constexpr double kRate = 44100.0;
    Steinberg::Vst::ProcessContext ctx{};
    bool hostHasPosition = true;
    double ppq = 0.0;
    size_t callLength = 32;

    SteppedSourceRig(ModSource source, double tempo) : isRandom(source == ModSource::Random) {
        ctx.sampleRate = kRate;
        ctx.tempo = tempo;
        data.processContext = &ctx;
        route.addChange(Ruinae::kModMatrixSlot0SourceId, sourceToNormalized(source));
        route.addChange(Ruinae::kModMatrixSlot0DestId, destToNormalized(0));
        route.addChange(Ruinae::kModMatrixSlot0AmountId, amountToNormalized(1.0f));
    }

    void syncTo(int noteIndex) {
        route.addChange(isRandom ? Ruinae::kRandomSyncId : Ruinae::kSampleHoldSyncId, 1.0);
        route.addChange(isRandom ? Ruinae::kRandomNoteValueId : Ruinae::kSampleHoldNoteValueId,
                        static_cast<double>(noteIndex) / static_cast<double>(Krate::DSP::kNoteValueDropdownCount - 1));
    }

    void freeRate(double hz) {
        route.addChange(isRandom ? Ruinae::kRandomSyncId : Ruinae::kSampleHoldSyncId, 0.0);
        route.addChange(isRandom ? Ruinae::kRandomRateId : Ruinae::kSampleHoldRateId,
                        Ruinae::sampleHoldRateToNormalized(static_cast<float>(hz)));
    }

    /// One call; the first one carries the parameters.
    void call(size_t n, bool playing) {
        using Steinberg::Vst::ProcessContext;
        ctx.state = ProcessContext::kTempoValid;
        if (playing) ctx.state |= ProcessContext::kPlaying;
        if (hostHasPosition) ctx.state |= ProcessContext::kProjectTimeMusicValid;
        ctx.projectTimeMusic = hostHasPosition ? ppq : 0.0;
        data.numSamples = static_cast<Steinberg::int32>(n);
        if (routed) {
            processEmpty();
        } else {
            processWithParams(route);
            routed = true;
        }
        if (playing) {
            ppq += static_cast<double>(n) * ctx.tempo / (60.0 * kRate);
            ctx.projectTimeSamples += static_cast<Steinberg::Vst::TSamples>(n);
        }
    }

    void idle(size_t samples) {
        for (size_t done = 0; done < samples; done += callLength) call(std::min(callLength, samples - done), false);
    }

    [[nodiscard]] float offset() const {
        return processor.engine().getGlobalModOffset(Krate::DSP::RuinaeModDest::GlobalFilterCutoff);
    }

    /// Play `samples` and return where the offset changed: the start of the call, counted from here.
    std::vector<size_t> playAndFindChanges(size_t samples) {
        std::vector<size_t> changes;
        float previous = offset();
        for (size_t done = 0; done < samples; done += callLength) {
            call(std::min(callLength, samples - done), true);
            const float now = offset();
            if (std::abs(now - previous) > 1e-6f) changes.push_back(done);
            previous = now;
        }
        return changes;
    }

private:
    PipelineParamChanges route;
    bool isRandom;
    bool routed = false;
};

std::string listed(const std::vector<size_t>& samples) {
    std::string s;
    for (const size_t v : samples) s += std::to_string(v) + " ";
    return s;
}

/// Each change lies within 128 samples of a line of the grid `first` + k * `period`, and each line has one change:
/// none is missing, none is double. A line within 128 samples of either end of the render may have none.
void checkStepsOnGrid(const std::vector<size_t>& changes, double first, double period, size_t length) {
    INFO("changes at samples " << listed(changes) << "; grid " << first << " + k * " << period);
    for (const size_t at : changes) {
        const double nearest = first + period * std::round((static_cast<double>(at) - first) / period);
        CHECK(std::abs(static_cast<double>(at) - nearest) <= 128.0);
    }
    for (int k = 0; first + period * k <= static_cast<double>(length) + 128.0; ++k) {
        const double line = first + period * k;
        const auto hits = std::count_if(changes.begin(), changes.end(), [line](size_t at) {
            return std::abs(static_cast<double>(at) - line) <= 128.0;
        });
        INFO("grid line at " << line << ": " << hits << " changes");
        CHECK(hits <= 1);
        if (line >= 128.0 && line < static_cast<double>(length) - 128.0) CHECK(hits == 1);
    }
}

constexpr int kQuarterNote = 13;       // dropdown indices, core/note_value.h
constexpr int kFourWholeNotes = 28;    // 4/1
constexpr int kSixtyFourthTriplet = 0;  // 1/64T
constexpr double kBeatAt120 = 22050.0;  // samples at 44.1 kHz

struct SteppedSource {
    ModSource source;
    const char* name;
};
constexpr SteppedSource kSteppedSources[] = {{ModSource::SampleHold, "Sample & Hold"}, {ModSource::Random, "Random"}};

} // namespace

TEST_CASE("Synced Sample and Hold steps on the beat after transport start", "[.][parked][integration][modmatrix]") {
    constexpr size_t kLength = 4 * 22050 + 1000;
    for (const auto& s : kSteppedSources) {
        for (const size_t idleSamples : {size_t{0}, size_t{5000}, size_t{9000}}) {
            DYNAMIC_SECTION(s.name << ", started at ppq 0 after " << idleSamples << " idle samples") {
                SteppedSourceRig rig(s.source, 120.0);
                rig.syncTo(kQuarterNote);
                rig.idle(idleSamples);
                checkStepsOnGrid(rig.playAndFindChanges(kLength), 0.0, kBeatAt120, kLength);
            }
        }
        DYNAMIC_SECTION(s.name << ", started between two beats") {
            SteppedSourceRig rig(s.source, 120.0);
            rig.syncTo(kQuarterNote);
            rig.idle(5000);
            rig.ppq = 8.25;  // the next beat is 3/4 of a beat away
            checkStepsOnGrid(rig.playAndFindChanges(kLength), 0.75 * kBeatAt120, kBeatAt120, kLength);
        }
        DYNAMIC_SECTION(s.name << ", a host without a song position") {
            SteppedSourceRig rig(s.source, 120.0);
            rig.hostHasPosition = false;
            rig.syncTo(kQuarterNote);
            rig.idle(9000);
            checkStepsOnGrid(rig.playAndFindChanges(kLength), 0.0, kBeatAt120, kLength);
        }
        for (const size_t callLength : {size_t{100}, size_t{512}}) {
            DYNAMIC_SECTION(s.name << ", in calls of " << callLength << " samples") {
                SteppedSourceRig rig(s.source, 120.0);
                rig.syncTo(kQuarterNote);
                rig.idle(5000);
                rig.callLength = callLength;
                // A change is seen as the start of its call: read it to the call.
                const auto changes = rig.playAndFindChanges(kLength);
                INFO("changes at samples " << listed(changes));
                size_t beat = 0;
                for (const size_t at : changes) {
                    if (at < 128) continue;
                    ++beat;
                    const double line = static_cast<double>(beat) * kBeatAt120;
                    CHECK(static_cast<double>(at) <= line + 128.0);
                    CHECK(static_cast<double>(at + callLength) >= line - 128.0);
                }
                CHECK(beat == 4);
            }
        }
    }
}

TEST_CASE("Synced Sample and Hold follows a jump of the song position", "[.][parked][integration][modmatrix]") {
    for (const auto& s : kSteppedSources) {
        DYNAMIC_SECTION(s.name << ", a jump that is no whole number of beats") {
            SteppedSourceRig rig(s.source, 120.0);
            rig.syncTo(kQuarterNote);
            (void)rig.playAndFindChanges(50000);
            rig.ppq = 1.5;  // the next beat is half a beat away
            constexpr size_t kLength = size_t{3} * 22050;
            checkStepsOnGrid(rig.playAndFindChanges(kLength), 0.5 * kBeatAt120, kBeatAt120, kLength);
        }
        DYNAMIC_SECTION(s.name << ", a loop of four beats") {
            SteppedSourceRig rig(s.source, 120.0);
            rig.syncTo(kQuarterNote);
            constexpr size_t kLoop = size_t{4} * 22050;
            rig.callLength = 30;  // the loop is a whole number of calls
            std::vector<size_t> changes;
            for (size_t pass = 0; pass < 3; ++pass) {
                rig.ppq = 0.0;
                for (const size_t at : rig.playAndFindChanges(kLoop)) changes.push_back(pass * kLoop + at);
            }
            // One step per beat across both seams as well.
            checkStepsOnGrid(changes, 0.0, kBeatAt120, 3 * kLoop);
        }
    }
}

TEST_CASE("Sample and Hold synced to 4/1 at 90 BPM steps every 16 beats", "[.][parked][integration][modmatrix]") {
    for (const auto& s : kSteppedSources) {
        DYNAMIC_SECTION(s.name << ", 4/1 at 90 BPM") {
            SteppedSourceRig rig(s.source, 90.0);
            rig.callLength = 64;
            rig.syncTo(kFourWholeNotes);
            const auto all = rig.playAndFindChanges(static_cast<size_t>(35.0 * SteppedSourceRig::kRate));
            INFO("changes at samples " << listed(all));
            std::vector<size_t> changes;
            for (const size_t at : all) {
                if (at >= 128) changes.push_back(at);  // not a first value taken at the start
            }
            REQUIRE(changes.size() == 3);
            for (size_t i = 1; i < changes.size(); ++i) {
                const double seconds = static_cast<double>(changes[i] - changes[i - 1]) / SteppedSourceRig::kRate;
                INFO("step " << i << " after " << seconds << " s");
                CHECK(std::abs(seconds - 16.0 * 60.0 / 90.0) <= 0.005);
            }
        }
        DYNAMIC_SECTION(s.name << ", 1/64 triplets at 160 BPM") {
            SteppedSourceRig rig(s.source, 160.0);
            rig.syncTo(kSixtyFourthTriplet);
            // 24 steps a beat, 64 a second
            const auto changes = rig.playAndFindChanges(static_cast<size_t>(5.0 * SteppedSourceRig::kRate));
            CHECK(changes.size() >= 318);
            CHECK(changes.size() <= 321);
        }
    }
}

TEST_CASE("Random and Sample and Hold modulate from their first period", "[.][parked][integration][modmatrix]") {
    for (const auto& s : kSteppedSources) {
        DYNAMIC_SECTION(s.name << " at 0.1 Hz") {
            SteppedSourceRig rig(s.source, 120.0);
            rig.freeRate(0.1);
            rig.idle(22050);  // 0.5 s of the 10 s period
            INFO("routed offset after 0.5 s: " << rig.offset());
            CHECK(std::abs(rig.offset()) > 0.001f);
            CHECK(std::abs(rig.offset()) <= 1.0f);
        }
    }
}

}} // namespace KRATE_UNITY_ID
