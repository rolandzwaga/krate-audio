// ==============================================================================
// Coupling Integration Tests -- Signal chain, noteOn/noteOff hooks
// ==============================================================================
// T018: Signal chain wiring -- process() with global coupling > 0 adds non-zero
// energy to output; process() with global coupling = 0 adds zero energy
// (SC-001); the pre-pan voice outputs drive the receivers (T2.27: not the
// panned L/R); SC-002: a kick with Snare Buzz makes the idle snares answer.
// Fix plan T4.1: coupling is a receiver model (PadReceiverBank); its own cases
// are in test_coupling_receivers.cpp, SC-008 among them.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "processor/processor.h"
#include "dsp/pad_config.h"
#include "dsp/pad_category.h"
#include "dsp/coupling_matrix.h"
#include "plugin_ids.h"
#include "membrum_processor_rig.h"

#include <krate/dsp/primitives/delay_line.h>

#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <numeric>
#include <utility>
#include <vector>
#include "vst_param_changes.h"
#include "vst_event_list.h"
#include "../bodies/body_test_helpers.h"
#include "coupling_integration_fixture.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using Catch::Approx;

// =============================================================================
// Helpers
// =============================================================================

static constexpr int32 kTestBlockSize = CouplingIntegrationFixture::kDefaultBlockSize;

// =============================================================================
// Tests
// =============================================================================

TEST_CASE("Coupling integration: noteOn with coupling engine set triggers resonance",
          "[coupling]")
{
    CouplingIntegrationFixture fix;

    // Set global coupling to 100% and snare buzz to 50%
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    fix.setParam(Membrum::kSnareBuzzId, 0.5);

    // Trigger the kick (MIDI 36) at full velocity
    fix.events.addNoteOn(36, 1.0f);

    // Process several blocks to allow coupling resonance to develop
    auto samples = fix.processNBlocks(20);

    // With coupling enabled, there should be non-zero energy
    double energy = 0.0;
    for (float s : samples)
        energy += static_cast<double>(s) * s;
    energy /= static_cast<double>(samples.size());

    // The coupling contribution should add energy above what the kick alone produces
    // This test verifies signal chain wiring is active
    CHECK(energy > 0.0);
}

TEST_CASE("Coupling integration: global coupling = 0 adds zero coupling energy (SC-001)",
          "[coupling]")
{
    // Run 1: with coupling disabled (global coupling = 0)
    CouplingIntegrationFixture fix1;
    fix1.setParam(Membrum::kGlobalCouplingId, 0.0);
    fix1.setParam(Membrum::kSnareBuzzId, 0.5);

    fix1.events.addNoteOn(36, 1.0f);
    auto samplesOff = fix1.processNBlocks(10);

    // Run 2: baseline with no coupling params at all (Phase 4 behavior)
    CouplingIntegrationFixture fix2;
    // Don't set any coupling params -- defaults should be 0
    fix2.events.addNoteOn(36, 1.0f);
    auto samplesBaseline = fix2.processNBlocks(10);

    // SC-001: outputs should be identical within -120 dBFS tolerance
    REQUIRE(samplesOff.size() == samplesBaseline.size());
    double maxDiff = 0.0;
    for (size_t i = 0; i < samplesOff.size(); ++i)
    {
        double diff = std::abs(static_cast<double>(samplesOff[i]) - samplesBaseline[i]);
        maxDiff = std::max(maxDiff, diff);
    }
    // -120 dBFS = 10^(-120/20) = 1e-6
    CHECK(maxDiff < 1e-6);
}

TEST_CASE("Coupling integration: SC-002 kick triggers audible snare buzz",
          "[coupling]")
{
    // T4.1: the kick is struck with Snare Buzz 1, so the idle snares answer;
    // the coupling component (Global Coupling 1 minus 0) is their answer.
    CouplingIntegrationFixture fix;

    // Enable coupling: global 100%, snare buzz 100%
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    fix.setParam(Membrum::kSnareBuzzId, 1.0);

    // Trigger kick (MIDI 36)
    fix.events.addNoteOn(36, 1.0f);
    auto samplesWithCoupling = fix.processNBlocks(20);

    // Get the kick peak level
    float kickPeak = 0.0f;
    for (float s : samplesWithCoupling)
        kickPeak = std::max(kickPeak, std::abs(s));

    // Now run without coupling for comparison
    CouplingIntegrationFixture fixNoCoupling;
    fixNoCoupling.setParam(Membrum::kGlobalCouplingId, 0.0);
    fixNoCoupling.setParam(Membrum::kSnareBuzzId, 1.0);

    fixNoCoupling.events.addNoteOn(36, 1.0f);
    auto samplesNoCoupling = fixNoCoupling.processNBlocks(20);

    // Compute the difference (coupling contribution)
    REQUIRE(samplesWithCoupling.size() == samplesNoCoupling.size());
    double couplingEnergy = 0.0;
    for (size_t i = 0; i < samplesWithCoupling.size(); ++i)
    {
        double diff = static_cast<double>(samplesWithCoupling[i]) - samplesNoCoupling[i];
        couplingEnergy += diff * diff;
    }
    couplingEnergy = std::sqrt(couplingEnergy / static_cast<double>(samplesWithCoupling.size()));

    // SC-002: coupling contribution must be measurably above noise floor
    CHECK(couplingEnergy > 1e-8);

    // SC-002: coupling contribution must be at least -40 dBFS below kick peak
    // i.e., coupling RMS < kickPeak * 10^(-40/20) = kickPeak * 0.01
    if (kickPeak > 0.0f)
    {
        CHECK(couplingEnergy < static_cast<double>(kickPeak) * 0.01);
    }
}

