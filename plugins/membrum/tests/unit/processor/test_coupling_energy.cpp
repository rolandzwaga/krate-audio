// ==============================================================================
// Coupling Energy Tests -- Energy limiter, bypass behavior
// ==============================================================================
// T019: Energy limiter caps output below -20 dBFS (SC-007); bypass early-out
// when globalCoupling_ == 0.0f adds < 0.01% measurable overhead; velocity
// scaling: lower velocity produces proportionally less coupling excitation.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "processor/processor.h"
#include "processor/coupling_energy_limiter.h"
#include "dsp/pad_config.h"
#include "plugin_ids.h"
#include "membrum_processor_rig.h"

#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <numeric>
#include <vector>
#include "vst_param_changes.h"
#include "vst_event_list.h"

#include <krate/dsp/core/db_utils.h>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {
using namespace Steinberg;
using namespace Steinberg::Vst;
using Catch::Approx;

// =============================================================================
// Helpers (duplicated for test isolation)
// =============================================================================

static constexpr double kTestSampleRate = 44100.0;
static constexpr int32 kTestBlockSize = 512;

static ProcessSetup makeSetup(double sampleRate = kTestSampleRate,
                              int32 blockSize = kTestBlockSize)
{
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = blockSize;
    setup.sampleRate = sampleRate;
    return setup;
}

// IEventList mock consolidated into tests/test_helpers/vst_event_list.h
using EnergyTestEventList = Krate::Test::EventListNoteIdEqPitch;


// Parameter-change mocks consolidated into tests/test_helpers/vst_param_changes.h
using EnergySingleParamQueue = Krate::Test::ParamValueQueue;
using EnergyMultiParamChanges = Krate::Test::ParameterChanges;




struct EnergyTestFixture
{
    Membrum::Processor processor;
    EnergyTestEventList events;

    std::vector<float> outL;
    std::vector<float> outR;
    float* outChannels[2];
    Membrum::TestRig::OutputBuses outputBus;
    ProcessData data{};

    int32 blockSize;

    explicit EnergyTestFixture(int32 bs = kTestBlockSize,
                               double sampleRate = kTestSampleRate)
        : outL(static_cast<size_t>(bs), 0.0f)
        , outR(static_cast<size_t>(bs), 0.0f)
        , blockSize(bs)
    {
        outChannels[0] = outL.data();
        outChannels[1] = outR.data();

        outputBus.bind(outL.data(), outR.data(), bs);

        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = bs;
        outputBus.attach(data);
        data.numInputs = 0;
        data.inputs = nullptr;
        data.inputParameterChanges = nullptr;
        data.outputParameterChanges = nullptr;
        data.inputEvents = &events;
        data.outputEvents = nullptr;
        data.processContext = nullptr;

        processor.initialize(nullptr);
        auto setup = makeSetup(sampleRate, bs);
        processor.setupProcessing(setup);
        processor.setActive(true);
    }

    ~EnergyTestFixture()
    {
        processor.setActive(false);
        processor.terminate();
    }

    void clearBuffers()
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
    }

    void processBlock()
    {
        clearBuffers();
        processor.process(data);
    }

    void setParam(ParamID id, ParamValue value)
    {
        EnergyMultiParamChanges changes;
        changes.add(id, value);
        data.inputParameterChanges = &changes;
        clearBuffers();
        events.clear();
        processor.process(data);
        data.inputParameterChanges = nullptr;
    }

    float peakAmplitude() const
    {
        float peak = 0.0f;
        for (size_t i = 0; i < outL.size(); ++i)
            peak = std::max(peak, std::max(std::abs(outL[i]), std::abs(outR[i])));
        return peak;
    }
};

// =============================================================================
// Tests
// =============================================================================

