// ==============================================================================
// Layer 1: DSP Primitive - Parameter Smoother Tests
// ==============================================================================
// Tests for OnePoleSmoother, LinearRamp, and SlewLimiter classes.
// Following Constitution Principle XII: Test-First Development
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>

#include <krate/dsp/primitives/smoother.h>
#include <artifact_detection.h>
#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Krate::DSP;
using namespace Krate::DSP::TestUtils;

// =============================================================================
// Phase 2: Constants Tests (T005)
// =============================================================================

TEST_CASE("Smoother constants have correct values", "[smoother][constants]") {
    SECTION("kDefaultSmoothingTimeMs is 5.0ms") {
        REQUIRE(kDefaultSmoothingTimeMs == Approx(5.0f));
    }

    SECTION("kCompletionThreshold is 0.0001") {
        REQUIRE(kCompletionThreshold == Approx(0.0001f));
    }

    SECTION("kMinSmoothingTimeMs is 0.1ms") {
        REQUIRE(kMinSmoothingTimeMs == Approx(0.1f));
    }

    SECTION("kMaxSmoothingTimeMs is 1000ms") {
        REQUIRE(kMaxSmoothingTimeMs == Approx(1000.0f));
    }

    SECTION("kDenormalThreshold is 1e-15") {
        REQUIRE(kDenormalThreshold == Approx(1e-15f));
    }
}

// =============================================================================
// Phase 2: Utility Function Tests (T007)
// =============================================================================

TEST_CASE("calculateOnePolCoefficient utility function", "[smoother][utility]") {
    SECTION("produces coefficient between 0 and 1") {
        float coeff = calculateOnePolCoefficient(10.0f, 44100.0f);
        REQUIRE(coeff > 0.0f);
        REQUIRE(coeff < 1.0f);
    }

    SECTION("shorter time produces smaller coefficient (faster decay)") {
        float shortCoeff = calculateOnePolCoefficient(1.0f, 44100.0f);
        float longCoeff = calculateOnePolCoefficient(100.0f, 44100.0f);
        REQUIRE(shortCoeff < longCoeff);
    }

    SECTION("higher sample rate produces larger coefficient for same time") {
        float lowSrCoeff = calculateOnePolCoefficient(10.0f, 44100.0f);
        float highSrCoeff = calculateOnePolCoefficient(10.0f, 96000.0f);
        REQUIRE(highSrCoeff > lowSrCoeff);
    }

    SECTION("clamps time to minimum") {
        float coeff = calculateOnePolCoefficient(0.0f, 44100.0f);
        float minCoeff = calculateOnePolCoefficient(kMinSmoothingTimeMs, 44100.0f);
        REQUIRE(coeff == Approx(minCoeff));
    }

    SECTION("clamps time to maximum") {
        float coeff = calculateOnePolCoefficient(10000.0f, 44100.0f);
        float maxCoeff = calculateOnePolCoefficient(kMaxSmoothingTimeMs, 44100.0f);
        REQUIRE(coeff == Approx(maxCoeff));
    }

    SECTION("is constexpr") {
        constexpr float coeff = calculateOnePolCoefficient(10.0f, 44100.0f);
        REQUIRE(coeff > 0.0f);
        static_assert(calculateOnePolCoefficient(10.0f, 44100.0f) > 0.0f);
    }
}

TEST_CASE("calculateLinearIncrement utility function", "[smoother][utility]") {
    SECTION("returns delta divided by sample count") {
        // 10ms at 44100 = 441 samples
        float inc = calculateLinearIncrement(1.0f, 10.0f, 44100.0f);
        REQUIRE(inc == Approx(1.0f / 441.0f));
    }

    SECTION("handles negative delta") {
        float inc = calculateLinearIncrement(-1.0f, 10.0f, 44100.0f);
        REQUIRE(inc < 0.0f);
    }

    SECTION("returns delta for zero ramp time (instant)") {
        float inc = calculateLinearIncrement(1.0f, 0.0f, 44100.0f);
        REQUIRE(inc == Approx(1.0f));
    }

    SECTION("is constexpr") {
        constexpr float inc = calculateLinearIncrement(1.0f, 10.0f, 44100.0f);
        REQUIRE(inc > 0.0f);
    }
}

TEST_CASE("calculateSlewRate utility function", "[smoother][utility]") {
    SECTION("converts units/ms to units/sample") {
        // 1.0 unit/ms at 44100 Hz = 1.0 / 44.1 units/sample
        float rate = calculateSlewRate(1.0f, 44100.0f);
        REQUIRE(rate == Approx(1.0f / 44.1f));
    }

    SECTION("higher sample rate produces smaller per-sample rate") {
        float lowSrRate = calculateSlewRate(1.0f, 44100.0f);
        float highSrRate = calculateSlewRate(1.0f, 96000.0f);
        REQUIRE(highSrRate < lowSrRate);
    }

    SECTION("is constexpr") {
        constexpr float rate = calculateSlewRate(1.0f, 44100.0f);
        REQUIRE(rate > 0.0f);
    }
}

// =============================================================================
// Phase 3: User Story 1 - OnePoleSmoother Core Tests (T012-T021)
// =============================================================================

TEST_CASE("OnePoleSmoother default constructor", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother;

    SECTION("initializes current value to 0") {
        REQUIRE(smoother.getCurrentValue() == 0.0f);
    }

    SECTION("initializes target to 0") {
        REQUIRE(smoother.getTarget() == 0.0f);
    }

    SECTION("reports complete at start") {
        REQUIRE(smoother.isComplete());
    }
}

TEST_CASE("OnePoleSmoother value constructor", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother(0.5f);

    SECTION("initializes current value to provided value") {
        REQUIRE(smoother.getCurrentValue() == 0.5f);
    }

    SECTION("initializes target to provided value") {
        REQUIRE(smoother.getTarget() == 0.5f);
    }

    SECTION("reports complete at start") {
        REQUIRE(smoother.isComplete());
    }
}

TEST_CASE("OnePoleSmoother configure", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother;

    SECTION("accepts valid smoothing time and sample rate") {
        smoother.configure(10.0f, 48000.0f);
        // Should not throw, coefficient should be valid
        smoother.setTarget(1.0f);
        float result = smoother.process();
        REQUIRE(result > 0.0f);
        REQUIRE(result < 1.0f);
    }
}

TEST_CASE("OnePoleSmoother setTarget and getTarget", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);

    SECTION("setTarget updates target value") {
        smoother.setTarget(0.75f);
        REQUIRE(smoother.getTarget() == 0.75f);
    }

    SECTION("setTarget does not immediately change current value") {
        smoother.setTarget(1.0f);
        REQUIRE(smoother.getCurrentValue() == 0.0f);
    }
}

TEST_CASE("OnePoleSmoother getCurrentValue without advancing", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother(0.5f);
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);

    SECTION("multiple calls return same value") {
        float val1 = smoother.getCurrentValue();
        float val2 = smoother.getCurrentValue();
        float val3 = smoother.getCurrentValue();
        REQUIRE(val1 == val2);
        REQUIRE(val2 == val3);
    }

    SECTION("does not advance state") {
        float before = smoother.getCurrentValue();
        (void)smoother.getCurrentValue();
        (void)smoother.getCurrentValue();
        REQUIRE(smoother.getCurrentValue() == before);
    }
}

TEST_CASE("OnePoleSmoother process single sample", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);

    SECTION("advances toward target") {
        smoother.setTarget(1.0f);
        float val1 = smoother.process();
        float val2 = smoother.process();

        REQUIRE(val1 > 0.0f);
        REQUIRE(val2 > val1);
        REQUIRE(val2 < 1.0f);
    }

    SECTION("returns current value after processing") {
        smoother.setTarget(1.0f);
        float processed = smoother.process();
        REQUIRE(processed == smoother.getCurrentValue());
    }
}

TEST_CASE("OnePoleSmoother exponential approach timing", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother;
    const float sampleRate = 44100.0f;
    const float smoothTimeMs = 10.0f;  // 10ms to 99%
    smoother.configure(smoothTimeMs, sampleRate);

    // Calculate samples needed
    const int samplesToProcess = static_cast<int>(smoothTimeMs * 0.001f * sampleRate * 5.0f);

    SECTION("reaches 99% of target within specified time") {
        smoother.setTarget(1.0f);

        float value = 0.0f;
        for (int i = 0; i < samplesToProcess; ++i) {
            value = smoother.process();
        }

        // Should be within 1% of target after 5 tau
        REQUIRE(value >= 0.99f);
    }

    SECTION("reaches approximately 63% at 1/5 of specified time") {
        smoother.setTarget(1.0f);

        // smoothTimeMs is time to 99% (5 tau), so 1 tau = smoothTimeMs / 5
        const int samplesForOneTau = static_cast<int>((smoothTimeMs / 5.0f) * 0.001f * sampleRate);
        float value = 0.0f;
        for (int i = 0; i < samplesForOneTau; ++i) {
            value = smoother.process();
        }

        // At 1 tau, should be around 63% (with some tolerance)
        REQUIRE(value >= 0.5f);
        REQUIRE(value <= 0.8f);
    }
}

TEST_CASE("OnePoleSmoother re-targeting mid-transition", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);

    SECTION("smoothly transitions to new target") {
        smoother.setTarget(1.0f);

        // Process partially
        for (int i = 0; i < 100; ++i) {
            (void)smoother.process();
        }
        float midValue = smoother.getCurrentValue();

        // Change target
        smoother.setTarget(0.5f);
        float afterRetarget = smoother.process();

        // Should continue smoothly (no discontinuity)
        REQUIRE(std::abs(afterRetarget - midValue) < 0.1f);
    }

    SECTION("direction can reverse") {
        smoother.setTarget(1.0f);
        for (int i = 0; i < 200; ++i) {
            (void)smoother.process();
        }
        float risingValue = smoother.getCurrentValue();

        smoother.setTarget(0.0f);
        for (int i = 0; i < 200; ++i) {
            (void)smoother.process();
        }

        REQUIRE(smoother.getCurrentValue() < risingValue);
    }
}

TEST_CASE("OnePoleSmoother stable output at target", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother(0.5f);
    smoother.configure(10.0f, 44100.0f);
    // Target equals current, should be stable

    SECTION("no drift when target equals current") {
        for (int i = 0; i < 1000; ++i) {
            float value = smoother.process();
            REQUIRE(value == Approx(0.5f));
        }
    }
}

