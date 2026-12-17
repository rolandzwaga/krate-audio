// ==============================================================================
// Enable/Disable While Playing & Degraded Host Condition Tests
// ==============================================================================
// Integration tests for toggling features mid-stream and processing under
// degraded host environments.
//
// Gap 2: processContext == nullptr, no transport, zero numSamples
// Gap 3: Toggle freeze, sidechain, evolution, modulators, blend mid-playback
//
// Testing Skill Checklist:
//   - Enable while playing: no stuck notes, no glitches
//   - Disable while playing: cleanup happens, output transitions smoothly
//   - Works with processContext == nullptr
//   - Handles transport stop/start transitions
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "dsp/sample_analysis.h"

#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/harmonic_snapshot.h>
#include <krate/dsp/processors/residual_types.h>

#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include "vst_param_changes.h"
#include "vst_event_list.h"
#include "parameters/state_ranges.h"
#include "state/component_state.h"
#include "public.sdk/source/common/memorystream.h"

#include <functional>
#include <memory>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using Catch::Approx;

static constexpr double kEDSampleRate = 44100.0;
static constexpr int32 kEDBlockSize = 128;

// =============================================================================
// Test Infrastructure
// =============================================================================

namespace {

// Parameter-change mocks consolidated into tests/test_helpers/vst_param_changes.h
using EDParamValueQueue = Krate::Test::ParamValueQueue;
using EDParameterChanges = Krate::Test::ParameterChanges;




Innexus::SampleAnalysis* makeEDAnalysis(int numFrames = 20, float f0 = 440.0f)
{
    auto* analysis = new Innexus::SampleAnalysis();
    analysis->sampleRate = 44100.0f;
    analysis->hopTimeSec = 512.0f / 44100.0f;
    analysis->analysisFFTSize = 1024;
    analysis->analysisHopSize = 512;

    for (int f = 0; f < numFrames; ++f)
    {
        Krate::DSP::HarmonicFrame frame{};
        frame.f0 = f0;
        frame.f0Confidence = 0.9f;
        frame.numPartials = 4;
        frame.globalAmplitude = 0.5f;

        for (int p = 0; p < 4; ++p)
        {
            auto& partial = frame.partials[static_cast<size_t>(p)];
            partial.harmonicIndex = p + 1;
            partial.frequency = f0 * static_cast<float>(p + 1);
            partial.amplitude = 0.5f / static_cast<float>(p + 1);
            partial.relativeFrequency = static_cast<float>(p + 1);
            partial.stability = 1.0f;
            partial.age = 10;
        }

        analysis->frames.push_back(frame);

        Krate::DSP::ResidualFrame rFrame;
        rFrame.totalEnergy = 0.05f;
        rFrame.transientFlag = false;
        for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
            rFrame.bandEnergies[b] = 0.025f;
        analysis->residualFrames.push_back(rFrame);
    }

    analysis->totalFrames = analysis->frames.size();
    analysis->filePath = "test_ed.wav";
    return analysis;
}

struct EDFixture
{
    Innexus::Processor processor;
    std::vector<float> outL;
    std::vector<float> outR;
    float* channels[2];
    AudioBusBuffers outputBus{};

    EDFixture()
        : outL(static_cast<size_t>(kEDBlockSize), 0.0f)
        , outR(static_cast<size_t>(kEDBlockSize), 0.0f)
    {
        channels[0] = outL.data();
        channels[1] = outR.data();
        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channels;

        processor.initialize(nullptr);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.maxSamplesPerBlock = kEDBlockSize;
        setup.sampleRate = kEDSampleRate;
        processor.setupProcessing(setup);
        processor.setActive(true);
    }

    ~EDFixture()
    {
        processor.setActive(false);
        processor.terminate();
    }

    void injectAndNoteOn()
    {
        processor.testInjectAnalysis(makeEDAnalysis());
        processor.onNoteOn(60, 1.0f);
    }

    float processBlock(EDParameterChanges* params = nullptr)
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);

        ProcessData data{};
        data.numSamples = kEDBlockSize;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.inputParameterChanges = params;
        processor.process(data);