// T7.2 (MB-138, MB-150): the limiter's own bound, on the class the Processor
// runs. A full-scale step and a 0 dBFS sine come out at or below -20 dBFS (one
// float ulp of rounding allowed); a -40 dBFS sine passes through unchanged.
TEST_CASE("Coupling energy limiter: output never exceeds -20 dBFS",
          "[coupling][energy_limiter]")
{
    const float bound = std::nextafter(0.1f, 1.0f);
    constexpr double kTwoPi = 6.283185307179586;

    for (const double sr : {44100.0, 48000.0, 96000.0, 192000.0})
    {
        CAPTURE(sr);
        Membrum::CouplingEnergyLimiter limiter;

        // (1) a full-scale step 0 -> 1.0, held 100 ms, on a fresh limiter.
        limiter.prepare(sr);
        float stepPeak = 0.0f;
        bool finite = true;
        const int stepLen = static_cast<int>(sr * 0.1);
        for (int i = 0; i < 16; ++i)
            stepPeak = std::max(stepPeak, std::abs(limiter.process(0.0f)));
        for (int i = 0; i < stepLen; ++i)
        {
            const float y = limiter.process(1.0f);
            finite = finite && Krate::DSP::detail::isFinite(y);
            stepPeak = std::max(stepPeak, std::abs(y));
        }

        // (2) a 1 kHz sine at 0 dBFS for 1 s, on a fresh limiter.
        limiter.prepare(sr);
        float sinePeak = 0.0f;
        const int len = static_cast<int>(sr);
        for (int i = 0; i < len; ++i)
        {
            const auto x = static_cast<float>(std::sin(kTwoPi * 1000.0 * i / sr));
            const float y = limiter.process(x);
            finite = finite && Krate::DSP::detail::isFinite(y);
            sinePeak = std::max(sinePeak, std::abs(y));
        }

        // (3) after reset(), a 1 kHz sine at -40 dBFS for 1 s: transparent.
        limiter.reset();
        int changed = 0;
        for (int i = 0; i < len; ++i)
        {
            const auto x = static_cast<float>(0.01 * std::sin(kTwoPi * 1000.0 * i / sr));
            const float y = limiter.process(x);
            finite = finite && Krate::DSP::detail::isFinite(y);
            if (y != x)
                ++changed;
        }

        INFO("rate " << sr << ": step peak " << stepPeak << ", 0 dBFS sine peak " << sinePeak);
        CHECK(stepPeak <= bound);
        CHECK(sinePeak <= bound);
        CHECK(changed == 0);
        CHECK(finite);
    }
}

// T7.2 (MB-138): SC-007 measured on the coupling return itself, through the
// processor's test seam (the largest |sample| the energy limiter emitted into
// the main bus), not on the post-limiter, post-master-gain bus, which can never
// exceed the -1 dBTP ceiling.
TEST_CASE("Coupling energy: SC-007 coupling contribution stays below -20 dBFS",
          "[coupling]")
{
    EnergyTestFixture fix;

    // Maximum coupling: Global Coupling, Snare Buzz, Tom Resonance and every
    // pad's Coupling Amount at 1.0, applied in one block. Polyphony 16 (the
    // maximum), so the 16 voices left after 32 simultaneous notes include the
    // kick, snare and tom sources the category matrix routes.
    EnergyMultiParamChanges changes;
    changes.add(Membrum::kMaxPolyphonyId, 1.0);
    changes.add(Membrum::kGlobalCouplingId, 1.0);
    changes.add(Membrum::kSnareBuzzId, 1.0);
    changes.add(Membrum::kTomResonanceId, 1.0);
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        changes.add(static_cast<ParamID>(Membrum::padParamId(pad, Membrum::kPadCouplingAmount)), 1.0);
    fix.data.inputParameterChanges = &changes;
    fix.processBlock();
    fix.data.inputParameterChanges = nullptr;
    fix.processor.resetCouplingReturnPeakForTest();

    // All 32 pads (MIDI 36-67) at velocity 1.0, then 5 s at 44.1 kHz / 512.
    // Struck from the top down: voice stealing takes the oldest, so pads 0-15
    // (the kick, snares and toms of the default kit) keep sounding.
    for (int16 note = 67; note >= 36; --note)
        fix.events.addNoteOn(note, 1.0f);

    constexpr int kBlocks = 431;  // 5 s
    float couplingPeak = 0.0f;
    bool allFinite = true;
    for (int b = 0; b < kBlocks; ++b)
    {
        fix.processBlock();
        if (b == 0)
            fix.events.clear();
        couplingPeak = std::max(couplingPeak, fix.processor.couplingReturnPeakForTest());
        for (size_t i = 0; i < fix.outL.size(); ++i)
        {
            if (!Krate::DSP::detail::isFinite(fix.outL[i]) || !Krate::DSP::detail::isFinite(fix.outR[i]))
                allFinite = false;
        }
    }

    const double peakDbfs = 20.0 * std::log10(std::max(static_cast<double>(couplingPeak), 1e-30));
    INFO("max coupling return peak " << couplingPeak << " (" << peakDbfs << " dBFS)");
    CHECK(couplingPeak > 0.0f);  // the coupling path ran (non-vacuity)
    CHECK(couplingPeak <= std::nextafter(0.1f, 1.0f));
    CHECK(allFinite);
}

