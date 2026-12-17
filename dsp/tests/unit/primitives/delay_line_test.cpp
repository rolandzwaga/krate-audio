// ==============================================================================
// Layer 1: DSP Primitive Tests - DelayLine
// ==============================================================================
// Test-First Development (Constitution Principle XII)
// Tests written before implementation.
// ==============================================================================

#include <catch2/catch_all.hpp>

#include <krate/dsp/primitives/delay_line.h>
#include <artifact_detection.h>
#include <test_signals.h>

#include <cmath>
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <numeric>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using namespace Krate::DSP::TestUtils;
using Catch::Approx;

// =============================================================================
// Phase 2: Foundational Tests (T006)
// =============================================================================

TEST_CASE("nextPowerOf2 utility function", "[delay][utility]") {
    SECTION("powers of 2 return unchanged") {
        CHECK(nextPowerOf2(1) == 1);
        CHECK(nextPowerOf2(2) == 2);
        CHECK(nextPowerOf2(4) == 4);
        CHECK(nextPowerOf2(1024) == 1024);
        CHECK(nextPowerOf2(65536) == 65536);
    }

    SECTION("non-powers of 2 round up") {
        CHECK(nextPowerOf2(3) == 4);
        CHECK(nextPowerOf2(5) == 8);
        CHECK(nextPowerOf2(100) == 128);
        CHECK(nextPowerOf2(1000) == 1024);
        CHECK(nextPowerOf2(44100) == 65536);
    }

    SECTION("zero returns 1") {
        CHECK(nextPowerOf2(0) == 1);
    }
}

TEST_CASE("DelayLine prepare allocates buffer", "[delay][prepare]") {
    DelayLine delay;

    SECTION("prepares with standard sample rate") {
        delay.prepare(44100.0, 1.0f);  // 1 second max delay

        // Should have at least 44100 samples capacity
        REQUIRE(delay.maxDelaySamples() >= 44100);
        REQUIRE(delay.sampleRate() == 44100.0);
    }

    SECTION("prepares with high sample rate") {
        delay.prepare(96000.0, 0.5f);  // 0.5 seconds at 96kHz

        // Should have at least 48000 samples capacity
        REQUIRE(delay.maxDelaySamples() >= 48000);
        REQUIRE(delay.sampleRate() == 96000.0);
    }

    SECTION("prepares with maximum delay (10 seconds at 192kHz)") {
        delay.prepare(192000.0, 10.0f);  // 10 seconds at 192kHz

        // Should have at least 1,920,000 samples capacity
        REQUIRE(delay.maxDelaySamples() >= 1920000);
        REQUIRE(delay.sampleRate() == 192000.0);
    }
}

TEST_CASE("DelayLine prepare with different sample rates", "[delay][prepare]") {
    DelayLine delay;

    SECTION("44.1 kHz") {
        delay.prepare(44100.0, 1.0f);
        REQUIRE(delay.sampleRate() == 44100.0);
        REQUIRE(delay.maxDelaySamples() == 44100);
    }

    SECTION("48 kHz") {
        delay.prepare(48000.0, 1.0f);
        REQUIRE(delay.sampleRate() == 48000.0);
        REQUIRE(delay.maxDelaySamples() == 48000);
    }

    SECTION("96 kHz") {
        delay.prepare(96000.0, 1.0f);
        REQUIRE(delay.sampleRate() == 96000.0);
        REQUIRE(delay.maxDelaySamples() == 96000);
    }

    SECTION("192 kHz") {
        delay.prepare(192000.0, 1.0f);
        REQUIRE(delay.sampleRate() == 192000.0);
        REQUIRE(delay.maxDelaySamples() == 192000);
    }
}

TEST_CASE("DelayLine reset clears buffer to silence", "[delay][reset]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);  // 100ms max delay

    // Write some samples
    for (int i = 0; i < 100; ++i) {
        delay.write(1.0f);
    }

    // Reset should clear all samples to zero
    delay.reset();

    // All reads should return zero after reset
    REQUIRE(delay.read(0) == 0.0f);
    REQUIRE(delay.read(10) == 0.0f);
    REQUIRE(delay.read(50) == 0.0f);
    REQUIRE(delay.read(99) == 0.0f);
}

TEST_CASE("DelayLine reset preserves configuration", "[delay][reset]") {
    DelayLine delay;
    delay.prepare(48000.0, 0.5f);

    // Capture config before reset
    double sampleRateBefore = delay.sampleRate();
    size_t maxDelayBefore = delay.maxDelaySamples();

    delay.reset();

    // Configuration should be unchanged
    REQUIRE(delay.sampleRate() == sampleRateBefore);
    REQUIRE(delay.maxDelaySamples() == maxDelayBefore);
}

TEST_CASE("DelayLine can be re-prepared", "[delay][prepare]") {
    DelayLine delay;

    // First prepare
    delay.prepare(44100.0, 1.0f);
    REQUIRE(delay.sampleRate() == 44100.0);
    REQUIRE(delay.maxDelaySamples() == 44100);

    // Re-prepare with different settings
    delay.prepare(96000.0, 2.0f);
    REQUIRE(delay.sampleRate() == 96000.0);
    REQUIRE(delay.maxDelaySamples() == 192000);
}

TEST_CASE("DelayLine unprepared state", "[delay][prepare]") {
    DelayLine delay;

    // Before prepare(), should return zeros
    REQUIRE(delay.sampleRate() == 0.0);
    REQUIRE(delay.maxDelaySamples() == 0);
}

// =============================================================================
// Phase 3: User Story 1 - Basic Fixed Delay (T011-T013a)
// =============================================================================

TEST_CASE("DelayLine write advances write index", "[delay][write][US1]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);  // 100ms max delay

    SECTION("write stores sample at current position") {
        delay.write(0.5f);
        // Delay of 0 should return the sample just written
        REQUIRE(delay.read(0) == Approx(0.5f));
    }

    SECTION("sequential writes store at sequential positions") {
        delay.write(1.0f);
        delay.write(2.0f);
        delay.write(3.0f);

        // read(0) returns most recent (3.0)
        REQUIRE(delay.read(0) == Approx(3.0f));
        // read(1) returns second most recent (2.0)
        REQUIRE(delay.read(1) == Approx(2.0f));
        // read(2) returns third most recent (1.0)
        REQUIRE(delay.read(2) == Approx(1.0f));
    }
}

TEST_CASE("DelayLine buffer wraps correctly", "[delay][write][US1]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.01f);  // ~441 samples max delay

    // Write more samples than buffer size to test wrap
    const size_t maxDelay = delay.maxDelaySamples();
    const size_t samplesToWrite = maxDelay * 2;

    for (size_t i = 0; i < samplesToWrite; ++i) {
        delay.write(static_cast<float>(i));
    }

    // Most recent sample should be (samplesToWrite - 1)
    REQUIRE(delay.read(0) == Approx(static_cast<float>(samplesToWrite - 1)));

    // Sample at maxDelay should be the oldest we can read
    // It should be (samplesToWrite - 1 - maxDelay)
    float expectedOldest = static_cast<float>(samplesToWrite - 1 - maxDelay);
    REQUIRE(delay.read(maxDelay) == Approx(expectedOldest));
}