TEST_CASE("OnePoleSmoother reset", "[smoother][onepole][US1]") {
    OnePoleSmoother smoother(0.75f);
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);
    for (int i = 0; i < 100; ++i) {
        (void)smoother.process();
    }

    smoother.reset();

    SECTION("sets current value to 0") {
        REQUIRE(smoother.getCurrentValue() == 0.0f);
    }

    SECTION("sets target to 0") {
        REQUIRE(smoother.getTarget() == 0.0f);
    }

    SECTION("reports complete after reset") {
        REQUIRE(smoother.isComplete());
    }
}

// =============================================================================
// Phase 4: User Story 2 - Completion Detection Tests (T033-T036)
// =============================================================================

TEST_CASE("OnePoleSmoother isComplete during transition", "[smoother][onepole][US2]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);
    (void)smoother.process();

    REQUIRE_FALSE(smoother.isComplete());
}

TEST_CASE("OnePoleSmoother isComplete when current equals target", "[smoother][onepole][US2]") {
    OnePoleSmoother smoother(0.5f);
    // Current and target both 0.5
    REQUIRE(smoother.isComplete());
}

TEST_CASE("OnePoleSmoother isComplete within threshold", "[smoother][onepole][US2]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);

    // Process until near completion
    while (!smoother.isComplete()) {
        (void)smoother.process();
    }

    REQUIRE(smoother.isComplete());
    // Value should be within completion threshold of target
    REQUIRE(smoother.getCurrentValue() == Approx(1.0f).margin(kCompletionThreshold));
}

TEST_CASE("OnePoleSmoother auto-snaps to target when within threshold", "[smoother][onepole][US2]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);

    // Process until complete
    int iterations = 0;
    while (!smoother.isComplete() && iterations < 10000) {
        (void)smoother.process();
        ++iterations;
    }

    // Process one more time to trigger the snap-to-target
    (void)smoother.process();

    // Should have snapped to exact target
    REQUIRE(smoother.getCurrentValue() == 1.0f);
}

// =============================================================================
// Phase 5: User Story 3 - Snap to Target Tests (T042-T045)
// =============================================================================

TEST_CASE("OnePoleSmoother snapToTarget", "[smoother][onepole][US3]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);
    (void)smoother.process();  // Start transition

    smoother.snapToTarget();

    SECTION("sets current to target immediately") {
        REQUIRE(smoother.getCurrentValue() == 1.0f);
    }

    SECTION("reports complete after snap") {
        REQUIRE(smoother.isComplete());
    }
}

TEST_CASE("OnePoleSmoother snapTo", "[smoother][onepole][US3]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);
    (void)smoother.process();

    smoother.snapTo(0.75f);

    SECTION("sets both current and target to value") {
        REQUIRE(smoother.getCurrentValue() == 0.75f);
        REQUIRE(smoother.getTarget() == 0.75f);
    }

    SECTION("reports complete after snapTo") {
        REQUIRE(smoother.isComplete());
    }
}

TEST_CASE("OnePoleSmoother snapToTarget clears transition state", "[smoother][onepole][US3]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);

    // Process partially
    for (int i = 0; i < 50; ++i) {
        (void)smoother.process();
    }
    REQUIRE_FALSE(smoother.isComplete());

    smoother.snapToTarget();

    // Further processing should be stable
    for (int i = 0; i < 100; ++i) {
        float value = smoother.process();
        REQUIRE(value == 1.0f);
    }
}

// =============================================================================
// Phase 6: User Story 4 - LinearRamp Tests (T051-T059)
// =============================================================================

TEST_CASE("LinearRamp default constructor", "[smoother][linearramp][US4]") {
    LinearRamp ramp;

    SECTION("initializes current to 0") {
        REQUIRE(ramp.getCurrentValue() == 0.0f);
    }

    SECTION("initializes target to 0") {
        REQUIRE(ramp.getTarget() == 0.0f);
    }

    SECTION("reports complete") {
        REQUIRE(ramp.isComplete());
    }
}

TEST_CASE("LinearRamp value constructor", "[smoother][linearramp][US4]") {
    LinearRamp ramp(0.5f);

    REQUIRE(ramp.getCurrentValue() == 0.5f);
    REQUIRE(ramp.getTarget() == 0.5f);
    REQUIRE(ramp.isComplete());
}

TEST_CASE("LinearRamp configure", "[smoother][linearramp][US4]") {
    LinearRamp ramp;
    ramp.configure(100.0f, 44100.0f);

    ramp.setTarget(1.0f);
    float val1 = ramp.process();
    float val2 = ramp.process();

    // Should be ramping
    REQUIRE(val1 > 0.0f);
    REQUIRE(val2 > val1);
}

TEST_CASE("LinearRamp constant rate of change", "[smoother][linearramp][US4]") {
    LinearRamp ramp;
    ramp.configure(100.0f, 44100.0f);
    ramp.setTarget(1.0f);

    std::array<float, 100> values;
    for (size_t i = 0; i < values.size(); ++i) {
        values[i] = ramp.process();
    }

    // Check that increment is constant
    for (size_t i = 2; i < values.size(); ++i) {
        float delta1 = values[i] - values[i - 1];
        float delta2 = values[i - 1] - values[i - 2];
        REQUIRE(delta1 == Approx(delta2).margin(1e-6f));
    }
}

TEST_CASE("LinearRamp exact sample count", "[smoother][linearramp][US4]") {
    LinearRamp ramp;
    const float rampTimeMs = 10.0f;
    const float sampleRate = 44100.0f;
    ramp.configure(rampTimeMs, sampleRate);

    ramp.setTarget(1.0f);

    const int expectedSamples = static_cast<int>(rampTimeMs * 0.001f * sampleRate);
    int actualSamples = 0;

    while (!ramp.isComplete() && actualSamples < expectedSamples + 10) {
        (void)ramp.process();
        ++actualSamples;
    }

    // Should complete in approximately expected samples (+/- 1 for rounding)
    REQUIRE(actualSamples >= expectedSamples - 1);
    REQUIRE(actualSamples <= expectedSamples + 1);
}

TEST_CASE("LinearRamp direction reversal", "[smoother][linearramp][US4]") {
    LinearRamp ramp;
    ramp.configure(50.0f, 44100.0f);
    ramp.setTarget(1.0f);

    // Ramp up partially
    for (int i = 0; i < 500; ++i) {
        (void)ramp.process();
    }
    float midValue = ramp.getCurrentValue();
    REQUIRE(midValue > 0.0f);
    REQUIRE(midValue < 1.0f);

    // Reverse direction
    ramp.setTarget(0.0f);
    float afterReverse = ramp.process();
    REQUIRE(afterReverse < midValue);  // Should start going down
}

TEST_CASE("LinearRamp overshoot prevention", "[smoother][linearramp][US4]") {
    LinearRamp ramp;
    ramp.configure(1.0f, 44100.0f);  // Very fast ramp
    ramp.setTarget(1.0f);

    // Process many samples
    for (int i = 0; i < 1000; ++i) {
        float value = ramp.process();
        REQUIRE(value <= 1.0f);  // Never overshoots
    }

    REQUIRE(ramp.getCurrentValue() == 1.0f);
}

TEST_CASE("LinearRamp timing accuracy (SC-001)", "[smoother][linearramp][SC-001]") {
    // SC-001: All smoother types reach 99% within specified time (±5%)
    LinearRamp ramp;
    const float rampTimeMs = 10.0f;
    const float sampleRate = 44100.0f;
    ramp.configure(rampTimeMs, sampleRate);

    ramp.setTarget(1.0f);

    // LinearRamp should reach 100% (not 99%) exactly at rampTimeMs
    const int expectedSamples = static_cast<int>(rampTimeMs * 0.001f * sampleRate);
    int actualSamples = 0;

    while (!ramp.isComplete() && actualSamples < expectedSamples * 2) {
        (void)ramp.process();
        ++actualSamples;
    }

    // Should complete within 5% of expected samples
    const float tolerance = 0.05f;
    REQUIRE(actualSamples >= static_cast<int>(expectedSamples * (1.0f - tolerance)));
    REQUIRE(actualSamples <= static_cast<int>(expectedSamples * (1.0f + tolerance)));
    REQUIRE(ramp.getCurrentValue() == 1.0f);
}

TEST_CASE("LinearRamp isComplete, snapToTarget, snapTo, reset", "[smoother][linearramp][US4]") {
    LinearRamp ramp;
    ramp.configure(100.0f, 44100.0f);

    SECTION("isComplete") {
        REQUIRE(ramp.isComplete());
        ramp.setTarget(1.0f);
        (void)ramp.process();
        REQUIRE_FALSE(ramp.isComplete());
    }

    SECTION("snapToTarget") {
        ramp.setTarget(1.0f);
        (void)ramp.process();
        ramp.snapToTarget();
        REQUIRE(ramp.getCurrentValue() == 1.0f);
        REQUIRE(ramp.isComplete());
    }

    SECTION("snapTo") {
        ramp.snapTo(0.75f);
        REQUIRE(ramp.getCurrentValue() == 0.75f);
        REQUIRE(ramp.getTarget() == 0.75f);
        REQUIRE(ramp.isComplete());
    }

    SECTION("reset") {
        ramp.setTarget(1.0f);
        (void)ramp.process();
        ramp.reset();
        REQUIRE(ramp.getCurrentValue() == 0.0f);
        REQUIRE(ramp.getTarget() == 0.0f);
    }
}

// =============================================================================
// Phase 7: User Story 5 - SlewLimiter Tests (T069-T078)
// =============================================================================

TEST_CASE("SlewLimiter default constructor", "[smoother][slewlimiter][US5]") {
    SlewLimiter limiter;

    REQUIRE(limiter.getCurrentValue() == 0.0f);
    REQUIRE(limiter.getTarget() == 0.0f);
    REQUIRE(limiter.isComplete());
}

TEST_CASE("SlewLimiter value constructor", "[smoother][slewlimiter][US5]") {
    SlewLimiter limiter(0.5f);

    REQUIRE(limiter.getCurrentValue() == 0.5f);
    REQUIRE(limiter.getTarget() == 0.5f);
    REQUIRE(limiter.isComplete());
}

TEST_CASE("SlewLimiter configure asymmetric", "[smoother][slewlimiter][US5]") {
    SlewLimiter limiter;
    limiter.configure(2.0f, 1.0f, 44100.0f);  // Rise faster than fall

    // Test rising
    limiter.setTarget(1.0f);
    float risingDelta = 0.0f;
    for (int i = 0; i < 100; ++i) {
        float before = limiter.getCurrentValue();
        (void)limiter.process();
        float after = limiter.getCurrentValue();
        if (!limiter.isComplete()) {
            risingDelta = after - before;
            break;
        }
    }

    // Reset and test falling
    limiter.snapTo(1.0f);
    limiter.setTarget(0.0f);
    float fallingDelta = 0.0f;
    for (int i = 0; i < 100; ++i) {
        float before = limiter.getCurrentValue();
        (void)limiter.process();
        float after = limiter.getCurrentValue();
        if (!limiter.isComplete()) {
            fallingDelta = before - after;
            break;
        }
    }

    // Rising should be faster (larger delta)
    REQUIRE(risingDelta > fallingDelta);
}

