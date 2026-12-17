// ==============================================================================
// Decay Skew per-mode decay -- all modal bodies (fix plan T4.8, MB-236)
// ==============================================================================
// Decay Skew tilts the per-mode DECAY, not the amplitudes: every modal mapper
// sets a per-mode decay-rate scale s_k = clamp((f_k / f_0)^(2 * decaySkew),
// 1/8, 8) (membrane_mapper.h kDecaySkewRateExponent, kDecaySkewMaxModeTilt),
// which the bank multiplies onto the whole decay rate of mode k. The T60 of
// mode k is therefore multiplied by m_k = 1 / s_k: at decaySkew = -1 the high
// modes ring longer than the low ones, at +1 they die faster.
//
// These tests assert that at the mapper level (deterministic, no audio), at
// the bars and the lo / hi mode indices of the amplitude-tilt cases they
// replace (audit M-5): the hi / lo T60-multiplier ratio is above 2 at
// decaySkew = -1 and below 0.6 at +1, and the amplitudes no longer move with
// the skew. decaySkew == 0 sets no scale at all (FR-055 default-off guarantee).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "dsp/bodies/bell_mapper.h"
#include "dsp/bodies/bell_modes.h"
#include "dsp/bodies/noise_body_mapper.h"
#include "dsp/bodies/plate_mapper.h"
#include "dsp/bodies/plate_modes.h"
#include "dsp/bodies/shell_mapper.h"
#include "dsp/bodies/shell_modes.h"
#include "dsp/voice_common_params.h"

#include <cmath>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;

namespace {

Membrum::VoiceCommonParams makeParams(float decaySkew)
{
    Membrum::VoiceCommonParams p{};
    p.material    = 0.5f;
    p.size        = 0.5f;
    p.decay       = 0.5f;
    p.strikePos   = 0.3f;
    p.level       = 0.8f;
    p.modeStretch = 1.0f;
    p.decaySkew   = decaySkew;
    return p;
}

/// T60 multiplier of mode k: 1 / decayRateScale[k] (1 without a scale).
double t60Multiplier(const Membrum::Bodies::MapperResult& r, int k)
{
    if (!r.hasDecayRateScale)
        return 1.0;
    return 1.0 / static_cast<double>(r.decayRateScale[k]);
}

/// hi-mode / lo-mode T60-multiplier ratio of a MapperResult.
double hiLoMultiplierRatio(const Membrum::Bodies::MapperResult& r, int loIdx, int hiIdx)
{
    return t60Multiplier(r, hiIdx) / t60Multiplier(r, loIdx);
}

/// The skew moves no amplitude: the arrays at -1, 0 and +1 are identical.
void checkAmplitudesUntilted(const Membrum::Bodies::MapperResult& rNeg,
                             const Membrum::Bodies::MapperResult& rZero,
                             const Membrum::Bodies::MapperResult& rPos)
{
    REQUIRE(rNeg.numPartials == rZero.numPartials);
    REQUIRE(rPos.numPartials == rZero.numPartials);
    for (int k = 0; k < rZero.numPartials; ++k)
    {
        INFO("mode " << k);
        CHECK(rNeg.amplitudes[k] == rZero.amplitudes[k]);
        CHECK(rPos.amplitudes[k] == rZero.amplitudes[k]);
    }
}

} // namespace

// ------------------------------------------------------------------------------
// Plate: kPlateRatios[0] = 1.0, kPlateRatios[8] = 5.2701 -> (5.27)^2 = 27.8,
// clamped to the 8x bound.
// ------------------------------------------------------------------------------
TEST_CASE("DecaySkew per-mode decay -- Plate", "[UnnaturalZone][DecaySkew][Plate]")
{
    using Membrum::Bodies::PlateMapper;
    constexpr int kLo = 0, kHi = 8;

    const auto rZero = PlateMapper::map(makeParams(0.0f), 0.0f);
    const auto rNeg  = PlateMapper::map(makeParams(-1.0f), 0.0f);
    const auto rPos  = PlateMapper::map(makeParams(1.0f), 0.0f);

    INFO("hi/lo T60 multiplier: skew-1=" << hiLoMultiplierRatio(rNeg, kLo, kHi)
         << " skew+1=" << hiLoMultiplierRatio(rPos, kLo, kHi));

    // Negative skew lengthens the high modes; positive shortens them.
    CHECK(hiLoMultiplierRatio(rNeg, kLo, kHi) > 2.0);
    CHECK(hiLoMultiplierRatio(rPos, kLo, kHi) < 0.6);
    checkAmplitudesUntilted(rNeg, rZero, rPos);
}