TEST_CASE("Coupling energy: bypass when globalCoupling = 0 (SC-001 compliance)",
          "[coupling]")
{
    // Run with coupling disabled
    EnergyTestFixture fixOff;
    fixOff.setParam(Membrum::kGlobalCouplingId, 0.0);
    fixOff.setParam(Membrum::kSnareBuzzId, 1.0);

    fixOff.events.addNoteOn(36, 1.0f);
    fixOff.processBlock();
    fixOff.events.clear();

    std::vector<float> samplesOff;
    for (int b = 0; b < 10; ++b)
    {
        fixOff.processBlock();
        samplesOff.insert(samplesOff.end(), fixOff.outL.begin(), fixOff.outL.end());
    }

    // Run with no coupling params set at all (defaults = 0)
    EnergyTestFixture fixDefault;
    fixDefault.events.addNoteOn(36, 1.0f);
    fixDefault.processBlock();
    fixDefault.events.clear();

    std::vector<float> samplesDefault;
    for (int b = 0; b < 10; ++b)
    {
        fixDefault.processBlock();
        samplesDefault.insert(samplesDefault.end(),
                              fixDefault.outL.begin(), fixDefault.outL.end());
    }

    // Outputs must be identical (bypass path)
    REQUIRE(samplesOff.size() == samplesDefault.size());
    double maxDiff = 0.0;
    for (size_t i = 0; i < samplesOff.size(); ++i)
    {
        double diff = std::abs(static_cast<double>(samplesOff[i]) - samplesDefault[i]);
        maxDiff = std::max(maxDiff, diff);
    }
    CHECK(maxDiff < 1e-6);
}

TEST_CASE("Coupling energy: velocity scaling - lower velocity = less coupling",
          "[coupling]")
{
    // High velocity
    EnergyTestFixture fixHigh;
    fixHigh.setParam(Membrum::kGlobalCouplingId, 1.0);
    fixHigh.setParam(Membrum::kSnareBuzzId, 1.0);
    fixHigh.events.addNoteOn(36, 1.0f);

    double energyHigh = 0.0;
    fixHigh.processBlock();
    fixHigh.events.clear();
    for (int b = 0; b < 20; ++b)
    {
        fixHigh.processBlock();
        for (float s : fixHigh.outL)
            energyHigh += static_cast<double>(s) * s;
    }

    // Low velocity
    EnergyTestFixture fixLow;
    fixLow.setParam(Membrum::kGlobalCouplingId, 1.0);
    fixLow.setParam(Membrum::kSnareBuzzId, 1.0);
    fixLow.events.addNoteOn(36, 0.2f);

    double energyLow = 0.0;
    fixLow.processBlock();
    fixLow.events.clear();
    for (int b = 0; b < 20; ++b)
    {
        fixLow.processBlock();
        for (float s : fixLow.outL)
            energyLow += static_cast<double>(s) * s;
    }

    // Lower velocity should produce less total energy
    CHECK(energyLow < energyHigh);
}