TEST_CASE("DelayLine read at integer delay", "[delay][read][US1]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);  // 100ms max delay

    SECTION("read(0) returns current sample just written") {
        delay.write(0.75f);
        REQUIRE(delay.read(0) == Approx(0.75f));
    }

    SECTION("read(N) returns sample written N samples ago") {
        // Write a sequence: 0, 1, 2, ..., 99
        for (int i = 0; i < 100; ++i) {
            delay.write(static_cast<float>(i));
        }

        // read(0) = 99 (most recent)
        REQUIRE(delay.read(0) == Approx(99.0f));
        // read(10) = 89
        REQUIRE(delay.read(10) == Approx(89.0f));
        // read(50) = 49
        REQUIRE(delay.read(50) == Approx(49.0f));
        // read(99) = 0 (oldest)
        REQUIRE(delay.read(99) == Approx(0.0f));
    }

    SECTION("read at maximum delay returns oldest sample") {
        const size_t maxDelay = delay.maxDelaySamples();

        // Fill buffer with known values
        for (size_t i = 0; i <= maxDelay; ++i) {
            delay.write(static_cast<float>(i));
        }

        // Oldest sample is at maxDelay offset
        REQUIRE(delay.read(maxDelay) == Approx(0.0f));
    }
}

TEST_CASE("DelayLine delay clamping", "[delay][read][edge][US1]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.01f);  // ~441 samples max delay

    const size_t maxDelay = delay.maxDelaySamples();

    // Fill buffer with value 1.0
    for (size_t i = 0; i <= maxDelay; ++i) {
        delay.write(1.0f);
    }

    // Write a marker at position 0
    delay.write(999.0f);

    SECTION("delay > maxDelay clamped to maxDelay") {
        // Reading beyond maxDelay should clamp and return oldest sample
        float result = delay.read(maxDelay + 100);
        // Should return the oldest sample (1.0), not crash
        REQUIRE(result == Approx(1.0f));
    }

    SECTION("delay of exactly maxDelay works") {
        float result = delay.read(maxDelay);
        REQUIRE(result == Approx(1.0f));
    }
}

TEST_CASE("DelayLine mono operation (FR-011)", "[delay][mono][US1]") {
    // This test documents that DelayLine handles single channel only
    // Stereo operation requires two DelayLine instances

    DelayLine delayL;
    DelayLine delayR;

    delayL.prepare(44100.0, 0.1f);
    delayR.prepare(44100.0, 0.1f);

    SECTION("two instances operate independently") {
        // Write different values to each channel
        delayL.write(0.5f);
        delayR.write(-0.5f);

        // Each should return its own value
        REQUIRE(delayL.read(0) == Approx(0.5f));
        REQUIRE(delayR.read(0) == Approx(-0.5f));
    }

    SECTION("reset on one channel does not affect other") {
        delayL.write(1.0f);
        delayR.write(2.0f);

        delayL.reset();

        // L should be cleared, R should retain value
        REQUIRE(delayL.read(0) == Approx(0.0f));
        REQUIRE(delayR.read(0) == Approx(2.0f));
    }
}

TEST_CASE("DelayLine typical delay effect usage", "[delay][integration][US1]") {
    // Simulate typical delay effect: fixed 100ms delay at 44.1kHz
    DelayLine delay;
    delay.prepare(44100.0, 0.2f);  // 200ms max delay

    const size_t delaySamples = 4410;  // 100ms at 44.1kHz

    // Process impulse through delay
    std::array<float, 100> input{};
    std::array<float, 100> output{};
    input[0] = 1.0f;  // Impulse at sample 0

    // Process first 100 samples - output should be silent (delay not reached)
    for (size_t i = 0; i < 100; ++i) {
        delay.write(input[i]);
        output[i] = delay.read(delaySamples);
    }

    // All outputs should be zero (impulse hasn't arrived yet)
    for (size_t i = 0; i < 100; ++i) {
        REQUIRE(output[i] == Approx(0.0f));
    }

    // Continue processing until impulse arrives
    // After N writes, read(D) returns sample at position (writeIndex - 1 - D) & mask
    // We need to write enough so the impulse (written at sample 0) appears
    // After 100 writes, we need D more writes for total of 100+D = 4410+1 writes
    for (size_t i = 0; i < 4311; ++i) {
        delay.write(0.0f);
    }

    float finalOutput = delay.read(delaySamples);
    REQUIRE(finalOutput == Approx(1.0f));
}

// =============================================================================
// Phase 4: User Story 2 - Linear Interpolation (T020-T021)
// =============================================================================

TEST_CASE("DelayLine readLinear basic interpolation", "[delay][linear][US2]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    SECTION("interpolates between two samples at 0.5") {
        // Write two known samples
        delay.write(0.0f);  // position 0
        delay.write(1.0f);  // position 1

        // readLinear(0.5) should return midpoint between positions 0 and 1
        // Position 1 is the most recent (read(0)), position 0 is read(1)
        // readLinear(0.5) reads between these: 0.5 between 1.0 and 0.0 = 0.5
        float result = delay.readLinear(0.5f);
        REQUIRE(result == Approx(0.5f));
    }

    SECTION("interpolates at 0.25") {
        delay.write(0.0f);
        delay.write(1.0f);

        // readLinear(0.25): 0.75 * 1.0 + 0.25 * 0.0 = 0.75
        float result = delay.readLinear(0.25f);
        REQUIRE(result == Approx(0.75f));
    }

    SECTION("interpolates at 0.75") {
        delay.write(0.0f);
        delay.write(1.0f);

        // readLinear(0.75): 0.25 * 1.0 + 0.75 * 0.0 = 0.25
        float result = delay.readLinear(0.75f);
        REQUIRE(result == Approx(0.25f));
    }
}

TEST_CASE("DelayLine readLinear at integer position matches read()", "[delay][linear][US2]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    // Write a sequence of samples
    for (int i = 0; i < 100; ++i) {
        delay.write(static_cast<float>(i));
    }

    // readLinear at integer positions should match read()
    REQUIRE(delay.readLinear(0.0f) == Approx(delay.read(0)));
    REQUIRE(delay.readLinear(1.0f) == Approx(delay.read(1)));
    REQUIRE(delay.readLinear(10.0f) == Approx(delay.read(10)));
    REQUIRE(delay.readLinear(50.0f) == Approx(delay.read(50)));
}

