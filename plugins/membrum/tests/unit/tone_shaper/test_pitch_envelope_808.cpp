// ==============================================================================
// Pitch Envelope 808 kick test (Phase 7 — T090)
// ==============================================================================
// SC-009 / tone_shaper_contract.md §808 kick test:
//   Configure Pitch Env Start=160 Hz, End=50 Hz, Time=20 ms, Curve=Exp.
//   Trigger Impulse + Membrane at velocity 100.
//   Measure fundamental pitch via short-time FFT over the first 50 ms.
//   At t = 20 ms, the fundamental MUST be within ±10% of 50 Hz.
// 160 / 50 Hz over 20 ms are SC-009's spec values
// (specs/137-membrum-phase2-exciters-bodies/spec.md SC-009), a generic sweep,
// not measured TR-808 values: the 808 bass drum rests near 49.5 Hz after an
// attack jump of more than an octave lasting about 6 ms (Werner, Abel & Smith,
// "A Physically-Informed, Circuit-Bendable, Digital Model of the Roland TR-808
// Bass Drum Circuit", DAFx-14, 2014).
// The sweep is checked on the per-sample process() path and on processBlock at
// 64 and 512 samples, with the start pitch read after noteOn (MB-240).
//
// Also covers:
//   - Disabled envelope returns Size-derived fundamental (contract item 6).
//   - Zero-duration edge case (contract item 7): no NaN, no divide-by-zero.
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/drum_voice.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "dsp/tone_shaper.h"

#include <krate/dsp/core/db_utils.h>

#include <algorithm>
#include <cmath>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;