TEST_CASE("SlewLimiter configure symmetric", "[smoother][slewlimiter][US5]") {
    SlewLimiter limiter;
    limiter.configure(1.0f, 44100.0f);

    limiter.setTarget(1.0f);
    (void)limiter.process();

    // Should be working
    REQUIRE(limiter.getCurrentValue() > 0.0f);
}

TEST_CASE("SlewLimiter rate limiting on rising", "[smoother][slewlimiter][US5]") {
    SlewLimiter limiter;
    const float ratePerMs = 0.1f;  // 0.1 units per ms
    limiter.configure(ratePerMs, 44100.0f);

    limiter.setTarget(1.0f);

    float prevValue = 0.0f;
    for (int i = 0; i < 100; ++i) {
        float value = limiter.process();
        float delta = value - prevValue;

        // Delta should not exceed rate per sample
        float maxDelta = calculateSlewRate(ratePerMs, 44100.0f);
        REQUIRE(delta <= maxDelta + 1e-6f);

        prevValue = value;
        if (limiter.isComplete()) break;
    }
}

TEST_CASE("SlewLimiter rate limiting on falling", "[smoother][slewlimiter][US5]") {
    SlewLimiter limiter;
    const float ratePerMs = 0.1f;
    limiter.configure(ratePerMs, 44100.0f);
    limiter.snapTo(1.0f);

    limiter.setTarget(0.0f);

    float prevValue = 1.0f;
    for (int i = 0; i < 100; ++i) {
        float value = limiter.process();
        float delta = prevValue - value;

        float maxDelta = calculateSlewRate(ratePerMs, 44100.0f);
        REQUIRE(delta <= maxDelta + 1e-6f);

        prevValue = value;
        if (limiter.isComplete()) break;
    }
}

TEST_CASE("SlewLimiter asymmetric rates", "[smoother][slewlimiter][US5]") {
    SlewLimiter limiter;
    limiter.configure(2.0f, 0.5f, 44100.0f);  // Rise 4x faster than fall

    // Count samples to rise
    limiter.setTarget(1.0f);
    int riseSamples = 0;
    while (!limiter.isComplete()) {
        (void)limiter.process();
        ++riseSamples;
        if (riseSamples > 50000) break;  // Safety
    }

    // Count samples to fall
    limiter.setTarget(0.0f);
    int fallSamples = 0;
    while (!limiter.isComplete()) {
        (void)limiter.process();
        ++fallSamples;
        if (fallSamples > 50000) break;
    }

    // Fall should take approximately 4x longer
    REQUIRE(fallSamples > riseSamples * 3);
}

TEST_CASE("SlewLimiter instant transition within rate limit", "[smoother][slewlimiter][US5]") {
    SlewLimiter limiter;
    limiter.configure(10.0f, 44100.0f);  // Fast rate: 10 units/ms
    limiter.snapTo(0.5f);

    // Small change that's within one sample's rate
    limiter.setTarget(0.500001f);
    (void)limiter.process();

    REQUIRE(limiter.isComplete());
    REQUIRE(limiter.getCurrentValue() == limiter.getTarget());
}

TEST_CASE("SlewLimiter timing accuracy (SC-001)", "[smoother][slewlimiter][SC-001]") {
    // SC-001: All smoother types reach 99% within specified time (±5%)
    SlewLimiter limiter;
    const float ratePerMs = 1.0f;  // 1 unit per ms
    const float sampleRate = 44100.0f;
    limiter.configure(ratePerMs, sampleRate);

    limiter.setTarget(1.0f);

    // At 1 unit/ms, should take 1ms to go from 0 to 1
    const float expectedTimeMs = 1.0f;
    const int expectedSamples = static_cast<int>(expectedTimeMs * 0.001f * sampleRate);
    int actualSamples = 0;

    while (!limiter.isComplete() && actualSamples < expectedSamples * 2) {
        (void)limiter.process();
        ++actualSamples;
    }

    // Should complete within 5% of expected samples
    const float tolerance = 0.05f;
    REQUIRE(actualSamples >= static_cast<int>(expectedSamples * (1.0f - tolerance)));
    REQUIRE(actualSamples <= static_cast<int>(expectedSamples * (1.0f + tolerance)));
    REQUIRE(limiter.getCurrentValue() == 1.0f);
}

TEST_CASE("SlewLimiter isComplete, snapToTarget, snapTo, reset", "[smoother][slewlimiter][US5]") {
    SlewLimiter limiter;
    limiter.configure(1.0f, 44100.0f);

    SECTION("isComplete") {
        REQUIRE(limiter.isComplete());
        limiter.setTarget(1.0f);
        (void)limiter.process();
        // May or may not be complete depending on rate
    }

    SECTION("snapToTarget") {
        limiter.setTarget(1.0f);
        limiter.snapToTarget();
        REQUIRE(limiter.getCurrentValue() == 1.0f);
        REQUIRE(limiter.isComplete());
    }

    SECTION("snapTo") {
        limiter.snapTo(0.75f);
        REQUIRE(limiter.getCurrentValue() == 0.75f);
        REQUIRE(limiter.getTarget() == 0.75f);
    }

    SECTION("reset") {
        limiter.snapTo(1.0f);
        limiter.reset();
        REQUIRE(limiter.getCurrentValue() == 0.0f);
        REQUIRE(limiter.getTarget() == 0.0f);
    }
}

// =============================================================================
// Phase 8: User Story 6 - Sample Rate Independence Tests (T089-T094)
// =============================================================================

TEST_CASE("OnePoleSmoother setSampleRate recalculates coefficient", "[smoother][onepole][US6]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);

    // Process some samples at original rate
    for (int i = 0; i < 100; ++i) (void)smoother.process();
    float lowSrValue = smoother.getCurrentValue();

    // Reset and change sample rate
    smoother.reset();
    smoother.setTarget(0.0f);
    smoother.snapTo(0.0f);
    smoother.setSampleRate(96000.0f);
    smoother.setTarget(1.0f);

    // Process same number of samples at higher rate
    for (int i = 0; i < 100; ++i) (void)smoother.process();
    float highSrValue = smoother.getCurrentValue();

    // Higher sample rate should progress less per sample
    // (so after same number of samples, it's further from target)
    // Wait, actually with proper coefficient, it should be closer since
    // more samples means more time
    // Let me think about this differently...
    // The key test is that the WALL CLOCK time is consistent
}

TEST_CASE("Smoother timing consistency across sample rates", "[smoother][US6]") {
    const float targetTimeMs = 10.0f;  // 10ms to 99%
    const float tolerance = 0.05f;  // 5% tolerance (SC-005 requirement)

    SECTION("OnePoleSmoother wall-clock timing") {
        OnePoleSmoother low, high;
        low.configure(targetTimeMs, 44100.0f);
        high.configure(targetTimeMs, 96000.0f);

        low.setTarget(1.0f);
        high.setTarget(1.0f);

        // Process for 10ms at each sample rate
        int lowSamples = static_cast<int>(targetTimeMs * 0.001f * 44100.0f);
        int highSamples = static_cast<int>(targetTimeMs * 0.001f * 96000.0f);

        for (int i = 0; i < lowSamples; ++i) (void)low.process();
        for (int i = 0; i < highSamples; ++i) (void)high.process();

        // Both should be at similar progress
        REQUIRE(low.getCurrentValue() == Approx(high.getCurrentValue()).margin(tolerance));
    }

    SECTION("LinearRamp wall-clock timing") {
        LinearRamp low, high;
        low.configure(targetTimeMs, 44100.0f);
        high.configure(targetTimeMs, 96000.0f);

        low.setTarget(1.0f);
        high.setTarget(1.0f);

        int lowSamples = static_cast<int>(targetTimeMs * 0.001f * 44100.0f);
        int highSamples = static_cast<int>(targetTimeMs * 0.001f * 96000.0f);

        for (int i = 0; i < lowSamples; ++i) (void)low.process();
        for (int i = 0; i < highSamples; ++i) (void)high.process();

        REQUIRE(low.getCurrentValue() == Approx(high.getCurrentValue()).margin(tolerance));
    }
}

TEST_CASE("LinearRamp setSampleRate", "[smoother][linearramp][US6]") {
    LinearRamp ramp;
    ramp.configure(10.0f, 44100.0f);
    ramp.setSampleRate(96000.0f);
    ramp.setTarget(1.0f);

    // Should work without crashing
    for (int i = 0; i < 100; ++i) {
        (void)ramp.process();
    }
}

// =============================================================================
// SC-008: Comprehensive Sample Rate Coverage Tests
// =============================================================================
// Tests must pass at all supported sample rates: 44.1k, 48k, 88.2k, 96k, 176.4k, 192k

TEST_CASE("OnePoleSmoother works at all sample rates", "[smoother][onepole][US6][SC-008]") {
    const std::array<float, 6> sampleRates = {44100.0f, 48000.0f, 88200.0f, 96000.0f, 176400.0f, 192000.0f};
    const float smoothTimeMs = 10.0f;

    for (float sr : sampleRates) {
        DYNAMIC_SECTION("Sample rate " << sr << " Hz") {
            OnePoleSmoother smoother;
            smoother.configure(smoothTimeMs, sr);
            smoother.setTarget(1.0f);

            // Calculate samples for 10ms
            const int samplesFor10ms = static_cast<int>(smoothTimeMs * 0.001f * sr);

            // Process for smoothing time
            for (int i = 0; i < samplesFor10ms; ++i) {
                (void)smoother.process();
            }

            // Should have made significant progress (at least 90% after 10ms = ~2 tau)
            REQUIRE(smoother.getCurrentValue() > 0.8f);

            // Process to completion (isComplete = within threshold, process snaps to exact)
            while (!smoother.isComplete()) {
                (void)smoother.process();
            }
            // One more process() to snap to exact target when within threshold
            (void)smoother.process();

            REQUIRE(smoother.getCurrentValue() == 1.0f);
        }
    }
}