TEST_CASE("Coupling integration: pre-pan voice outputs feed the receivers then the delay",
          "[coupling]")
{
    // This test verifies the signal chain order: per-pad pre-pan voice
    // outputs (T2.27, T4.1: VoicePool::sourceBuffers) -> receivers -> delay
    // We verify this indirectly by checking the coupling output is consistent
    // with the expected signal flow
    CouplingIntegrationFixture fix;

    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    fix.setParam(Membrum::kSnareBuzzId, 1.0);

    // Trigger kick
    fix.events.addNoteOn(36, 1.0f);
    auto samples = fix.processNBlocks(10);

    // With coupling enabled, output should have energy
    double energy = 0.0;
    for (float s : samples)
        energy += static_cast<double>(s) * s;

    CHECK(energy > 0.0);
}

// =============================================================================
// T2.27 (MB-066): the coupling engine is driven by the pre-pan voice sum, so a
// hard-panned pad excites sympathetic resonance exactly as much as a centred
// one. Before, the feed was (outL + outR) / 2 after the pan: 3 dB lower at a
// hard pan.
// =============================================================================
TEST_CASE("Coupling integration: coupling excitation does not depend on pad pan",
          "[coupling][pan]")
{
    constexpr double kRate = 48000.0;
    const auto renderTrace = [&](float pan)
    {
        CouplingIntegrationFixture fix(kTestBlockSize, kRate);
        fix.setParam(Membrum::kGlobalCouplingId, 1.0);
        fix.setParam(Membrum::kSnareBuzzId, 1.0);  // T4.1: the kick drives the snares
        fix.processor.voicePoolForTest().setPadConfigField(0, Membrum::kPadPan, pan);

        fix.events.addNoteOn(36, 1.0f);
        const int numBlocks = static_cast<int>(std::ceil(0.2 * kRate / kTestBlockSize));
        std::vector<float> trace;
        trace.reserve(static_cast<std::size_t>(numBlocks));
        for (int b = 0; b < numBlocks; ++b)
        {
            fix.processBlock();
            fix.events.clear();
            trace.push_back(fix.processor.energyEnvelopeForTest());
        }
        return trace;
    };

    const std::vector<float> centre = renderTrace(0.5f);
    const std::vector<float> left   = renderTrace(0.0f);
    REQUIRE(centre.size() == left.size());
    REQUIRE(*std::max_element(centre.begin(), centre.end()) > 0.0f);

    int mismatches = 0;
    double worstRel = 0.0;
    for (std::size_t i = 0; i < centre.size(); ++i)
    {
        const double a = centre[i];
        const double b = left[i];
        const double scale = std::max(std::abs(a), std::abs(b));
        const double rel = scale > 0.0 ? std::abs(a - b) / scale : 0.0;
        worstRel = std::max(worstRel, rel);
        if (rel > 1e-6)
            ++mismatches;
    }
    CAPTURE(worstRel, centre.back(), left.back());
    CHECK(mismatches == 0);
}

// =============================================================================
// Phase 4 (User Story 2) -- Tom Sympathetic Resonance (T030, T032)
// =============================================================================

TEST_CASE("Phase 4: classifyPad identifies Tom pads from default kit configuration "
          "(T030)",
          "[coupling][phase4]")
{
    // Default kit Tom pads (from DefaultKit::apply): indices 5, 7, 9, 11, 12, 14.
    // Template: Mallet exciter + Membrane body, no pitch envelope, no noise burst.
    Membrum::PadConfig tom;
    tom.exciterType    = Membrum::ExciterType::Mallet;
    tom.bodyModel      = Membrum::BodyModelType::Membrane;
    tom.tsPitchEnvTime = 0.0f;
    CHECK(Membrum::classifyPad(tom) == Membrum::PadCategory::Tom);

    // Kick template -- Membrane + pitch envelope active.
    Membrum::PadConfig kick;
    kick.exciterType    = Membrum::ExciterType::Impulse;
    kick.bodyModel      = Membrum::BodyModelType::Membrane;
    kick.tsPitchEnvTime = 0.04f;
    CHECK(Membrum::classifyPad(kick) == Membrum::PadCategory::Kick);

    // Snare template -- Membrane + NoiseBurst exciter, no pitch env.
    Membrum::PadConfig snare;
    snare.exciterType    = Membrum::ExciterType::NoiseBurst;
    snare.bodyModel      = Membrum::BodyModelType::Membrane;
    snare.tsPitchEnvTime = 0.0f;
    CHECK(Membrum::classifyPad(snare) == Membrum::PadCategory::Snare);

    // Hat template -- NoiseBody.
    Membrum::PadConfig hat;
    hat.exciterType = Membrum::ExciterType::NoiseBurst;
    hat.bodyModel   = Membrum::BodyModelType::NoiseBody;
    CHECK(Membrum::classifyPad(hat) == Membrum::PadCategory::HatCymbal);
}