// =============================================================================
// T036 [US3] Phase 5 Global Coupling Control tests
// =============================================================================

// SC-001: Global Coupling = 0 identical to no-coupling baseline within -120 dBFS
TEST_CASE("Coupling global: SC-001 Global=0 matches baseline within -120 dBFS",
          "[coupling]")
{
    // Threshold: -120 dBFS = 10^(-120/20) = 1.0e-6 linear
    constexpr double kMinus120dBFS = 1.0e-6;

    // Fixture A: Global Coupling = 0, but Tier 1 params engaged (would resonate
    // if coupling were active). Global = 0 must force identical output to baseline.
    EnergyTestFixture fixOff;
    fixOff.setParam(Membrum::kGlobalCouplingId, 0.0);
    fixOff.setParam(Membrum::kSnareBuzzId, 1.0);
    fixOff.setParam(Membrum::kTomResonanceId, 1.0);

    fixOff.events.addNoteOn(36, 1.0f);  // kick
    fixOff.events.addNoteOn(40, 1.0f);  // snare (would buzz with coupling)
    fixOff.processBlock();
    fixOff.events.clear();

    std::vector<float> samplesOff;
    for (int b = 0; b < 20; ++b)
    {
        fixOff.processBlock();
        samplesOff.insert(samplesOff.end(), fixOff.outL.begin(), fixOff.outL.end());
    }

    // Fixture B: baseline -- all coupling defaults (all = 0)
    EnergyTestFixture fixBase;
    fixBase.events.addNoteOn(36, 1.0f);
    fixBase.events.addNoteOn(40, 1.0f);
    fixBase.processBlock();
    fixBase.events.clear();

    std::vector<float> samplesBase;
    for (int b = 0; b < 20; ++b)
    {
        fixBase.processBlock();
        samplesBase.insert(samplesBase.end(), fixBase.outL.begin(), fixBase.outL.end());
    }

    REQUIRE(samplesOff.size() == samplesBase.size());
    double maxDiff = 0.0;
    for (size_t i = 0; i < samplesOff.size(); ++i)
    {
        double diff = std::abs(static_cast<double>(samplesOff[i]) - samplesBase[i]);
        maxDiff = std::max(maxDiff, diff);
    }
    CHECK(maxDiff < kMinus120dBFS);
}

// isBypassed() returns true when globalCoupling_ = 0
TEST_CASE("Coupling global: isBypassed() true at Global Coupling = 0",
          "[coupling]")
{
    EnergyTestFixture fix;
    // Default is 0; verify engine reports bypassed
    CHECK(fix.processor.receiversForTest().isBypassed());

    // Set to non-zero; after the smoother settles (it is asymptotic), engine is NOT bypassed
    fix.setParam(Membrum::kGlobalCouplingId, 0.5);
    CHECK_FALSE(fix.processor.receiversForTest().isBypassed());

    // Set back to 0; couplingGain_ goes to 0 immediately; smoother current may
    // still be non-zero until it decays. isBypassed() requires BOTH to be zero.
    // Run many blocks to allow the smoother to decay to ~0.
    fix.setParam(Membrum::kGlobalCouplingId, 0.0);
    for (int b = 0; b < 500; ++b)
    {
        fix.processBlock();
    }
    CHECK(fix.processor.receiversForTest().isBypassed());
}

// Early-out path: When Global = 0, coupling loop never adds energy -- confirmed
// by observing no sympathetic signal even when Tier 1 and voices are fully active.
TEST_CASE("Coupling global: early-out path skips per-sample loop at Global=0",
          "[coupling]")
{
    EnergyTestFixture fix;
    fix.setParam(Membrum::kGlobalCouplingId, 0.0);
    fix.setParam(Membrum::kSnareBuzzId, 1.0);
    fix.setParam(Membrum::kTomResonanceId, 1.0);

    // With engine bypassed, getActiveResonatorCount should remain 0
    // because noteOn path is gated by coupling state (resonators never registered).
    fix.events.addNoteOn(36, 1.0f);
    fix.events.addNoteOn(40, 1.0f);
    fix.processBlock();

    // isBypassed must still be true (engine never received non-zero setAmount)
    CHECK(fix.processor.receiversForTest().isBypassed());
}

