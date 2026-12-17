// ==============================================================================
// Dead-parameter regression tests (correctness-audit findings 3, 4, 5)
// ==============================================================================
// FM Ratio (kExciterFMRatioId), Feedback Amount (kExciterFeedbackAmountId), and
// Friction Pressure (kExciterFrictionPressureId) were registered, dispatched,
// stored into PadConfig, and persisted -- but applyPadConfigToSlot() never
// forwarded them to any voice, so they had ZERO audio effect.
//
// Each test renders the SAME pad/exciter/body twice through the full
// VoicePool -> DrumVoice -> ExciterBank -> exciter path, changing ONLY the
// parameter under test, and asserts the rendered audio differs. These tests
// FAIL on the pre-fix code (identical output) and PASS once the parameter is
// plumbed through applyPadConfigToSlot.
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "voice_pool/voice_pool.h"
#include "dsp/pad_config.h"
#include "plugin_ids.h"

#include "audio_features.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;

namespace {

// Render `numSamples` of a single note (MIDI 36 = pad 0) into a mono buffer,
// applying one secondary-exciter parameter value. A fresh pool guarantees
// deterministic per-voice RNG seeds, so the ONLY difference between two
// renders is the parameter value. hit >= 0 selects that per-hit noise
// realisation (VoicePool::setPadHitCountForTest); -1 keeps the fresh pool's.
std::vector<float> renderPad0(ExciterType exciter,
                              int          padOffset,
                              float        paramValue,
                              float        velocity,
                              int          numSamples,
                              int          hit = -1)
{
    constexpr double kSR        = 44100.0;
    constexpr int    kBlockSize = 256;

    VoicePool pool;
    pool.prepare(kSR, kBlockSize);
    pool.setPadConfigSelector(0, kPadExciterType, static_cast<int>(exciter));
    pool.setPadConfigField(0, padOffset, paramValue);
    if (hit >= 0)
        pool.setPadHitCountForTest(0, static_cast<std::uint32_t>(hit));
    pool.noteOn(36, velocity);

    std::vector<float> mono;
    mono.reserve(static_cast<std::size_t>(numSamples));
    std::vector<float> outL(static_cast<std::size_t>(kBlockSize), 0.0f);
    std::vector<float> outR(static_cast<std::size_t>(kBlockSize), 0.0f);

    int rendered = 0;
    while (rendered < numSamples)
    {
        const int n = std::min(kBlockSize, numSamples - rendered);
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        pool.processBlock(outL.data(), outR.data(), n);
        for (int i = 0; i < n; ++i)
            mono.push_back(outL[static_cast<std::size_t>(i)]);
        rendered += n;
    }
    return mono;
}

float peakAbs(const std::vector<float>& b)
{
    float p = 0.0f;
    for (float s : b) p = std::max(p, std::fabs(s));
    return p;
}

// Mean absolute difference between two equal-length buffers.
float meanAbsDiff(const std::vector<float>& a, const std::vector<float>& b)
{
    REQUIRE(a.size() == b.size());
    double acc = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
        acc += std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
    return static_cast<float>(acc / static_cast<double>(a.size()));
}

// MB-023: the voice-level reading of one parameter at one velocity. Renders
// 1 s of pad 0 at the parameter's 0 and 1 for each of kHits per-hit noise
// realisations (VoicePool::setPadHitCountForTest), and reports the change of
// the mean rmsDbfs (dB) and of the mean centroid (fraction of the value at 0),
// plus each term's spread: the range of the per-hit changes.
struct AudibilityReading
{
    double rmsDeltaDb      = 0.0;
    double centroidChange  = 0.0;
    double rmsSpreadDb     = 0.0;
    double centroidSpread  = 0.0;
};

AudibilityReading readAudibility(ExciterType exciter, int padOffset, float velocity)
{
    constexpr int    kN    = 44100; // 1 s at 44.1 kHz
    constexpr int    kHits = 8;
    AudibilityReading r;
    double rmsLo = 0.0, rmsHi = 0.0, cLo = 0.0, cHi = 0.0;
    double dRmsMin = 1e9, dRmsMax = -1e9, dCMin = 1e9, dCMax = -1e9;
    for (int h = 0; h < kHits; ++h)
    {
        const auto lo = Krate::Test::extractAudioFeatures(
            renderPad0(exciter, padOffset, 0.0f, velocity, kN, h), 44100.0);
        const auto hi = Krate::Test::extractAudioFeatures(
            renderPad0(exciter, padOffset, 1.0f, velocity, kN, h), 44100.0);
        rmsLo += lo.rmsDbfs;
        rmsHi += hi.rmsDbfs;
        cLo += lo.centroidHz;
        cHi += hi.centroidHz;
        const double dRms = hi.rmsDbfs - lo.rmsDbfs;
        const double dC   = lo.centroidHz > 0.0 ? (hi.centroidHz - lo.centroidHz) / lo.centroidHz : 0.0;
        dRmsMin = std::min(dRmsMin, dRms);
        dRmsMax = std::max(dRmsMax, dRms);
        dCMin   = std::min(dCMin, dC);
        dCMax   = std::max(dCMax, dC);
    }
    rmsLo /= kHits;
    rmsHi /= kHits;
    cLo /= kHits;
    cHi /= kHits;
    r.rmsDeltaDb     = rmsHi - rmsLo;
    r.centroidChange = cLo > 0.0 ? (cHi - cLo) / cLo : 0.0;
    r.rmsSpreadDb    = dRmsMax - dRmsMin;
    r.centroidSpread = dCMax - dCMin;
    return r;
}

// MB-023 criterion: the parameter's 0 -> 1 move changes the level by more
// than 1.5 dB OR the centroid by more than 10 %.
bool audible(const AudibilityReading& r)
{
    return std::fabs(r.rmsDeltaDb) > 1.5 || std::fabs(r.centroidChange) > 0.10;
}

} // namespace

