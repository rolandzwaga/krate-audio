// ==============================================================================
// Mallet body-size contact hint -- 06-orchestralKit-fix-plan.md D4
// ==============================================================================
// MalletExciter hardcoded mass 0.3 -> base Hertzian contact ~9.5 ms (3.8 ms at
// v=1). An ~8 ms Hann-like pulse has a spectral null region near ~244 Hz and
// couples terribly into small metal bodies (crotales/triangle/bell tree need
// ~0.5-2 ms contacts). D4 passes a body-size hint from DrumVoice so the
// effective mallet mass -- and hence contact time -- scales with the struck
// body, WITHOUT touching the velocity mapping (velocity-mapped mass was tried
// and reverted: it broke the 10 ms centroid window / velocity-ratio tests,
// see mallet_exciter.h history note).
//
//   (a) default hint (never wired) is bit-identical to the old fixed mass;
//   (b) a crotale-sized hint shortens the contact pulse decisively;
//   (c) a large-body hint keeps the long soft contact (timpani unchanged-ish).
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/drum_voice.h"
#include "dsp/exciters/impulse_exciter.h"
#include "dsp/exciters/mallet_exciter.h"
#include "exciter_test_helpers.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSampleRate = 44100.0;

// Samples from trigger until the excitation envelope last exceeds the
// threshold (pulse + its noise component).
template <typename Exciter>
int activeLengthSamples(Exciter& ex, float velocity)
{
    ex.trigger(velocity);
    const int n = static_cast<int>(kSampleRate / 2);
    int last = 0;
    for (int i = 0; i < n; ++i)
    {
        const float s = ex.process(0.0f);
        if (std::fabs(s) > 1e-4f)
            last = i;
    }
    return last;
}

// Full width at half maximum of the excitation |output|, in ms: first to last
// sample at or above half the peak.
template <typename Exciter>
double fwhmMs(Exciter& ex, float velocity)
{
    ex.trigger(velocity);
    const int n = static_cast<int>(kSampleRate / 10);
    std::vector<float> out(static_cast<std::size_t>(n));
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        out[static_cast<std::size_t>(i)] = std::fabs(ex.process(0.0f));
        peak = std::max(peak, out[static_cast<std::size_t>(i)]);
    }
    int first = -1;
    int last = -1;
    for (int i = 0; i < n; ++i)
    {
        if (out[static_cast<std::size_t>(i)] >= 0.5f * peak)
        {
            if (first < 0)
                first = i;
            last = i;
        }
    }
    return 1000.0 * static_cast<double>(last - first + 1) / kSampleRate;
}

} // namespace

TEST_CASE("Mallet default hint reproduces the legacy fixed-mass pulse", "[exciters][mallet][D4]")
{
    // Two exciters, same voiceId (same RNG stream): one never touched, one
    // explicitly set to the neutral hint. Pulse lengths must match exactly.
    Membrum::MalletExciter untouched;
    untouched.prepare(kSampleRate, 42);
    Membrum::MalletExciter neutral;
    neutral.prepare(kSampleRate, 42);
    neutral.setBodySizeHint(1.0f);

    const int a = activeLengthSamples(untouched, 0.5f);
    const int b = activeLengthSamples(neutral, 0.5f);
    REQUIRE(a == b);
}

TEST_CASE("Crotale-sized hint shortens the mallet contact decisively", "[exciters][mallet][D4]")
{
    Membrum::MalletExciter big;
    big.prepare(kSampleRate, 42);
    big.setBodySizeHint(1.0f);

    Membrum::MalletExciter small;
    small.prepare(kSampleRate, 42);
    small.setBodySizeHint(0.12f);   // crotales-hi size

    const int lenBig   = activeLengthSamples(big, 1.0f);
    const int lenSmall = activeLengthSamples(small, 1.0f);

    INFO("big " << lenBig << " samples (" << 1000.0 * lenBig / kSampleRate
         << " ms), small " << lenSmall << " samples ("
         << 1000.0 * lenSmall / kSampleRate << " ms)");
    // ~3.5 ms class vs ~1.8 ms class at v=1 (measured envelope includes a
    // shared SVF/noise tail past the Hertzian T, which compresses the ratio):
    // require at least a 1.5x shortening plus the absolute class bound below.
    REQUIRE(lenSmall * 3 < lenBig * 2);
    // And the small contact lands in the small-metal class (< 2 ms, the
    // 0.5-2 ms range the D4 finding targets).
    REQUIRE(lenSmall < static_cast<int>(kSampleRate * 0.002));
}

