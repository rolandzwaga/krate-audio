// ==============================================================================
// Layer 1: DSP Primitive - Shared Envelope Utilities Tests
// ==============================================================================
// Constitution Principle XII: Test-First Development
// Tests for extracted envelope_utils.h (constants, enums, coefficient calc)
// ==============================================================================

#include <krate/dsp/primitives/envelope_utils.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cmath>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using Catch::Approx;

// =============================================================================
// Constants Tests
// =============================================================================

TEST_CASE("envelope_utils: constants have correct values", "[primitives][envelope_utils]") {
    REQUIRE(kEnvelopeIdleThreshold == Approx(1e-4f));
    REQUIRE(kMinEnvelopeTimeMs == Approx(0.1f));
    REQUIRE(kMaxEnvelopeTimeMs == Approx(10000.0f));
    REQUIRE(kSustainSmoothTimeMs == Approx(5.0f));
    REQUIRE(kDefaultTargetRatioA == Approx(0.3f));
    REQUIRE(kDefaultTargetRatioDR == Approx(0.0001f));
    REQUIRE(kLinearTargetRatio == Approx(100.0f));
}

// =============================================================================
// Enumeration Tests
// =============================================================================

TEST_CASE("envelope_utils: EnvCurve enum values", "[primitives][envelope_utils]") {
    REQUIRE(static_cast<uint8_t>(EnvCurve::Exponential) == 0);
    REQUIRE(static_cast<uint8_t>(EnvCurve::Linear) == 1);
    REQUIRE(static_cast<uint8_t>(EnvCurve::Logarithmic) == 2);
}

TEST_CASE("envelope_utils: RetriggerMode enum values", "[primitives][envelope_utils]") {
    REQUIRE(static_cast<uint8_t>(RetriggerMode::Hard) == 0);
    REQUIRE(static_cast<uint8_t>(RetriggerMode::Legato) == 1);
}

// =============================================================================
// StageCoefficients Tests
// =============================================================================

TEST_CASE("envelope_utils: StageCoefficients default initialization", "[primitives][envelope_utils]") {
    StageCoefficients sc;
    REQUIRE(sc.coef == 0.0f);
    REQUIRE(sc.base == 0.0f);
}

// =============================================================================
// calcEnvCoefficients Tests
// =============================================================================

TEST_CASE("envelope_utils: calcEnvCoefficients produces valid coefficients for rising curve", "[primitives][envelope_utils]") {
    auto coeffs = calcEnvCoefficients(10.0f, 44100.0f, 1.0f, kDefaultTargetRatioA, true);

    // Coefficient must be in (0, 1) for convergent one-pole filter
    REQUIRE(coeffs.coef > 0.0f);
    REQUIRE(coeffs.coef < 1.0f);

    // Base must be positive for rising curve to target 1.0
    REQUIRE(coeffs.base > 0.0f);
}

TEST_CASE("envelope_utils: calcEnvCoefficients produces valid coefficients for falling curve", "[primitives][envelope_utils]") {
    auto coeffs = calcEnvCoefficients(50.0f, 44100.0f, 0.0f, kDefaultTargetRatioDR, false);

    REQUIRE(coeffs.coef > 0.0f);
    REQUIRE(coeffs.coef < 1.0f);

    // Base must be negative for falling curve to target 0.0
    REQUIRE(coeffs.base < 0.0f);
}

TEST_CASE("envelope_utils: calcEnvCoefficients clamps rate to minimum 1 sample", "[primitives][envelope_utils]") {
    // Very short time that would yield rate < 1
    auto coeffs = calcEnvCoefficients(0.001f, 44100.0f, 1.0f, kDefaultTargetRatioA, true);

    // Should still produce valid coefficients (no division by zero)
    REQUIRE(coeffs.coef > 0.0f);
    REQUIRE(coeffs.coef < 1.0f);
    REQUIRE(std::isfinite(coeffs.base));
}