// Fix plan T3.3 (MB-183): the default kit's snares (Impulse + the noise layer as
// wires) receive Snare Buzz from the kick, and an edit of a field the classifier
// reads (pitch-envelope end, wire coupling) reclassifies the pad at once.
TEST_CASE("Coupling integration: categories follow the default snares and pitch-end / wire edits",
          "[coupling][pad_category]")
{
    CouplingIntegrationFixture fix;
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        fix.setParam(static_cast<ParamID>(Membrum::padParamId(pad, Membrum::kPadCouplingAmount)),
                     1.0);
    fix.setParam(Membrum::kSnareBuzzId, 1.0);
    fix.setParam(Membrum::kTomResonanceId, 1.0);
    constexpr float kFull = Membrum::CouplingMatrix::kMaxCoefficient;

    // Kick (pad 0) -> default snares (pads 2 and 4).
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(0, 2) == Approx(kFull));
        CHECK(m.getEffectiveGain(0, 4) == Approx(kFull));
        CHECK(m.getEffectiveGain(2, 5) == 0.0f); // a snare is not a tom
    }

    // Pad 0's pitch envelope now settles at ~318 Hz: no longer a kick, a tom.
    fix.setParam(static_cast<ParamID>(Membrum::padParamId(0, Membrum::kPadTSPitchEnvEnd)), 0.6);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(0, 2) == 0.0f);
        CHECK(m.getEffectiveGain(0, 5) == Approx(kFull));
    }

    // Wire coupling on: the pad has snare wires, so it is a snare.
    fix.setParam(static_cast<ParamID>(Membrum::padParamId(0, Membrum::kPadWireCoupling)), 0.5);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(0, 5) == 0.0f);
        CHECK(m.getEffectiveGain(5, 0) == 0.0f);
    }
}

TEST_CASE("Phase 4: Tom Resonance knob at 50% yields Tom->Tom effectiveGain = 0.025 "
          "in processor matrix (T030)",
          "[coupling][phase4]")
{
    // End-to-end: setting the kTomResonanceId parameter must flow through
    // Processor::processParameterChanges -> CouplingMatrix::recomputeFromTier1,
    // with pad categories derived from the (default kit) PadConfig instances.
    CouplingIntegrationFixture fix;

    // Phase 6 (FR-014): per-pad couplingAmount is baked into effectiveGain.
    // Force every pad's amount to 1.0 so the matrix reports the raw Tier 1
    // coefficient (isolates the Tom Resonance behavior under test).
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
    {
        const auto pid = static_cast<ParamID>(
            Membrum::padParamId(pad, Membrum::kPadCouplingAmount));
        fix.setParam(pid, 1.0);
    }

    fix.setParam(Membrum::kTomResonanceId, 0.5);
    fix.setParam(Membrum::kSnareBuzzId,    0.0);

    const auto& matrix = fix.processor.couplingMatrixForTest();

    // Default kit Tom pads: 5, 7, 9, 11, 12, 14.
    constexpr int toms[] = {5, 7, 9, 11, 12, 14};
    const float expected = 0.5f * Membrum::CouplingMatrix::kMaxCoefficient; // 0.025

    for (int src : toms) {
        for (int dst : toms) {
            if (src == dst) {
                CHECK(matrix.getEffectiveGain(src, dst) == 0.0f);
            } else {
                CHECK(matrix.getEffectiveGain(src, dst) == Approx(expected));
            }
        }
    }

    // Non-tom pads must not gain Tom-style coupling.
    // Pad 0 is Kick, pad 6 is Hat.
    CHECK(matrix.getEffectiveGain(0, 5) == 0.0f);
    CHECK(matrix.getEffectiveGain(5, 0) == 0.0f);
    CHECK(matrix.getEffectiveGain(6, 5) == 0.0f);
}

TEST_CASE("Phase 4: Tom Resonance = 0 produces zero Tom->Tom gain in processor matrix "
          "(T030)",
          "[coupling][phase4]")
{
    CouplingIntegrationFixture fix;
    fix.setParam(Membrum::kTomResonanceId, 0.0);
    fix.setParam(Membrum::kSnareBuzzId,    1.0);

    const auto& matrix = fix.processor.couplingMatrixForTest();
    constexpr int toms[] = {5, 7, 9, 11, 12, 14};
    for (int src : toms)
        for (int dst : toms)
            CHECK(matrix.getEffectiveGain(src, dst) == 0.0f);
}