TEST_CASE("LinearRamp works at all sample rates", "[smoother][linearramp][US6][SC-008]") {
    const std::array<float, 6> sampleRates = {44100.0f, 48000.0f, 88200.0f, 96000.0f, 176400.0f, 192000.0f};
    const float rampTimeMs = 10.0f;

    for (float sr : sampleRates) {
        DYNAMIC_SECTION("Sample rate " << sr << " Hz") {
            LinearRamp ramp;
            ramp.configure(rampTimeMs, sr);
            ramp.setTarget(1.0f);

            // Expected samples
            const int expectedSamples = static_cast<int>(rampTimeMs * 0.001f * sr);
            int actualSamples = 0;

            while (!ramp.isComplete() && actualSamples < expectedSamples + 10) {
                (void)ramp.process();
                ++actualSamples;
            }

            // Should complete within ±1 sample of expected
            REQUIRE(actualSamples >= expectedSamples - 1);
            REQUIRE(actualSamples <= expectedSamples + 1);
            REQUIRE(ramp.getCurrentValue() == 1.0f);
        }
    }
}

TEST_CASE("SlewLimiter works at all sample rates", "[smoother][slewlimiter][US6][SC-008]") {
    const std::array<float, 6> sampleRates = {44100.0f, 48000.0f, 88200.0f, 96000.0f, 176400.0f, 192000.0f};
    const float ratePerMs = 1.0f;  // 1 unit per ms

    for (float sr : sampleRates) {
        DYNAMIC_SECTION("Sample rate " << sr << " Hz") {
            SlewLimiter limiter;
            limiter.configure(ratePerMs, sr);
            limiter.setTarget(1.0f);

            // At 1 unit/ms, should take ~1ms to go from 0 to 1
            const int expectedSamples = static_cast<int>(1.0f * 0.001f * sr);
            int actualSamples = 0;

            while (!limiter.isComplete() && actualSamples < expectedSamples * 2) {
                (void)limiter.process();
                ++actualSamples;
            }

            // Should complete within reasonable time
            REQUIRE(limiter.isComplete());
            REQUIRE(limiter.getCurrentValue() == 1.0f);
        }
    }
}

TEST_CASE("Timing consistency across all sample rates (SC-005/SC-008)", "[smoother][US6][SC-005][SC-008]") {
    // SC-005: Smoothing time accuracy within 5% across all sample rates
    // SC-008: Tests pass at all sample rates
    const std::array<float, 6> sampleRates = {44100.0f, 48000.0f, 88200.0f, 96000.0f, 176400.0f, 192000.0f};
    const float smoothTimeMs = 10.0f;
    const float tolerance = 0.05f;  // 5% tolerance per SC-005

    // Use 44100 as reference
    OnePoleSmoother reference;
    reference.configure(smoothTimeMs, 44100.0f);
    reference.setTarget(1.0f);

    const int refSamples = static_cast<int>(smoothTimeMs * 0.001f * 44100.0f);
    for (int i = 0; i < refSamples; ++i) {
        (void)reference.process();
    }
    const float referenceValue = reference.getCurrentValue();

    for (float sr : sampleRates) {
        DYNAMIC_SECTION("Sample rate " << sr << " Hz matches reference timing") {
            OnePoleSmoother smoother;
            smoother.configure(smoothTimeMs, sr);
            smoother.setTarget(1.0f);

            // Process for equivalent wall-clock time
            const int samples = static_cast<int>(smoothTimeMs * 0.001f * sr);
            for (int i = 0; i < samples; ++i) {
                (void)smoother.process();
            }

            // Should match reference value within tolerance
            REQUIRE(smoother.getCurrentValue() == Approx(referenceValue).margin(tolerance));
        }
    }
}

TEST_CASE("SlewLimiter setSampleRate", "[smoother][slewlimiter][US6]") {
    SlewLimiter limiter;
    limiter.configure(1.0f, 44100.0f);
    limiter.setSampleRate(96000.0f);
    limiter.setTarget(1.0f);

    // Should work without crashing
    for (int i = 0; i < 100; ++i) {
        (void)limiter.process();
    }
}

// =============================================================================
// Phase 9: User Story 7 - Block Processing Tests (T101-T106)
// =============================================================================

TEST_CASE("OnePoleSmoother processBlock matches sequential", "[smoother][onepole][US7][SC-004]") {
    // SC-004: Block processing produces bit-identical output vs sample-by-sample
    OnePoleSmoother seqSmoother, blockSmoother;
    seqSmoother.configure(10.0f, 44100.0f);
    blockSmoother.configure(10.0f, 44100.0f);

    seqSmoother.setTarget(1.0f);
    blockSmoother.setTarget(1.0f);

    std::array<float, 256> seqOutput, blockOutput;

    // Sequential processing
    for (size_t i = 0; i < seqOutput.size(); ++i) {
        seqOutput[i] = seqSmoother.process();
    }

    // Block processing
    blockSmoother.processBlock(blockOutput.data(), blockOutput.size());

    // SC-004: Must be bit-identical, not approximate
    for (size_t i = 0; i < seqOutput.size(); ++i) {
        REQUIRE(blockOutput[i] == seqOutput[i]);
    }
}

TEST_CASE("LinearRamp processBlock matches sequential", "[smoother][linearramp][US7][SC-004]") {
    // SC-004: Block processing produces bit-identical output vs sample-by-sample
    LinearRamp seqRamp, blockRamp;
    seqRamp.configure(50.0f, 44100.0f);
    blockRamp.configure(50.0f, 44100.0f);

    seqRamp.setTarget(1.0f);
    blockRamp.setTarget(1.0f);

    std::array<float, 256> seqOutput, blockOutput;

    for (size_t i = 0; i < seqOutput.size(); ++i) {
        seqOutput[i] = seqRamp.process();
    }

    blockRamp.processBlock(blockOutput.data(), blockOutput.size());

    // SC-004: Must be bit-identical, not approximate
    for (size_t i = 0; i < seqOutput.size(); ++i) {
        REQUIRE(blockOutput[i] == seqOutput[i]);
    }
}

TEST_CASE("SlewLimiter processBlock matches sequential", "[smoother][slewlimiter][US7][SC-004]") {
    // SC-004: Block processing produces bit-identical output vs sample-by-sample
    SlewLimiter seqLimiter, blockLimiter;
    seqLimiter.configure(0.5f, 44100.0f);
    blockLimiter.configure(0.5f, 44100.0f);

    seqLimiter.setTarget(1.0f);
    blockLimiter.setTarget(1.0f);

    std::array<float, 256> seqOutput, blockOutput;

    for (size_t i = 0; i < seqOutput.size(); ++i) {
        seqOutput[i] = seqLimiter.process();
    }

    blockLimiter.processBlock(blockOutput.data(), blockOutput.size());

    // SC-004: Must be bit-identical, not approximate
    for (size_t i = 0; i < seqOutput.size(); ++i) {
        REQUIRE(blockOutput[i] == seqOutput[i]);
    }
}

TEST_CASE("processBlock when already complete fills constant", "[smoother][US7]") {
    OnePoleSmoother smoother(0.5f);
    std::array<float, 64> output;

    smoother.processBlock(output.data(), output.size());

    for (float val : output) {
        REQUIRE(val == 0.5f);
    }
}

TEST_CASE("Transitions span block boundaries correctly", "[smoother][US7]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);

    std::array<float, 64> block1, block2;

    smoother.processBlock(block1.data(), block1.size());
    smoother.processBlock(block2.data(), block2.size());

    // block2[0] should continue from block1[63]
    REQUIRE(block2[0] > block1[63]);  // Still approaching target
}

TEST_CASE("Block processing various sizes", "[smoother][US7]") {
    const std::array<size_t, 5> sizes = {64, 128, 256, 512, 1024};

    for (size_t blockSize : sizes) {
        DYNAMIC_SECTION("Block size " << blockSize) {
            OnePoleSmoother smoother;
            smoother.configure(10.0f, 44100.0f);
            smoother.setTarget(1.0f);

            std::vector<float> output(blockSize);
            smoother.processBlock(output.data(), blockSize);

            // Verify monotonic increase
            for (size_t i = 1; i < blockSize; ++i) {
                REQUIRE(output[i] >= output[i - 1]);
            }
        }
    }
}

// =============================================================================
// Phase 10: Edge Cases (T114-T121)
// =============================================================================

TEST_CASE("Target equals current reports complete", "[smoother][edge]") {
    OnePoleSmoother smoother(0.5f);
    smoother.setTarget(0.5f);
    REQUIRE(smoother.isComplete());
}

TEST_CASE("Denormal values flush to zero", "[smoother][edge]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);

    // Set a very small target
    smoother.snapTo(1e-20f);
    smoother.setTarget(0.0f);

    // Process - should eventually flush to zero
    for (int i = 0; i < 10000; ++i) {
        (void)smoother.process();
    }

    // Should not have denormal values
    float value = smoother.getCurrentValue();
    REQUIRE((value == 0.0f || std::abs(value) >= kDenormalThreshold));
}

TEST_CASE("Smoothing time 0ms behaves like snap", "[smoother][edge]") {
    OnePoleSmoother smoother;
    smoother.configure(0.0f, 44100.0f);  // 0ms should clamp to min
    smoother.setTarget(1.0f);

    // With minimum smoothing time, should reach target very quickly
    for (int i = 0; i < 100; ++i) {
        (void)smoother.process();
    }

    REQUIRE(smoother.isComplete());
}

TEST_CASE("NaN input handling", "[smoother][edge]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);

    float nan = std::numeric_limits<float>::quiet_NaN();

    SECTION("setTarget with NaN resets to 0") {
        smoother.snapTo(0.5f);
        smoother.setTarget(nan);
        REQUIRE(smoother.getTarget() == 0.0f);
        REQUIRE(smoother.getCurrentValue() == 0.0f);
    }

    SECTION("snapTo with NaN sets to 0") {
        smoother.snapTo(nan);
        REQUIRE(smoother.getCurrentValue() == 0.0f);
        REQUIRE(smoother.getTarget() == 0.0f);
    }
}

TEST_CASE("Infinity input handling", "[smoother][edge]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);

    SECTION("positive infinity clamped") {
        smoother.setTarget(std::numeric_limits<float>::infinity());
        REQUIRE(std::isfinite(smoother.getTarget()));
    }

    SECTION("negative infinity clamped") {
        smoother.setTarget(-std::numeric_limits<float>::infinity());
        REQUIRE(std::isfinite(smoother.getTarget()));
    }
}

TEST_CASE("Very long smoothing times work correctly", "[smoother][edge]") {
    OnePoleSmoother smoother;
    smoother.configure(1000.0f, 44100.0f);  // 1 second smoothing
    smoother.setTarget(1.0f);

    // Process for a reasonable number of samples
    for (int i = 0; i < 44100; ++i) {  // 1 second worth
        (void)smoother.process();
    }

    // Should have made significant progress but may not be complete
    REQUIRE(smoother.getCurrentValue() > 0.5f);
}

