// ==============================================================================
// Layer 0: Core Utility Tests - Rate Reference
// ==============================================================================
// Block-rate audit T2.1 (specs/block-rate-audit/shared-design.md section 2.10):
// the laws that bring a quantity voiced at 44.1 kHz to the running rate.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/rate_reference.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

using namespace Krate::DSP;

namespace {

constexpr std::array<double, 6> kRates = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

/// Kellet's published poles, as PinkNoiseFilter holds them (float).
constexpr std::array<float, 6> kKelletPoles = {0.99886f, 0.99332f, 0.96900f,
                                               0.86650f, 0.55000f, -0.7616f};

/// The -63 % step-response time, in seconds, of y += a (x - y) at fs, measured
/// by running the recursion and interpolating the crossing geometrically
/// between the two samples that bracket it (exact for the recursion's
/// geometric decay of 1 - y).
double stepResponseTimeSeconds(double a, double fs) {
    const double target = 1.0 - std::exp(-1.0);
    double y = 0.0;
    double prev = 0.0;
    int n = 0;
    while (y < target && n < 10000000) {
        prev = y;
        y += a * (1.0 - y);
        ++n;
    }
    const double rPrev = 1.0 - prev;   // residual at sample n - 1
    const double rNow = 1.0 - y;       // residual at sample n
    const double rTarget = 1.0 - target;
    const double frac = std::log(rPrev / rTarget) / std::log(rPrev / rNow);
    return (static_cast<double>(n - 1) + frac) / fs;
}

/// fdn_reverb.h's Jot damping coefficient (its updateParameters lines, before
/// the 0.001 floor of filterCoeffs_), recomputed here in float as it runs there.
double fdnJotCoeff(float t60dc, float t60nyq, float loopSeconds) {
    const float sr = 44100.0f;
    const float loopSamples = loopSeconds * sr;
    const float gDC = std::pow(10.0f, -3.0f * loopSamples / (t60dc * sr));
    const float gNyq = std::pow(10.0f, -3.0f * loopSamples / (t60nyq * sr));
    float ratio = (gDC > 1e-10f) ? (gNyq / gDC) : 1.0f;
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    const float coeff = 2.0f * ratio / (1.0f + ratio);
    return static_cast<double>(coeff);
}

} // namespace

TEST_CASE("RateReference_IdentityAt44k1", "[core][rate_reference]") {
    CHECK(kVoicingReferenceRateHz == 44100.0);
    CHECK(kVoicingReferenceNyquistHz == 22050.0);
    CHECK(rateScaledPow2(1024, 44100.0) == 1024u);
    CHECK(referenceScaledSamples(512.0, 44100.0) == 512);
    for (const float p : kKelletPoles) {
        const double pd = static_cast<double>(p);
        CHECK(onePolePoleAtRate(pd, 44100.0) == pd);
    }
    for (const double a : {0.001, 0.01, 0.1, 0.3, 0.5, 0.9, 0.999}) {
        CHECK(onePoleCoeffAtRate(a, 44100.0) == a);
    }
    CHECK(whiteNoiseDensityGain(44100.0) == 1.0);
    CHECK(static_cast<float>(whiteNoiseDensityGain(44100.0)) == 1.0f);
    CHECK(whiteNoiseDensityGain(48000.0, 48000.0) == 1.0);
    CHECK(hzAtReferenceNyquist(1.0) == 22050.0);
    CHECK(hzAtReferenceNyquist(0.5) == 11025.0);
}

TEST_CASE("RateReference_Pow2Table", "[core][rate_reference]") {
    constexpr std::array<std::size_t, 6> expected = {1024, 1024, 2048, 2048, 4096, 4096};
    for (std::size_t i = 0; i < kRates.size(); ++i) {
        INFO("fs = " << kRates[i]);
        CHECK(rateScaledPow2(1024, kRates[i]) == expected[i]);
    }
    // Below the reference the size shrinks by octaves, never below 1.
    CHECK(rateScaledPow2(1024, 22050.0) == 512u);
    CHECK(rateScaledPow2(1, 22050.0) == 1u);
}

TEST_CASE("RateReference_ReferenceScaledSamples", "[core][rate_reference]") {
    constexpr std::array<std::int64_t, 6> expected = {100, 109, 200, 218, 400, 435};
    for (std::size_t i = 0; i < kRates.size(); ++i) {
        INFO("fs = " << kRates[i]);
        CHECK(referenceScaledSamples(100.0, kRates[i]) == expected[i]);
    }
}