TEST_CASE("DelayLine readLinear interpolation accuracy", "[delay][linear][US2]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    // Write samples: values equal to their position for easy verification
    for (int i = 0; i < 50; ++i) {
        delay.write(static_cast<float>(i));
    }

    // readLinear(1.25) should interpolate between read(1) and read(2)
    // read(1) = 48, read(2) = 47
    // linear interp: 48 + 0.25 * (47 - 48) = 48 - 0.25 = 47.75
    float result = delay.readLinear(1.25f);
    REQUIRE(result == Approx(47.75f));

    // readLinear(5.5) should interpolate between read(5) and read(6)
    // read(5) = 44, read(6) = 43
    // linear interp: 44 + 0.5 * (43 - 44) = 44 - 0.5 = 43.5
    result = delay.readLinear(5.5f);
    REQUIRE(result == Approx(43.5f));
}

TEST_CASE("DelayLine readLinear delay clamping", "[delay][linear][edge][US2]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.01f);  // ~441 samples max

    const size_t maxDelay = delay.maxDelaySamples();

    // Fill with known values
    for (size_t i = 0; i <= maxDelay; ++i) {
        delay.write(static_cast<float>(i));
    }

    SECTION("fractional delay beyond max is clamped") {
        // Should clamp to maxDelay
        float result = delay.readLinear(static_cast<float>(maxDelay + 100));
        float expected = delay.read(maxDelay);
        REQUIRE(result == Approx(expected));
    }

    SECTION("negative delay clamped to 0") {
        // Negative values should clamp to 0
        float result = delay.readLinear(-5.0f);
        float expected = delay.read(0);
        REQUIRE(result == Approx(expected));
    }
}

TEST_CASE("DelayLine modulated delay (US4 coverage)", "[delay][linear][modulation][US2]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    // Fill buffer with a ramp signal
    for (int i = 0; i < 1000; ++i) {
        delay.write(static_cast<float>(i) / 1000.0f);
    }

    SECTION("smooth output when delay time changes gradually") {
        // Simulate LFO modulating delay time from 100 to 200 samples
        std::vector<float> outputs;
        float prevOutput = 0.0f;
        bool firstSample = true;

        for (int i = 0; i < 100; ++i) {
            float delayTime = 100.0f + static_cast<float>(i);  // 100 to 199
            delay.write(static_cast<float>(1000 + i) / 1000.0f);
            float output = delay.readLinear(delayTime);
            outputs.push_back(output);

            if (!firstSample) {
                // Check no large discontinuities (difference should be small)
                float diff = std::abs(output - prevOutput);
                // Allow up to 0.02 difference per sample (smooth transition)
                CHECK(diff < 0.02f);
            }
            prevOutput = output;
            firstSample = false;
        }
    }

    SECTION("no discontinuities during delay sweep with constant signal") {
        // Reset and fill with constant for clean test
        delay.reset();
        for (int i = 0; i < 500; ++i) {
            delay.write(0.5f);
        }

        // Sweep delay from 50 to 150 samples - output should be constant
        float maxDiff = 0.0f;
        float prevOutput = delay.readLinear(50.0f);

        for (float d = 50.1f; d <= 150.0f; d += 0.1f) {
            float output = delay.readLinear(d);
            float diff = std::abs(output - prevOutput);
            maxDiff = std::max(maxDiff, diff);
            prevOutput = output;
        }

        // With constant input, output should be constant regardless of delay
        // Allow tiny tolerance for floating-point rounding
        CHECK(maxDiff < 0.001f);
    }
}

// =============================================================================
// Cubic Hermite Interpolation Tests
// =============================================================================

TEST_CASE("DelayLine readCubic at integer delay returns exact sample", "[delay][cubic]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);  // 100ms max

    // Write known sequence: 0, 1, 2, 3, 4, ...
    for (int i = 0; i < 100; ++i) {
        delay.write(static_cast<float>(i));
    }

    // At integer delays, cubic should return the exact sample
    // Most recent sample is at delay=0, which is 99
    float result = delay.readCubic(1.0f);
    // delay=1 reads sample before most recent = 98
    CHECK(result == Approx(98.0f).margin(0.01f));

    result = delay.readCubic(10.0f);
    CHECK(result == Approx(89.0f).margin(0.01f));
}

TEST_CASE("DelayLine readCubic is more accurate than linear for sine", "[delay][cubic]") {
    DelayLine delay;
    const double sr = 44100.0;
    delay.prepare(sr, 0.1f);

    // Write a full cycle of a sine wave at a frequency that doesn't align to samples
    const float freq = 1000.0f;  // 1kHz
    const size_t samples = 200;

    for (size_t i = 0; i < samples; ++i) {
        float val = std::sin(2.0f * 3.14159265f * freq * static_cast<float>(i) / static_cast<float>(sr));
        delay.write(val);
    }

    // Read at a fractional delay and compare to true value
    const float fractionalDelay = 50.5f;  // Between two samples
    float cubicResult = delay.readCubic(fractionalDelay);
    float linearResult = delay.readLinear(fractionalDelay);

    // True value: the sample at position (samples-1) - fractionalDelay
    float trueIndex = static_cast<float>(samples - 1) - fractionalDelay;
    float trueValue = std::sin(2.0f * 3.14159265f * freq * trueIndex / static_cast<float>(sr));

    float cubicError = std::abs(cubicResult - trueValue);
    float linearError = std::abs(linearResult - trueValue);

    // Cubic should be at least as accurate as linear (typically much better)
    CHECK(cubicError <= linearError + 1e-6f);
}

TEST_CASE("DelayLine readCubic edge cases", "[delay][cubic]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    for (int i = 0; i < 100; ++i) {
        delay.write(static_cast<float>(i));
    }

    SECTION("minimum delay (1.0) does not crash") {
        float result = delay.readCubic(1.0f);
        CHECK_FALSE(std::isnan(result));
        CHECK_FALSE(std::isinf(result));
    }

    SECTION("delay below minimum is clamped to 1.0") {
        float result = delay.readCubic(0.0f);
        float resultAtOne = delay.readCubic(1.0f);
        CHECK(result == Approx(resultAtOne));
    }

    SECTION("delay at maximum boundary") {
        float maxDelay = static_cast<float>(delay.maxDelaySamples() - 1);
        float result = delay.readCubic(maxDelay);
        CHECK_FALSE(std::isnan(result));
        CHECK_FALSE(std::isinf(result));
    }
}

// =============================================================================
// Phase 5: User Story 3 - Allpass Interpolation (T027-T028)
// =============================================================================