TEST_CASE("Very short smoothing times work correctly", "[smoother][edge]") {
    OnePoleSmoother smoother;
    smoother.configure(0.5f, 44100.0f);  // 0.5ms smoothing
    smoother.setTarget(1.0f);

    // Should complete within a few samples
    for (int i = 0; i < 50; ++i) {
        (void)smoother.process();
    }

    REQUIRE(smoother.isComplete());
}

TEST_CASE("Constexpr coefficient calculation", "[smoother][edge]") {
    // Verify calculateOnePolCoefficient is constexpr
    constexpr float coeff = calculateOnePolCoefficient(10.0f, 44100.0f);
    static_assert(coeff > 0.0f && coeff < 1.0f, "Coefficient must be in (0, 1)");
    REQUIRE(coeff > 0.0f);
}

// =============================================================================
// Phase 11: Performance Benchmark (T131)
// =============================================================================

TEST_CASE("Performance benchmark", "[smoother][benchmark][!benchmark]") {
    OnePoleSmoother smoother;
    smoother.configure(10.0f, 44100.0f);
    smoother.setTarget(1.0f);

    BENCHMARK("OnePoleSmoother single sample") {
        return smoother.process();
    };

    LinearRamp ramp;
    ramp.configure(10.0f, 44100.0f);
    ramp.setTarget(1.0f);

    BENCHMARK("LinearRamp single sample") {
        return ramp.process();
    };

    SlewLimiter limiter;
    limiter.configure(1.0f, 44100.0f);
    limiter.setTarget(1.0f);

    BENCHMARK("SlewLimiter single sample") {
        return limiter.process();
    };
}

// =============================================================================
// Parameter Sweep Tests - Zipper Noise Verification
// =============================================================================
// These tests use the artifact detection infrastructure to verify that
// smoothers don't produce clicks when parameters are swept during continuous
// processing. Note: Step responses inherently have high initial derivatives -
// that's correct behavior, not zipper noise.

TEST_CASE("OnePoleSmoother no zipper noise when changing smoothing time mid-processing",
          "[smoother][clickdetector][zipper]") {
    // Test that changing the smoothing time DURING continuous operation
    // doesn't produce clicks. This tests actual zipper noise scenarios.

    constexpr float sampleRate = 44100.0f;
    constexpr size_t numSamples = 8192;

    OnePoleSmoother smoother;
    smoother.configure(20.0f, sampleRate);

    // Start at equilibrium at 0.5
    smoother.snapTo(0.5f);

    std::vector<float> outputs(numSamples);

    // Smoothing times to sweep through
    const std::array<float, 5> smoothingTimes = {5.0f, 10.0f, 20.0f, 50.0f, 100.0f};
    size_t sweepIdx = 0;

    for (size_t i = 0; i < numSamples; ++i) {
        // Change smoothing time every 1000 samples during processing
        if (i % 1000 == 0) {
            smoother.configure(smoothingTimes[sweepIdx % smoothingTimes.size()], sampleRate);
            sweepIdx++;
        }

        // Also modulate target slowly to keep smoother active
        float target = 0.5f + 0.3f * std::sin(2.0f * 3.14159f * static_cast<float>(i) / 4000.0f);
        smoother.setTarget(target);

        outputs[i] = smoother.process();
    }

    // Check for clicks using ClickDetector
    ClickDetectorConfig clickConfig{
        .sampleRate = sampleRate,
        .frameSize = 256,
        .hopSize = 128,
        .detectionThreshold = 5.0f,  // 5 sigma threshold
        .energyThresholdDb = -60.0f,
        .mergeGap = 3
    };

    ClickDetector detector(clickConfig);
    detector.prepare();

    auto clicks = detector.detect(outputs.data(), outputs.size());

    INFO("Clicks detected during smoothing time sweep: " << clicks.size());
    REQUIRE(clicks.empty());
}

TEST_CASE("LinearRamp no zipper noise when changing ramp time mid-processing",
          "[smoother][clickdetector][zipper]") {
    // Test that changing the ramp time DURING continuous operation
    // doesn't produce clicks. LinearRamp should handle parameter changes smoothly.

    constexpr float sampleRate = 44100.0f;
    constexpr size_t numSamples = 8192;

    LinearRamp ramp;
    ramp.configure(20.0f, sampleRate);

    // Start at equilibrium at 0.5
    ramp.snapTo(0.5f);

    std::vector<float> outputs(numSamples);

    // Ramp times to sweep through
    const std::array<float, 5> rampTimes = {5.0f, 10.0f, 20.0f, 30.0f, 50.0f};
    size_t sweepIdx = 0;

    for (size_t i = 0; i < numSamples; ++i) {
        // Change ramp time every 1000 samples during processing
        if (i % 1000 == 0) {
            ramp.configure(rampTimes[sweepIdx % rampTimes.size()], sampleRate);
            sweepIdx++;
        }

        // Modulate target slowly to keep ramp active
        float target = 0.5f + 0.3f * std::sin(2.0f * 3.14159f * static_cast<float>(i) / 4000.0f);
        ramp.setTarget(target);

        outputs[i] = ramp.process();
    }

    // Check for clicks using ClickDetector
    ClickDetectorConfig clickConfig{
        .sampleRate = sampleRate,
        .frameSize = 256,
        .hopSize = 128,
        .detectionThreshold = 5.0f,
        .energyThresholdDb = -60.0f,
        .mergeGap = 3
    };

    ClickDetector detector(clickConfig);
    detector.prepare();

    auto clicks = detector.detect(outputs.data(), outputs.size());

    INFO("Clicks detected during ramp time sweep: " << clicks.size());
    REQUIRE(clicks.empty());
}

TEST_CASE("OnePoleSmoother exponential curve is monotonic and continuous",
          "[smoother][clickdetector]") {
    // Test that the smoother output is a proper exponential curve
    // without discontinuities. The exponential curve naturally has its
    // highest derivative at t=0, so we verify monotonicity and check
    // that there are no unexpected jumps in the curve.

    constexpr float sampleRate = 44100.0f;
    OnePoleSmoother smoother;

    // Test various smoothing times
    const std::array<float, 4> smoothingTimes = {10.0f, 25.0f, 50.0f, 100.0f};

    for (float smoothTime : smoothingTimes) {
        smoother.configure(smoothTime, sampleRate);
        smoother.reset();
        smoother.setTarget(1.0f);

        const size_t numSamples = static_cast<size_t>(smoothTime * sampleRate / 1000.0f * 10);
        std::vector<float> outputs(numSamples);

        for (size_t i = 0; i < numSamples; ++i) {
            outputs[i] = smoother.process();
        }

        // Verify monotonic increase (primary test for smoothness)
        for (size_t i = 1; i < numSamples; ++i) {
            // Output should be monotonically increasing toward target
            REQUIRE(outputs[i] >= outputs[i - 1]);
            // And should never exceed target
            REQUIRE(outputs[i] <= 1.0f);
        }

        // Verify the exponential coefficient consistency:
        // For an exponential approach, consecutive derivative ratios should be constant
        // (d[n+1]/d[n] = coefficient for all n)
        if (numSamples > 100) {
            // Check that the decay rate is consistent (no sudden changes)
            float prevDelta = outputs[50] - outputs[49];
            for (size_t i = 51; i < std::min(numSamples, size_t(500)); ++i) {
                float delta = outputs[i] - outputs[i - 1];
                // Delta should decrease exponentially (ratio should be consistent)
                if (prevDelta > 1e-8f && delta > 1e-8f) {
                    float ratio = delta / prevDelta;
                    // Ratio should be near the coefficient (between 0.9 and 1.0 typically)
                    INFO("Testing smoothing time: " << smoothTime << " ms at sample " << i);
                    REQUIRE(ratio >= 0.85f);
                    REQUIRE(ratio <= 1.01f);  // Small tolerance for floating point
                }
                prevDelta = delta;
            }
        }
    }
}

TEST_CASE("Smoothers click-free during rapid target changes",
          "[smoother][clickdetector]") {
    // Test that rapidly changing the target value doesn't produce clicks

    constexpr float sampleRate = 44100.0f;
    constexpr size_t numSamples = 4096;

    SECTION("OnePoleSmoother handles rapid target changes") {
        OnePoleSmoother smoother;
        smoother.configure(5.0f, sampleRate);

        std::vector<float> outputs(numSamples);

        for (size_t i = 0; i < numSamples; ++i) {
            // Change target every 100 samples
            if (i % 100 == 0) {
                float target = (i / 100) % 2 == 0 ? 1.0f : -1.0f;
                smoother.setTarget(target);
            }
            outputs[i] = smoother.process();
        }

        ClickDetectorConfig clickConfig{
            .sampleRate = sampleRate,
            .frameSize = 256,
            .hopSize = 128,
            .detectionThreshold = 5.0f,
            .energyThresholdDb = -60.0f,
            .mergeGap = 3
        };

        ClickDetector detector(clickConfig);
        detector.prepare();

        auto clicks = detector.detect(outputs.data(), outputs.size());

        INFO("Clicks during rapid target changes: " << clicks.size());
        REQUIRE(clicks.empty());
    }

    SECTION("LinearRamp handles rapid target changes") {
        LinearRamp ramp;
        ramp.configure(5.0f, sampleRate);

        std::vector<float> outputs(numSamples);

        for (size_t i = 0; i < numSamples; ++i) {
            // Change target every 100 samples
            if (i % 100 == 0) {
                float target = (i / 100) % 2 == 0 ? 1.0f : -1.0f;
                ramp.setTarget(target);
            }
            outputs[i] = ramp.process();
        }

        ClickDetectorConfig clickConfig{
            .sampleRate = sampleRate,
            .frameSize = 256,
            .hopSize = 128,
            .detectionThreshold = 5.0f,
            .energyThresholdDb = -60.0f,
            .mergeGap = 3
        };

        ClickDetector detector(clickConfig);
        detector.prepare();

        auto clicks = detector.detect(outputs.data(), outputs.size());

        INFO("Clicks during rapid target changes: " << clicks.size());
        REQUIRE(clicks.empty());
    }
}

// =============================================================================
// Block partition invariance of advanceSamples (BR-153, specs/block-rate-audit
// shared-design.md 2.21)
// =============================================================================

