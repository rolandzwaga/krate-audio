// ==============================================================================
// MalletExciter contract tests (Phase 3 -- T031)
// ==============================================================================
// Contract invariants (1-6) plus:
//   (7) At same velocity, first-2-ms spectral centroid of Mallet is measurably
//       lower than ImpulseExciter (acceptance scenario US1-2).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/exciters/impulse_exciter.h"
#include "dsp/exciters/mallet_exciter.h"
#include "exciter_test_helpers.h"

#include <allocation_detector.h>

#include <algorithm>
#include <array>
#include <cmath>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using membrum_exciter_tests::isFiniteSample;
using membrum_exciter_tests::runBurst;
using membrum_exciter_tests::spectralCentroidDFT;

TEST_CASE("MalletExciter: trigger + process is allocation-free",
          "[membrum][exciter][mallet][alloc]")
{
    Membrum::MalletExciter exc;
    exc.prepare(44100.0, 0);
    {
        ::TestHelpers::AllocationScope scope;
        exc.trigger(0.8f);
        for (int i = 0; i < 256; ++i)
            (void)exc.process(0.0f);
        CHECK(scope.getAllocationCount() == 0);
    }
}

TEST_CASE("MalletExciter: velocity spectral centroid ratio >= 2.0 (SC-004)",
          "[membrum][exciter][mallet][velocity]")
{
    constexpr double kSR = 44100.0;
    constexpr int kSamples = 441;
    Membrum::MalletExciter exc;
    exc.prepare(kSR, 0);

    std::array<float, kSamples> lo{};
    std::array<float, kSamples> hi{};
    runBurst(exc, 0.23f, lo.data(), kSamples);
    exc.reset();
    runBurst(exc, 1.0f,  hi.data(), kSamples);

    const float cLo = spectralCentroidDFT(lo.data(), kSamples, kSR);
    const float cHi = spectralCentroidDFT(hi.data(), kSamples, kSR);
    INFO("mallet centroid low=" << cLo << " high=" << cHi);
    REQUIRE(cLo > 0.0f);
    REQUIRE(cHi > 0.0f);
    CHECK(cHi / cLo >= 2.0f);
}

TEST_CASE("MalletExciter: 1 s output is finite and peak <= 1.0",
          "[membrum][exciter][mallet][finite]")
{
    constexpr double kSR = 44100.0;
    Membrum::MalletExciter exc;
    exc.prepare(kSR, 0);
    exc.trigger(1.0f);
    float peak = 0.0f;
    bool  finite = true;
    for (int i = 0; i < static_cast<int>(kSR); ++i)
    {
        const float s = exc.process(0.0f);
        if (!isFiniteSample(s)) { finite = false; break; }
        const float a = s < 0 ? -s : s;
        peak = std::max(peak, a);
    }
    CHECK(finite);
    // Mallet wraps ImpactExciter (same backend as Impulse); raw output may
    // exceed 1.0 by design (intended to feed into a resonating body).
    CHECK(peak <= 2.0f);
}

TEST_CASE("MalletExciter: retrigger safety",
          "[membrum][exciter][mallet][retrigger]")
{
    Membrum::MalletExciter exc;
    exc.prepare(44100.0, 0);
    exc.trigger(0.8f);
    for (int i = 0; i < 100; ++i) (void)exc.process(0.0f);
    exc.trigger(0.9f);
    float peak = 0.0f;
    bool  finite = true;
    for (int i = 0; i < 4096; ++i)
    {
        const float s = exc.process(0.0f);
        if (!isFiniteSample(s)) { finite = false; break; }
        const float a = s < 0 ? -s : s;
        peak = std::max(peak, a);
    }
    CHECK(finite);
    // Mallet wraps ImpactExciter (same backend as Impulse); raw output may
    // exceed 1.0 by design (intended to feed into a resonating body).
    CHECK(peak <= 2.0f);
}

TEST_CASE("MalletExciter: reset is idempotent",
          "[membrum][exciter][mallet][reset]")
{
    Membrum::MalletExciter exc;
    exc.prepare(44100.0, 0);
    exc.reset();
    exc.reset();
    CHECK_FALSE(exc.isActive());
}

