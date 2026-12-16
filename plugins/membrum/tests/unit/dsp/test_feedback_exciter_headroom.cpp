// T1.16 (MB-017): the Feedback exciter must run its modal bank below the
// soft-clip rail, like every other exciter, and Feedback Amount must set the
// sustain.
//
// Before the fix a Feedback voice skipped the strike normalisation: the bank
// ran at unity output gain into a 0.707 soft clip, the raw modal sum sat far
// above it, and the voice output was a square pinned at 0.707 x velocity
// (crest 0 dB) whatever the body or the Feedback Amount.

#include <catch2/catch_test_macros.hpp>

#include "voice_pool/voice_pool.h"
#include "dsp/pad_config.h"

#include <signal_metrics.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;

namespace {

constexpr double kSR    = 48000.0;
constexpr int    kBlock = 64;

// Pad 0 as an isolated modal body driven by the given exciter, every other
// layer / character stage OFF (the configureBodyOnly idea of
// test_body_headroom_budget.cpp, with the exciter as a parameter).
void configureBodyOnly(VoicePool& pool, ExciterType exciter, BodyModelType body,
                       float feedbackAmount)
{
    pool.setPadConfigSelector(0, kPadExciterType, static_cast<int>(exciter));
    pool.setPadConfigSelector(0, kPadBodyModel,   static_cast<int>(body));
    pool.setPadConfigField(0, kPadMaterial,        0.30f);
    pool.setPadConfigField(0, kPadSize,            0.80f);
    pool.setPadConfigField(0, kPadDecay,           0.85f);
    pool.setPadConfigField(0, kPadStrikePosition,  0.30f);
    pool.setPadConfigField(0, kPadLevel,           1.0f);
    pool.setPadConfigField(0, kPadFeedbackAmount,  feedbackAmount);
    pool.setPadConfigField(0, kPadNoiseLayerMix,    0.0f);
    pool.setPadConfigField(0, kPadClickLayerMix,    0.0f);
    pool.setPadConfigField(0, kPadSecondaryEnabled, 0.0f);
    pool.setPadConfigField(0, kPadCouplingStrength, 0.0f);
    pool.setPadConfigField(0, kPadCouplingAmount,   0.0f);
    pool.setPadConfigField(0, kPadNonlinearCoupling,0.0f);
    pool.setPadConfigField(0, kPadModeInjectAmount, 0.0f);
    pool.setPadConfigField(0, kPadTSDriveAmount,    0.0f);
    pool.setPadConfigField(0, kPadTSFoldAmount,     0.0f);
    pool.setPadConfigField(0, kPadTSPitchEnvTime,   0.0f);
    pool.setPadConfigField(0, kPadTensionModAmt,    0.0f);
    pool.setPadConfigField(0, kPadMorphEnabled,     0.0f);
    pool.setPadConfigField(0, kPadEnabled,          1.0f);
}

struct Render
{
    std::vector<float> out;
    // Active voice count after each block (index = block number).
    std::vector<int> activeAfterBlock;
};

// One hit on pad 0 (no note-off), `seconds` long. `hit` is the pad's hit
// number: since T2.23 (MB-025) each hit plays its own strike noise.
Render renderHit(BodyModelType body, float velocity, float feedbackAmount, double seconds,
                 ExciterType exciter = ExciterType::Feedback, std::uint32_t hit = 0)
{
    VoicePool pool;
    pool.prepare(kSR, kBlock);
    pool.setMaxPolyphony(1);
    configureBodyOnly(pool, exciter, body, feedbackAmount);
    pool.setPadHitCountForTest(0, hit);
    pool.noteOn(36, velocity);

    const int total = static_cast<int>(seconds * kSR);
    Render r;
    r.out.assign(static_cast<std::size_t>(total), 0.0f);
    std::vector<float> outL(kBlock), outR(kBlock);
    for (int s = 0; s < total; s += kBlock) {
        pool.processBlock(outL.data(), outR.data(), kBlock);
        const int n = std::min(kBlock, total - s);
        std::copy_n(outL.begin(), n, r.out.begin() + s);
        r.activeAfterBlock.push_back(pool.getActiveVoiceCount());
    }
    return r;
}

float peakOf(const std::vector<float>& x)
{
    float p = 0.0f;
    for (float v : x) p = std::max(p, std::abs(v));
    return p;
}

float rmsOver(const std::vector<float>& x, double t0, double t1)
{
    const auto a = static_cast<std::size_t>(t0 * kSR);
    const auto b = std::min(x.size(), static_cast<std::size_t>(t1 * kSR));
    double acc = 0.0;
    for (std::size_t i = a; i < b; ++i) acc += static_cast<double>(x[i]) * x[i];
    return static_cast<float>(std::sqrt(acc / static_cast<double>(b - a)));
}

// Time (s) at which the 50 ms RMS envelope (5 ms hop) first falls 40 dB below
// its maximum, after that maximum. Returns the render length when it never does.
double fall40dbTime(const std::vector<float>& x)
{
    const auto win = static_cast<std::size_t>(0.050 * kSR);
    const auto hop = static_cast<std::size_t>(0.005 * kSR);
    std::vector<float> env;
    for (std::size_t s = 0; s + win <= x.size(); s += hop) {
        double acc = 0.0;
        for (std::size_t i = s; i < s + win; ++i) acc += static_cast<double>(x[i]) * x[i];
        env.push_back(static_cast<float>(std::sqrt(acc / static_cast<double>(win))));
    }
    const auto maxIt = std::max_element(env.begin(), env.end());
    const float floorLevel = *maxIt * 0.01f;  // -40 dB
    for (auto it = maxIt; it != env.end(); ++it)
        if (*it <= floorLevel)
            return static_cast<double>(std::distance(env.begin(), it)) * 0.005;
    return static_cast<double>(x.size()) / kSR;
}

// Time (s) at the end of the first block after which no voice is active; the
// render length when the voice never retired.
double retireTime(const Render& r)
{
    for (std::size_t b = 0; b < r.activeAfterBlock.size(); ++b)
        if (r.activeAfterBlock[b] == 0)
            return static_cast<double>((b + 1) * kBlock) / kSR;
    return static_cast<double>(r.out.size()) / kSR;
}

// T2.23 (MB-025, user ruling 2026-11-25): the Feedback strike noise differs
// from hit to hit, and these bars sit inside that spread, so they are read on
// kHits hits (hit numbers 0..kHits-1): levels as a power mean, times and crest
// factors as a median.
constexpr std::uint32_t kHits = 8;

float powerMean(const std::vector<float>& v)
{
    double acc = 0.0;
    for (float x : v) acc += static_cast<double>(x) * x;
    return static_cast<float>(std::sqrt(acc / static_cast<double>(v.size())));
}

template <typename T>
T median(std::vector<T> v)
{
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return (n % 2 == 1) ? v[n / 2] : static_cast<T>((v[n / 2 - 1] + v[n / 2]) / 2);
}

const char* bodyName(BodyModelType b)
{
    switch (b) {
    case BodyModelType::Membrane:  return "Membrane";
    case BodyModelType::Plate:     return "Plate";
    case BodyModelType::Shell:     return "Shell";
    case BodyModelType::Bell:      return "Bell";
    case BodyModelType::NoiseBody: return "NoiseBody";
    default:                       return "other";
    }
}

} // namespace