TEST_CASE("Phase 4: padCategories_ updates when pad body model / exciter / pitch env change "
          "(T032)",
          "[coupling][phase4]")
{
    // T032: verify that per-pad config changes (body model, exciter type,
    // or pitch envelope time) trigger pad-category recomputation, and that
    // the coupling matrix reflects the new categorization afterwards.
    CouplingIntegrationFixture fix;

    // Phase 6 (FR-014): isolate the effect of category changes by forcing
    // every pad's couplingAmount to 1.0 so effectiveGain reflects the Tier 1
    // coefficient alone.
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
    {
        const auto pid = static_cast<ParamID>(
            Membrum::padParamId(pad, Membrum::kPadCouplingAmount));
        fix.setParam(pid, 1.0);
    }

    // Enable Tom Resonance so Tom->Tom pairs have non-zero gain.
    fix.setParam(Membrum::kTomResonanceId, 1.0);

    // Baseline: pad 5 is a Tom (default kit). Pad 5 <-> pad 7 should couple.
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        REQUIRE(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Change pad 5's body model to NoiseBody -> it becomes HatCymbal.
    // kPadBodyModel = offset 1. Normalized selector index for NoiseBody.
    const int padIdx = 5;
    const int bodyModelParam = Membrum::padParamId(padIdx, Membrum::kPadBodyModel);
    const double noiseBodyNorm =
        (static_cast<double>(static_cast<int>(Membrum::BodyModelType::NoiseBody)) + 0.5) /
        static_cast<double>(Membrum::BodyModelType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(bodyModelParam), noiseBodyNorm);

    // Pad 5 is no longer a Tom -> Tom->Tom coupling with pad 7 must vanish.
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == 0.0f);
        CHECK(m.getEffectiveGain(7, 5) == 0.0f);
    }

    // Restore Membrane body; still a Mallet Tom -> coupling returns.
    const double membraneNorm =
        (static_cast<double>(static_cast<int>(Membrum::BodyModelType::Membrane)) + 0.5) /
        static_cast<double>(Membrum::BodyModelType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(bodyModelParam), membraneNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Switch exciter to NoiseBurst -> pad 5 becomes Snare, not Tom.
    const int exciterParam = Membrum::padParamId(padIdx, Membrum::kPadExciterType);
    const double noiseBurstNorm =
        (static_cast<double>(static_cast<int>(Membrum::ExciterType::NoiseBurst)) + 0.5) /
        static_cast<double>(Membrum::ExciterType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(exciterParam), noiseBurstNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == 0.0f);
    }

    // Back to Mallet; pad 5 is a Tom again.
    const double malletNorm =
        (static_cast<double>(static_cast<int>(Membrum::ExciterType::Mallet)) + 0.5) /
        static_cast<double>(Membrum::ExciterType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(exciterParam), malletNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Tom-depth Rule 0: a Mallet Membrane pad stays a Tom even with a pitch
    // envelope active (the tom "tonk" glide). Adding a pitch env must NOT
    // reclassify it as a Kick, so the Tom<->Tom coupling remains.
    const int pitchEnvTimeParam = Membrum::padParamId(padIdx, Membrum::kPadTSPitchEnvTime);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(pitchEnvTimeParam), 0.25);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Switch the exciter to Impulse WHILE the pitch env is active -> now it is a
    // Kick (Membrane + pitch env + non-Mallet exciter), so the coupling vanishes.
    const double impulseNorm =
        (static_cast<double>(static_cast<int>(Membrum::ExciterType::Impulse)) + 0.5) /
        static_cast<double>(Membrum::ExciterType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(exciterParam), impulseNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == 0.0f);
    }

    // Back to Mallet (pitch env still active) -> Tom again, coupling returns.
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(exciterParam), malletNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Clear pitch envelope time -> still a Mallet Tom, coupling remains.
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(pitchEnvTimeParam), 0.0);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }
}

// SC-008 (frequency-selective coupling via modal coincidence) is rewritten by
// fix plan T4.1 as "SC-008: coupling peaks at the never-struck receiver's own
// mode" in test_coupling_receivers.cpp: the old case struck only pad 5, so
// the energy it measured was pad 5's own partial (MB-232, MB-258).

TEST_CASE("Coupling integration: velocity scaling produces proportionally less coupling",
          "[coupling]")
{
    // High velocity
    CouplingIntegrationFixture fixHigh;
    fixHigh.setParam(Membrum::kGlobalCouplingId, 1.0);
    fixHigh.setParam(Membrum::kSnareBuzzId, 1.0);
    fixHigh.events.addNoteOn(36, 1.0f);
    auto samplesHigh = fixHigh.processNBlocks(20);

    // Low velocity
    CouplingIntegrationFixture fixLow;
    fixLow.setParam(Membrum::kGlobalCouplingId, 1.0);
    fixLow.setParam(Membrum::kSnareBuzzId, 1.0);
    fixLow.events.addNoteOn(36, 0.3f);
    auto samplesLow = fixLow.processNBlocks(20);

    // Compute RMS energy for both
    double energyHigh = 0.0, energyLow = 0.0;
    for (float s : samplesHigh) energyHigh += static_cast<double>(s) * s;
    for (float s : samplesLow)  energyLow  += static_cast<double>(s) * s;

    // Lower velocity should produce less total energy
    CHECK(energyLow < energyHigh);
}

// =============================================================================
// Phase 6 (US4) -- Per-Pad Coupling Amount tests (T042)
// =============================================================================

TEST_CASE("Phase 6 (T042): per-pad coupling amount param ID formula",
          "[coupling][phase6]")
{
    // ID formula: kPadBaseId + N * kPadParamStride + kPadCouplingAmount(=36)
    for (int n = 0; n < Membrum::kNumPads; ++n)
    {
        const int expected = Membrum::kPadBaseId
                           + n * Membrum::kPadParamStride
                           + Membrum::kPadCouplingAmount;
        CHECK(Membrum::padParamId(n, Membrum::kPadCouplingAmount) == expected);

        // Round-trip through pad/offset decoders.
        CHECK(Membrum::padIndexFromParamId(expected) == n);
        CHECK(Membrum::padOffsetFromParamId(expected) == Membrum::kPadCouplingAmount);
    }

    // Cross-check: offset 36 is the active V5 frontier.
    CHECK(Membrum::kPadCouplingAmount == 36);
    CHECK(Membrum::kPadActiveParamCountV5 == 37);
}

TEST_CASE("Phase 6 (T042): setPadConfigField with offset 36 updates couplingAmount",
          "[coupling][phase6]")
{
    CouplingIntegrationFixture fix;

    // Start at default 0.5f.
    CHECK(fix.processor.voicePoolForTest().padConfig(3).couplingAmount
          == Approx(0.5f).margin(1e-6f));

    fix.processor.voicePoolForTest().setPadConfigField(
        3, Membrum::kPadCouplingAmount, 0.75f);
    CHECK(fix.processor.voicePoolForTest().padConfig(3).couplingAmount
          == Approx(0.75f).margin(1e-6f));

    fix.processor.voicePoolForTest().setPadConfigField(
        3, Membrum::kPadCouplingAmount, 0.0f);
    CHECK(fix.processor.voicePoolForTest().padConfig(3).couplingAmount
          == Approx(0.0f).margin(1e-6f));
}