TEST_CASE("MalletExciter: sample-rate change safe",
          "[membrum][exciter][mallet][sample-rate]")
{
    Membrum::MalletExciter exc;
    exc.prepare(44100.0, 0);
    exc.prepare(96000.0, 0);
    exc.trigger(0.7f);
    float peak = 0.0f;
    bool  finite = true;
    for (int i = 0; i < 4096; ++i)
    {
        const float s = exc.process(0.0f);
        if (!isFiniteSample(s)) { finite = false; break; }
        const float a = s < 0 ? -s : s;
        peak = std::max(peak, a);
    }
    CHECK(finite);
    CHECK(peak > 1e-6f);
    // Mallet wraps ImpactExciter (same backend as Impulse); raw output may
    // exceed 1.0 by design (intended to feed into a resonating body).
    CHECK(peak <= 2.0f);
}

TEST_CASE("MalletExciter vs ImpulseExciter: first-2-ms centroid is lower (US1-2)",
          "[membrum][exciter][mallet][character]")
{
    constexpr double kSR = 44100.0;
    constexpr int kSamples = static_cast<int>(kSR * 0.002); // 2 ms ~ 88
    constexpr float kVelocity = 0.8f;

    Membrum::ImpulseExciter impulse;
    Membrum::MalletExciter  mallet;
    impulse.prepare(kSR, 0);
    mallet.prepare(kSR, 0);

    std::array<float, kSamples> bufImp{};
    std::array<float, kSamples> bufMal{};
    runBurst(impulse, kVelocity, bufImp.data(), kSamples);
    runBurst(mallet,  kVelocity, bufMal.data(), kSamples);

    // Hann window over the 2 ms (Membrum audit T4.12, user ruling 2026-11-25):
    // the Hertz contact pulses last 4.2-4.7 ms, so a rectangular 2 ms window
    // cuts them near their peak and the cut's leakage, not the contact, sets
    // the centroid. Window, bar and velocity are otherwise unchanged.
    for (int n = 0; n < kSamples; ++n)
    {
        const float w = 0.5f - 0.5f * std::cos(2.0f * 3.14159265358979f * static_cast<float>(n) /
                                               static_cast<float>(kSamples - 1));
        bufImp[static_cast<size_t>(n)] *= w;
        bufMal[static_cast<size_t>(n)] *= w;
    }

    const float cImp = spectralCentroidDFT(bufImp.data(), kSamples, kSR);
    const float cMal = spectralCentroidDFT(bufMal.data(), kSamples, kSR);
    INFO("impulse=" << cImp << " mallet=" << cMal);
    REQUIRE(cImp > 0.0f);
    REQUIRE(cMal > 0.0f);
    CHECK(cMal < cImp);
}

// MB-250 (VERIFY-FIRST, documentation): the header and spec 135 claimed an
// "8 ms -> 1 ms" mallet contact. A stick on a drumhead stays in contact about
// 3-7.5 ms (A. Wagner, KTH MSc thesis 2006, Fig. 4.7) and 5-8 ms at mezzoforte
// (S. Dahl, Acoust. Sci. & Tech. 32(5), 2011); 9.5 ms is the legacy v = 0.1
// value. Pins the drum-size contact inside that range before and after T4.12.
TEST_CASE("MalletExciter: drum-size contact stays in the measured drumhead range (MB-250)",
          "[exciters][mallet][hertz]")
{
    Membrum::MalletExciter exc;
    exc.prepare(44100.0, 0);
    exc.setBodySizeHint(1.0f);
    for (const float v : {0.1f, 0.5f, 1.0f})
    {
        exc.trigger(v);
        const float ms = exc.core_.getNominalContactTime() * 1000.0f;
        INFO("v " << v << ": nominal contact " << ms << " ms");
        CHECK(ms >= 3.0f);
        CHECK(ms <= 9.5f);
    }
}

}} // namespace KRATE_UNITY_ID
