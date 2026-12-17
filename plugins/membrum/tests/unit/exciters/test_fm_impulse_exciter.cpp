// ==============================================================================
// FMImpulseExciter contract tests (Phase 3 -- T034)
// ==============================================================================
// Contract invariants (1-6) plus:
//   (7) First-50-ms output contains inharmonic sidebands at carrier:modulator
//       ratio 1:1.4 (acceptance scenario US1-5).
//   (8) Modulation index envelope decays faster than amplitude envelope
//       (spectral centroid early → centroid later ratio).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/exciters/fm_impulse_exciter.h"
#include "exciter_test_helpers.h"

#include <allocation_detector.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using membrum_exciter_tests::isFiniteSample;
using membrum_exciter_tests::runBurst;
using membrum_exciter_tests::spectralCentroidDFT;

TEST_CASE("FMImpulseExciter: trigger + process is allocation-free",
          "[membrum][exciter][fmimpulse][alloc]")
{
    Membrum::FMImpulseExciter exc;
    exc.prepare(44100.0, 0);
    {
        ::TestHelpers::AllocationScope scope;
        exc.trigger(0.8f);
        for (int i = 0; i < 2048; ++i)
            (void)exc.process(0.0f);
        CHECK(scope.getAllocationCount() == 0);
    }
}

TEST_CASE("FMImpulseExciter: velocity spectral centroid ratio >= 2.0 (SC-004)",
          "[membrum][exciter][fmimpulse][velocity]")
{
    constexpr double kSR = 44100.0;
    constexpr int kSamples = 441; // 10 ms
    Membrum::FMImpulseExciter exc;
    exc.prepare(kSR, 0);

    std::array<float, kSamples> lo{};
    std::array<float, kSamples> hi{};
    runBurst(exc, 0.23f, lo.data(), kSamples);
    exc.reset();
    runBurst(exc, 1.0f,  hi.data(), kSamples);

    const float cLo = spectralCentroidDFT(lo.data(), kSamples, kSR);
    const float cHi = spectralCentroidDFT(hi.data(), kSamples, kSR);
    INFO("fmimpulse centroid low=" << cLo << " high=" << cHi);
    REQUIRE(cLo > 0.0f);
    REQUIRE(cHi > 0.0f);
    CHECK(cHi / cLo >= 2.0f);
}

TEST_CASE("FMImpulseExciter: velocity drives modulation index / high-order sidebands (L-3/L-4)",
          "[membrum][exciter][fmimpulse][modindex]")
{
    // L-3 (AUDIT-signal-path): the modulation index (0.5..3.0 rad) was routed
    // through FMOperator::setLevel, which clamps to [0,1]. That caps the index
    // at 1.0 for any velocity >= 0.2, so the entire 1.0..3.0 range -- the range
    // that spreads energy into wide, bright high-order sidebands -- is dead, and
    // index/velocity sensitivity is lost.
    //
    // L-4: the old SC-004 test only checks the spectral CENTROID ratio, which
    // passes purely on the 4x carrier-frequency sweep (400->2500 Hz) and is
    // therefore blind to the index clamp. This test instead measures HIGH-ORDER
    // sideband energy (carrier + 2..4 * modulator) relative to the CARRIER --
    // a ratio that is independent of the carrier-frequency sweep and only grows
    // when the modulation index actually increases. With the clamp both
    // velocities cap at index 1.0 -> J2/J3/J4 stay tiny -> the ratios match and
    // this fails. After the fix, v=1.0 reaches index 3.0 -> rich high-order
    // sidebands -> a much larger ratio than v=0.5 (index 1.75).
    constexpr double kSR = 44100.0;
    constexpr int kSamples = 1024; // ~23 ms; captures the bright onset burst

    auto goertzel = [&](const float* buf, double freq) noexcept {
        const double w = 2.0 * std::numbers::pi * freq / kSR;
        const double coeff = 2.0 * std::cos(w);
        double s1 = 0.0;
        double s2 = 0.0;
        for (int n = 0; n < kSamples; ++n)
        {
            const double s = static_cast<double>(buf[n]) + coeff * s1 - s2;
            s2 = s1; s1 = s;
        }
        const double re = s1 - s2 * std::cos(w);
        const double im = s2 * std::sin(w);
        return std::sqrt(re * re + im * im);
    };

    // High-order-sideband-to-carrier ratio at a given velocity. At velocity v
    // the base freq is 400*6.25^v, carrier = base, modulator = base*1.4.
    auto sidebandRatio = [&](float velocity) {
        Membrum::FMImpulseExciter exc;
        exc.prepare(kSR, 0);
        std::array<float, kSamples> buf{};
        runBurst(exc, velocity, buf.data(), kSamples);

        const double base    = 400.0 * std::pow(6.25, static_cast<double>(velocity));
        const double carrier = base;          // carrier ratio 1.0
        const double mod     = base * 1.4;    // default modulator ratio
        const double cMag = goertzel(buf.data(), carrier);
        const double upper = goertzel(buf.data(), carrier + 2.0 * mod)
                           + goertzel(buf.data(), carrier + 3.0 * mod)
                           + goertzel(buf.data(), carrier + 4.0 * mod);
        return upper / std::max(cMag, 1e-12);
    };

    const double rLo = sidebandRatio(0.5f); // index 1.75 (clamped to 1.0 when broken)
    const double rHi = sidebandRatio(1.0f); // index 3.0  (clamped to 1.0 when broken)
    INFO("high-order sideband/carrier ratio: v=0.5 -> " << rLo << ", v=1.0 -> " << rHi);
    // Higher velocity -> higher modulation index -> substantially more
    // high-order sideband energy. The clamp flattens this (both cap at 1.0).
    CHECK(rHi > rLo * 1.5);
}