TEST_CASE("Phase 6 (T042): per-pad coupling amount change triggers matrix recompute (FR-034)",
          "[coupling][phase6]")
{
    CouplingIntegrationFixture fix;

    // Enable Tom Resonance so Tom->Tom pairs have non-zero gain.
    fix.setParam(Membrum::kTomResonanceId, 1.0);

    // Default Tom->Tom effective gain (both pads at amount=0.5, product=0.25).
    const auto& m = fix.processor.couplingMatrixForTest();
    const float gainBefore = m.getEffectiveGain(5, 7);
    REQUIRE(gainBefore > 0.0f);

    // Drop pad 5's coupling amount to 0 via VST param change.
    const auto pad5CouplingId = static_cast<ParamID>(
        Membrum::padParamId(5, Membrum::kPadCouplingAmount));
    fix.setParam(pad5CouplingId, 0.0);

    // After recompute, pad 5 participation == 0 zeros the row/column.
    const float gainAfter = fix.processor.couplingMatrixForTest()
                              .getEffectiveGain(5, 7);
    CHECK(gainAfter == 0.0f);

    // Conversely, Tom pads whose amounts are still 0.5 should still couple.
    CHECK(fix.processor.couplingMatrixForTest().getEffectiveGain(7, 9) > 0.0f);
}

TEST_CASE("Phase 6 (T042): pad with couplingAmount=0 excluded as a coupling source (FR-023)",
          "[coupling][phase6]")
{
    // T4.1: pad 0 (MIDI 36) is the default kit's only Kick, so it is the
    // only source the matrix routes to the snares.
    const auto kickRingsSnares = [](bool kickCouples)
    {
        CouplingIntegrationFixture fix;
        fix.setParam(Membrum::kGlobalCouplingId, 1.0);
        fix.setParam(Membrum::kSnareBuzzId, 1.0);
        if (!kickCouples)
            fix.setParam(static_cast<ParamID>(
                             Membrum::padParamId(0, Membrum::kPadCouplingAmount)),
                         0.0);
        // The snare (pad 2) has a receiver only while a source is routed to it.
        CHECK(fix.processor.receiversForTest().isPadReceiving(2) == kickCouples);
        REQUIRE_FALSE(fix.processor.receiversForTest().isRinging());

        fix.events.addNoteOn(36, 1.0f);
        (void)fix.processNBlocks(2);
        return fix.processor.receiversForTest().isRinging();
    };

    // With its default amount the kick's hit rings the snares; with coupling
    // amount zero on the source pad its hit drives no receiver (FR-023).
    CHECK(kickRingsSnares(true));
    CHECK_FALSE(kickRingsSnares(false));
}

TEST_CASE("Phase 6 (T042): pad with couplingAmount=0 excluded as receiver (zero sympathetic energy)",
          "[coupling][phase6]")
{
    CouplingIntegrationFixture fix;
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    fix.setParam(Membrum::kTomResonanceId, 1.0);

    // Silence a tom pad (pad 7) as receiver.
    const auto pad7CouplingId = static_cast<ParamID>(
        Membrum::padParamId(7, Membrum::kPadCouplingAmount));
    fix.setParam(pad7CouplingId, 0.0);

    // Effective gain into pad 7 from any other source must be zero.
    const auto& m = fix.processor.couplingMatrixForTest();
    for (int src = 0; src < Membrum::kNumPads; ++src)
    {
        INFO("src=" << src << " dst=7 must be 0 when pad 7 amount = 0");
        CHECK(m.getEffectiveGain(src, 7) == 0.0f);
    }

    // T4.1: so pad 7 has no receiver, while the other toms keep theirs.
    CHECK_FALSE(fix.processor.receiversForTest().isPadReceiving(7));
    CHECK(fix.processor.receiversForTest().isPadReceiving(9));
}

// =============================================================================
// T2.26 (MB-015): the coupling energy limiter's release is a time in seconds,
// so it is the same in milliseconds at every host rate; its attack is a peak
// hold, so the -20 dBFS cap holds from the first sample.
// =============================================================================
TEST_CASE("Coupling integration: energy-limiter release time is the same in milliseconds at 44.1 and 192 kHz",
          "[coupling][sample-rate]")
{
    for (const double rate : {44100.0, 192000.0})
    {
        INFO("sample rate " << rate);
        {
            CouplingIntegrationFixture fix(kTestBlockSize, rate);
            for (int i = 0; i < 64; ++i)
                (void)fix.processor.applyEnergyLimiterForTest(1.0f);
            const float peak = fix.processor.energyEnvelopeForTest();
            REQUIRE(peak > 0.0f);
            const float target = peak * std::exp(-1.0f);

            int count = 0;
            const int maxCount = static_cast<int>(rate * 2.0);
            while (fix.processor.energyEnvelopeForTest() > target && count < maxCount)
            {
                (void)fix.processor.applyEnergyLimiterForTest(0.0f);
                ++count;
            }
            const double releaseMs = 1000.0 * static_cast<double>(count) / rate;
            CAPTURE(peak, count, releaseMs);
            CHECK(std::abs(releaseMs - 226.7) <= 0.05 * 226.7);
        }
        {
            CouplingIntegrationFixture fix(kTestBlockSize, rate);
            constexpr double kTwoPi = 6.283185307179586;
            const int n = static_cast<int>(rate * 0.5);
            float maxOut = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const auto x = static_cast<float>(
                    0.5 * std::sin(kTwoPi * 100.0 * static_cast<double>(i) / rate));
                maxOut = std::max(maxOut,
                                  std::abs(fix.processor.applyEnergyLimiterForTest(x)));
            }
            CAPTURE(maxOut);
            CHECK(maxOut <= 0.1f);  // the -20 dBFS cap
        }
    }
}