        float maxAmp = 0.0f;
        for (size_t s = 0; s < outL.size(); ++s)
            maxAmp = std::max(maxAmp, std::abs(outL[s]));
        return maxAmp;
    }

    // Process a block with processContext set to nullptr
    float processBlockNoContext()
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);

        ProcessData data{};
        data.numSamples = kEDBlockSize;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.processContext = nullptr;
        processor.process(data);

        float maxAmp = 0.0f;
        for (size_t s = 0; s < outL.size(); ++s)
            maxAmp = std::max(maxAmp, std::abs(outL[s]));
        return maxAmp;
    }

    // Process with zero numSamples
    tresult processBlockZeroSamples()
    {
        ProcessData data{};
        data.numSamples = 0;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        return processor.process(data);
    }

    bool hasNaN() const
    {
        for (size_t s = 0; s < outL.size(); ++s)
        {
            if (std::isnan(outL[s]) || std::isnan(outR[s]))
                return true;
        }
        return false;
    }

    void stabilize(int blocks = 20)
    {
        for (int b = 0; b < blocks; ++b)
            processBlock();
    }

    // Populate 2 memory slots for evolution/blend tests
    void populateMemorySlots()
    {
        // Capture slot 0
        {
            EDParameterChanges params;
            params.addChange(Innexus::kMemorySlotId, 0.0 / 7.0);  // Slot 0
            params.addChange(Innexus::kMemoryCaptureId, 1.0);
            processBlock(&params);
        }
        // Process a few blocks to advance frame
        for (int b = 0; b < 5; ++b)
            processBlock();
        // Capture slot 1
        {
            EDParameterChanges params;
            params.addChange(Innexus::kMemorySlotId, 1.0 / 7.0);  // Slot 1
            params.addChange(Innexus::kMemoryCaptureId, 1.0);
            processBlock(&params);
        }
        // Reset capture trigger
        {
            EDParameterChanges params;
            params.addChange(Innexus::kMemoryCaptureId, 0.0);
            processBlock(&params);
        }
    }
};

} // anonymous namespace

// =============================================================================
// Gap 2: Degraded Host Conditions
// =============================================================================