// ------------------------------------------------------------------------------
// Shell: kShellRatios[0] = 1.0, kShellRatios[7] = 31.87 -> very strong skew.
// ------------------------------------------------------------------------------
TEST_CASE("DecaySkew per-mode decay -- Shell", "[UnnaturalZone][DecaySkew][Shell]")
{
    using Membrum::Bodies::ShellMapper;
    constexpr int kLo = 0, kHi = 7;

    const auto rZero = ShellMapper::map(makeParams(0.0f), 0.0f);
    const auto rNeg  = ShellMapper::map(makeParams(-1.0f), 0.0f);
    const auto rPos  = ShellMapper::map(makeParams(1.0f), 0.0f);

    INFO("hi/lo T60 multiplier: skew-1=" << hiLoMultiplierRatio(rNeg, kLo, kHi)
         << " skew+1=" << hiLoMultiplierRatio(rPos, kLo, kHi));

    CHECK(hiLoMultiplierRatio(rNeg, kLo, kHi) > 2.0);
    CHECK(hiLoMultiplierRatio(rPos, kLo, kHi) < 0.6);

    // Bound check (kDecaySkewMaxModeTilt): shell's ratio[7] = 31.87 would,
    // without the clamp, stretch the high mode's T60 about 1000x. The clamp
    // caps the per-mode decay-rate multiplier at 8x.
    CHECK(hiLoMultiplierRatio(rNeg, kLo, kHi) < 9.0);
    checkAmplitudesUntilted(rNeg, rZero, rPos);
}

// ------------------------------------------------------------------------------
// Bell: kBellRatios[0] = 0.25 (hum, the body's lowest mode), kBellRatios[15]
// = 12.0: the skew pivots on the hum.
// ------------------------------------------------------------------------------
TEST_CASE("DecaySkew per-mode decay -- Bell", "[UnnaturalZone][DecaySkew][Bell]")
{
    using Membrum::Bodies::BellMapper;
    constexpr int kLo = 0, kHi = 15;

    const auto rZero = BellMapper::map(makeParams(0.0f), 0.0f);
    const auto rNeg  = BellMapper::map(makeParams(-1.0f), 0.0f);
    const auto rPos  = BellMapper::map(makeParams(1.0f), 0.0f);

    INFO("hi/lo T60 multiplier: skew-1=" << hiLoMultiplierRatio(rNeg, kLo, kHi)
         << " skew+1=" << hiLoMultiplierRatio(rPos, kLo, kHi));

    CHECK(hiLoMultiplierRatio(rNeg, kLo, kHi) > 2.0);
    CHECK(hiLoMultiplierRatio(rPos, kLo, kHi) < 0.6);
    checkAmplitudesUntilted(rNeg, rZero, rPos);
}

// ------------------------------------------------------------------------------
// NoiseBody: shares the plate ratio table on its modal layer.
// ------------------------------------------------------------------------------
TEST_CASE("DecaySkew per-mode decay -- NoiseBody",
          "[UnnaturalZone][DecaySkew][NoiseBody]")
{
    using Membrum::Bodies::NoiseBodyMapper;
    constexpr int kLo = 0, kHi = 8;

    const auto rZero = NoiseBodyMapper::map(makeParams(0.0f), 0.0f);
    const auto rNeg  = NoiseBodyMapper::map(makeParams(-1.0f), 0.0f);
    const auto rPos  = NoiseBodyMapper::map(makeParams(1.0f), 0.0f);

    INFO("hi/lo T60 multiplier: skew-1=" << hiLoMultiplierRatio(rNeg.modal, kLo, kHi)
         << " skew+1=" << hiLoMultiplierRatio(rPos.modal, kLo, kHi));

    CHECK(hiLoMultiplierRatio(rNeg.modal, kLo, kHi) > 2.0);
    CHECK(hiLoMultiplierRatio(rPos.modal, kLo, kHi) < 0.6);
    checkAmplitudesUntilted(rNeg.modal, rZero.modal, rPos.modal);
}

// ------------------------------------------------------------------------------
// Default-off guarantee: decaySkew == 0 sets no decay-rate scale (the bank gets
// the plain law) and leaves amplitudes untilted. A nonzero skew must actually
// set a scale that moves at least one mode, proving the skew = 0 path is a
// real (not vacuous) bypass.
// ------------------------------------------------------------------------------
TEST_CASE("DecaySkew per-mode tilt -- decaySkew==0 leaves amplitudes untilted",
          "[UnnaturalZone][DecaySkew][DefaultsOff]")
{
    using Membrum::Bodies::PlateMapper;
    const auto a = PlateMapper::map(makeParams(0.0f), 0.0f);
    const auto b = PlateMapper::map(makeParams(0.0f), 0.0f);
    for (int k = 0; k < PlateMapper::kModeCount; ++k)
        CHECK(a.amplitudes[k] == Approx(b.amplitudes[k]).margin(1e-9f));
    CHECK_FALSE(a.hasDecayRateScale);
    CHECK(a.decayRateScaleOrNull() == nullptr);

    const auto skewed = PlateMapper::map(makeParams(-1.0f), 0.0f);
    REQUIRE(skewed.hasDecayRateScale);
    bool moved = false;
    for (int k = 0; k < PlateMapper::kModeCount; ++k)
        if (std::abs(skewed.decayRateScale[k] - 1.0f) > 1e-4f) { moved = true; break; }
    CHECK(moved);
}

}} // namespace KRATE_UNITY_ID