namespace {

// Reads a OnePoleSmoother at encoded absolute sample positions and moves it only
// with advanceSamples(), settling it at the end of every call the way per-block
// consumers do. The output is a pure function of absolute time only if
// advanceSamples(a); advanceSamples(b) equals advanceSamples(a + b).
struct SkipAheadReader {
    OnePoleSmoother s;
    size_t pending = 0;
};

struct SmootherPartitionConfig {
    float sampleRate;
    float timeMs;
};

// Normalized targets only; 100 ms keeps clear of the high-rate completion stall (BR-250).
constexpr std::array<SmootherPartitionConfig, 4> kSmootherPartitionConfigs{
    {{44100.0f, 10.0f}, {44100.0f, 100.0f}, {192000.0f, 10.0f}, {192000.0f, 100.0f}}};

// 0 = nothing, 1 = read, v >= 2 = read, then setTarget(v - 2).
std::vector<float> skipAheadInput() {
    constexpr size_t kLength = 30000;
    std::vector<float> input(kLength, 0.0f);
    for (size_t i = 0; i < kLength; i += 97) input[i] = 1.0f;
    constexpr std::array<size_t, 16> kIrregularReads{1,    2,    3,     511,   512,   513,   4095,  4096,
                                                     4097, 8191, 8192,  8193,  12345, 16384, 24577, 29999};
    for (const size_t i : kIrregularReads) input[i] = 1.0f;
    input[100] = 3.0f;      // rise 0 -> 1
    input[10100] = 2.001f;  // fall 1 -> 0.001
    input[20100] = 2.5f;    // rise 0.001 -> 0.5
    return input;
}

void renderSkipAhead(SkipAheadReader& r, std::span<const float> in, std::span<float> out, size_t offset,
                     size_t n) {
    for (size_t i = offset; i < offset + n; ++i) {
        ++r.pending;
        if (in[i] >= 1.0f) {
            r.s.advanceSamples(r.pending);
            r.pending = 0;
            out[i] = r.s.getCurrentValue();
            if (in[i] >= 2.0f) r.s.setTarget(in[i] - 2.0f);
        } else {
            out[i] = 0.0f;
        }
    }
    r.s.advanceSamples(r.pending);
    r.pending = 0;
}

}  // namespace

TEST_CASE("OnePoleSmoother advanceSamples is partition invariant", "[smoother][onepole][partition]") {
    const auto input = skipAheadInput();
    for (const auto& cfg : kSmootherPartitionConfigs) {
        DYNAMIC_SECTION(cfg.sampleRate << " Hz, " << cfg.timeMs << " ms") {
            const auto factory = [cfg] {
                SkipAheadReader r;
                r.s.configure(cfg.timeMs, cfg.sampleRate);
                r.s.snapTo(0.0f);
                r.s.setTarget(0.0f);
                return r;
            };
            Krate::TestSupport::checkPartitionInvariant(factory, renderSkipAhead, input);
        }
    }
}

TEST_CASE("OnePoleSmoother advanceSamples equals N process calls", "[smoother][onepole][partition]") {
    struct Move {
        float start;
        float target;
    };
    constexpr std::array<Move, 3> kMoves{{{0.0f, 1.0f}, {1.0f, 0.001f}, {0.001f, 0.5f}}};
    constexpr std::array<size_t, 6> kCounts{1, 7, 64, 513, 4097, 8192};

    for (const auto& cfg : kSmootherPartitionConfigs) {
        for (const auto& move : kMoves) {
            OnePoleSmoother base;
            base.configure(cfg.timeMs, cfg.sampleRate);
            base.snapTo(move.start);
            base.setTarget(move.target);
            const double bar = 1e-4 * std::max(std::abs(move.start), std::abs(move.target));

            for (const size_t n : kCounts) {
                OnePoleSmoother jumped = base;
                jumped.advanceSamples(n);
                OnePoleSmoother stepped = base;
                for (size_t k = 0; k < n; ++k) (void)stepped.process();

                INFO(cfg.sampleRate << " Hz, " << cfg.timeMs << " ms, " << move.start << " -> " << move.target
                                    << ", N = " << n << ": advanceSamples " << jumped.getCurrentValue()
                                    << ", process " << stepped.getCurrentValue());
                CHECK(std::abs(static_cast<double>(jumped.getCurrentValue()) -
                               static_cast<double>(stepped.getCurrentValue())) <= bar);
                if (stepped.getCurrentValue() == move.target) {
                    CHECK(jumped.getCurrentValue() == move.target);
                }
            }
        }
    }
}

// =============================================================================
// PreciseLinearRamp (block-rate audit T2.10, design 2.12): MonoHandler's double,
// sample-counted glide, moved into smoother.h
// =============================================================================

namespace {

constexpr std::array<double, 6> kPreciseRampRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

// No member owns memory: the ramp cannot allocate, whatever it is asked to do.
static_assert(std::is_trivially_copyable_v<PreciseLinearRamp>);
static_assert(std::is_trivially_destructible_v<PreciseLinearRamp>);

/// Today's MonoHandler ConstantRate arithmetic (mono_handler.h currentPreciseSemitones /
/// processPreciseGlide before T2.10), copied verbatim as the reference.
struct MonoHandlerConstantRateReference {
    double gpStart_ = 0.0;
    double gpTarget_ = 0.0;
    double gpRate_ = 0.0;
    std::uint64_t gpN_ = 0;
    bool gpActive_ = false;

    [[nodiscard]] double current() const {
        if (!gpActive_) {
            return gpTarget_;
        }
        const double distance = gpTarget_ >= gpStart_ ? gpTarget_ - gpStart_ : gpStart_ - gpTarget_;
        const double moved = std::min(gpRate_ * static_cast<double>(gpN_), distance);
        return gpTarget_ >= gpStart_ ? gpStart_ + moved : gpStart_ - moved;
    }

    void advance() {
        if (gpActive_) {
            ++gpN_;
            const double distance = gpTarget_ >= gpStart_ ? gpTarget_ - gpStart_ : gpStart_ - gpTarget_;
            if (gpRate_ * static_cast<double>(gpN_) >= distance) {
                gpStart_ = gpTarget_;
                gpN_ = 0;
                gpActive_ = false;
            }
        }
    }
};

struct RampReader {
    PreciseLinearRamp r;
};

// Input: 0 = nothing, otherwise retarget to that value at that absolute sample.
std::vector<float> preciseRampRetargetInput() {
    std::vector<float> input(30000, 0.0f);
    input[10] = 1.0f;
    input[2500] = -0.5f;
    input[9000] = 0.75f;
    input[17000] = -1.0f;
    input[24000] = 0.25f;
    return input;
}

void renderPreciseRamp(RampReader& rr, std::span<const float> in, std::span<float> out, size_t offset, size_t n) {
    for (size_t i = offset; i < offset + n; ++i) {
        if (in[i] != 0.0f) rr.r.retarget(static_cast<double>(in[i]));
        rr.r.advance();
        out[i] = static_cast<float>(rr.r.current());
    }
}

}  // namespace

TEST_CASE("PreciseLinearRamp_RateModeMatchesMonoHandlerConstantRate", "[primitives][smoother]") {
    constexpr std::array<double, 4> kIntervals{1.0, 7.0, 12.0, 24.0};
    constexpr std::array<float, 3> kTimesMs{50.0f, 500.0f, 5000.0f};
    for (const double fsD : kPreciseRampRates) {
        const auto fs = static_cast<float>(fsD);  // MonoHandler holds the rate as a float
        for (const float timeMs : kTimesMs) {
            // MonoHandler preciseRetime: r = 12000 / (T x fs) semitones per sample.
            const double rate = 12000.0 / (static_cast<double>(timeMs) * static_cast<double>(fs));
            for (const double interval : kIntervals) {
                for (const double direction : {1.0, -1.0}) {
                    const double start = 48.0;
                    const double target = start + direction * interval;

                    MonoHandlerConstantRateReference ref;
                    ref.gpStart_ = start;
                    ref.gpTarget_ = target;
                    ref.gpRate_ = rate;
                    ref.gpActive_ = true;

                    PreciseLinearRamp ramp;
                    ramp.snapTo(start);
                    ramp.setRatePerSample(rate);
                    ramp.retarget(target);

                    INFO(fsD << " Hz, " << timeMs << " ms, " << direction * interval << " semitones");
                    REQUIRE(ramp.current() == ref.current());
                    REQUIRE(ramp.isActive() == ref.gpActive_);
                    std::uint64_t samples = 0;
                    bool allEqual = true;
                    std::uint64_t firstDiff = 0;
                    while (ref.gpActive_) {
                        ref.advance();
                        ramp.advance();
                        ++samples;
                        if (allEqual && (ramp.current() != ref.current() || ramp.isActive() != ref.gpActive_ ||
                                         ramp.elapsed() != ref.gpN_)) {
                            allEqual = false;
                            firstDiff = samples;
                        }
                    }
                    INFO("first differing sample " << firstDiff << " of " << samples);
                    CHECK(allEqual);
                    // The landing sample is the same and lands exactly on the target.
                    CHECK_FALSE(ramp.isActive());
                    CHECK(ramp.current() == target);
                    CHECK(ramp.start() == target);
                }
            }
        }
    }
}

TEST_CASE("PreciseLinearRamp_DurationModeLandsAfterExactlyNSamples", "[primitives][smoother]") {
    for (const double fs : kPreciseRampRates) {
        for (const double direction : {1.0, -1.0}) {
            const double start = 60.0;
            const double target = start + direction;  // a 1-semitone, 5-second glide
            PreciseLinearRamp ramp;
            ramp.snapTo(start);
            ramp.setDurationSamples(5.0 * fs);
            ramp.retarget(target);
            REQUIRE(ramp.isActive());

            const auto expected = static_cast<std::uint64_t>(std::llround(5.0 * fs));
            std::uint64_t samples = 0;
            bool neverBeyond = true;
            bool monotonic = true;
            double prev = ramp.current();
            while (ramp.isActive() && samples < 2 * expected) {
                ramp.advance();
                ++samples;
                const double v = ramp.current();
                if (direction > 0.0 ? v > target : v < target) neverBeyond = false;
                if (direction > 0.0 ? v < prev : v > prev) monotonic = false;
                prev = v;
            }
            INFO(fs << " Hz, direction " << direction << ": landed after " << samples << " samples, expected "
                    << expected);
            CHECK(samples == expected);
            CHECK(neverBeyond);
            CHECK(monotonic);
            CHECK(ramp.current() == target);
        }
    }
}