// =============================================================================
// T2.26 (MB-064, MB-182): with Global Coupling on, the main bus is flagged
// silent once no voice and no coupling resonator is left and the block is
// silent; the idle coupling loop stops after its hold.
// =============================================================================
TEST_CASE("Coupling integration: main bus is flagged silent once voices and coupling resonators have decayed",
          "[coupling][silence]")
{
    constexpr double kRate = 48000.0;
    constexpr int32 kBlock = 256;
    CouplingIntegrationFixture fix(kBlock, kRate);
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);

    fix.events.addNoteOn(36, 1.0f);
    const int totalBlocks = static_cast<int>(std::ceil(10.0 * kRate / kBlock));
    const int lastSecondStart = totalBlocks - static_cast<int>(std::ceil(kRate / kBlock));
    int unflagged = 0;
    int nonZero = 0;
    for (int b = 0; b < totalBlocks; ++b)
    {
        fix.outputBus.main().silenceFlags = 0;
        fix.processBlock();
        fix.events.clear();
        if (b < lastSecondStart)
            continue;
        if (fix.outputBus.main().silenceFlags != 3)
            ++unflagged;
        const bool allZero =
            std::all_of(fix.outL.begin(), fix.outL.end(), [](float v) { return v == 0.0f; })
            && std::all_of(fix.outR.begin(), fix.outR.end(), [](float v) { return v == 0.0f; });
        if (!allZero)
            ++nonZero;
    }
    CAPTURE(totalBlocks - lastSecondStart);
    CHECK(unflagged == 0);
    CHECK(nonZero == 0);
}

TEST_CASE("Coupling integration: idle processor with coupling on reports silence",
          "[coupling][silence]")
{
    constexpr double kRate = 48000.0;
    constexpr int32 kBlock = 256;
    CouplingIntegrationFixture fix(kBlock, kRate);
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);

    const int totalBlocks = static_cast<int>(std::ceil(5.0 * kRate / kBlock));
    const int after200ms = static_cast<int>(std::ceil(0.2 * kRate / kBlock));
    int flagged = 0;
    int unflaggedAfter200ms = 0;
    for (int b = 0; b < totalBlocks; ++b)
    {
        fix.outputBus.main().silenceFlags = 0;
        fix.processBlock();
        if (fix.outputBus.main().silenceFlags == 3)
            ++flagged;
        else if (b >= after200ms)
            ++unflaggedAfter200ms;
    }
    CAPTURE(flagged, totalBlocks, unflaggedAfter200ms);
    CHECK(static_cast<double>(flagged) >= 0.95 * static_cast<double>(totalBlocks));
    CHECK(unflaggedAfter200ms == 0);
}

// =============================================================================
// T2.28 (MB-016): the voice pool runs at the host rate. Pad 0 (default kick)
// with tension modulation, pitch envelope, noise and click layers off is
// sample-rate invariant inside 44.1-192 kHz; outside that range its pitch must
// not move either (a private [22050, 192000] clamp detuned it by the ratio).
// =============================================================================
namespace {

double renderPad0Fundamental(double rate)
{
    CouplingIntegrationFixture fix(kTestBlockSize, rate);
    auto& pool = fix.processor.voicePoolForTest();
    pool.setPadConfigField(0, Membrum::kPadTensionModAmt, 0.0f);
    pool.setPadConfigField(0, Membrum::kPadTSPitchEnvTime, 0.0f);
    pool.setPadConfigField(0, Membrum::kPadNoiseLayerMix, 0.0f);
    pool.setPadConfigField(0, Membrum::kPadClickLayerMix, 0.0f);

    fix.events.addNoteOn(36, 1.0f);
    const int numBlocks = static_cast<int>(std::ceil(rate / kTestBlockSize));
    const std::vector<float> out = fix.processNBlocks(numBlocks);
    const auto nonFinite = std::count_if(out.begin(), out.end(), [](float s) {
        return !Krate::DSP::detail::isFinite(s);
    });
    REQUIRE(nonFinite == 0);
    return membrum_body_tests::findPeakFrequency(out.data(),
                                                 static_cast<int>(rate),
                                                 rate, 60.0, 100.0, 2048);
}

} // namespace

TEST_CASE("Processor: pad pitch is the same at 384 kHz and 16 kHz as inside the clamp range",
          "[processor][sample-rate]")
{
    const std::pair<double, double> pairs[] = {{192000.0, 384000.0}, {44100.0, 16000.0}};
    for (const auto& [inside, outside] : pairs)
    {
        const double fInside = renderPad0Fundamental(inside);
        const double fOutside = renderPad0Fundamental(outside);
        const double cents = 1200.0 * std::log2(fOutside / fInside);
        INFO("rates " << inside << " vs " << outside);
        CAPTURE(fInside, fOutside, cents);
        CHECK(std::abs(cents) <= 5.0);
    }
}