TEST_CASE("Feedback exciter: voice stays under the body budget and off the clip rail on every modal body",
          "[feedback_exciter][gain_staging]")
{
    // kBodyHeadroom (0.5) x kStrikeCeiling (1.6) x level (1.0) x 1.12: the
    // strike ceiling is the body budget since T4.25 (user ruling 2026-11-26;
    // was 0.56 = kBodyHeadroom x 1.12).
    constexpr float kPeakBar =
        DrumVoice::kBodyHeadroom * DrumVoice::kStrikeCeiling * 1.12f; // 0.896
    const BodyModelType bodies[] = {BodyModelType::Membrane, BodyModelType::Plate,
                                    BodyModelType::Shell, BodyModelType::Bell,
                                    BodyModelType::NoiseBody};
    const float velocities[] = {0.3f, 0.8f, 1.0f};

    for (BodyModelType body : bodies) {
        float prevPeak = 0.0f;
        for (float v : velocities) {
            // Crest: median of kHits hits; peak: their power mean (T2.23).
            std::vector<float> crests;
            std::vector<float> peaks;
            for (std::uint32_t h = 0; h < kHits; ++h) {
                const Render r = renderHit(body, v, /*amount*/ 0.5f, /*seconds*/ 1.5,
                                           ExciterType::Feedback, h);
                const auto a = static_cast<std::size_t>(0.2 * kSR);
                const auto b = static_cast<std::size_t>(1.0 * kSR);
                crests.push_back(Krate::DSP::TestUtils::SignalMetrics::calculateCrestFactorDb(
                    r.out.data() + a, b - a));
                peaks.push_back(peakOf(r.out));
            }
            const float crest = median(crests);
            const float peak = powerMean(peaks);
            INFO(bodyName(body) << " v " << v << ": crest(0.2-1.0 s) " << crest
                 << " dB, peak " << peak << ", previous-velocity peak " << prevPeak);
            // (a) off the clip rail: a pinned square has a 0 dB crest.
            CHECK(crest > 3.0f);
            // (b) the full hit stays inside the body's strike budget.
            if (v == 1.0f)
                CHECK(peak <= kPeakBar);
            // (c) a harder hit is never quieter.
            CHECK(peak >= prevPeak);
            prevPeak = peak;
        }
    }
}