TEST_CASE("Drum-sized hints keep the legacy soft mallet contact exactly", "[exciters][mallet][D4]")
{
    // Above the 0.5 knee the effective mass is the legacy 0.3 EXACTLY --
    // toms/timpani/gran cassa contacts (and the tension-glide calibration
    // that depends on their contact energy) are untouched. Same voiceId =
    // same RNG micro-variation stream, so equal mass => equal pulse length.
    for (const float hint : {0.5f, 0.68f, 0.90f})
    {
        Membrum::MalletExciter fixed;
        fixed.prepare(kSampleRate, 42);
        fixed.setBodySizeHint(1.0f);

        Membrum::MalletExciter drum;
        drum.prepare(kSampleRate, 42);
        drum.setBodySizeHint(hint);

        const int lenFixed = activeLengthSamples(fixed, 0.5f);
        const int lenDrum  = activeLengthSamples(drum, 0.5f);
        INFO("hint " << hint << ": fixed " << lenFixed << ", drum " << lenDrum);
        REQUIRE(lenDrum == lenFixed);
    }
}

TEST_CASE("MalletExciter: a soft hit on a small body ends without a step", "[membrum][exciter][mallet]")
{
    // MB-022 (membrum audit T2.22): the ~1.8 ms contact of a soft hit on a
    // small body ends while ImpactExciter's lowpass is mid-swing. The
    // excitation must end with the filter's own ring-down, not a step.
    constexpr int kNumSamples = 4096;
    Membrum::MalletExciter ex;
    ex.prepare(kSampleRate, 0);
    ex.setBodySizeHint(0.1f);
    ex.trigger(0.1f);

    std::vector<float> out(static_cast<std::size_t>(kNumSamples), 0.0f);
    bool allFinite = true;
    for (int i = 0; i < kNumSamples; ++i)
    {
        const float s = ex.process(0.0f);
        allFinite = allFinite && membrum_exciter_tests::isFiniteSample(s);
        out[static_cast<std::size_t>(i)] = s;
    }
    REQUIRE(allFinite);

    float peak = 0.0f;
    int lastNonZero = -1;
    for (int i = 0; i < kNumSamples; ++i)
    {
        const float a = std::fabs(out[static_cast<std::size_t>(i)]);
        peak = std::max(peak, a);
        if (a > 0.0f)
            lastNonZero = i;
    }
    REQUIRE(peak > 0.0f);
    REQUIRE(lastNonZero >= 0);

    const float ratio = std::fabs(out[static_cast<std::size_t>(lastNonZero)]) / peak;
    INFO("peak " << peak << ", last non-zero sample " << lastNonZero << " = "
         << out[static_cast<std::size_t>(lastNonZero)] << ", ratio " << ratio);
    CHECK(ratio < 0.01f);
}