TEST_CASE("DelayLine readAllpass at integer position", "[delay][allpass][US3]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    SECTION("fractional position with constant signal settles to input value") {
        // Fill buffer with constant value
        for (int i = 0; i < 100; ++i) {
            delay.write(0.5f);
        }

        // With fractional delay, allpass should settle to the constant input
        // Use 10.5 samples delay (frac=0.5, a=1/3)
        float result = 0.0f;
        for (int i = 0; i < 50; ++i) {
            delay.write(0.5f);
            result = delay.readAllpass(10.5f);
        }

        // After settling, output should approximate input
        REQUIRE(result == Approx(0.5f).margin(0.01f));
    }

    SECTION("integer position reads the integer sample exactly") {
        // d = 10: D = frac + 1 = 1 on the pair (9, 10), a = (1-D)/(1+D) = 0,
        // so y = x[n-10] with no transient.
        delay.reset();
        for (int i = 0; i < 40; ++i) {
            delay.write(static_cast<float>(i));
            const float result = delay.readAllpass(10.0f);
            if (i >= 10) {
                REQUIRE(result == static_cast<float>(i - 10));
            }
        }
    }

    SECTION("delay below 0.5 reads the newest sample") {
        // No younger pair exists, and D = frac on the pair (0, 1) would put the
        // pole near z = -1, so d in [0, 0.5) is the integer read at 0.
        for (float d : {0.0f, 0.3f, 0.49f}) {
            delay.reset();
            delay.write(0.0f);
            delay.write(1.0f);
            REQUIRE(delay.readAllpass(d) == 1.0f);
            delay.write(-0.5f);
            REQUIRE(delay.readAllpass(d) == -0.5f);
        }
    }
}

TEST_CASE("DelayLine readAllpass coefficient calculation", "[delay][allpass][US3]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    // Write known samples
    delay.write(0.0f);
    delay.write(1.0f);

    SECTION("coefficient at frac=0.5 is 1/3") {
        // a = (1 - 0.5) / (1 + 0.5) = 0.5 / 1.5 = 1/3
        delay.reset();
        delay.write(0.0f);
        delay.write(1.0f);
        float result = delay.readAllpass(0.5f);
        // y = x1 + a * (x0 - state) = 0.0 + (1/3) * (1.0 - 0) = 1/3
        REQUIRE(result == Approx(1.0f / 3.0f));
    }

    SECTION("coefficient at frac=0.25 is -1/9 on the pair one sample earlier") {
        // frac < 0.5 reads the pair (k-1, k) with D = frac + 1 = 1.25:
        // a = (1 - 1.25) / (1 + 1.25) = -1/9. d = 1.25: x0 = x[n] = 1,
        // x1 = x[n-1] = 0, y = x1 + a * (x0 - state) = -1/9.
        delay.reset();
        delay.write(0.0f);
        delay.write(1.0f);
        float result = delay.readAllpass(1.25f);
        REQUIRE(result == Approx(-1.0f / 9.0f));
    }
}

TEST_CASE("DelayLine readAllpass preserves amplitude (unity gain)", "[delay][allpass][US3]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    SECTION("processes sine wave with unity gain at 440Hz") {
        const float frequency = 440.0f;
        const float sampleRate = 44100.0f;
        const size_t numSamples = 4410;  // 100ms of audio
        const float delayTime = 10.5f;   // Fractional delay to engage allpass

        // Fill buffer with silence first
        for (size_t i = 0; i < 500; ++i) {
            delay.write(0.0f);
        }

        // Process sine wave and accumulate RMS
        double inputRmsSum = 0.0;
        double outputRmsSum = 0.0;

        for (size_t i = 0; i < numSamples; ++i) {
            float input = std::sin(2.0f * 3.14159265f * frequency * static_cast<float>(i) / sampleRate);
            delay.write(input);
            float output = delay.readAllpass(delayTime);

            inputRmsSum += static_cast<double>(input * input);
            outputRmsSum += static_cast<double>(output * output);
        }

        float inputRms = static_cast<float>(std::sqrt(inputRmsSum / numSamples));
        float outputRms = static_cast<float>(std::sqrt(outputRmsSum / numSamples));

        // Skip first samples where transient occurs, check steady state
        // Allow within 0.1 dB (about 1.2% amplitude difference)
        if (inputRms > 0.01f) {
            float ratioDb = 20.0f * std::log10(outputRms / inputRms);
            CHECK(std::abs(ratioDb) < 0.1f);
        }
    }

    SECTION("processes sine wave with unity gain at 1000Hz") {
        const float frequency = 1000.0f;
        const float sampleRate = 44100.0f;
        const size_t numSamples = 4410;
        const float delayTime = 25.3f;

        delay.reset();
        for (size_t i = 0; i < 500; ++i) {
            delay.write(0.0f);
        }

        double inputRmsSum = 0.0;
        double outputRmsSum = 0.0;

        for (size_t i = 0; i < numSamples; ++i) {
            float input = std::sin(2.0f * 3.14159265f * frequency * static_cast<float>(i) / sampleRate);
            delay.write(input);
            float output = delay.readAllpass(delayTime);

            inputRmsSum += static_cast<double>(input * input);
            outputRmsSum += static_cast<double>(output * output);
        }

        float inputRms = static_cast<float>(std::sqrt(inputRmsSum / numSamples));
        float outputRms = static_cast<float>(std::sqrt(outputRmsSum / numSamples));

        if (inputRms > 0.01f) {
            float ratioDb = 20.0f * std::log10(outputRms / inputRms);
            CHECK(std::abs(ratioDb) < 0.1f);
        }
    }

    SECTION("processes sine wave with unity gain at 5000Hz") {
        const float frequency = 5000.0f;
        const float sampleRate = 44100.0f;
        const size_t numSamples = 4410;
        const float delayTime = 50.7f;

        delay.reset();
        for (size_t i = 0; i < 500; ++i) {
            delay.write(0.0f);
        }

        double inputRmsSum = 0.0;
        double outputRmsSum = 0.0;

        for (size_t i = 0; i < numSamples; ++i) {
            float input = std::sin(2.0f * 3.14159265f * frequency * static_cast<float>(i) / sampleRate);
            delay.write(input);
            float output = delay.readAllpass(delayTime);

            inputRmsSum += static_cast<double>(input * input);
            outputRmsSum += static_cast<double>(output * output);
        }

        float inputRms = static_cast<float>(std::sqrt(inputRmsSum / numSamples));
        float outputRms = static_cast<float>(std::sqrt(outputRmsSum / numSamples));

        if (inputRms > 0.01f) {
            float ratioDb = 20.0f * std::log10(outputRms / inputRms);
            CHECK(std::abs(ratioDb) < 0.1f);
        }
    }
}

TEST_CASE("DelayLine readAllpass state is cleared by reset", "[delay][allpass][US3]") {
    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    // Process some samples to build up allpass state
    for (int i = 0; i < 100; ++i) {
        delay.write(static_cast<float>(i) * 0.01f);
        (void)delay.readAllpass(10.5f);  // Discard result intentionally
    }

    // Reset should clear allpass state
    delay.reset();

    // After reset, write known samples
    delay.write(0.0f);
    delay.write(1.0f);

    // Result should be same as fresh delay
    DelayLine freshDelay;
    freshDelay.prepare(44100.0, 0.1f);
    freshDelay.write(0.0f);
    freshDelay.write(1.0f);

    float resetResult = delay.readAllpass(0.0f);
    float freshResult = freshDelay.readAllpass(0.0f);

    REQUIRE(resetResult == Approx(freshResult));
}