TEST_CASE("FMImpulseExciter: 1 s output is finite and the operator peak <= 1.0 at the internal rate",
          "[membrum][exciter][fmimpulse][finite]")
{
    // T4.39 ruling Q-A (2026-11-27): below 88.2 kHz the exciter runs at twice
    // the host rate and an unscaled halfband decimator brings it back. The
    // FM operator (carrier level = velocity <= 1) is bounded at its INTERNAL
    // rate, before decimation; the decimated host-rate output may reach 1.48
    // at 44.1 / 48 kHz, so at the host rate only finiteness is asserted.
    for (const double sr : {44100.0, 48000.0})
    {
        // Default 1.4 Chowning ratio, and ratio 4.0 (the host-rate worst case
        // of the T4.39 scan, 1.48 at 48 kHz with the 400 Hz reference).
        for (const float ratioNorm : {(1.4f - 1.0f) / 3.0f, 1.0f})
        {
            INFO("sr=" << sr << " ratioNorm=" << ratioNorm);
            const int hostSamples = static_cast<int>(sr); // 1 s

            Membrum::FMImpulseExciter internal;
            internal.prepare(sr, 0);
            REQUIRE(internal.isOversampled());
            internal.setModulatorRatio(ratioNorm);
            internal.trigger(1.0f);
            float internalPeak   = 0.0f;
            bool  internalFinite = true;
            for (int i = 0; i < 2 * hostSamples; ++i)
            {
                const float s = internal.step();
                if (!isFiniteSample(s)) { internalFinite = false; break; }
                internalPeak = std::max(internalPeak, std::abs(s));
            }

            Membrum::FMImpulseExciter host;
            host.prepare(sr, 0);
            host.setModulatorRatio(ratioNorm);
            host.trigger(1.0f);
            float hostPeak   = 0.0f;
            bool  hostFinite = true;
            for (int i = 0; i < hostSamples; ++i)
            {
                const float s = host.process(0.0f);
                if (!isFiniteSample(s)) { hostFinite = false; break; }
                hostPeak = std::max(hostPeak, std::abs(s));
            }

            INFO("internal-rate peak=" << internalPeak << " host-rate peak=" << hostPeak);
            CHECK(internalFinite);
            CHECK(internalPeak <= 1.0f);
            CHECK(hostFinite);
            CHECK(hostPeak > 1e-6f);
        }
    }
}

TEST_CASE("FMImpulseExciter: retrigger safety",
          "[membrum][exciter][fmimpulse][retrigger]")
{
    Membrum::FMImpulseExciter exc;
    exc.prepare(44100.0, 0);
    exc.trigger(0.8f);
    for (int i = 0; i < 200; ++i) (void)exc.process(0.0f);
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
    CHECK(peak <= 1.0f);
}