TEST_CASE("envelope_utils: calcEnvCoefficients with linear target ratio", "[primitives][envelope_utils]") {
    // Linear curve uses a large target ratio (100.0) for near-linear behavior
    auto coeffs = calcEnvCoefficients(10.0f, 44100.0f, 1.0f, kLinearTargetRatio, true);

    REQUIRE(coeffs.coef > 0.0f);
    REQUIRE(coeffs.coef < 1.0f);
    REQUIRE(coeffs.base > 0.0f);
}

TEST_CASE("envelope_utils: calcEnvCoefficients one-pole converges to target", "[primitives][envelope_utils]") {
    // Simulate a rising curve from 0.0 to 1.0
    auto coeffs = calcEnvCoefficients(10.0f, 44100.0f, 1.0f, kDefaultTargetRatioA, true);

    double output = 0.0;  // the coefficients are double (BR-119)
    int numSamples = static_cast<int>(10.0f * 0.001f * 44100.0f); // 441 samples

    for (int i = 0; i < numSamples; ++i) {
        output = coeffs.base + output * coeffs.coef;
    }

    // After the configured time, the output should be close to the target
    REQUIRE(output > 0.8f);
    REQUIRE(output <= 1.0f + 0.01f); // May slightly overshoot with target ratio
}

// =============================================================================
// Target Ratio Helper Tests
// =============================================================================

TEST_CASE("envelope_utils: getAttackTargetRatio returns correct values", "[primitives][envelope_utils]") {
    REQUIRE(getAttackTargetRatio(EnvCurve::Exponential) == Approx(kDefaultTargetRatioA));
    REQUIRE(getAttackTargetRatio(EnvCurve::Linear) == Approx(kLinearTargetRatio));
    REQUIRE(getAttackTargetRatio(EnvCurve::Logarithmic) == Approx(kDefaultTargetRatioA));
}

TEST_CASE("envelope_utils: getDecayTargetRatio returns correct values", "[primitives][envelope_utils]") {
    REQUIRE(getDecayTargetRatio(EnvCurve::Exponential) == Approx(kDefaultTargetRatioDR));
    REQUIRE(getDecayTargetRatio(EnvCurve::Linear) == Approx(kLinearTargetRatio));
    REQUIRE(getDecayTargetRatio(EnvCurve::Logarithmic) == Approx(kDefaultTargetRatioDR));
}

// =============================================================================
// BR-119: coefficient precision at long times and high rates
// =============================================================================
// 1 - coef is about log((1+r)/r) / (t fs): at 120 s / 192 kHz a few float ulps
// below 1.0, so a float coefficient quantises it by up to 50 %.

TEST_CASE("BR-119 calcEnvCoefficients: 1 - coef keeps its precision at 120 s / 192 kHz",
          "[primitives][envelope_utils][sample_rate]") {
    const float rates[] = {44100.0f, 48000.0f, 88200.0f, 96000.0f, 176400.0f, 192000.0f};
    const float timesMs[] = {1000.0f, 30000.0f, 120000.0f};
    const float ratios[] = {kDefaultTargetRatioA, kDefaultTargetRatioDR};

    for (const float fs : rates) {
        for (const float timeMs : timesMs) {
            for (const float ratio : ratios) {
                INFO("fs " << fs << " Hz, t " << timeMs << " ms, ratio " << ratio);
                const auto coeffs = calcEnvCoefficients(timeMs, fs, 1.0f, ratio, true);
                const long double r = static_cast<long double>(ratio);
                const long double rate = static_cast<long double>(timeMs) * 0.001L *
                                         static_cast<long double>(fs);
                const long double expected = -std::expm1(-std::log((1.0L + r) / r) / rate);
                const long double actual = 1.0L - static_cast<long double>(coeffs.coef);
                INFO("1 - coef " << static_cast<double>(actual) << ", expected "
                                 << static_cast<double>(expected));
                CHECK(std::abs(actual - expected) <= 1e-6L * expected);
            }
        }
    }

    // The Linear ratio (100) at 2 s / 192 kHz: 1 - coef is about 2.6e-8, below
    // half a float ulp under 1.0. The coefficient must still be below 1.
    const auto linear = calcEnvCoefficients(2000.0f, 192000.0f, 1.0f, kLinearTargetRatio, true);
    CHECK(linear.coef < 1.0);
}

}} // namespace KRATE_UNITY_ID