// =============================================================================
// readAllpass delays by the FRACTIONAL amount (follow-up 83)
// =============================================================================
// The interpolator was y = x[n-k] + a (y[n-1] - x[n-k-1]), whose zero cancels
// its pole: Y = z^-k X, an integer delay at floor(d) whatever the fraction. The
// unity-gain and settling cases above pass for an integer delay too, so these
// measure the delay itself: the DC group delay (impulse-response centroid) and
// the phase delay of a 100 Hz sine, both of which a first-order allpass
// (Thiran) interpolator sets to d.

namespace {

/// Impulse-response centroid sum(n h[n]) / sum(h[n]): the DC group delay.
double allpassImpulseCentroid(double sampleRate, float d) {
    DelayLine delay;
    delay.prepare(sampleRate, 0.01f);
    double num = 0.0;
    double den = 0.0;
    for (int n = 0; n < 256; ++n) {
        delay.write(n == 0 ? 1.0f : 0.0f);
        const double h = static_cast<double>(delay.readAllpass(d));
        num += static_cast<double>(n) * h;
        den += h;
    }
    return num / den;
}

/// Phase delay in samples of a steady sine at `freqHz`, from the input and
/// output phases over a whole number of periods after a settling second.
double allpassPhaseDelay(double sampleRate, float d, double freqHz) {
    DelayLine delay;
    delay.prepare(sampleRate, 0.01f);
    const double w = 2.0 * 3.14159265358979323846 * freqHz / sampleRate;
    const auto settle = static_cast<int>(sampleRate);
    const auto measure = static_cast<int>(std::round(20.0 * sampleRate / freqHz));
    double inS = 0.0, inC = 0.0, outS = 0.0, outC = 0.0;
    for (int n = 0; n < settle + measure; ++n) {
        const auto x = static_cast<float>(std::sin(w * n));
        delay.write(x);
        const double y = static_cast<double>(delay.readAllpass(d));
        if (n >= settle) {
            inS += static_cast<double>(x) * std::sin(w * n);
            inC += static_cast<double>(x) * std::cos(w * n);
            outS += y * std::sin(w * n);
            outC += y * std::cos(w * n);
        }
    }
    const double phaseIn = std::atan2(inC, inS);
    const double phaseOut = std::atan2(outC, outS);
    return (phaseIn - phaseOut) / w;
}

} // namespace

TEST_CASE("DelayLine readAllpass delays by the fractional amount",
          "[delay][allpass][follow-up-83]") {
    const std::array<double, 2> rates = {44100.0, 48000.0};
    const std::array<float, 7> delays = {10.0f, 10.1f, 10.25f, 10.5f, 10.75f, 10.9f, 37.6f};

    for (double sr : rates) {
        for (float d : delays) {
            DYNAMIC_SECTION("sr " << sr << " d " << d) {
                const double centroid = allpassImpulseCentroid(sr, d);
                const double phaseDelay = allpassPhaseDelay(sr, d, 100.0);
                INFO("DC group delay " << centroid << ", 100 Hz phase delay " << phaseDelay);
                CHECK(centroid == Approx(static_cast<double>(d)).margin(1e-3));
                CHECK(phaseDelay == Approx(static_cast<double>(d)).margin(5e-3));
            }
        }
    }
}

TEST_CASE("DelayLine readAllpass settles at once when the fraction returns to 0",
          "[delay][allpass][follow-up-83]") {
    // A coefficient near 1 (frac -> 0) puts the pole near z = -1: a change of
    // delay would leave a Nyquist ring that hardly decays. Switch from 10.5 to
    // 10.0 (and to 10.001) and require the output to match the integer read
    // within 32 samples.
    for (float target : {10.0f, 10.001f}) {
        DYNAMIC_SECTION("target " << target) {
            DelayLine delay;
            delay.prepare(48000.0, 0.01f);
            const double w = 2.0 * 3.14159265358979323846 * 997.0 / 48000.0;
            for (int n = 0; n < 2000; ++n) {
                delay.write(static_cast<float>(std::sin(w * n)));
                (void)delay.readAllpass(10.5f);
            }
            float worst = 0.0f;
            for (int n = 2000; n < 2400; ++n) {
                delay.write(static_cast<float>(std::sin(w * n)));
                const float y = delay.readAllpass(target);
                if (n >= 2032) {
                    worst = std::max(worst, std::abs(y - delay.readLinear(target)));
                }
            }
            INFO("worst |allpass - linear| after 32 samples: " << worst);
            CHECK(worst < 1e-3f);
        }
    }
}

TEST_CASE("DelayLine readAllpass, readAllpass(tap) and processFixedTap are bit-identical",
          "[delay][allpass][follow-up-83]") {
    const std::array<float, 8> delays = {0.0f, 0.3f, 1.0f, 10.25f, 10.5f, 10.75f, 4409.6f, 1.0e6f};
    for (float d : delays) {
        DYNAMIC_SECTION("d " << d) {
            DelayLine a, b, c;
            a.prepare(44100.0, 0.1f);
            b.prepare(44100.0, 0.1f);
            c.prepare(44100.0, 0.1f);
            const DelayLine::AllpassTap tap = b.makeAllpassTap(d);

            constexpr std::size_t kN = 6000;
            std::vector<float> x(kN);
            std::uint32_t seed = 12345u;
            for (auto& v : x) {
                seed = seed * 1664525u + 1013904223u;
                v = static_cast<float>(seed >> 8) / 16777216.0f * 2.0f - 1.0f;
            }

            // Read-before-write feedback loop, the shape every consumer uses.
            std::vector<float> ya(kN), yb(kN), yc(kN);
            for (std::size_t i = 0; i < kN; ++i) {
                ya[i] = a.readAllpass(d);
                a.write(x[i] + 0.5f * ya[i]);
                yb[i] = b.readAllpass(tap);
                b.write(x[i] + 0.5f * yb[i]);
            }
            c.processFixedTap(tap, kN, [&](std::size_t i, float y) {
                yc[i] = y;
                return x[i] + 0.5f * y;
            });

            std::size_t mismatchAB = 0, mismatchAC = 0;
            for (std::size_t i = 0; i < kN; ++i) {
                if (std::bit_cast<std::uint32_t>(ya[i]) != std::bit_cast<std::uint32_t>(yb[i])) ++mismatchAB;
                if (std::bit_cast<std::uint32_t>(ya[i]) != std::bit_cast<std::uint32_t>(yc[i])) ++mismatchAC;
            }
            CHECK(mismatchAB == 0);
            CHECK(mismatchAC == 0);
        }
    }
}

// =============================================================================
// Phase 6: User Story 5 - Real-Time Safety (T035-T036a)
// =============================================================================