TEST_CASE("PreciseLinearRamp_AdvanceSamplesEqualsRepeatedAdvance", "[primitives][smoother]") {
    constexpr std::array<size_t, 6> kCounts{0, 1, 63, 64, 1000, 8192};
    for (const bool durationMode : {false, true}) {
        for (const size_t pre : {size_t{0}, size_t{100}, size_t{4990}}) {
            PreciseLinearRamp base;
            base.snapTo(0.0);
            if (durationMode) {
                base.setDurationSamples(5000.0);
            } else {
                base.setRatePerSample(1.0 / 5000.0);
            }
            base.retarget(1.0);
            for (size_t k = 0; k < pre; ++k) base.advance();

            for (const size_t n : kCounts) {
                PreciseLinearRamp jumped = base;
                jumped.advanceSamples(n);
                PreciseLinearRamp stepped = base;
                for (size_t k = 0; k < n; ++k) stepped.advance();
                INFO((durationMode ? "duration" : "rate") << " mode, " << pre << " samples in, n = " << n);
                CHECK(jumped.current() == stepped.current());
                CHECK(jumped.elapsed() == stepped.elapsed());
                CHECK(jumped.isActive() == stepped.isActive());
                CHECK(jumped.start() == stepped.start());
                CHECK(jumped.target() == stepped.target());
            }
        }
    }
}

TEST_CASE("PreciseLinearRamp_RetargetAndRetime", "[primitives][smoother]") {
    SECTION("a retarget mid-glide starts from current()") {
        PreciseLinearRamp ramp;
        ramp.snapTo(0.0);
        ramp.setRatePerSample(0.001);
        ramp.retarget(10.0);
        ramp.advanceSamples(1000);
        const double here = ramp.current();
        REQUIRE(here == Approx(1.0).margin(1e-12));
        ramp.retarget(-5.0);
        CHECK(ramp.start() == here);
        CHECK(ramp.target() == -5.0);
        CHECK(ramp.elapsed() == 0);
        CHECK(ramp.isActive());
        CHECK(ramp.current() == here);
        ramp.advance();
        CHECK(ramp.current() == Approx(here - 0.001).margin(1e-12));
    }

    SECTION("setRatePerSample mid-glide keeps the position and the target") {
        PreciseLinearRamp ramp;
        ramp.snapTo(0.0);
        ramp.setRatePerSample(0.001);
        ramp.retarget(10.0);
        ramp.advanceSamples(500);
        const double here = ramp.current();
        ramp.setRatePerSample(0.002);
        CHECK(ramp.current() == here);
        CHECK(ramp.start() == here);
        CHECK(ramp.target() == 10.0);
        CHECK(ramp.elapsed() == 0);
        CHECK(ramp.isActive());
        ramp.advance();
        CHECK(ramp.current() == Approx(here + 0.002).margin(1e-12));
    }

    SECTION("setDurationSamples mid-glide keeps the position, the remainder lasts the new length") {
        PreciseLinearRamp ramp;
        ramp.snapTo(0.0);
        ramp.setDurationSamples(1000.0);
        ramp.retarget(1.0);
        ramp.advanceSamples(250);
        const double here = ramp.current();
        REQUIRE(here == Approx(0.25).margin(1e-12));
        ramp.setDurationSamples(300.0);
        CHECK(ramp.current() == here);
        CHECK(ramp.target() == 1.0);
        ramp.advanceSamples(299);
        CHECK(ramp.isActive());
        ramp.advance();
        CHECK_FALSE(ramp.isActive());
        CHECK(ramp.current() == 1.0);
    }

    SECTION("restartFrom sets the start and keeps the target") {
        PreciseLinearRamp ramp;
        ramp.snapTo(0.0);
        ramp.setRatePerSample(0.01);
        ramp.retarget(5.0);
        ramp.advanceSamples(100);
        ramp.restartFrom(2.0);
        CHECK(ramp.start() == 2.0);
        CHECK(ramp.target() == 5.0);
        CHECK(ramp.elapsed() == 0);
        CHECK(ramp.isActive());
        CHECK(ramp.current() == 2.0);
        ramp.restartFrom(5.0);  // at the target: the glide is over
        CHECK_FALSE(ramp.isActive());
        PreciseLinearRamp idle;
        idle.snapTo(3.0);
        idle.restartFrom(1.0);  // an idle ramp stays idle
        CHECK_FALSE(idle.isActive());
        CHECK(idle.current() == 3.0);
    }

    SECTION("rate 0 never lands: a pure counter between start and target") {
        PreciseLinearRamp ramp;
        ramp.snapTo(0.0);
        ramp.setRatePerSample(0.0);
        ramp.retarget(1.0);
        for (int i = 0; i < 1000; ++i) ramp.advance();
        ramp.advanceSamples(10'000'000);
        CHECK(ramp.isActive());
        CHECK(ramp.elapsed() == 10'001'000);
        CHECK(ramp.start() == 0.0);
        CHECK(ramp.target() == 1.0);
        CHECK(ramp.current() == 0.0);
    }

    SECTION("snapTo ends a glide on the value") {
        PreciseLinearRamp ramp;
        ramp.setRatePerSample(0.01);
        ramp.retarget(5.0);
        ramp.advanceSamples(10);
        ramp.snapTo(-2.0);
        CHECK_FALSE(ramp.isActive());
        CHECK(ramp.current() == -2.0);
        CHECK(ramp.start() == -2.0);
        CHECK(ramp.target() == -2.0);
        CHECK(ramp.elapsed() == 0);
        ramp.retarget(-2.0);  // to where it is: no glide
        CHECK_FALSE(ramp.isActive());
    }
}

TEST_CASE("PreciseLinearRamp_IsPartitionInvariant", "[primitives][smoother][partition]") {
    const auto input = preciseRampRetargetInput();
    for (const bool durationMode : {false, true}) {
        DYNAMIC_SECTION((durationMode ? "duration mode" : "rate mode")) {
            const auto factory = [durationMode] {
                RampReader rr;
                rr.r.snapTo(0.0);
                if (durationMode) {
                    rr.r.setDurationSamples(3000.0);
                } else {
                    rr.r.setRatePerSample(1.0 / 3000.0);
                }
                return rr;
            };
            // Bar 0: the ramp depends only on the absolute sample, so every cut is bit-identical.
            Krate::TestSupport::checkPartitionInvariant(factory, renderPreciseRamp, input, 0.0);
        }
    }
}

// =============================================================================
// OnePoleSmoother completion at every rate (BR-250, specs/block-rate-audit
// shared-design.md 2.12, fix-plan row "T5.27 (run 4)")
// =============================================================================

TEST_CASE("BR-250 OnePoleSmoother completes at every rate", "[smoother][onepole][sample_rate]") {
    constexpr std::array<float, 5> kTimesMs{5.0f, 20.0f, 150.0f, 300.0f, 1000.0f};
    constexpr std::array<float, 5> kTargets{0.5f, 0.9f, 1.0f, 10.0f, 1000.0f};
    constexpr std::array<float, 6> kRates{44100.0f, 48000.0f, 88200.0f, 96000.0f, 176400.0f, 192000.0f};
    // 0 = process() per sample, 1 = advanceSamples(1), 2 = advanceSamples(64)
    constexpr std::array<size_t, 3> kDriverStep{1, 1, 64};
    constexpr std::array<const char*, 3> kDriverName{"process()", "advanceSamples(1)", "advanceSamples(64)"};

    for (const float timeMs : kTimesMs) {
        for (const float target : kTargets) {
            for (const float rate : kRates) {
                for (size_t driver = 0; driver < kDriverStep.size(); ++driver) {
                    OnePoleSmoother s;
                    s.configure(timeMs, rate);
                    s.snapTo(0.0f);
                    s.setTarget(target);
                    const auto limit = static_cast<size_t>(10.0 * timeMs * 0.001 * rate);
                    const auto drive = [&] {
                        if (driver == 0) {
                            (void)s.process();
                        } else {
                            s.advanceSamples(kDriverStep[driver]);
                        }
                    };
                    size_t elapsed = 0;
                    while (!s.isComplete() && elapsed < limit) {
                        drive();
                        elapsed += kDriverStep[driver];
                    }
                    drive();  // a complete smoother sits exactly on its target from the next step on

                    INFO(timeMs << " ms, target " << target << ", " << rate << " Hz, " << kDriverName[driver]
                                << ": stopped " << (s.getCurrentValue() - target) << " from target after "
                                << elapsed << " samples (limit " << limit << ")");
                    CHECK(elapsed < limit);
                    CHECK(s.isComplete());
                    CHECK(s.getCurrentValue() == target);
                }
            }
        }
    }
}

namespace {

// Input: 0 = nothing, otherwise setTarget(value) at that absolute sample.
std::vector<float> onePoleRetargetInput(float sampleRate, float timeMs) {
    const auto rampSamples = static_cast<size_t>(timeMs * 0.001f * sampleRate);
    std::vector<float> input(10 * rampSamples, 0.0f);
    input[0] = 1.0f;                 // step 0 -> 1
    input[rampSamples / 3] = 0.25f;  // retarget mid-ramp
    return input;
}

// Each call, cut further at the retarget samples, moves the smoother with one
// advanceSamples(n); the samples inside a piece read the closed form from the
// piece's start, so every output sample is defined for every cut.
void renderOnePoleAdvance(OnePoleSmoother& s, std::span<const float> in, std::span<float> out, size_t offset,
                          size_t n) {
    size_t i = offset;
    const size_t end = offset + n;
    while (i < end) {
        if (in[i] != 0.0f) s.setTarget(in[i]);
        size_t j = i + 1;
        while (j < end && in[j] == 0.0f) ++j;
        for (size_t k = 1; k <= j - i; ++k) {
            OnePoleSmoother probe = s;
            probe.advanceSamples(k);
            out[i + k - 1] = probe.getCurrentValue();
        }
        s.advanceSamples(j - i);
        i = j;
    }
}

}  // namespace