// MB-140 / T8.1: hosts pass every declared output bus, so production runs the
// multi-bus VoicePool::processBlock overload; the mono overload is the one a
// single-bus fixture runs. The two must agree on the main bus.
TEST_CASE("Mono and multi-bus render paths are equivalent on the main bus",
          "[coupling][processor][multi-bus]")
{
    using namespace Membrum::TestRig;
    constexpr double kRate = 48000.0;
    constexpr int kBlock = 256;
    constexpr int kSamples = 15 * 48000; // the plan renders 3 s; the 36 retriggered at 2.13 s still rings then

    ProcessorRig mono(kRate, kBlock, 1);
    ProcessorRig multi(kRate, kBlock, Membrum::kMaxOutputBuses);

    const std::vector<RigEvent> events{
        paramAt(0, Membrum::kGlobalCouplingId, 1.0),
        onAt(0, 36, 100.0f / 127.0f),
        onAt(77, 38, 100.0f / 127.0f),
        onAt(130, 42, 100.0f / 127.0f),
        onAt(10 * kBlock + 5, 41, 100.0f / 127.0f),
        onAt(400 * kBlock, 36, 100.0f / 127.0f),
    };
    const RigRender rm = render(mono, events, kSamples, false);
    const RigRender rb = render(multi, events, kSamples, false);

    REQUIRE(rm.L.size() == rb.L.size());
    float maxL = 0.0f;
    float maxR = 0.0f;
    float peak = 0.0f;
    for (std::size_t i = 0; i < rm.L.size(); ++i)
    {
        maxL = std::max(maxL, std::abs(rm.L[i] - rb.L[i]));
        maxR = std::max(maxR, std::abs(rm.R[i] - rb.R[i]));
        peak = std::max(peak, std::max(std::abs(rm.L[i]), std::abs(rm.R[i])));
    }
    CAPTURE(maxL, maxR, peak);
    CHECK(peak > 0.01f); // the comparison is not between two silences
    CHECK(maxL <= 1.0e-6f);
    CHECK(maxR <= 1.0e-6f);

    for (ProcessorRig* rig : {&mono, &multi})
    {
        CHECK(rig->proc->voicePoolForTest().getActiveVoiceCount() == 0);
        for (int slot = 0; slot < Membrum::kMaxVoices; ++slot)
            CHECK(rig->proc->voicePoolForTest().voiceMeta(slot).state == Membrum::VoiceSlotState::Free);
    }
    // T4.1: the coupling receivers are in the same state on both paths.
    CHECK(mono.proc->receiversForTest().isRinging()
          == multi.proc->receiversForTest().isRinging());
}

// =============================================================================
// Fix plan T5.2 (MB-169, MB-170, MB-259): Global Coupling has an audible range,
// and Coupling Delay sets when the sympathetic return starts.
// Default kit, 48 kHz, block 256: tom note 45 (pad 9) struck at velocity 1.0,
// tom note 47 (pad 11) never struck; Global Coupling and Tom Resonance at 1.0,
// every Coupling Amount at its default. The coupling component is the render
// with Global Coupling on minus the same render with it off.
// MB-169 (ruling A, 2026-11-27): pad 11 is tuned to pad 9 (its Size and its
// pitch envelope take pad 9's values), as SC-008 tunes its receiver: an
// unstruck drum answers strongly only where its modes line up with the struck
// drum's spectrum (Fletcher & Rossing, The Physics of Musical Instruments,
// 2nd ed., 1998, section 18.10). The default pair sits a major third apart.
// =============================================================================
namespace {

constexpr double kT52Rate = 48000.0;
constexpr int32 kT52Block = 256;
constexpr int kT52Samples = 48000;  // 1 s

struct TomPairRender
{
    std::vector<float> mid;  // (L + R) / 2, kT52Samples long
    float rxF0 = 0.0f;       // pad 11's lowest receiver mode
    float srcF0 = 0.0f;      // pad 9's lowest receiver mode (its resting f0)
};

/// `tuneToPad9`: pad 11 takes pad 9's Size and pitch envelope. `hitCount`:
/// pad 9's hit count before the strike (it selects the per-hit noise seed;
/// coupling on and off use the same one, so their difference is coupling only).
TomPairRender renderTomPair(double global, double delayNorm, bool tuneToPad9 = false,
                            std::uint32_t hitCount = 0)
{
    CouplingIntegrationFixture fix(kT52Block, kT52Rate);
    Krate::Test::ParameterChanges changes;
    changes.add(Membrum::kGlobalCouplingId, global);
    changes.add(Membrum::kTomResonanceId, 1.0);
    changes.add(Membrum::kCouplingDelayId, delayNorm);
    if (tuneToPad9)
    {
        const Membrum::PadConfig& p9 = fix.processor.voicePoolForTest().padConfig(9);
        const auto id11 = [](int offset) {
            return static_cast<ParamID>(Membrum::padParamId(11, offset));
        };
        changes.add(id11(Membrum::kPadSize), p9.size);
        changes.add(id11(Membrum::kPadTSPitchEnvStart), p9.tsPitchEnvStart);
        changes.add(id11(Membrum::kPadTSPitchEnvEnd), p9.tsPitchEnvEnd);
        changes.add(id11(Membrum::kPadTSPitchEnvTime), p9.tsPitchEnvTime);
    }
    fix.data.inputParameterChanges = &changes;
    fix.processBlock();
    fix.data.inputParameterChanges = nullptr;

    TomPairRender out;
    out.rxF0 = fix.processor.receiversForTest().modeFrequency(11, 0);
    out.srcF0 = fix.processor.receiversForTest().modeFrequency(9, 0);
    out.mid.reserve(static_cast<std::size_t>(kT52Samples + kT52Block));
    fix.processor.voicePoolForTest().setPadHitCountForTest(9, hitCount);
    fix.events.addNoteOn(45, 1.0f);
    while (static_cast<int>(out.mid.size()) < kT52Samples)
    {
        fix.processBlock();
        fix.events.clear();
        for (std::size_t i = 0; i < fix.outL.size(); ++i)
            out.mid.push_back(0.5f * (fix.outL[i] + fix.outR[i]));
    }
    out.mid.resize(static_cast<std::size_t>(kT52Samples));
    return out;
}

/// Energy of `x` in [centre x (1 - halfWidth), centre x (1 + halfWidth)], by
/// Parseval over the exact DFT bins of the whole window: 2 |X_k|^2 / N per bin.
double bandEnergy(const std::vector<float>& x, double centreHz, double halfWidth)
{
    const int n = static_cast<int>(x.size());
    const double binHz = kT52Rate / static_cast<double>(n);
    const auto kLo = static_cast<int>(std::ceil(centreHz * (1.0 - halfWidth) / binHz));
    const auto kHi = static_cast<int>(std::floor(centreHz * (1.0 + halfWidth) / binHz));
    double e = 0.0;
    for (int k = kLo; k <= kHi; ++k)
    {
        const double m = membrum_body_tests::goertzelMag(x.data(), n, kT52Rate,
                                                         static_cast<double>(k) * binHz);
        e += m * m;
    }
    return 2.0 * e / static_cast<double>(n);
}

double totalEnergy(const std::vector<float>& x)
{
    double e = 0.0;
    for (const float s : x)
        e += static_cast<double>(s) * s;
    return e;
}

std::vector<float> couplingComponent(const TomPairRender& on, const TomPairRender& off)
{
    std::vector<float> d(on.mid.size());
    for (std::size_t i = 0; i < d.size(); ++i)
        d[i] = on.mid[i] - off.mid[i];
    return d;
}

/// First sample whose magnitude is above -60 dB relative to the signal's peak.
int onsetSample(const std::vector<float>& x)
{
    float peak = 0.0f;
    for (const float s : x)
        peak = std::max(peak, std::abs(s));
    const float threshold = peak * 1.0e-3f;
    for (std::size_t i = 0; i < x.size(); ++i)
        if (std::abs(x[i]) > threshold)
            return static_cast<int>(i);
    return -1;
}

} // namespace