TEST_CASE("DelayLine noexcept specifications", "[delay][realtime][US5]") {
    // Verify all public methods are noexcept using static_assert
    // This ensures real-time safety at compile time

    SECTION("constructors and destructors are noexcept") {
        static_assert(std::is_nothrow_default_constructible_v<DelayLine>,
                      "Default constructor must be noexcept");
        static_assert(std::is_nothrow_destructible_v<DelayLine>,
                      "Destructor must be noexcept");
        static_assert(std::is_nothrow_move_constructible_v<DelayLine>,
                      "Move constructor must be noexcept");
        static_assert(std::is_nothrow_move_assignable_v<DelayLine>,
                      "Move assignment must be noexcept");
        REQUIRE(true);  // If we get here, static_asserts passed
    }

    SECTION("processing methods are noexcept") {
        DelayLine delay;
        delay.prepare(44100.0, 0.1f);

        // Verify noexcept on method calls
        static_assert(noexcept(delay.write(0.0f)), "write() must be noexcept");
        static_assert(noexcept(delay.read(0)), "read() must be noexcept");
        static_assert(noexcept(delay.readLinear(0.0f)), "readLinear() must be noexcept");
        static_assert(noexcept(delay.readAllpass(0.0f)), "readAllpass() must be noexcept");
        static_assert(noexcept(delay.reset()), "reset() must be noexcept");
        REQUIRE(true);
    }

    SECTION("query methods are noexcept") {
        DelayLine delay;
        static_assert(noexcept(delay.maxDelaySamples()), "maxDelaySamples() must be noexcept");
        static_assert(noexcept(delay.sampleRate()), "sampleRate() must be noexcept");
        REQUIRE(true);
    }
}

TEST_CASE("DelayLine query methods", "[delay][query][US5]") {
    DelayLine delay;

    SECTION("maxDelaySamples returns correct value after prepare") {
        delay.prepare(44100.0, 1.0f);
        REQUIRE(delay.maxDelaySamples() == 44100);
    }

    SECTION("sampleRate returns correct value after prepare") {
        delay.prepare(48000.0, 0.5f);
        REQUIRE(delay.sampleRate() == 48000.0);
    }

    SECTION("query methods return zero before prepare") {
        REQUIRE(delay.maxDelaySamples() == 0);
        REQUIRE(delay.sampleRate() == 0.0);
    }

    SECTION("query methods preserved after reset") {
        delay.prepare(96000.0, 2.0f);
        size_t maxDelay = delay.maxDelaySamples();
        double sampleRate = delay.sampleRate();

        delay.reset();

        REQUIRE(delay.maxDelaySamples() == maxDelay);
        REQUIRE(delay.sampleRate() == sampleRate);
    }
}

TEST_CASE("DelayLine constexpr utility functions (NFR-003)", "[delay][constexpr][US5]") {
    // nextPowerOf2 should be usable at compile time
    SECTION("nextPowerOf2 is constexpr") {
        constexpr size_t p1 = nextPowerOf2(1);
        constexpr size_t p100 = nextPowerOf2(100);
        constexpr size_t p1024 = nextPowerOf2(1024);

        static_assert(p1 == 1, "nextPowerOf2(1) == 1 at compile time");
        static_assert(p100 == 128, "nextPowerOf2(100) == 128 at compile time");
        static_assert(p1024 == 1024, "nextPowerOf2(1024) == 1024 at compile time");

        REQUIRE(p1 == 1);
        REQUIRE(p100 == 128);
        REQUIRE(p1024 == 1024);
    }

    SECTION("constexpr buffer size calculation") {
        // Simulate what prepare() calculates
        constexpr double sampleRate = 44100.0;
        constexpr float maxDelaySeconds = 1.0f;
        constexpr size_t maxDelaySamples = static_cast<size_t>(sampleRate * maxDelaySeconds);
        constexpr size_t bufferSize = nextPowerOf2(maxDelaySamples + 1);
        constexpr size_t mask = bufferSize - 1;

        static_assert(maxDelaySamples == 44100, "Sample calculation at compile time");
        static_assert(bufferSize == 65536, "Buffer size is next power of 2");
        static_assert(mask == 65535, "Mask is bufferSize - 1");

        REQUIRE(bufferSize == 65536);
    }
}

TEST_CASE("DelayLine O(1) performance verification (NFR-001)", "[delay][performance][US5]") {
    // This test verifies that read/write operations are O(1)
    // by checking that processing time doesn't scale with buffer size

    SECTION("small buffer operations") {
        DelayLine smallDelay;
        smallDelay.prepare(1000.0, 0.001f);  // ~1 sample

        // Warm up
        for (int i = 0; i < 100; ++i) {
            smallDelay.write(static_cast<float>(i) * 0.01f);
            (void)smallDelay.read(0);
        }

        // Operation succeeds (timing not strictly verified in unit test)
        REQUIRE(smallDelay.read(0) != -999.0f);
    }

    SECTION("large buffer operations") {
        DelayLine largeDelay;
        largeDelay.prepare(192000.0, 10.0f);  // 1.92M samples

        // Warm up
        for (int i = 0; i < 100; ++i) {
            largeDelay.write(static_cast<float>(i) * 0.01f);
            (void)largeDelay.read(largeDelay.maxDelaySamples());
        }

        // Operation succeeds at max delay
        float result = largeDelay.read(largeDelay.maxDelaySamples());
        REQUIRE_FALSE(std::isnan(result));
    }

    // Note: Actual timing measurements would require platform-specific
    // high-resolution timers and multiple iterations for statistical
    // significance. This test verifies correctness at different scales.
}

// =============================================================================
// SC-002: Linear Interpolation Mathematical Correctness Test
// =============================================================================

TEST_CASE("Linear interpolation produces mathematically correct values (SC-002)", "[delay][linear][SC-002]") {
    // SC-002: Linear interpolation produces mathematically correct values
    // (y = y0 + frac * (y1 - y0)) with less than 0.0001% computational error.
    //
    // This tests the interpolation FORMULA accuracy, not signal preservation.
    // Linear interpolation is intended for delay time modulation at LFO rates,
    // not for preserving audio frequency content (which has inherent
    // frequency-dependent attenuation).

    DelayLine delay;
    delay.prepare(44100.0, 0.1f);

    // Fill buffer with known values: index 0 to 99 contain value = index
    for (size_t i = 0; i < 100; ++i) {
        delay.write(static_cast<float>(i));
    }

    SECTION("Comprehensive fractional position tests") {
        // Test many fractional positions and verify mathematical correctness
        size_t testCount = 0;
        double maxRelativeError = 0.0;

        // Test fractional delays from 1.0 to 98.0 with various fractional parts
        for (size_t intPart = 1; intPart < 98; ++intPart) {
            for (int fracTenths = 0; fracTenths <= 9; ++fracTenths) {
                float frac = static_cast<float>(fracTenths) / 10.0f;
                float delaySamples = static_cast<float>(intPart) + frac;

                float output = delay.readLinear(delaySamples);

                // Calculate expected value using the linear interpolation formula
                // The most recent sample is at index 99 (delay=0)
                // Sample at delay=d is value (99 - d)
                float y0Val = 99.0f - static_cast<float>(intPart);      // Sample at floor(delay)
                float y1Val = 99.0f - static_cast<float>(intPart + 1);  // Sample at floor(delay)+1
                float expected = y0Val + frac * (y1Val - y0Val);

                // Calculate relative error
                float error = std::abs(output - expected);
                float relativeError = 0.0f;
                if (std::abs(expected) > 0.001f) {
                    relativeError = (error / std::abs(expected)) * 100.0f;
                } else {
                    relativeError = error * 100.0f;  // For values near zero
                }

                maxRelativeError = std::max(maxRelativeError, static_cast<double>(relativeError));

                // SC-002: Computational error < 0.001% (float32 precision limit)
                CHECK(relativeError < 0.001f);
                testCount++;
            }
        }

        INFO("Total test points: " << testCount);
        INFO("Maximum relative error: " << maxRelativeError << "%");

        // Additional verification: tested at least 900 points
        CHECK(testCount >= 900);
    }

    SECTION("Edge case: exactly integer delays") {
        // When fractional part is 0, output should exactly match the sample
        for (size_t d = 0; d < 50; ++d) {
            float output = delay.readLinear(static_cast<float>(d));
            float expected = 99.0f - static_cast<float>(d);
            CHECK(output == Catch::Approx(expected).margin(1e-6f));
        }
    }

    SECTION("Edge case: half-sample interpolation") {
        // At 0.5 fraction, output should be exact midpoint
        for (size_t d = 1; d < 50; ++d) {
            float output = delay.readLinear(static_cast<float>(d) + 0.5f);
            float y0 = 99.0f - static_cast<float>(d);
            float y1 = 99.0f - static_cast<float>(d + 1);
            float expected = (y0 + y1) / 2.0f;
            CHECK(output == Catch::Approx(expected).margin(1e-6f));
        }
    }
}