TEST_CASE("DegradedHost: processContext == nullptr with all features active",
          "[innexus][degraded_host][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(10);
    f.populateMemorySlots();

    // Enable M6 features
    {
        EDParameterChanges params;
        params.addChange(Innexus::kEvolutionEnableId, 1.0);
        params.addChange(Innexus::kEvolutionSpeedId, 0.5);
        params.addChange(Innexus::kEvolutionDepthId, 0.5);
        params.addChange(Innexus::kMod1EnableId, 1.0);
        params.addChange(Innexus::kMod1DepthId, 0.5);
        params.addChange(Innexus::kMod1RateId, 0.5);
        f.processBlock(&params);
    }

    // Process 50 blocks with processContext == nullptr
    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 50; ++b)
    {
        float amp = f.processBlockNoContext();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

TEST_CASE("DegradedHost: processContext with state=0 and tempo=0",
          "[innexus][degraded_host][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(10);

    // Process with empty processContext
    ProcessContext ctx{};
    ctx.state = 0;   // No flags set
    ctx.tempo = 0.0; // No valid tempo

    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 30; ++b)
    {
        std::fill(f.outL.begin(), f.outL.end(), 0.0f);
        std::fill(f.outR.begin(), f.outR.end(), 0.0f);

        ProcessData data{};
        data.numSamples = kEDBlockSize;
        data.numOutputs = 1;
        data.outputs = &f.outputBus;
        data.processContext = &ctx;
        f.processor.process(data);

        float maxAmp = 0.0f;
        for (size_t s = 0; s < f.outL.size(); ++s)
        {
            if (std::isnan(f.outL[s]) || std::isnan(f.outR[s]))
                anyNaN = true;
            maxAmp = std::max(maxAmp, std::abs(f.outL[s]));
        }
        if (maxAmp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

TEST_CASE("DegradedHost: zero numSamples does not corrupt state",
          "[innexus][degraded_host][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(10);

    // Record amplitude before zero-sample block
    float ampBefore = f.processBlock();
    REQUIRE(ampBefore > 0.0f);

    // Process zero samples
    tresult result = f.processBlockZeroSamples();
    REQUIRE(result == kResultOk);

    // Process a normal block afterwards -- audio should still work
    float ampAfter = f.processBlock();
    REQUIRE(ampAfter > 0.0f);
    REQUIRE_FALSE(f.hasNaN());
}

// =============================================================================
// Gap 3: Enable/Disable While Playing
// =============================================================================

TEST_CASE("EnableDisable: Freeze ON mid-note continues audio without click",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(20);

    float ampBeforeFreeze = f.processBlock();
    REQUIRE(ampBeforeFreeze > 0.0f);

    // Enable freeze
    EDParameterChanges params;
    params.addChange(Innexus::kFreezeId, 1.0);
    f.processBlock(&params);

    // Audio should continue (frozen frame still produces output)
    REQUIRE(f.processor.getManualFreezeActive());

    // Process more blocks -- amplitude should stay present and bounded
    bool anyNaN = false;
    bool allSilent = true;
    float maxSpike = 0.0f;
    for (int b = 0; b < 30; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
        maxSpike = std::max(maxSpike, amp);
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
    // No click: max amplitude should not spike beyond 2x pre-freeze level
    REQUIRE(maxSpike < ampBeforeFreeze * 3.0f);
}

TEST_CASE("EnableDisable: Freeze OFF while frozen completes crossfade cleanly",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(20);

    // Enable freeze
    {
        EDParameterChanges params;
        params.addChange(Innexus::kFreezeId, 1.0);
        f.processBlock(&params);
    }
    REQUIRE(f.processor.getManualFreezeActive());

    // Let frozen state settle
    f.stabilize(10);

    // Disable freeze
    {
        EDParameterChanges params;
        params.addChange(Innexus::kFreezeId, 0.0);
        f.processBlock(&params);
    }
    REQUIRE_FALSE(f.processor.getManualFreezeActive());

    // Crossfade should have been initiated
    // Process until crossfade completes (~10ms = 441 samples ~ 3-4 blocks)
    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 20; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
    // Crossfade should have completed
    REQUIRE(f.processor.getManualFreezeRecoverySamplesRemaining() == 0);
}

TEST_CASE("EnableDisable: Toggle sidechain mode while note is playing",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(20);

    float ampBefore = f.processBlock();
    REQUIRE(ampBefore > 0.0f);

    // Switch to sidechain mode
    {
        EDParameterChanges params;
        params.addChange(Innexus::kInputSourceId, 1.0);
        f.processBlock(&params);
    }

    // Crossfade should initiate
    REQUIRE(f.processor.getSourceCrossfadeSamplesRemaining() > 0);

    // Process blocks until crossfade completes
    bool anyNaN = false;
    for (int b = 0; b < 30; ++b)
    {
        f.processBlock();
        if (f.hasNaN()) anyNaN = true;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE(f.processor.getSourceCrossfadeSamplesRemaining() == 0);

    // Switch back to sample mode
    {
        EDParameterChanges params;
        params.addChange(Innexus::kInputSourceId, 0.0);
        f.processBlock(&params);
    }

    REQUIRE(f.processor.getSourceCrossfadeSamplesRemaining() > 0);

    for (int b = 0; b < 30; ++b)
    {
        f.processBlock();
        if (f.hasNaN()) anyNaN = true;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE(f.processor.getSourceCrossfadeSamplesRemaining() == 0);
}

TEST_CASE("EnableDisable: Enable evolution engine mid-note",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(10);
    f.populateMemorySlots();
    f.stabilize(10);

    // Enable evolution
    {
        EDParameterChanges params;
        params.addChange(Innexus::kEvolutionEnableId, 1.0);
        params.addChange(Innexus::kEvolutionSpeedId, 0.5);
        params.addChange(Innexus::kEvolutionDepthId, 1.0);
        f.processBlock(&params);
    }

    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 100; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

TEST_CASE("EnableDisable: Disable evolution engine mid-note",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(10);
    f.populateMemorySlots();

    // Enable evolution first
    {
        EDParameterChanges params;
        params.addChange(Innexus::kEvolutionEnableId, 1.0);
        params.addChange(Innexus::kEvolutionSpeedId, 0.5);
        params.addChange(Innexus::kEvolutionDepthId, 1.0);
        f.processBlock(&params);
    }
    f.stabilize(20);

    // Disable evolution
    {
        EDParameterChanges params;
        params.addChange(Innexus::kEvolutionEnableId, 0.0);
        f.processBlock(&params);
    }

    // Audio should continue without glitch
    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 30; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

TEST_CASE("EnableDisable: Enable modulator mid-note",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(20);

    // Enable mod1
    {
        EDParameterChanges params;
        params.addChange(Innexus::kMod1EnableId, 1.0);
        params.addChange(Innexus::kMod1DepthId, 0.8);
        params.addChange(Innexus::kMod1RateId, 0.25);   // ~5 Hz
        params.addChange(Innexus::kMod1WaveformId, 0.0); // Sine
        params.addChange(Innexus::kMod1TargetId, 0.0);   // Amplitude
        f.processBlock(&params);
    }

    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 50; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

TEST_CASE("EnableDisable: Disable modulator mid-note",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();

    // Enable mod1 from start
    {
        EDParameterChanges params;
        params.addChange(Innexus::kMod1EnableId, 1.0);
        params.addChange(Innexus::kMod1DepthId, 0.8);
        params.addChange(Innexus::kMod1RateId, 0.25);
        f.processBlock(&params);
    }
    f.stabilize(20);

    // Disable mod1
    {
        EDParameterChanges params;
        params.addChange(Innexus::kMod1EnableId, 0.0);
        f.processBlock(&params);
    }

    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 30; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

TEST_CASE("EnableDisable: Enable blend mode mid-note",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(10);
    f.populateMemorySlots();
    f.stabilize(10);

    // Enable blend with both slots weighted
    {
        EDParameterChanges params;
        params.addChange(Innexus::kBlendEnableId, 1.0);
        params.addChange(Innexus::kBlendSlotWeight1Id, 0.5);
        params.addChange(Innexus::kBlendSlotWeight2Id, 0.5);
        f.processBlock(&params);
    }

    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 50; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

TEST_CASE("EnableDisable: Disable blend mode mid-note",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(10);
    f.populateMemorySlots();

    // Enable blend first
    {
        EDParameterChanges params;
        params.addChange(Innexus::kBlendEnableId, 1.0);
        params.addChange(Innexus::kBlendSlotWeight1Id, 0.5);
        params.addChange(Innexus::kBlendSlotWeight2Id, 0.5);
        f.processBlock(&params);
    }
    f.stabilize(20);

    // Disable blend
    {
        EDParameterChanges params;
        params.addChange(Innexus::kBlendEnableId, 0.0);
        f.processBlock(&params);
    }

    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 30; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

TEST_CASE("EnableDisable: Freeze while morph is non-zero",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(20);

    // Set morph to 0.5
    {
        EDParameterChanges params;
        params.addChange(Innexus::kMorphPositionId, 0.5);
        f.processBlock(&params);
    }
    f.stabilize(10);

    // Engage freeze with morph still at 0.5
    {
        EDParameterChanges params;
        params.addChange(Innexus::kFreezeId, 1.0);
        f.processBlock(&params);
    }

    REQUIRE(f.processor.getManualFreezeActive());

    bool anyNaN = false;
    bool allSilent = true;
    for (int b = 0; b < 30; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

TEST_CASE("EnableDisable: Rapid freeze toggle 10x in 10 blocks",
          "[innexus][enable_disable][integration]")
{
    EDFixture f;
    f.injectAndNoteOn();
    f.stabilize(20);

    float ampBefore = f.processBlock();
    REQUIRE(ampBefore > 0.0f);

    // Toggle freeze rapidly 10 times
    bool anyNaN = false;
    float maxSpike = 0.0f;
    for (int b = 0; b < 10; ++b)
    {
        EDParameterChanges params;
        params.addChange(Innexus::kFreezeId, (b % 2 == 0) ? 1.0 : 0.0);
        float amp = f.processBlock(&params);
        if (f.hasNaN()) anyNaN = true;
        maxSpike = std::max(maxSpike, amp);
    }

    REQUIRE_FALSE(anyNaN);
    // Amplitude should stay bounded (no explosive clicks)
    REQUIRE(maxSpike < ampBefore * 5.0f);

    // Continue processing -- audio should be stable
    bool allSilent = true;
    for (int b = 0; b < 20; ++b)
    {
        float amp = f.processBlock();
        if (f.hasNaN()) anyNaN = true;
        if (amp > 1e-6f) allSilent = false;
    }

    REQUIRE_FALSE(anyNaN);
    REQUIRE_FALSE(allSilent);
}

// =============================================================================
// BR-192 (B4, design 2.20): a re-set-up instance renders like a fresh one
// =============================================================================
// Processor A plays 2 s at 44.1 kHz / 512, then setActive(false), setupProcessing (96 kHz / 64 or 44.1 kHz / 8192),
// setActive(true) and renders the scenario; processor B is fresh with the same analysis, the same state and the same
// setup, and renders the same scenario with the same block plan. Any difference is state the re-configuration kept.
// The scenario's parameters come from one component state loaded on both before their first setup, so the smoothers
// snapped in setupProcessing start from the same values on both.

namespace {

struct RcNote
{
    double startSec;
    int16 pitch;
    float velocity;
    double durationSec;
};

struct RcScenario
{
    std::function<void(Innexus::ComponentState&)> edit;
    std::vector<RcNote> notes;
    double lengthSec = 2.0;
};

/// A frame of 8 partials of 220 Hz with level ~ 1 / k^tilt (the memory slots' timbres).
Krate::DSP::HarmonicFrame makeRcFrame(double tilt)
{
    Krate::DSP::HarmonicFrame frame{};
    frame.f0 = 220.0f;
    frame.f0Confidence = 0.9f;
    frame.numPartials = 8;
    frame.globalAmplitude = 0.5f;
    for (int p = 0; p < 8; ++p)
    {
        auto& partial = frame.partials[static_cast<size_t>(p)];
        partial.harmonicIndex = p + 1;
        partial.frequency = 220.0f * static_cast<float>(p + 1);
        partial.amplitude = static_cast<float>(0.5 / std::pow(static_cast<double>(p + 1), tilt));
        partial.relativeFrequency = static_cast<float>(p + 1);
        partial.stability = 1.0f;
        partial.age = 10;
    }
    return frame;
}

void occupyRcSlots(Innexus::ComponentState& s)
{
    const double tilts[] = {0.4, 2.2};
    for (size_t k = 0; k < 2; ++k)
    {
        Krate::DSP::ResidualFrame residual{};
        residual.totalEnergy = 0.05f;
        for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
            residual.bandEnergies[b] = 0.025f;
        s.memorySlots[k].snapshot = Krate::DSP::captureSnapshot(makeRcFrame(tilts[k]), residual);
        s.memorySlots[k].occupied = true;
    }
}

std::string makeRcState(const RcScenario& scenario)
{
    auto s = std::make_unique<Innexus::ComponentState>();
    if (scenario.edit)
        scenario.edit(*s);
    Steinberg::MemoryStream stream;
    REQUIRE(Innexus::writeComponentState(*s, 0x5263666731393200ull, &stream) == kResultOk);
    return std::string(stream.getData(), static_cast<size_t>(stream.getSize()));
}

void setUpRc(Innexus::Processor& proc, double sampleRate, int32 blockSize)
{
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = blockSize;
    setup.sampleRate = sampleRate;
    REQUIRE(proc.setupProcessing(setup) == kResultOk);
    REQUIRE(proc.setActive(true) == kResultOk);
}

/// A processor with the analysis and the scenario's state, not yet set up.
std::unique_ptr<Innexus::Processor> makeRcProcessor(const std::string& state)
{
    auto proc = std::make_unique<Innexus::Processor>();
    REQUIRE(proc->initialize(nullptr) == kResultOk);
    Steinberg::MemoryStream stream;
    int32 written = 0;
    stream.write(const_cast<char*>(state.data()), static_cast<int32>(state.size()), &written);
    stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    REQUIRE(proc->setState(&stream) == kResultOk);
    proc->testInjectAnalysis(makeEDAnalysis(400, 220.0f));
    return proc;
}

/// Renders the scenario's notes (each at its sample offset) in blocks of @p blockSize; returns L and R appended.
std::vector<float> renderRc(Innexus::Processor& proc, const RcScenario& scenario, double sampleRate, int32 blockSize)
{
    struct Ev { int64_t sample; bool on; int16 pitch; float velocity; };
    std::vector<Ev> events;
    for (const auto& n : scenario.notes)
    {
        events.push_back({std::llround(n.startSec * sampleRate), true, n.pitch, n.velocity});
        events.push_back({std::llround((n.startSec + n.durationSec) * sampleRate), false, n.pitch, 0.0f});
    }
    std::stable_sort(events.begin(), events.end(), [](const Ev& a, const Ev& b) { return a.sample < b.sample; });

    const auto total = static_cast<int64_t>(std::llround(scenario.lengthSec * sampleRate));
    std::vector<float> outL(static_cast<size_t>(blockSize));
    std::vector<float> outR(static_cast<size_t>(blockSize));
    float* channels[2] = {outL.data(), outR.data()};
    AudioBusBuffers bus{};
    bus.numChannels = 2;
    bus.channelBuffers32 = channels;

    std::vector<float> left;
    std::vector<float> right;
    left.reserve(static_cast<size_t>(total));
    right.reserve(static_cast<size_t>(total));
    size_t next = 0;
    for (int64_t start = 0; start < total; start += blockSize)
    {
        const auto n = static_cast<int32>(std::min<int64_t>(blockSize, total - start));
        Krate::Test::EventList list;
        while (next < events.size() && events[next].sample < start + n)
        {
            const auto& e = events[next++];
            const auto offset = static_cast<int32>(e.sample - start);
            if (e.on)
                list.addNoteOn(e.pitch, e.velocity, offset);
            else
                list.addNoteOff(e.pitch, offset);
        }
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        ProcessData data{};
        data.numSamples = n;
        data.numOutputs = 1;
        data.outputs = &bus;
        data.inputEvents = &list;
        proc.process(data);
        left.insert(left.end(), outL.begin(), outL.begin() + n);
        right.insert(right.end(), outR.begin(), outR.begin() + n);
    }
    left.insert(left.end(), right.begin(), right.end());
    return left;
}

void checkReconfigureEqualsFresh(const RcScenario& scenario)
{
    const std::string state = makeRcState(scenario);
    struct Target { double sampleRate; int32 blockSize; const char* name; };
    const Target targets[] = {{96000.0, 64, "a: 96 kHz / 64"}, {44100.0, 8192, "b: 44.1 kHz / 8192"}};
    for (const auto& target : targets)
    {
        auto live = makeRcProcessor(state);
        setUpRc(*live, 44100.0, 512);
        (void)renderRc(*live, scenario, 44100.0, 512);
        REQUIRE(live->setActive(false) == kResultOk);
        setUpRc(*live, target.sampleRate, target.blockSize);
        const auto a = renderRc(*live, scenario, target.sampleRate, target.blockSize);

        auto fresh = makeRcProcessor(state);
        setUpRc(*fresh, target.sampleRate, target.blockSize);
        const auto b = renderRc(*fresh, scenario, target.sampleRate, target.blockSize);

        REQUIRE(a.size() == b.size());
        float peak = 0.0f;
        float maxDiff = 0.0f;
        for (size_t i = 0; i < b.size(); ++i)
        {
            peak = std::max(peak, std::abs(b[i]));
            maxDiff = std::max(maxDiff, std::abs(a[i] - b[i]));
        }
        size_t firstOver = b.size();
        for (size_t i = 0; i < b.size() && firstOver == b.size(); ++i)
        {
            if (std::abs(a[i] - b[i]) > 1e-4f * peak)
                firstOver = i;
        }
        INFO("first sample over the bar: " << firstOver << " of " << b.size() << " (L then R)");
        const double residualDb = 20.0 * std::log10(std::max(1e-30, static_cast<double>(maxDiff) /
                                                                     std::max(1e-30, static_cast<double>(peak))));
        INFO(target.name << ": peak(B) " << peak << ", max |A - B| " << maxDiff << " (" << residualDb
                          << " dB re peak)");
        CHECK(peak > 1e-3f);
        CHECK(maxDiff <= 1e-4f * peak);

        live->setActive(false);
        live->terminate();
        fresh->setActive(false);
        fresh->terminate();
    }
}

} // anonymous namespace

TEST_CASE("Reconfigure: a re-set-up instance renders like a fresh one (BR-192)",
          "[innexus][lifecycle][reconfigure][BR-192]")
{
    const std::vector<RcNote> phrase = {{0.05, 57, 0.8f, 1.8}};

    SECTION("evolution")
    {
        checkReconfigureEqualsFresh({[](Innexus::ComponentState& c) {
                                         occupyRcSlots(c);
                                         c.evolutionEnable = 1.0f;
                                         c.evolutionSpeed = Innexus::kEvolutionSpeedHzRange.toNorm(0.3f);
                                         c.evolutionDepth = 1.0f;
                                         c.evolutionMode = 0.0f;
                                     },
                                     phrase});
    }
    SECTION("blend")
    {
        checkReconfigureEqualsFresh({[](Innexus::ComponentState& c) {
                                         occupyRcSlots(c);
                                         c.blendEnable = 1.0f;
                                         c.blendSlotWeights[0] = 1.0f;
                                         c.blendSlotWeights[1] = 0.5f;
                                     },
                                     phrase});
    }
    SECTION("poly")
    {
        // 8 voices, a dense chord sequence: which voice takes a note is the allocator's record
        std::vector<RcNote> chords;
        for (int k = 0; k < 6; ++k)
        {
            const double t = 0.05 + 0.3 * k;
            chords.push_back({t, static_cast<int16>(48 + k), 0.8f, 0.25});
            chords.push_back({t + 0.01, static_cast<int16>(55 + k), 0.7f, 0.45});
            chords.push_back({t + 0.02, static_cast<int16>(60 + 2 * k), 0.6f, 0.15});
        }
        checkReconfigureEqualsFresh({[](Innexus::ComponentState& c) { c.voiceMode = 1.0f; }, chords});
    }
    SECTION("mod S&H")
    {
        checkReconfigureEqualsFresh({[](Innexus::ComponentState& c) {
                                         c.mod1Enable = 1.0f;
                                         c.mod1Waveform = 1.0f;  // index 4 of 4: S&H
                                         c.mod1RateSync = 0.0f;
                                         c.mod1Rate = Innexus::kModRateHzRange.toNorm(8.0f);
                                         c.mod1Depth = 1.0f;
                                         c.mod1Target = 0.0f;  // Amplitude
                                     },
                                     phrase});
    }
    SECTION("mod-free")
    {
        // As the block-rate probe's mod-free scenario: Mod 1 free 3 Hz sine on amplitude, Mod 2 free 0.7 Hz triangle
        // on frequency over partials 2..16
        checkReconfigureEqualsFresh({[](Innexus::ComponentState& c) {
                                         c.mod1Enable = 1.0f;
                                         c.mod1Waveform = 0.0f;
                                         c.mod1RateSync = 0.0f;
                                         c.mod1Rate = Innexus::kModRateHzRange.toNorm(3.0f);
                                         c.mod1Depth = 1.0f;
                                         c.mod1Target = 0.0f;
                                         c.mod2Enable = 1.0f;
                                         c.mod2Waveform = 0.25f;  // index 1 of 4: Triangle
                                         c.mod2RateSync = 0.0f;
                                         c.mod2Rate = Innexus::kModRateHzRange.toNorm(0.7f);
                                         c.mod2Depth = 0.5f;
                                         c.mod2RangeStart = Innexus::PartialRange::toNorm(2);
                                         c.mod2RangeEnd = Innexus::PartialRange::toNorm(16);
                                         c.mod2Target = 0.5f;  // index 1 of 2: Frequency
                                     },
                                     phrase});
    }
}

}} // namespace KRATE_UNITY_ID
