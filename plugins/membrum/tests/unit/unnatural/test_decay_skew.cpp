// ==============================================================================
// Decay Skew tests -- Phase 8, T103
// ==============================================================================
// Covers unnatural_zone_contract.md "Decay Skew" section and FR-051.
//
// US6-2 (unnatural_zone_contract.md:165): at decaySkew = -1 the T60 of mode 7
// exceeds the T60 of mode 0. Decay Skew scales each mode's decay RATE by
// (f_k / f_0)^(2 * decaySkew) (fix plan T4.8, MB-236; membrane_mapper.h
// kDecaySkewRateExponent), so the case "skew -1 inverts per-mode T60" reads the
// T60 of each mode straight from the bank's radius targets. The late-window
// Goertzel case below checks the audible consequence: at decaySkew = -1 the
// mode 7 / fundamental ratio in 100..400 ms is larger than at decaySkew = 0.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "dsp/drum_voice.h"
#include "dsp/bodies/membrane_mapper.h"

#include <allocation_detector.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSampleRate = 44100.0;
constexpr int    kLengthSamples = static_cast<int>(0.5 * 44100); // 500 ms

// Goertzel single-bin magnitude over [start, start+len).
double goertzelMag(const float* samples, int start, int len,
                   double sampleRate, double targetHz)
{
    const double omega = 2.0 * 3.14159265358979323846 * targetHz / sampleRate;
    const double coeff = 2.0 * std::cos(omega);
    double q0 = 0.0, q1 = 0.0, q2 = 0.0;
    for (int i = 0; i < len; ++i)
    {
        q0 = coeff * q1 - q2 + static_cast<double>(samples[start + i]);
        q2 = q1;
        q1 = q0;
    }
    const double mag2 = q1 * q1 + q2 * q2 - q1 * q2 * coeff;
    return std::sqrt(std::max(0.0, mag2));
}

// mode7Hz, when given, receives the bank's live mode-7 frequency after the render.
std::vector<float> renderWithSkew(float decaySkew, double* mode7Hz = nullptr)
{
    Membrum::DrumVoice voice;
    voice.prepare(kSampleRate);
    voice.setMaterial(0.5f);
    voice.setSize(0.5f);
    voice.setDecay(0.8f);   // long decay so late-window magnitudes are measurable
    voice.setStrikePosition(0.3f);
    voice.setLevel(0.8f);
    voice.setExciterType(Membrum::ExciterType::Impulse);
    voice.setBodyModel(Membrum::BodyModelType::Membrane);
    voice.unnaturalZone().setModeStretch(1.0f);
    voice.unnaturalZone().setDecaySkew(decaySkew);

    voice.noteOn(0.8f);

    std::vector<float> out(static_cast<std::size_t>(kLengthSamples), 0.0f);
    for (int i = 0; i < kLengthSamples; ++i)
        out[static_cast<std::size_t>(i)] = voice.process();
    if (mode7Hz != nullptr)
        *mode7Hz = static_cast<double>(
            voice.getBodyBankForTest().getSharedBank().getModeFrequency(7));
    return out;
}

float rmsDb(const std::vector<float>& a, const std::vector<float>& b)
{
    REQUIRE(a.size() == b.size());
    double sumSq = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const double d = static_cast<double>(a[i]) - static_cast<double>(b[i]);
        sumSq += d * d;
    }
    const double rms = std::sqrt(sumSq / static_cast<double>(a.size()));
    return (rms < 1e-12) ? -240.0f : static_cast<float>(20.0 * std::log10(rms));
}

} // namespace

// ==============================================================================
// T103(a) -- decaySkew = -1.0 biases the energy ratio toward higher modes.
// ==============================================================================

TEST_CASE("UnnaturalZone Decay Skew -- inversion shifts energy toward high modes",
          "[UnnaturalZone][DecaySkew]")
{
    // Reference frequencies: material=0.5 size=0.5 => f0 = 500 * 0.1^0.5.
    const float size = 0.5f;
    const float f0 = 500.0f * std::pow(0.1f, size);
    const double fundamentalHz =
        static_cast<double>(f0) * Membrum::kMembraneRatios[0];

    // Mode 7 is read at the bank's live mode-7 frequency (ruling 2026-11-25,
    // T4.12): Mode Stretch 1.0 moves it off f0 * kMembraneRatios[7].
    double natMode7Hz = 0.0;
    double invMode7Hz = 0.0;
    const auto natural = renderWithSkew(0.0f, &natMode7Hz);
    const auto inverted = renderWithSkew(-1.0f, &invMode7Hz);
    INFO("live mode-7 frequency: natural " << natMode7Hz << " Hz, inverted "
                                           << invMode7Hz << " Hz");
    REQUIRE(natMode7Hz > 0.0);
    REQUIRE(invMode7Hz > 0.0);

    const int winStart = static_cast<int>(0.1 * kSampleRate);
    const int winLen   = static_cast<int>(0.3 * kSampleRate);

    const double natF  = goertzelMag(natural.data(), winStart, winLen,
                                     kSampleRate, fundamentalHz);
    const double natH  = goertzelMag(natural.data(), winStart, winLen,
                                     kSampleRate, natMode7Hz);
    const double invF  = goertzelMag(inverted.data(), winStart, winLen,
                                     kSampleRate, fundamentalHz);
    const double invH  = goertzelMag(inverted.data(), winStart, winLen,
                                     kSampleRate, invMode7Hz);

    const double natRatio = (natF > 1e-9) ? natH / natF : 0.0;
    const double invRatio = (invF > 1e-9) ? invH / invF : 0.0;

    INFO("natural  -> fund=" << natF << " mode7=" << natH
                             << " ratio=" << natRatio);
    INFO("inverted -> fund=" << invF << " mode7=" << invH
                             << " ratio=" << invRatio);

    // With decaySkew=-1, the mode7/fundamental ratio must be strictly larger
    // than with decaySkew=0 (scalar-bias approximation's best achievable
    // inversion, research.md §9).
    CHECK(invRatio > natRatio);
}