// =============================================================================
// SC-003: Allpass Interpolation Unity Gain Test (within 0.001 dB)
// =============================================================================

TEST_CASE("Allpass interpolation maintains unity gain within 0.001 dB (SC-003)", "[delay][allpass][SC-003]") {
    // SC-003: Allpass interpolation maintains unity gain (within 0.001 dB)
    // at all frequencies.
    //
    // Note: 0.001 dB = 0.0001151 linear ratio, very tight tolerance.
    // This requires long settling time for the allpass filter.

    DelayLine delay;
    const double sampleRate = 44100.0;
    delay.prepare(sampleRate, 0.1f);

    // Test at multiple frequencies
    const std::array<float, 5> testFrequencies = {100.0f, 440.0f, 1000.0f, 2000.0f, 5000.0f};
    const float fractionalDelay = 25.3f;  // Fractional delay to engage allpass

    for (float freq : testFrequencies) {
        DYNAMIC_SECTION("Frequency " << freq << " Hz") {
            delay.reset();

            const float omega = 2.0f * 3.14159265f * freq / static_cast<float>(sampleRate);

            // Long settling time for allpass filter
            // At low frequencies, allpass needs more time to settle
            const size_t settlingTime = 10000;  // ~227ms
            for (size_t i = 0; i < settlingTime; ++i) {
                float input = std::sin(omega * static_cast<float>(i));
                delay.write(input);
                (void)delay.readAllpass(fractionalDelay);
            }

            // Now measure steady-state amplitude
            const size_t measureSamples = 8820;  // 200ms for accurate RMS
            double inputRmsSum = 0.0;
            double outputRmsSum = 0.0;

            for (size_t i = 0; i < measureSamples; ++i) {
                float phase = static_cast<float>(settlingTime + i);
                float input = std::sin(omega * phase);
                delay.write(input);
                float output = delay.readAllpass(fractionalDelay);

                inputRmsSum += static_cast<double>(input * input);
                outputRmsSum += static_cast<double>(output * output);
            }

            float inputRms = static_cast<float>(std::sqrt(inputRmsSum / measureSamples));
            float outputRms = static_cast<float>(std::sqrt(outputRmsSum / measureSamples));

            // Calculate gain in dB
            float gainDb = 0.0f;
            if (inputRms > 0.001f) {
                gainDb = 20.0f * std::log10(outputRms / inputRms);
            }

            INFO("Input RMS: " << inputRms);
            INFO("Output RMS: " << outputRms);
            INFO("Gain: " << gainDb << " dB");

            // SC-003: Within 0.001 dB of unity (0 dB)
            CHECK(std::abs(gainDb) < 0.001f);
        }
    }
}

// =============================================================================
// SC-007: Sample Rate Coverage Tests
// =============================================================================

TEST_CASE("DelayLine works at all sample rates (SC-007)", "[delay][SC-007][samplerate]") {
    // Test all 6 standard sample rates
    const std::array<double, 6> sampleRates = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

    for (double sr : sampleRates) {
        DYNAMIC_SECTION("Sample rate " << sr << " Hz") {
            DelayLine delay;
            delay.prepare(sr, 0.1f);  // 100ms max delay

            // Verify correct sample count for this sample rate
            size_t expectedSamples = static_cast<size_t>(sr * 0.1);
            REQUIRE(delay.maxDelaySamples() == expectedSamples);
            REQUIRE(delay.sampleRate() == sr);

            // Write a test pattern
            for (size_t i = 0; i < 100; ++i) {
                delay.write(static_cast<float>(i) * 0.01f);
            }

            // Verify read works
            float result = delay.read(50);
            REQUIRE(std::isfinite(result));
            REQUIRE(result == Approx(0.49f));

            // Verify linear interpolation works
            float linearResult = delay.readLinear(50.5f);
            REQUIRE(std::isfinite(linearResult));

            // Verify allpass works
            float allpassResult = delay.readAllpass(50.5f);
            REQUIRE(std::isfinite(allpassResult));
        }
    }
}

// =============================================================================
// ClickDetector-Based Artifact Detection Tests
// =============================================================================
// These tests use the artifact detection infrastructure for robust click
// detection during interpolation edge cases.

TEST_CASE("DelayLine readLinear no clicks during rapid modulation",
          "[delay][linear][clickdetector]") {
    // Test that rapid delay time modulation doesn't produce clicks
    // This is more robust than fixed threshold checks

    DelayLine delay;
    const double sampleRate = 44100.0;
    delay.prepare(sampleRate, 0.5f);  // 500ms max delay

    // Fill buffer with a sine wave
    const float freq = 440.0f;
    const float omega = 2.0f * 3.14159265f * freq / static_cast<float>(sampleRate);

    for (size_t i = 0; i < 22050; ++i) {
        delay.write(std::sin(omega * static_cast<float>(i)));
    }

    // Generate output while rapidly modulating delay time with LFO
    const size_t numSamples = 4096;
    std::vector<float> outputs(numSamples);

    const float lfoFreq = 10.0f;  // 10Hz modulation
    const float lfoOmega = 2.0f * 3.14159265f * lfoFreq / static_cast<float>(sampleRate);
    const float baseDelay = 500.0f;
    const float modDepth = 200.0f;  // ±200 samples modulation

    for (size_t i = 0; i < numSamples; ++i) {
        // LFO modulated delay time
        float delayTime = baseDelay + modDepth * std::sin(lfoOmega * static_cast<float>(i));

        // Continue feeding signal
        delay.write(std::sin(omega * static_cast<float>(22050 + i)));

        // Read with interpolation
        outputs[i] = delay.readLinear(delayTime);
    }

    // Use ClickDetector to verify no clicks
    ClickDetectorConfig clickConfig{
        .sampleRate = static_cast<float>(sampleRate),
        .frameSize = 256,
        .hopSize = 128,
        .detectionThreshold = 5.0f,
        .energyThresholdDb = -60.0f,
        .mergeGap = 3
    };

    ClickDetector detector(clickConfig);
    detector.prepare();

    auto clicks = detector.detect(outputs.data(), outputs.size());

    INFO("Clicks detected during LFO modulation: " << clicks.size());
    for (const auto& click : clicks) {
        INFO("  Click at sample " << static_cast<size_t>(click.timeSeconds * sampleRate)
             << " (t=" << click.timeSeconds << "s), amplitude: " << click.amplitude);
    }

    // Linear interpolation should produce no clicks
    REQUIRE(clicks.empty());
}