TEST_CASE("Feedback exciter: Feedback Amount sets the sustain",
          "[feedback_exciter][gain_staging]")
{
    const BodyModelType bodies[] = {BodyModelType::Membrane, BodyModelType::Plate};
    for (BodyModelType body : bodies) {
        // 8 s, so the -40 dB fall time of a long Plate tail is measured, not
        // clipped at the end of the render. kHits hits per amount (T2.23):
        // the RMS as their power mean, the fall time as their median.
        // The sustain RMS is read over 0.5-2.0 s (T8.7, the user's margin
        // rule 2026-11-26): over 0.2-1.2 s the strike still dominates and the
        // rows read Membrane 3.65 / Plate 2.28 dB with 0.34 / 0.23 dB between
        // disjoint 8-hit sets; over 0.5-2.0 s 5.19-5.62 / 3.18-3.40 dB.
        std::vector<float> rms0s, rms1s;
        std::vector<double> t0s, t05s, t1s;
        for (std::uint32_t h = 0; h < kHits; ++h) {
            const Render r0  = renderHit(body, 0.8f, 0.0f, 8.0, ExciterType::Feedback, h);
            const Render r05 = renderHit(body, 0.8f, 0.5f, 8.0, ExciterType::Feedback, h);
            const Render r1  = renderHit(body, 0.8f, 1.0f, 8.0, ExciterType::Feedback, h);
            rms0s.push_back(rmsOver(r0.out, 0.5, 2.0));
            rms1s.push_back(rmsOver(r1.out, 0.5, 2.0));
            t0s.push_back(fall40dbTime(r0.out));
            t05s.push_back(fall40dbTime(r05.out));
            t1s.push_back(fall40dbTime(r1.out));
        }

        const float rms0 = powerMean(rms0s);
        const float rms1 = powerMean(rms1s);
        const float diffDb = 20.0f * std::log10(std::max(rms1, 1e-12f) / std::max(rms0, 1e-12f));
        const double t0  = median(t0s);
        const double t05 = median(t05s);
        const double t1  = median(t1s);
        INFO(bodyName(body) << ": RMS(0.5-2.0 s) amount 0 = " << rms0 << ", amount 1 = " << rms1
             << " (" << diffDb << " dB); -40 dB fall time 0 / 0.5 / 1 = "
             << t0 << " / " << t05 << " / " << t1 << " s");
        // Plate: >= 2 dB (user ruling 2026-11-25, T4.30 option (D)). Its old
        // > 3 dB came from the loop pumping the 141 Hz plate mode, which the
        // Mallet retirement bound below forbids; the single-mode regulated
        // loop reads 2.3-2.75 dB there. Membrane keeps > 3 dB.
        if (body == BodyModelType::Plate)
            CHECK(std::abs(diffDb) >= 2.0f);
        else
            CHECK(std::abs(diffDb) > 3.0f);
        CHECK(t0 < t05);
        CHECK(t05 < t1);

        // The longest sustain still retires with no note-off (user ruling
        // 2026-11-24): within T1.7's 20 s, and no later than the same pad
        // struck by the Mallet exciter (both strike-normalised to the same
        // body budget).
        const Render full   = renderHit(body, 1.0f, 1.0f, 20.0);
        const Render mallet = renderHit(body, 1.0f, 1.0f, 20.0, ExciterType::Mallet);
        const double tFull   = retireTime(full);
        const double tMallet = retireTime(mallet);
        INFO(bodyName(body) << ": retirement at amount 1, v 1: Feedback " << tFull
             << " s, Mallet " << tMallet << " s (20 s = never)");
        CHECK(tFull < 20.0);
        CHECK(tFull <= tMallet);
    }
}

}} // namespace KRATE_UNITY_ID