TEST_CASE("Contact time shortens from centre to rim on a Membrane (MB-249)",
          "[exciters][mallet][D4][MB249][physics]")
{
    using Membrum::BodyModelType;
    using Membrum::DrumVoice;

    // The voice's stiffness law: neutral at the reference strike (strikePos 0.3),
    // rising monotonically toward the rim, and (7/4)^2.5 = 4.0513 from centre to
    // rim: A. Wagner, KTH MSc thesis 2006, Fig. 4.7 (centre about 7 ms, rim
    // about 4 ms) through Hertz's T ~ k^-0.4.
    REQUIRE(DrumVoice::contactStiffnessFor(BodyModelType::Membrane, 0.3f) == 1.0f);
    float prev = 0.0f;
    for (int i = 0; i <= 20; ++i)
    {
        const float pos = 0.05f * static_cast<float>(i);
        const float k = DrumVoice::contactStiffnessFor(BodyModelType::Membrane, pos);
        INFO("strikePos " << pos << ": stiffness " << k << ", previous " << prev);
        if (i > 0)
            CHECK(k > prev);
        prev = k;
    }
    const float kCentre = DrumVoice::contactStiffnessFor(BodyModelType::Membrane, 0.0f);
    const float kRim    = DrumVoice::contactStiffnessFor(BodyModelType::Membrane, 1.0f);
    CHECK(kRim / kCentre == Catch::Approx(4.0513f).epsilon(0.001));

    // Velocity 0.5, Membrane size 0.6 (the Mallet's D4 hint): T(rim) / T(centre)
    // in [0.43, 0.64], typed from Wagner Fig. 4.7 (rim 3-4.5 ms / centre 7 ms).
    {
        Membrum::MalletExciter centre;
        centre.prepare(kSampleRate, 42);
        centre.setBodySizeHint(0.6f);
        centre.setContactStiffness(kCentre);
        Membrum::MalletExciter rim;
        rim.prepare(kSampleRate, 42);
        rim.setBodySizeHint(0.6f);
        rim.setContactStiffness(kRim);
        const int lenCentre = activeLengthSamples(centre, 0.5f);
        const int lenRim    = activeLengthSamples(rim, 0.5f);
        const double ratio  = static_cast<double>(lenRim) / static_cast<double>(lenCentre);
        INFO("Mallet: centre " << lenCentre << " samples (T " << centre.core_.getNominalContactTime() * 1000.0f
             << " ms), rim " << lenRim << " samples (T " << rim.core_.getNominalContactTime() * 1000.0f
             << " ms), ratio " << ratio);
        CHECK(ratio >= 0.43);
        CHECK(ratio <= 0.64);
    }
    {
        Membrum::ImpulseExciter centre;
        centre.prepare(kSampleRate, 42);
        centre.setContactStiffness(kCentre);
        Membrum::ImpulseExciter rim;
        rim.prepare(kSampleRate, 42);
        rim.setContactStiffness(kRim);
        const int lenCentre = activeLengthSamples(centre, 0.5f);
        const int lenRim    = activeLengthSamples(rim, 0.5f);
        const double ratio  = static_cast<double>(lenRim) / static_cast<double>(lenCentre);
        INFO("Impulse: centre " << lenCentre << " samples (T " << centre.core_.getNominalContactTime() * 1000.0f
             << " ms), rim " << lenRim << " samples (T " << rim.core_.getNominalContactTime() * 1000.0f
             << " ms), ratio " << ratio);
        CHECK(ratio >= 0.43);
        CHECK(ratio <= 0.64);
    }
}

TEST_CASE("Hard small bodies get short contacts for Impulse and Mallet (MB-249)",
          "[exciters][mallet][impulse][D4][MB249]")
{
    using Membrum::BodyModelType;
    using Membrum::DrumVoice;

    // Size 0.3, the default strike position 0.3, velocity 0.5: FWHM below 2 ms
    // for both impact exciters (the 0.5-2 ms small-metal class of D4).
    for (const auto body : {BodyModelType::Plate, BodyModelType::Shell, BodyModelType::Bell})
    {
        const float k = DrumVoice::contactStiffnessFor(body, 0.3f);

        Membrum::MalletExciter mallet;
        mallet.prepare(kSampleRate, 42);
        mallet.setBodySizeHint(0.3f);
        mallet.setContactStiffness(k);
        const double malletMs = fwhmMs(mallet, 0.5f);

        Membrum::ImpulseExciter impulse;
        impulse.prepare(kSampleRate, 42);
        impulse.setContactStiffness(k);
        const double impulseMs = fwhmMs(impulse, 0.5f);

        INFO("body " << static_cast<int>(body) << ", stiffness " << k << ": Mallet FWHM " << malletMs
             << " ms (T " << mallet.core_.getNominalContactTime() * 1000.0f << " ms), Impulse FWHM "
             << impulseMs << " ms (T " << impulse.core_.getNominalContactTime() * 1000.0f << " ms)");
        CHECK(malletMs < 2.0);
        CHECK(impulseMs < 2.0);
    }
}

}} // namespace KRATE_UNITY_ID