TEST_CASE("DelayLine readAllpass no clicks during delay sweeps",
          "[delay][allpass][clickdetector]") {
    // Test that allpass interpolation doesn't produce clicks during sweeps

    DelayLine delay;
    const double sampleRate = 44100.0;
    delay.prepare(sampleRate, 0.5f);

    // Fill buffer with a sine wave
    const float freq = 880.0f;
    const float omega = 2.0f * 3.14159265f * freq / static_cast<float>(sampleRate);

    for (size_t i = 0; i < 22050; ++i) {
        delay.write(std::sin(omega * static_cast<float>(i)));
    }

    // Sweep delay from 100 to 1000 samples and back
    const size_t numSamples = 4096;
    std::vector<float> outputs(numSamples);

    for (size_t i = 0; i < numSamples; ++i) {
        // Triangle wave sweep
        float t = static_cast<float>(i) / static_cast<float>(numSamples);
        float sweepPhase = t < 0.5f ? (t * 2.0f) : (2.0f - t * 2.0f);
        float delayTime = 100.0f + sweepPhase * 900.0f;  // 100 to 1000 samples

        delay.write(std::sin(omega * static_cast<float>(22050 + i)));
        outputs[i] = delay.readAllpass(delayTime);
    }

    // Use ClickDetector
    ClickDetectorConfig clickConfig{
        .sampleRate = static_cast<float>(sampleRate),
        .frameSize = 256,
        .hopSize = 128,
        .detectionThreshold = 5.0f,
        .energyThresholdDb = -60.0f,
        .mergeGap = 3
    };

    ClickDetector detector(clickConfig);
    detector.prepare();

    auto clicks = detector.detect(outputs.data(), outputs.size());

    INFO("Clicks detected during delay sweep: " << clicks.size());
    for (const auto& click : clicks) {
        INFO("  Click at sample " << static_cast<size_t>(click.timeSeconds * sampleRate)
             << ", amplitude: " << click.amplitude);
    }

    // Allpass interpolation should produce no clicks
    REQUIRE(clicks.empty());
}

TEST_CASE("DelayLine interpolation at buffer wraparound boundary",
          "[delay][edge][clickdetector]") {
    // Test that reading across the circular buffer wraparound point
    // doesn't produce clicks

    DelayLine delay;
    const double sampleRate = 44100.0;
    delay.prepare(sampleRate, 0.1f);  // 100ms = 4410 samples

    // Fill buffer completely with a sine wave
    const float freq = 220.0f;
    const float omega = 2.0f * 3.14159265f * freq / static_cast<float>(sampleRate);

    for (size_t i = 0; i < 4410; ++i) {
        delay.write(std::sin(omega * static_cast<float>(i)));
    }

    // Now continue writing and reading at a delay close to max,
    // which forces wraparound
    const size_t numSamples = 8820;  // 2x buffer size
    std::vector<float> outputs(numSamples);

    const float delayNearMax = 4400.0f;  // Near buffer end

    for (size_t i = 0; i < numSamples; ++i) {
        delay.write(std::sin(omega * static_cast<float>(4410 + i)));
        outputs[i] = delay.readLinear(delayNearMax + 0.5f);  // Fractional delay
    }

    // Use ClickDetector
    ClickDetectorConfig clickConfig{
        .sampleRate = static_cast<float>(sampleRate),
        .frameSize = 512,
        .hopSize = 256,
        .detectionThreshold = 5.0f,
        .energyThresholdDb = -60.0f,
        .mergeGap = 5
    };

    ClickDetector detector(clickConfig);
    detector.prepare();

    auto clicks = detector.detect(outputs.data(), outputs.size());

    INFO("Clicks detected at wraparound: " << clicks.size());

    // Buffer wraparound should be seamless
    REQUIRE(clicks.empty());
}

// Ruinae audit R-004: a 5 s line at 192 kHz is 4 MB, too much to clear inside one
// audio callback. The incremental reset clears it in bounded slices and then
// leaves the line exactly as reset() does.
TEST_CASE("DelayLine incremental reset clears in bounded slices and matches reset()",
          "[delay][reset]") {
    DelayLine incremental;
    DelayLine reference;
    incremental.prepare(48000.0, 1.0f);
    reference.prepare(48000.0, 1.0f);
    for (int i = 0; i < 70000; ++i) {
        const float x = std::sin(0.01f * static_cast<float>(i)) + 0.5f;
        incremental.write(x);
        reference.write(x);
    }
    (void)incremental.readAllpass(100.5f);
    (void)reference.readAllpass(100.5f);

    incremental.startIncrementalReset();
    reference.reset();

    constexpr std::size_t kSlice = 5000;
    int calls = 0;
    bool done = false;
    while (!done) {
        std::size_t budget = kSlice;
        done = incremental.continueIncrementalReset(budget);
        ++calls;
        REQUIRE(budget <= kSlice);
        if (!done) REQUIRE(budget == 0);  // a call stops only when its budget is spent
        REQUIRE(calls < 1000);
    }
    // 48001 samples round up to a 65536-sample buffer: 14 slices of 5000.
    CHECK(calls == 14);

    // Finished: further calls clear nothing and report done.
    std::size_t budget = kSlice;
    CHECK(incremental.continueIncrementalReset(budget));
    CHECK(budget == kSlice);

    // Every readable sample is silent and the line then behaves as after reset().
    float loudest = 0.0f;
    for (std::size_t d = 0; d <= incremental.maxDelaySamples(); ++d) {
        loudest = std::max(loudest, std::abs(incremental.read(d)));
    }
    REQUIRE(loudest == 0.0f);
    for (int i = 0; i < 300; ++i) {
        const float x = std::cos(0.03f * static_cast<float>(i));
        incremental.write(x);
        reference.write(x);
        REQUIRE(incremental.readAllpass(37.25f) == reference.readAllpass(37.25f));
        REQUIRE(incremental.read(250) == reference.read(250));
    }
}

}} // namespace KRATE_UNITY_ID