namespace {

constexpr double kSampleRate = 44100.0;
constexpr double kPi         = 3.14159265358979323846;

// Goertzel-based frequency magnitude at the given target Hz over a window.
double goertzelMagnitude(const float* samples, int numSamples,
                         double sampleRate, double targetHz)
{
    const double omega = 2.0 * kPi * targetHz / sampleRate;
    const double coeff = 2.0 * std::cos(omega);
    double s1 = 0.0;
    double s2 = 0.0;
    for (int i = 0; i < numSamples; ++i)
    {
        const double s = static_cast<double>(samples[i]) + coeff * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    const double real = s1 - s2 * std::cos(omega);
    const double imag = s2 * std::sin(omega);
    return std::sqrt(real * real + imag * imag);
}

// Scan a frequency range and return the peak frequency via Goertzel scan.
double peakFrequencyInWindow(const float* samples, int numSamples,
                             double sampleRate, double fMin, double fMax, int numBins)
{
    double bestHz  = fMin;
    double bestMag = 0.0;
    for (int i = 0; i < numBins; ++i)
    {
        const double t = static_cast<double>(i) / static_cast<double>(numBins - 1);
        const double f = fMin + t * (fMax - fMin);
        const double m = goertzelMagnitude(samples, numSamples, sampleRate, f);
        if (m > bestMag)
        {
            bestMag = m;
            bestHz  = f;
        }
    }
    return bestHz;
}

bool hasNaNOrInf(const std::vector<float>& buf)
{
    // detail::isFinite reads the bits through db_utils.h's barrier; a local memcpy + mask is folded to "finite"
    // under -ffast-math by newer Apple clang.
    for (float s : buf)
    {
        if (!::Krate::DSP::detail::isFinite(s))
            return true;
    }
    return false;
}

} // namespace

TEST_CASE("808Kick: PitchEnv Start=160 End=50 Time=20 ms gives ~50 Hz at t=20 ms (SC-009)",
          "[membrum][tone_shaper][pitch_env][808Kick]")
{
    Membrum::DrumVoice voice;
    voice.prepare(kSampleRate);

    // Default patch params.
    voice.setMaterial(0.5f);
    voice.setSize(0.5f);
    voice.setDecay(0.5f);
    voice.setStrikePosition(0.3f);
    voice.setLevel(0.8f);
    voice.setExciterType(Membrum::ExciterType::Impulse);
    voice.setBodyModel(Membrum::BodyModelType::Membrane);

    // Configure the pitch envelope.
    voice.toneShaper().setPitchEnvStartHz(160.0f);
    voice.toneShaper().setPitchEnvEndHz(50.0f);
    voice.toneShaper().setPitchEnvTimeMs(20.0f);
    voice.toneShaper().setPitchEnvCurve(Membrum::ToneShaperCurve::Exponential);

    voice.noteOn(100.0f / 127.0f);

    // MB-240: the start of the sweep must sound too: the bank's RUNNING mode 0
    // sits at (at least 0.85 x) this note's start the moment noteOn returns.
    // Fix plan T4.43: on a Membrane the envelope's excursion from End follows
    // the strike energy v^2, so a velocity-100 note starts at
    // 50 + (100/127)^2 x 110 = 118.2 Hz (160 Hz at full velocity).
    constexpr float kNoteStartHz = 118.2f;
    const float startHz =
        voice.getBodyBankForTest().getSharedBank().getLiveModeFrequency(0);
    INFO("live mode-0 after noteOn: " << startHz << " Hz (expected >= " << 0.85f * kNoteStartHz << " Hz)");
    CHECK(startHz >= 0.85f * kNoteStartHz);

    // Render 200 ms to get a good post-sweep analysis window, through the
    // per-sample process() path and through processBlock at host block sizes
    // (MB-240: VoicePool renders through processBlock only).
    const int kTotalSamples = static_cast<int>(kSampleRate * 0.200);
    std::vector<float> buf(static_cast<std::size_t>(kTotalSamples), 0.0f);
    auto renderBlocks = [&](int blockSize) {
        for (int pos = 0; pos < kTotalSamples; pos += blockSize)
            voice.processBlock(buf.data() + pos, std::min(blockSize, kTotalSamples - pos));
    };
    SECTION("process() per sample")
    {
        for (int i = 0; i < kTotalSamples; ++i)
            buf[static_cast<std::size_t>(i)] = voice.process();
    }
    SECTION("processBlock, 64-sample blocks")
    {
        renderBlocks(64);
    }
    SECTION("processBlock, 512-sample blocks")
    {
        renderBlocks(512);
    }

    REQUIRE_FALSE(hasNaNOrInf(buf));

    // At t=20 ms the pitch envelope has just finished sweeping from 160 Hz
    // to 50 Hz. Subsequent samples ring at the 50 Hz fundamental. Analyse
    // the post-sweep window (20..100 ms = 80 ms = 3528 samples → ~12.5 Hz
    // DFT bin width, sub-bin accuracy via dense Goertzel scan).
    const int analysisStart = static_cast<int>(kSampleRate * 0.020);
    const int analysisEnd   = static_cast<int>(kSampleRate * 0.100);
    const int analysisLen   = analysisEnd - analysisStart;
    REQUIRE(analysisLen > 0);

    // Scan 30..80 Hz for the peak; this covers 50 Hz ± 60% with room to spare.
    const double measuredHz =
        peakFrequencyInWindow(buf.data() + analysisStart, analysisLen, kSampleRate,
                              30.0, 80.0, 512);

    INFO("Measured fundamental post-sweep (20..100 ms): " << measuredHz
         << " Hz (expected 50 Hz ± 10%)");
    // ±10% of 50 Hz = [45, 55]
    CHECK(measuredHz >= 45.0);
    CHECK(measuredHz <= 55.0);
}

TEST_CASE("808Kick: disabled pitch envelope returns Size-derived fundamental",
          "[membrum][tone_shaper][pitch_env]")
{
    Membrum::ToneShaper ts;
    ts.prepare(kSampleRate);

    ts.setPitchEnvTimeMs(0.0f);
    ts.setPitchEnvStartHz(160.0f);
    ts.setPitchEnvEndHz(50.0f);

    // Size-derived for size=0.5 is 500 * 0.1^0.5 = 158.1138... Hz.
    const float natural = 500.0f * std::pow(0.1f, 0.5f);
    ts.setNaturalFundamentalHz(natural);
    ts.noteOn(1.0f);

    const float hz = ts.processPitchEnvelope();
    CHECK(hz == Approx(natural).epsilon(1e-5f));

    // Should NOT interpolate (repeat call returns same value). Accumulate
    // worst-case deviation in the loop and assert once after.
    float worstDeviation = 0.0f;
    for (int i = 0; i < 500; ++i)
    {
        const float current = ts.processPitchEnvelope();
        worstDeviation = std::max(worstDeviation, std::abs(current - natural));
    }
    CHECK(worstDeviation <= natural * 1e-5f);
}

TEST_CASE("808Kick: zero-duration edge case produces no NaN/Inf",
          "[membrum][tone_shaper][pitch_env][edge]")
{
    Membrum::ToneShaper ts;
    ts.prepare(kSampleRate);

    // Set a tiny non-zero time. Nothing clamps it to 1 ms: 0.001 ms rounds to
    // 0 samples (pitch_segment_envelope.h, msToSamples), so the envelope
    // returns End at once.
    ts.setPitchEnvTimeMs(0.001f);
    ts.setPitchEnvStartHz(160.0f);
    ts.setPitchEnvEndHz(50.0f);
    ts.setPitchEnvCurve(Membrum::ToneShaperCurve::Exponential);

    ts.noteOn(1.0f);

    bool sawInvalid = false;
    float minHz = 1e9f;
    float maxHz = -1e9f;
    for (int i = 0; i < 2000; ++i)
    {
        const float hz = ts.processPitchEnvelope();
        if (!::Krate::DSP::detail::isFinite(hz)) sawInvalid = true;
        if (hz < minHz) minHz = hz;
        if (hz > maxHz) maxHz = hz;
    }
    CHECK_FALSE(sawInvalid);
    CHECK(minHz >= 30.0f);
    CHECK(maxHz <= 200.0f);
}

}} // namespace KRATE_UNITY_ID