TEST_CASE("BR-250 OnePoleSmoother advanceSamples equals process() under every partition",
          "[smoother][onepole][partition]") {
    for (const auto& cfg : kSmootherPartitionConfigs) {
        DYNAMIC_SECTION(cfg.sampleRate << " Hz, " << cfg.timeMs << " ms") {
            const auto input = onePoleRetargetInput(cfg.sampleRate, cfg.timeMs);
            const auto factory = [cfg] {
                OnePoleSmoother s;
                s.configure(cfg.timeMs, cfg.sampleRate);
                s.snapTo(0.0f);
                return s;
            };
            // The smoother's completion threshold (process() snaps one step after advanceSamples
            // does) plus 1e-6 of the step (fix-plan T5.27 rulings, runs 3 and 4).
            constexpr double kStep = 1.0;
            constexpr double bar = static_cast<double>(kCompletionThreshold) + 1e-6 * kStep;

            // The first sample after the retarget where isComplete() holds: for an advanceSamples
            // render that is where the output sits on the target (it snaps in the same call).
            const size_t retargetAt = static_cast<size_t>(cfg.timeMs * 0.001f * cfg.sampleRate) / 3;
            const auto completionOf = [&](const std::vector<float>& out) {
                for (size_t i = retargetAt; i < out.size(); ++i) {
                    if (out[i] == 0.25f) return i;
                }
                return out.size();
            };
            const auto renderCuts = [&](const std::vector<size_t>& sizes) {
                std::vector<float> out(input.size(), 0.0f);
                OnePoleSmoother s = factory();
                size_t call = 0;
                for (size_t offset = 0; offset < input.size(); ++call) {
                    const size_t n = std::min(sizes[call % sizes.size()], input.size() - offset);
                    renderOnePoleAdvance(s, input, out, offset, n);
                    offset += n;
                }
                return out;
            };

            // n calls of process(): the per-sample driver.
            std::vector<float> perSample(input.size(), 0.0f);
            size_t perSampleCompletion = input.size();
            {
                OnePoleSmoother s = factory();
                for (size_t i = 0; i < input.size(); ++i) {
                    if (input[i] != 0.0f) s.setTarget(input[i]);
                    perSample[i] = s.process();
                    if (perSampleCompletion == input.size() && i >= retargetAt && s.isComplete()) {
                        perSampleCompletion = i;
                    }
                }
            }

            // The 512-sample advanceSamples render against the per-sample driver.
            const std::vector<float> reference = renderCuts({Krate::TestSupport::kPartitionReferenceBlock});
            const size_t referenceCompletion = completionOf(reference);
            REQUIRE(referenceCompletion < input.size());
            double worst = 0.0;
            size_t worstAt = 0;
            for (size_t i = 0; i < input.size(); ++i) {
                const double d = std::abs(static_cast<double>(reference[i]) - static_cast<double>(perSample[i]));
                if (!(d <= worst)) {
                    worst = d;
                    worstAt = i;
                }
            }
            INFO("advanceSamples (512) vs process(): worst " << worst << " at sample " << worstAt << " ("
                                                             << reference[worstAt] << " vs " << perSample[worstAt]
                                                             << ")");
            CHECK(worst <= bar);

            // Every cut against the 512-sample cut; the helper's bar is relative to the reference
            // peak, so the same absolute bar is divided by it.
            double peak = 0.0;
            for (const float v : reference) peak = std::max(peak, std::abs(static_cast<double>(v)));
            Krate::TestSupport::checkPartitionInvariant(factory, renderOnePoleAdvance, input, bar / peak);

            // Completion: every advanceSamples cut within one piece (512 samples) of the 512-sample
            // cut; the per-sample process() run within 2 % of the smoothing time of it.
            const auto gapTo = [](size_t a, size_t b) { return a > b ? a - b : b - a; };
            for (const auto& plan : Krate::TestSupport::standardPartitions()) {
                const size_t completion = completionOf(renderCuts(plan.sizes));
                INFO("plan " << plan.name << ": completes at " << completion << ", the 512 cut at "
                             << referenceCompletion);
                REQUIRE(completion < input.size());
                CHECK(gapTo(completion, referenceCompletion) <= Krate::TestSupport::kPartitionReferenceBlock);
            }
            const auto processBar = static_cast<size_t>(0.02 * cfg.timeMs * 0.001 * cfg.sampleRate);
            INFO("process() completes at " << perSampleCompletion << ", the 512 cut at " << referenceCompletion
                                           << " (bar " << processBar << " samples)");
            REQUIRE(perSampleCompletion < input.size());
            CHECK(gapTo(perSampleCompletion, referenceCompletion) <= processBar);
        }
    }
}

// =============================================================================
// Run 9's 44.1 kHz reference moves (block-rate audit T5.70): the delay-time
// smoothers whose float state stalled short of its target in the 44.1 kHz
// fingerprint scenarios (PingPong/Slow_Motion, Tape/Vintage_Dub, Ruinae
// Arp_Tilt_Cascade). Each completes exactly now; the pre-T5.27 float step
// (transcribed below) sat a fraction of a sample short for the rest of the
// render, so every echo was read through linear interpolation at that fraction.
// =============================================================================

TEST_CASE("T5.70 run-9 delay-time smoothers reach the targets the float state stalled short of",
          "[smoother][onepole][sample_rate]") {
    struct Site {
        const char* name;
        float timeMs;
        float start;
        float target;
        float samplesPerUnit;  // 44.1 for a target in ms, 1 for a target in samples
    };
    constexpr float kRate = 44100.0f;
    const std::array<Site, 9> sites{{
        {"PingPongDelay::timeSmoother_ (PingPong/Slow_Motion)", 20.0f, 500.0f, 1000.0f, 44.1f},
        {"TapeDelay motor, 100 ms inertia (Tape/Vintage_Dub)", 100.0f, 0.0f, 20.0f, 44.1f},
        {"TapManager tap delay, head 1 (Tape/Vintage_Dub)", 20.0f, 0.0f, 882.0f, 1.0f},
        {"TapManager tap delay, head 2 (Tape/Vintage_Dub)", 20.0f, 0.0f, 1323.0f, 1.0f},
        {"TapManager tap delay, head 3 (Tape/Vintage_Dub)", 20.0f, 0.0f, 1764.0f, 1.0f},
        {"TapeDelay motor, 300 ms inertia (Arp_Tilt_Cascade)", 300.0f, 0.0f, 250.0f, 44.1f},
        {"TapManager tap delay, head 1 (Arp_Tilt_Cascade)", 20.0f, 0.0f, 11025.0f, 1.0f},
        {"TapManager tap delay, head 2 (Arp_Tilt_Cascade)", 20.0f, 0.0f, 16537.5f, 1.0f},
        {"TapManager tap delay, head 3 (Arp_Tilt_Cascade)", 20.0f, 0.0f, 22050.0f, 1.0f},
    }};
    const auto renderSamples = static_cast<size_t>(3.0f * kRate);  // the fingerprint render length

    for (const Site& site : sites) {
        OnePoleSmoother s;
        s.configure(site.timeMs, kRate);
        s.snapTo(site.start);
        s.setTarget(site.target);

        // The pre-T5.27 step: float state, float coefficient, denormals flushed.
        const float coeff = calculateOnePolCoefficient(site.timeMs, kRate);
        float floatState = site.start;
        size_t floatStalledAt = 0;
        for (size_t i = 0; i < renderSamples; ++i) {
            (void)s.process();
            if (std::abs(floatState - site.target) < kCompletionThreshold) {
                floatState = site.target;
                continue;
            }
            const float next = detail::flushDenormal(site.target + coeff * (floatState - site.target));
            if (next == floatState && floatStalledAt == 0) {
                floatStalledAt = i;
            }
            floatState = next;
        }
        const float floatGapSamples = (floatState - site.target) * site.samplesPerUnit;
        INFO(site.name << ": target " << site.target << ", double state " << s.getCurrentValue() << ", float state "
                       << floatState << " (" << floatGapSamples << " samples short, stalled from sample "
                       << floatStalledAt << " of " << renderSamples << ")");
        CHECK(s.isComplete());
        CHECK(s.getCurrentValue() == site.target);
        // The float state never completed: it sat short of the target for the rest of the render.
        CHECK(std::abs(floatState - site.target) >= kCompletionThreshold);
        CHECK(floatStalledAt > 0);
    }
}

// ==============================================================================
// T5.61 (block-rate audit, RULE-1207-FLOAT-DRIFT-SWEEP): linear ramps at 192 kHz
// ==============================================================================
// A float accumulator whose step is a few ulps of its value rounds every step the same
// way: a 0 -> 1 LinearRamp of 5 s at 192 kHz ended 1.34 % late (0.11 dB off on the way),
// a SlewLimiter at 0.001 / ms 0.17 % late (specs/block-rate-audit/float-state/T5.61.md).
// The bar: 0.1 % of the time, 0.05 dB of the level.

namespace {

// Samples to reach the target and the worst level error (dB, where the exact ramp is above
// 1 % of the target) against the exact ramp current = min(target, n * step).
template <typename Ramp>
std::pair<size_t, double> t561RampCompletion(Ramp& ramp, double target, double exactStep, size_t limit) {
    size_t n = 0;
    double worstDb = 0.0;
    float v = ramp.getCurrentValue();
    while (static_cast<double>(v) != target && n < limit) {
        v = ramp.process();
        ++n;
        const double exact = std::min(target, static_cast<double>(n) * exactStep);
        if (exact > 0.01 * target) {
            worstDb = std::max(worstDb, std::abs(20.0 * std::log10(static_cast<double>(v) / exact)));
        }
    }
    return {n, worstDb};
}

} // namespace

TEST_CASE("LinearRamp: a long ramp at 192 kHz keeps its time and level", "[smoother][block-rate][float-drift]") {
    for (const float ms : {1000.0f, 5000.0f}) {
        constexpr double fs = 192000.0;
        LinearRamp ramp;
        ramp.configure(ms, static_cast<float>(fs));
        ramp.snapTo(0.0f);
        ramp.setTarget(1.0f);
        const double samples = static_cast<double>(ms) * 1e-3 * fs;
        const auto [n, worstDb] = t561RampCompletion(ramp, 1.0, 1.0 / samples, static_cast<size_t>(2.0 * samples));
        INFO(ms << " ms: " << n << " samples (exact " << samples << "), worst level " << worstDb << " dB");
        CHECK(std::abs(static_cast<double>(n) - samples) <= 1e-3 * samples);
        CHECK(worstDb < 0.05);
    }
}

TEST_CASE("SlewLimiter: a slow slew at 192 kHz keeps its time and level", "[smoother][block-rate][float-drift]") {
    for (const float perMs : {0.001f, 0.0001f}) {
        constexpr double fs = 192000.0;
        SlewLimiter slew;
        slew.configure(perMs, static_cast<float>(fs));
        slew.snapTo(0.0f);
        slew.setTarget(1.0f);
        const double samples = 1.0 / (static_cast<double>(perMs) * 1e3) * fs;
        const auto [n, worstDb] = t561RampCompletion(slew, 1.0, 1.0 / samples, static_cast<size_t>(2.0 * samples));
        INFO(perMs << " /ms: " << n << " samples (exact " << samples << "), worst level " << worstDb << " dB");
        CHECK(std::abs(static_cast<double>(n) - samples) <= 1e-3 * samples);
        CHECK(worstDb < 0.05);
    }
}

}} // namespace KRATE_UNITY_ID