TEST_CASE("RateReference_OnePoleKeepsTimeConstant", "[core][rate_reference]") {
    for (const double a : {0.01, 0.1, 0.5}) {
        const double tRef = stepResponseTimeSeconds(a, 44100.0);
        for (const double fs : kRates) {
            const double aAtRate = onePoleCoeffAtRate(a, fs);
            const double t = stepResponseTimeSeconds(aAtRate, fs);
            INFO("a = " << a << ", fs = " << fs << ", a' = " << aAtRate << ", t = " << t
                        << " s, t(44.1k) = " << tRef << " s");
            CHECK(std::fabs(t - tRef) <= 0.01 * tRef);
        }
    }
}

TEST_CASE("RateReference_PinkPolesUnchanged", "[core][rate_reference]") {
    for (const double fs : kRates) {
        for (const float p : kKelletPoles) {
            const double aRef = static_cast<double>(p);
            // PinkNoiseFilter::prepare's expression before T2.1.
            const double mag = std::pow(std::fabs(aRef), 44100.0 / fs);
            const double expected = (aRef < 0.0) ? -mag : mag;
            INFO("fs = " << fs << ", pole = " << aRef);
            CHECK(std::fabs(onePolePoleAtRate(aRef, fs) - expected) <= 1e-12);
        }
    }
}

TEST_CASE("RateReference_OutOfDomainIsFinite", "[core][rate_reference]") {
    const std::array<double, 4> rates = {0.0, -1.0, 44100.0, 192000.0};
    for (const double fs : rates) {
        INFO("fs = " << fs);
        for (const double p : {-2.0, 2.0, -1.0, 1.0, 0.0}) {
            const double r = onePolePoleAtRate(p, fs);
            CHECK(detail::isFinite(r));
            CHECK(r >= -1.0);
            CHECK(r <= 1.0);
        }
        for (const double a : {-1.0, 2.0, 0.0, 1.0}) {
            const double r = onePoleCoeffAtRate(a, fs);
            CHECK(detail::isFinite(r));
            CHECK(r >= 0.0);
            CHECK(r <= 1.0);
        }
        const double g = whiteNoiseDensityGain(fs);
        CHECK(detail::isFinite(g));
        CHECK(g > 0.0);
        const double g2 = whiteNoiseDensityGain(48000.0, fs);
        CHECK(detail::isFinite(g2));
        CHECK(g2 > 0.0);
        CHECK(rateScaledPow2(1024, fs) >= 1u);
        CHECK(referenceScaledSamples(100.0, fs) >= 0);
        for (const double t60 : {0.0, -1.0, 1.0}) {
            for (const double loop : {0.0, -1.0, 0.05}) {
                const double j = jotDampingCoeff(t60, t60, loop, fs);
                CHECK(detail::isFinite(j));
                CHECK(j >= 0.0);
                CHECK(j <= 1.0);
                const double j2 = jotDampingCoeff(1.0, t60, loop, fs);
                CHECK(detail::isFinite(j2));
                CHECK(j2 >= 0.0);
                CHECK(j2 <= 1.0);
            }
        }
    }
}

TEST_CASE("RateReference_JotMatchesFdnAt44k1", "[core][rate_reference]") {
    constexpr double kTwoPi = 6.283185307179586;
    for (const float t60dc : {0.5f, 3.0f, 10.0f}) {
        for (const float damping : {0.0f, 0.5f, 1.0f}) {
            const float t60nyq = t60dc * std::pow(0.05f, damping);
            for (const float loop : {0.01f, 0.05f}) {
                INFO("t60Dc = " << t60dc << ", damping = " << damping << ", loop = " << loop);
                const double a44 = jotDampingCoeff(t60dc, t60nyq, loop, 44100.0);
                CHECK(std::fabs(a44 - fdnJotCoeff(t60dc, t60nyq, loop)) <= 1e-6);

                const double a96 = jotDampingCoeff(t60dc, t60nyq, loop, 96000.0);
                if (a44 >= 1.0) {
                    CHECK(a96 == 1.0);
                } else {
                    const double fc44 = -44100.0 / kTwoPi * std::log(1.0 - a44);
                    const double fc96 = -96000.0 / kTwoPi * std::log(1.0 - a96);
                    INFO("corner 44.1k = " << fc44 << " Hz, 96k = " << fc96 << " Hz");
                    CHECK(std::fabs(fc96 - fc44) <= 0.005 * fc44);
                }
            }
        }
    }
}