// ==============================================================================
// US6-2 -- decaySkew = -1 inverts the per-mode T60 order (fix plan T4.8,
//          MB-236): T60(mode 7) > T60(mode 0), read from the bank's radii.
// ==============================================================================

namespace {

/// T60(mode 7) / T60(mode 0) of the contract patch at `decaySkew`, from the
/// bank's radius targets after noteOn: T60_k = ln(1000) / (-ln(R_k) * fs).
double t60Ratio7Over0(float decaySkew)
{
    Membrum::DrumVoice voice;
    voice.prepare(kSampleRate);
    voice.setMaterial(0.5f);
    voice.setSize(0.5f);
    voice.setDecay(0.8f);
    voice.setStrikePosition(0.3f);
    voice.setLevel(0.8f);
    voice.setExciterType(Membrum::ExciterType::Impulse);
    voice.setBodyModel(Membrum::BodyModelType::Membrane);
    voice.unnaturalZone().setModeStretch(1.0f);
    voice.unnaturalZone().setDecaySkew(decaySkew);
    voice.noteOn(0.8f);

    const float* radii = voice.getBodyBankForTest().getSharedBank().getRadiusTargets();
    const double r0 = static_cast<double>(radii[0]);
    const double r7 = static_cast<double>(radii[7]);
    REQUIRE(r0 > 0.0);
    REQUIRE(r0 < 1.0);
    REQUIRE(r7 > 0.0);
    REQUIRE(r7 < 1.0);
    const double t60_0 = 6.9078 / (-std::log(r0) * kSampleRate);
    const double t60_7 = 6.9078 / (-std::log(r7) * kSampleRate);
    INFO("skew " << decaySkew << ": T60 mode 0 " << t60_0 << " s, mode 7 " << t60_7 << " s");
    return t60_7 / t60_0;
}

} // namespace

TEST_CASE("UnnaturalZone Decay Skew -- skew -1 inverts per-mode T60 (US6-2)",
          "[UnnaturalZone][DecaySkew]")
{
    const double qNeg  = t60Ratio7Over0(-1.0f);
    const double qZero = t60Ratio7Over0(0.0f);
    const double qPos  = t60Ratio7Over0(1.0f);
    INFO("q(-1) = " << qNeg << ", q(0) = " << qZero << ", q(+1) = " << qPos);

    CHECK(qNeg > 1.0);    // the contract: t60(mode7) > t60(mode0)
    CHECK(qZero < 1.0);   // the natural law: high modes die first
    CHECK(qNeg > qZero);
    CHECK(qPos < qZero);
}

// ==============================================================================
// T103(b) -- decaySkew == 0.0 must produce bit-identical DrumVoice output
//            compared to the "Unnatural Zone disabled" path (FR-055).
// ==============================================================================

TEST_CASE("UnnaturalZone Decay Skew -- decaySkew==0 matches defaults-off path",
          "[UnnaturalZone][DecaySkew][DefaultsOff]")
{
    const auto withZeroSkew = renderWithSkew(0.0f);

    Membrum::DrumVoice voice;
    voice.prepare(kSampleRate);
    voice.setMaterial(0.5f);
    voice.setSize(0.5f);
    voice.setDecay(0.8f);
    voice.setStrikePosition(0.3f);
    voice.setLevel(0.8f);
    voice.setExciterType(Membrum::ExciterType::Impulse);
    voice.setBodyModel(Membrum::BodyModelType::Membrane);
    voice.noteOn(0.8f);

    std::vector<float> baseline(static_cast<std::size_t>(kLengthSamples), 0.0f);
    for (int i = 0; i < kLengthSamples; ++i)
        baseline[static_cast<std::size_t>(i)] = voice.process();

    const float db = rmsDb(baseline, withZeroSkew);
    INFO("RMS difference (zero-skew vs untouched) = " << db << " dBFS");
    CHECK(db <= -120.0f);
}

// ==============================================================================
// T103(c) -- Allocation detector: zero heap activity for decaySkew path.
// ==============================================================================

TEST_CASE("UnnaturalZone Decay Skew -- zero heap allocations on audio thread",
          "[UnnaturalZone][DecaySkew][allocation]")
{
    Membrum::DrumVoice voice;
    voice.prepare(kSampleRate);
    voice.setMaterial(0.5f);
    voice.setSize(0.5f);
    voice.setDecay(0.5f);
    voice.setStrikePosition(0.3f);
    voice.setLevel(0.8f);
    voice.setExciterType(Membrum::ExciterType::Impulse);
    voice.setBodyModel(Membrum::BodyModelType::Membrane);

    voice.noteOn(0.8f);
    std::array<float, 64> drain{};
    for (int i = 0; i < 8; ++i)
        voice.processBlock(drain.data(), 64);
    voice.noteOff();

    {
        ::TestHelpers::AllocationScope scope;
        voice.unnaturalZone().setDecaySkew(-1.0f);
        voice.noteOn(0.8f);
        std::array<float, 512> block{};
        voice.processBlock(block.data(), 512);
        voice.noteOff();
        const size_t count = scope.getAllocationCount();
        INFO("Decay Skew path alloc count = " << count);
        CHECK(count == 0u);
    }
}

}} // namespace KRATE_UNITY_ID