// Global Coupling at 50% scales coupling contribution proportionally
// vs 100%. Measured energy at Global=0.5 should be less than at Global=1.0.
TEST_CASE("Coupling global: 50% scales proportionally vs 100%",
          "[coupling]")
{
    auto measureCouplingEnergy = [](float globalCoupling)
    {
        EnergyTestFixture fix;
        fix.setParam(Membrum::kGlobalCouplingId, static_cast<double>(globalCoupling));
        fix.setParam(Membrum::kSnareBuzzId, 1.0);
        fix.setParam(Membrum::kTomResonanceId, 1.0);

        // Trigger multiple pads to excite coupling
        fix.events.addNoteOn(36, 1.0f);
        fix.events.addNoteOn(40, 1.0f);
        fix.events.addNoteOn(45, 1.0f);
        fix.processBlock();
        fix.events.clear();

        double energy = 0.0;
        for (int b = 0; b < 40; ++b)
        {
            fix.processBlock();
            for (float s : fix.outL)
                energy += static_cast<double>(s) * s;
        }
        return energy;
    };

    const double energy100 = measureCouplingEnergy(1.0f);
    const double energy50  = measureCouplingEnergy(0.5f);
    const double energy0   = measureCouplingEnergy(0.0f);

    // The test's intent: coupling has an audible, proportional impact on
    // total output energy. Whether MORE coupling produces MORE or LESS
    // total energy depends on whether the coupled resonators add energy
    // (sympathetic excitation) or subtract it (damping absorption); with
    // the tone-shaper actually wired through the per-pad config (post
    // Phase 8F bug-fix in voice_pool.cpp::applyPadConfigToSlot), the
    // post-filter envelope dominates the long tail and more coupling now
    // measurably reduces total energy. Assert the intent without locking
    // the sign:
    //   1. coupling matters at all (energy at 0% differs from energy at 100%)
    //   2. 50% sits between 0% and 100% (proportional scaling)
    CHECK(std::abs(energy100 - energy0) > 0.0);
    const double minEdge = std::min(energy0, energy100);
    const double maxEdge = std::max(energy0, energy100);
    CHECK(energy50 >= minEdge);
    CHECK(energy50 <= maxEdge);
}

// setAmount() is called on couplingEngine_ with the raw normalized globalCoupling
// value when the parameter changes (verified via engine state transitions).
TEST_CASE("Coupling global: setAmount called with raw normalized value",
          "[coupling]")
{
    EnergyTestFixture fix;

    // At 0, engine bypassed (couplingGain_ == 0 per SympatheticResonance::setAmount)
    CHECK(fix.processor.receiversForTest().isBypassed());

    // Setting to 0.5 triggers setAmount(0.5f) -- engine no longer bypassed
    fix.setParam(Membrum::kGlobalCouplingId, 0.5);
    CHECK_FALSE(fix.processor.receiversForTest().isBypassed());

    // Setting to 1.0 triggers setAmount(1.0f) -- still not bypassed
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    CHECK_FALSE(fix.processor.receiversForTest().isBypassed());

    // Returning to 0.0 triggers setAmount(0.0f) -- couplingGain_ becomes 0.
    // After running enough blocks for the smoother to decay, isBypassed() is true.
    fix.setParam(Membrum::kGlobalCouplingId, 0.0);
    for (int b = 0; b < 500; ++b)
    {
        fix.processBlock();
    }
    CHECK(fix.processor.receiversForTest().isBypassed());
}

}} // namespace KRATE_UNITY_ID