TEST_CASE("Dead-param: FM Ratio changes FMImpulse output (audit finding 3)",
          "[membrum][voice_pool][dead_param][fmratio]")
{
    constexpr int kN = 2048;
    // norm 0.0 -> ratio 1.0 ; norm 1.0 -> ratio 4.0 (plugin_ids.h: 1.0..4.0).
    const auto lo = renderPad0(ExciterType::FMImpulse, kPadFMRatio, 0.0f, 0.9f, kN);
    const auto hi = renderPad0(ExciterType::FMImpulse, kPadFMRatio, 1.0f, 0.9f, kN);

    REQUIRE(peakAbs(lo) > 1e-4f);
    REQUIRE(peakAbs(hi) > 1e-4f);
    // Different modulator ratios produce audibly different inharmonic spectra.
    CHECK(meanAbsDiff(lo, hi) > 1e-4f);
}

TEST_CASE("Dead-param: Feedback Amount changes Feedback exciter output (audit finding 4)",
          "[membrum][voice_pool][dead_param][feedback]")
{
    constexpr int kN = 2048;
    // Moderate velocity so the drive floor (amount=1) clearly exceeds the
    // velocity-only baseline (amount=0).
    const auto lo = renderPad0(ExciterType::Feedback, kPadFeedbackAmount, 0.0f, 0.3f, kN);
    const auto hi = renderPad0(ExciterType::Feedback, kPadFeedbackAmount, 1.0f, 0.3f, kN);

    REQUIRE(peakAbs(lo) > 1e-4f);
    REQUIRE(peakAbs(hi) > 1e-4f);
    CHECK(meanAbsDiff(lo, hi) > 1e-4f);
}

TEST_CASE("Dead-param: Friction Pressure changes Friction exciter output (audit finding 5)",
          "[membrum][voice_pool][dead_param][friction]")
{
    constexpr int kN = 2048;
    const auto lo = renderPad0(ExciterType::Friction, kPadFrictionPressure, 0.0f, 0.6f, kN);
    const auto hi = renderPad0(ExciterType::Friction, kPadFrictionPressure, 1.0f, 0.6f, kN);

    REQUIRE(peakAbs(lo) > 1e-4f);
    REQUIRE(peakAbs(hi) > 1e-4f);
    CHECK(meanAbsDiff(lo, hi) > 1e-4f);
}

// MB-023: the old cases above accept a 1e-4 mean difference. These read the
// parameter at the voice output the way a listener does: Amount 0 vs 1 must
// move the 1 s level by more than 1.5 dB or the centroid by more than 10 %,
// at every velocity (mean of 8 per-hit noise realisations).
TEST_CASE("Dead-param: Feedback Amount is audible at the voice output at every velocity (MB-023)",
          "[membrum][voice_pool][dead_param][feedback][MB023]")
{
    for (const float v : {0.3f, 0.6f, 1.0f})
    {
        const auto r = readAudibility(ExciterType::Feedback, kPadFeedbackAmount, v);
        INFO("velocity " << v << ": rms change " << r.rmsDeltaDb << " dB (spread "
             << r.rmsSpreadDb << "), centroid change " << r.centroidChange * 100.0
             << " % (spread " << r.centroidSpread * 100.0 << ")");
        CHECK(audible(r));
    }
}

TEST_CASE("Dead-param: Friction Pressure is audible at the voice output at every velocity (MB-023)",
          "[membrum][voice_pool][dead_param][friction][MB023]")
{
    for (const float v : {0.3f, 0.6f, 1.0f})
    {
        const auto r = readAudibility(ExciterType::Friction, kPadFrictionPressure, v);
        INFO("velocity " << v << ": rms change " << r.rmsDeltaDb << " dB (spread "
             << r.rmsSpreadDb << "), centroid change " << r.centroidChange * 100.0
             << " % (spread " << r.centroidSpread * 100.0 << ")");
        CHECK(audible(r));
    }
}

TEST_CASE("Dead-param: FM Ratio amount=0 default preserves the 1.4 bell ratio",
          "[membrum][voice_pool][dead_param][fmratio][default]")
{
    // The per-pad PadConfig default for fmRatio must map to the documented
    // 1.4 Chowning-bell ratio (norm (1.4-1.0)/3.0 = 0.133333), matching the
    // global proxy default -- so plumbing the parameter does not silently
    // change the default FM voice timbre.
    PadConfig cfg{};
    CHECK(cfg.fmRatio == Catch::Approx(0.133333f).margin(1e-5f));
}

}} // namespace KRATE_UNITY_ID