TEST_CASE("FMImpulseExciter: reset is idempotent",
          "[membrum][exciter][fmimpulse][reset]")
{
    Membrum::FMImpulseExciter exc;
    exc.prepare(44100.0, 0);
    exc.reset();
    exc.reset();
    CHECK_FALSE(exc.isActive());
}

TEST_CASE("FMImpulseExciter: sample-rate change safe",
          "[membrum][exciter][fmimpulse][sample-rate]")
{
    Membrum::FMImpulseExciter exc;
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
    CHECK(peak <= 1.0f);
}

TEST_CASE("FMImpulseExciter: first-50-ms has energy at 1:1.4 sideband (US1-5)",
          "[membrum][exciter][fmimpulse][character]")
{
    constexpr double kSR = 44100.0;
    constexpr int kSamples = static_cast<int>(kSR * 0.050);
    Membrum::FMImpulseExciter exc;
    exc.prepare(kSR, 0);
    std::array<float, kSamples> buf{};
    runBurst(exc, 1.0f, buf.data(), kSamples);

    // At velocity 1.0, FMImpulseExciter uses base freq = 2500 Hz, carrier
    // ratio 1.0, modulator ratio 1.4 → modulator at 3500 Hz. In FM the
    // modulator does not appear directly in the output; instead it generates
    // sidebands around the carrier at f_c ± k*f_m:
    //     ..., 2500 - 3500 = −1000 (aliases to +1000),
    //          2500 + 3500 = 6000,
    //          2500 + 7000 = 9500, ...
    // Verify energy at the carrier (2500 Hz) and the first upper 1:1.4
    // sideband (6000 Hz) both dominate a far control band — the inharmonic
    // signature of the 1:1.4 Chowning bell (FR-014 / US1-5).
    auto goertzel = [&](float freq) noexcept {
        const float w = 2.0f * std::numbers::pi_v<float> * freq / static_cast<float>(kSR);
        float re = 0.0f;
        float im = 0.0f;
        for (int n = 0; n < kSamples; ++n)
        {
            re += buf[n] * std::cos(w * n);
            im -= buf[n] * std::sin(w * n);
        }
        return std::sqrt(re * re + im * im);
    };
    const float magCarrier  = goertzel(2500.0f);
    const float magSideband = goertzel(6000.0f); // f_c + f_m at 1:1.4
    const float magControl  = goertzel(100.0f);  // far sub-band
    INFO("magCarrier="  << magCarrier
         << " magSideband=" << magSideband
         << " magControl="  << magControl);
    REQUIRE(magCarrier  > magControl * 1.5f);
    REQUIRE(magSideband > magControl * 1.5f);
}

TEST_CASE("FMImpulseExciter: modIndex envelope decays faster than amp envelope",
          "[membrum][exciter][fmimpulse][envelopes]")
{
    constexpr double kSR = 44100.0;
    Membrum::FMImpulseExciter exc;
    exc.prepare(kSR, 0);
    exc.trigger(1.0f);

    // Measure spectral centroid in an early window (0-10 ms) vs late window
    // (40-50 ms). If modIndex decays faster than amplitude, the late window
    // should show a LOWER centroid (fewer sidebands survive while the
    // carrier is still audible).
    constexpr int kWindow = static_cast<int>(kSR * 0.010);
    constexpr int kGap    = static_cast<int>(kSR * 0.030);
    std::array<float, kWindow> early{};
    std::array<float, kWindow> late{};
    for (int i = 0; i < kWindow; ++i) early[i] = exc.process(0.0f);
    for (int i = 0; i < kGap; ++i)    (void)exc.process(0.0f);
    for (int i = 0; i < kWindow; ++i) late[i]  = exc.process(0.0f);

    const float cEarly = spectralCentroidDFT(early.data(), kWindow, kSR);
    const float cLate  = spectralCentroidDFT(late.data(),  kWindow, kSR);
    INFO("early centroid=" << cEarly << " late centroid=" << cLate);
    REQUIRE(cEarly > 0.0f);
    REQUIRE(cLate  > 0.0f);
    CHECK(cLate < cEarly);
}

}} // namespace KRATE_UNITY_ID