TEST_CASE("Coupling integration: Global Coupling at 1.0 rings a coupled tom pair audibly (MB-169)",
          "[coupling][MB169]")
{
    // Pad 11 tuned to pad 9 (ruling A). Eight takes, each with its own hit
    // count (per-hit noise seed); the reading is the power mean of the eight
    // band / dry ratios, the spread the range of the per-take readings.
    constexpr int kTakes = 8;
    double ratioSum = 0.0;
    double takeMinDb = 1e300;
    double takeMaxDb = -1e300;
    float rxF0 = 0.0f;
    float srcF0 = 0.0f;
    for (int t = 0; t < kTakes; ++t)
    {
        const auto hits = static_cast<std::uint32_t>(t);
        const TomPairRender on  = renderTomPair(1.0, 0.0, true, hits);
        const TomPairRender off = renderTomPair(0.0, 0.0, true, hits);
        REQUIRE(on.rxF0 > 0.0f);
        rxF0 = on.rxF0;
        srcF0 = on.srcF0;

        const std::vector<float> component = couplingComponent(on, off);
        const double eDry = totalEnergy(off.mid);
        REQUIRE(eDry > 0.0);
        const double ratio = bandEnergy(component, on.rxF0, 0.03) / eDry;
        const double takeDb = 10.0 * std::log10(std::max(ratio, 1e-300));
        UNSCOPED_INFO("take " << t << ": band " << takeDb << " dB, component "
                      << 10.0 * std::log10(std::max(totalEnergy(component) / eDry, 1e-300))
                      << " dB");
        ratioSum += ratio;
        takeMinDb = std::min(takeMinDb, takeDb);
        takeMaxDb = std::max(takeMaxDb, takeDb);
    }
    const double bandDb = 10.0 * std::log10(std::max(ratioSum / kTakes, 1e-300));
    const double spreadDb = takeMaxDb - takeMinDb;
    CAPTURE(rxF0, srcF0, bandDb, takeMinDb, takeMaxDb, spreadDb);
    // The receiver sits on pad 9's resting fundamental (within 1 %).
    CHECK(std::abs(rxF0 - srcF0) <= 0.01f * srcF0);
    // MB-169: the unstruck tom's answer at its lowest mode is at least -30 dB
    // relative to the dry hit's energy over the same 1 s.
    CHECK(bandDb >= -30.0);
}

TEST_CASE("Coupling integration: Coupling Delay sets the onset of the sympathetic return (MB-170, MB-259)",
          "[coupling][MB170]")
{
    const TomPairRender off = renderTomPair(0.0, 0.0);
    const std::vector<float> c0 = couplingComponent(renderTomPair(1.0, 0.0), off);  // 0.5 ms
    const std::vector<float> c1 = couplingComponent(renderTomPair(1.0, 1.0), off);  // 2.0 ms
    const int onset0 = onsetSample(c0);
    const int onset1 = onsetSample(c1);
    REQUIRE(onset0 >= 0);
    REQUIRE(onset1 >= 0);
    const int shift = onset1 - onset0;
    const int expected = static_cast<int>(std::lround(0.0015 * kT52Rate));  // 72
    CAPTURE(onset0, onset1, shift, expected);
    CHECK(std::abs(shift - expected) <= 1);
}

}} // namespace KRATE_UNITY_ID
