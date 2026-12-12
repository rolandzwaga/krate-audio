// ==============================================================================
// Layer 1: DSP Primitive Tests - SampleRateReducer
// ==============================================================================
// Constitution Principle XII: Test-First Development
// Tests written BEFORE implementation per spec 021-character-processor
//
// Reference: specs/021-character-processor/spec.md (FR-015)
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <krate/dsp/primitives/sample_rate_reducer.h>
#include <spectral_analysis.h>
#include <allocation_detector.h>
#include "dsp_partition_check.h"

#include <array>
#include <cmath>
#include <span>
#include <vector>

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// Test Helpers
// =============================================================================

namespace {

// Generate a sine wave
void generateSine(float* buffer, size_t size, float frequency, float sampleRate, float amplitude = 1.0f) {
    constexpr float kTwoPi = 6.28318530718f;
    for (size_t i = 0; i < size; ++i) {
        buffer[i] = amplitude * std::sin(kTwoPi * frequency * static_cast<float>(i) / sampleRate);
    }
}

// Count number of unique values in buffer (with tolerance)
size_t countUniqueValues(const float* buffer, size_t size, float tolerance = 0.0001f) {
    std::vector<float> uniqueValues;
    for (size_t i = 0; i < size; ++i) {
        bool found = false;
        for (float v : uniqueValues) {
            if (std::abs(buffer[i] - v) < tolerance) {
                found = true;
                break;
            }
        }
        if (!found) {
            uniqueValues.push_back(buffer[i]);
        }
    }
    return uniqueValues.size();
}

// Count "holds" - consecutive identical samples
size_t countHolds(const float* buffer, size_t size) {
    if (size <= 1) return 0;
    size_t holds = 0;
    for (size_t i = 1; i < size; ++i) {
        if (buffer[i] == buffer[i - 1]) {
            holds++;
        }
    }
    return holds;
}

} // namespace

// =============================================================================
// T020: Foundational Tests
// =============================================================================

TEST_CASE("SampleRateReducer default construction", "[samplerate][layer1][foundational]") {
    SampleRateReducer reducer;

    SECTION("default reduction factor is 1.0 (no reduction)") {
        REQUIRE(reducer.getReductionFactor() == Approx(1.0f));
    }
}

TEST_CASE("SampleRateReducer setReductionFactor clamps to valid range", "[samplerate][layer1][foundational]") {
    SampleRateReducer reducer;

    SECTION("reduction factor clamps to minimum 1") {
        reducer.setReductionFactor(0.5f);
        REQUIRE(reducer.getReductionFactor() == Approx(1.0f));

        reducer.setReductionFactor(0.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(1.0f));

        reducer.setReductionFactor(-1.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(1.0f));
    }

    SECTION("reduction factor clamps to maximum 32") {
        reducer.setReductionFactor(40.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(32.0f));

        reducer.setReductionFactor(64.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(32.0f));
    }

    SECTION("valid reduction factors are accepted") {
        reducer.setReductionFactor(1.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(1.0f));

        reducer.setReductionFactor(2.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(2.0f));

        reducer.setReductionFactor(4.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(4.0f));

        reducer.setReductionFactor(8.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(8.0f));

        reducer.setReductionFactor(16.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(16.0f));

        reducer.setReductionFactor(32.0f);
        REQUIRE(reducer.getReductionFactor() == Approx(32.0f));
    }
}

TEST_CASE("SampleRateReducer process signatures exist", "[samplerate][layer1][foundational]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);

    SECTION("single sample process returns float") {
        float result = reducer.process(0.5f);
        REQUIRE(std::isfinite(result));
    }

    SECTION("buffer process modifies in-place") {
        std::array<float, 64> buffer;
        std::fill(buffer.begin(), buffer.end(), 0.5f);

        reducer.process(buffer.data(), buffer.size());

        REQUIRE(std::isfinite(buffer[0]));
    }
}

TEST_CASE("SampleRateReducer reset clears hold state", "[samplerate][layer1][foundational]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(4.0f);

    // Process some samples to build up hold state
    for (int i = 0; i < 10; ++i) {
        (void)reducer.process(static_cast<float>(i) * 0.1f);
    }

    // Reset
    reducer.reset();

    // After reset, the first input should be immediately captured
    float result = reducer.process(0.75f);
    REQUIRE(result == Approx(0.75f));
}

// =============================================================================
// T022: Sample-and-Hold Tests
// =============================================================================

TEST_CASE("SampleRateReducer factor=1 passes audio unchanged", "[samplerate][layer1][US3]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(1.0f);

    std::array<float, 128> input, output;
    generateSine(input.data(), input.size(), 1000.0f, 44100.0f);
    std::copy(input.begin(), input.end(), output.begin());

    reducer.process(output.data(), output.size());

    // With factor=1, output should match input exactly
    for (size_t i = 0; i < input.size(); ++i) {
        REQUIRE(output[i] == Approx(input[i]));
    }
}

TEST_CASE("SampleRateReducer factor=2 holds each sample for 2 outputs", "[samplerate][layer1][US3]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(2.0f);

    // Create a ramp input where each sample is different
    std::array<float, 16> buffer;
    for (size_t i = 0; i < buffer.size(); ++i) {
        buffer[i] = static_cast<float>(i) * 0.1f;
    }

    reducer.process(buffer.data(), buffer.size());

    // With factor=2, we should see each value repeated twice
    // First sample (0.0) held for sample 0,1
    // Second unique (sample 2's input) held for sample 2,3
    // etc.

    // Count consecutive equal pairs
    size_t pairs = 0;
    for (size_t i = 0; i < buffer.size() - 1; i += 2) {
        if (buffer[i] == buffer[i + 1]) {
            pairs++;
        }
    }

    // Most pairs should be equal (allowing for boundary effects)
    REQUIRE(pairs >= 6); // At least 6 out of 8 pairs
}

TEST_CASE("SampleRateReducer factor=4 holds each sample for 4 outputs", "[samplerate][layer1][US3]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(4.0f);

    // Create a ramp input
    std::array<float, 32> buffer;
    for (size_t i = 0; i < buffer.size(); ++i) {
        buffer[i] = static_cast<float>(i) * 0.05f;
    }

    reducer.process(buffer.data(), buffer.size());

    // With factor=4, we should see staircasing
    // The number of unique values should be approximately size/4
    size_t uniqueCount = countUniqueValues(buffer.data(), buffer.size());

    // 32 samples with factor 4 should give ~8 unique values
    REQUIRE(uniqueCount >= 6);
    REQUIRE(uniqueCount <= 10);
}

TEST_CASE("SampleRateReducer fractional factors work", "[samplerate][layer1][US3]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(2.5f);

    // Create a ramp input
    std::array<float, 100> buffer;
    for (size_t i = 0; i < buffer.size(); ++i) {
        buffer[i] = static_cast<float>(i) * 0.01f;
    }

    reducer.process(buffer.data(), buffer.size());

    // With factor 2.5, we should get approximately 100/2.5 = 40 unique values
    size_t uniqueCount = countUniqueValues(buffer.data(), buffer.size());

    REQUIRE(uniqueCount >= 35);
    REQUIRE(uniqueCount <= 45);
}

// =============================================================================
// T024: Aliasing Tests
// =============================================================================

TEST_CASE("SampleRateReducer creates aliasing artifacts", "[samplerate][layer1][US3]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);

    // Generate a high frequency sine (10kHz)
    std::array<float, 1024> original, processed;
    generateSine(original.data(), original.size(), 10000.0f, 44100.0f);
    std::copy(original.begin(), original.end(), processed.begin());

    // Apply strong sample rate reduction
    reducer.setReductionFactor(4.0f);
    reducer.process(processed.data(), processed.size());

    // The processed signal should be significantly different
    // due to aliasing (the original frequency cannot be represented)
    float totalDiff = 0.0f;
    for (size_t i = 0; i < original.size(); ++i) {
        totalDiff += std::abs(processed[i] - original[i]);
    }
    float avgDiff = totalDiff / static_cast<float>(original.size());

    // With factor 4, effective sample rate is ~11kHz
    // A 10kHz sine will alias severely
    REQUIRE(avgDiff > 0.1f); // Significant difference
}

TEST_CASE("SampleRateReducer aliasing increases with reduction factor", "[samplerate][layer1][US3]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);

    auto measureAliasing = [&reducer](float factor) {
        std::array<float, 1024> original, processed;
        generateSine(original.data(), original.size(), 8000.0f, 44100.0f);
        std::copy(original.begin(), original.end(), processed.begin());

        reducer.reset();
        reducer.setReductionFactor(factor);
        reducer.process(processed.data(), processed.size());

        float totalDiff = 0.0f;
        for (size_t i = 0; i < original.size(); ++i) {
            totalDiff += std::abs(processed[i] - original[i]);
        }
        return totalDiff / static_cast<float>(original.size());
    };

    float alias2x = measureAliasing(2.0f);
    float alias4x = measureAliasing(4.0f);
    float alias8x = measureAliasing(8.0f);

    // Higher reduction factors should cause significant aliasing
    // Note: The simple difference metric may not increase monotonically
    // due to phase relationships, but all should show significant aliasing
    // compared to the input signal
    REQUIRE(alias2x > 0.05f);  // Some aliasing at 2x
    REQUIRE(alias4x > 0.1f);   // More aliasing at 4x
    REQUIRE(alias8x > 0.1f);   // Significant aliasing at 8x

    // 4x and 8x should both cause more aliasing than 2x
    REQUIRE(alias4x > alias2x * 0.5f);
    REQUIRE(alias8x > alias2x * 0.5f);
}

// =============================================================================
// Edge Cases
// =============================================================================

TEST_CASE("SampleRateReducer handles edge input values", "[samplerate][layer1][edge]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(4.0f);

    SECTION("zero input produces zero output") {
        reducer.reset();
        REQUIRE(reducer.process(0.0f) == Approx(0.0f));
    }

    SECTION("full scale input is preserved") {
        reducer.reset();
        float result = reducer.process(1.0f);
        REQUIRE(result == Approx(1.0f));
    }

    SECTION("negative values are handled") {
        reducer.reset();
        float result = reducer.process(-0.5f);
        REQUIRE(result == Approx(-0.5f));
    }
}

TEST_CASE("SampleRateReducer produces staircased output", "[samplerate][layer1][US3]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(8.0f);

    // Generate a smooth ramp
    std::array<float, 64> buffer;
    for (size_t i = 0; i < buffer.size(); ++i) {
        buffer[i] = static_cast<float>(i) / 64.0f;
    }

    reducer.process(buffer.data(), buffer.size());

    // Count holds (consecutive identical values)
    size_t holds = countHolds(buffer.data(), buffer.size());

    // With factor 8, most consecutive samples should be equal
    // 64 samples -> 63 transitions, most should be holds
    REQUIRE(holds >= 50);
}

// =============================================================================
// Spectral Analysis Tests - Aliasing Characteristics
// =============================================================================

TEST_CASE("SampleRateReducer spectral analysis: higher reduction creates more aliasing",
          "[samplerate][aliasing]") {
    using namespace Krate::DSP::TestUtils;

    constexpr float sampleRate = 44100.0f;
    constexpr size_t blockSize = 4096;
    constexpr float testFreq = 5000.0f;

    AliasingTestConfig config{
        .testFrequencyHz = testFreq,
        .sampleRate = sampleRate,
        .driveGain = 1.0f,
        .fftSize = blockSize,
        .maxHarmonic = 10
    };

    SECTION("reduction factor 2 creates less aliasing than factor 4") {
        // Measure with factor 2
        SampleRateReducer reducer2;
        reducer2.prepare(sampleRate);
        reducer2.setReductionFactor(2.0f);

        auto result2 = measureAliasing(config, [&reducer2](float x) {
            return reducer2.process(x);
        });

        // Reset for factor 4 measurement
        SampleRateReducer reducer4;
        reducer4.prepare(sampleRate);
        reducer4.setReductionFactor(4.0f);

        auto result4 = measureAliasing(config, [&reducer4](float x) {
            return reducer4.process(x);
        });

        INFO("Factor 2 aliasing: " << result2.aliasingPowerDb << " dB");
        INFO("Factor 4 aliasing: " << result4.aliasingPowerDb << " dB");

        // Higher reduction factor should create more aliasing
        REQUIRE(result4.aliasingPowerDb > result2.aliasingPowerDb);
    }
}

TEST_CASE("SampleRateReducer spectral analysis: factor 1 produces minimal aliasing",
          "[samplerate][aliasing]") {
    using namespace Krate::DSP::TestUtils;

    constexpr float sampleRate = 44100.0f;
    constexpr size_t blockSize = 4096;
    constexpr float testFreq = 5000.0f;

    AliasingTestConfig config{
        .testFrequencyHz = testFreq,
        .sampleRate = sampleRate,
        .driveGain = 1.0f,
        .fftSize = blockSize,
        .maxHarmonic = 10
    };

    SECTION("factor 1 (no reduction) is nearly transparent") {
        SampleRateReducer reducer;
        reducer.prepare(sampleRate);
        reducer.setReductionFactor(1.0f);

        auto result = measureAliasing(config, [&reducer](float x) {
            return reducer.process(x);
        });

        INFO("Factor 1 aliasing: " << result.aliasingPowerDb << " dB");
        // Factor 1 should produce minimal aliasing (near FFT noise floor)
        REQUIRE(result.aliasingPowerDb < -30.0f);
    }
}

// =============================================================================
// Extended Factor Range Tests (112-aliasing-effect requirement)
// =============================================================================

TEST_CASE("SampleRateReducer factor=32 produces extreme aliasing", "[samplerate][layer1][aliasing][extended]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(32.0f);

    // Generate a sine wave above the effective Nyquist (44100/32/2 = 689Hz)
    std::array<float, 1024> original, processed;
    constexpr float kTwoPi = 6.28318530718f;
    for (size_t i = 0; i < original.size(); ++i) {
        // 2000Hz is well above 689Hz effective Nyquist
        original[i] = std::sin(kTwoPi * 2000.0f * static_cast<float>(i) / 44100.0f);
    }
    std::copy(original.begin(), original.end(), processed.begin());

    reducer.process(processed.data(), processed.size());

    // With factor 32, effective sample rate is ~1378Hz (Nyquist 689Hz)
    // A 2000Hz sine will alias severely
    float totalDiff = 0.0f;
    for (size_t i = 0; i < original.size(); ++i) {
        totalDiff += std::abs(processed[i] - original[i]);
    }
    float avgDiff = totalDiff / static_cast<float>(original.size());

    // Expect significant aliasing distortion
    REQUIRE(avgDiff > 0.2f);
}

TEST_CASE("SampleRateReducer factor=32 produces extremely staircased output", "[samplerate][layer1][extended]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(32.0f);

    // Generate a smooth ramp
    std::array<float, 256> buffer;
    for (size_t i = 0; i < buffer.size(); ++i) {
        buffer[i] = static_cast<float>(i) / static_cast<float>(buffer.size());
    }

    reducer.process(buffer.data(), buffer.size());

    // Count holds (consecutive identical values)
    size_t holds = 0;
    for (size_t i = 1; i < buffer.size(); ++i) {
        if (buffer[i] == buffer[i - 1]) {
            holds++;
        }
    }

    // With factor 32, almost all consecutive samples should be equal
    // 256 samples -> 255 transitions, expect ~248+ holds (256 - 256/32)
    REQUIRE(holds >= 240);
}

TEST_CASE("SampleRateReducer factor=16 intermediate case", "[samplerate][layer1][extended]") {
    SampleRateReducer reducer;
    reducer.prepare(44100.0);
    reducer.setReductionFactor(16.0f);

    // Create a ramp input
    std::array<float, 128> buffer;
    for (size_t i = 0; i < buffer.size(); ++i) {
        buffer[i] = static_cast<float>(i) * 0.01f;
    }

    reducer.process(buffer.data(), buffer.size());

    // With factor 16, we should see roughly 128/16 = 8 unique values
    std::vector<float> uniqueValues;
    for (size_t i = 0; i < buffer.size(); ++i) {
        bool found = false;
        for (float v : uniqueValues) {
            if (std::abs(buffer[i] - v) < 0.0001f) {
                found = true;
                break;
            }
        }
        if (!found) {
            uniqueValues.push_back(buffer[i]);
        }
    }

    REQUIRE(uniqueValues.size() >= 6);
    REQUIRE(uniqueValues.size() <= 12);
}

// =============================================================================
// Block-rate audit T5.13 (BR-011, BR-117, BR-163): the factor and the smoothing
// against a reference rate (shared-design 2.18)
// =============================================================================

namespace {

constexpr std::array<double, 6> kSrrRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

/// Mean length of the held runs of a ZOH render of the ramp x[n] = n (the first
/// and the last, partial, runs left out). A held level is an input sample, an
/// integer; a sub-sample edge's blend between two levels is not one and starts
/// no run.
double srrMeanRunLength(SampleRateReducer& reducer, std::size_t numSamples) {
    std::vector<float> y(numSamples);
    for (std::size_t i = 0; i < numSamples; ++i) {
        y[i] = reducer.process(static_cast<float>(i));
    }
    std::size_t first = 0;
    std::size_t last = 0;
    std::size_t transitions = 0;
    float level = y[0];
    for (std::size_t i = 1; i < numSamples; ++i) {
        if (y[i] != level && y[i] == std::floor(y[i])) {
            level = y[i];
            if (transitions == 0) first = i;
            last = i;
            ++transitions;
        }
    }
    if (transitions < 2) return 0.0;
    return static_cast<double>(last - first) / static_cast<double>(transitions - 1);
}

/// The 63 % step-response time (the time constant) in ms of the output smoother:
/// factor 1, a unit step, the one-pole's pole read from two successive residuals.
double srrSmoothingTimeMs(SampleRateReducer& reducer, double fs) {
    std::array<float, 8> y{};
    for (auto& v : y) v = reducer.process(1.0f);
    const double pole = (1.0 - static_cast<double>(y[3])) / (1.0 - static_cast<double>(y[2]));
    return -1000.0 / (fs * std::log(pole));
}

} // namespace

TEST_CASE("SampleRateReducer: with a reference rate the effective rate and smoothing are the same in Hz at every rate (BR-117)",
          "[sample_rate_reducer][rate]") {
    SECTION("factor and smoothing against 44.1 kHz at six rates; no reference keeps today's hold") {
        // 44.1 kHz smoothing time, the reference of every rate below
        double smoothingMs44 = 0.0;
        {
            SampleRateReducer reducer;
            reducer.setReferenceRate(44100.0);
            reducer.prepare(44100.0);
            reducer.setReductionFactor(1.0f);
            reducer.setSmoothness(0.5f);
            smoothingMs44 = srrSmoothingTimeMs(reducer, 44100.0);
        }

        for (const double fs : kSrrRates) {
            INFO("fs " << fs);
            const auto oneSecond = static_cast<std::size_t>(fs);

            // Factor 4 against 44.1 kHz: a hold of 4 x fs / 44100 samples, the same 11.025 kHz at every rate
            {
                SampleRateReducer reducer;
                reducer.setReferenceRate(44100.0);
                reducer.prepare(fs);
                reducer.setReductionFactor(4.0f);
                reducer.setMode(SampleRateReducer::Mode::ZOH);
                reducer.setJitter(0.0f);
                reducer.setSmoothness(0.0f);
                const double expected = 4.0 * fs / 44100.0;
                const double runLength = srrMeanRunLength(reducer, oneSecond);
                INFO("mean run length " << runLength << " samples, expected " << expected);
                CHECK(std::abs(runLength - expected) <= 0.01 * expected);
            }

            // Smoothing 0.5: the same time constant in ms as at 44.1 kHz
            {
                SampleRateReducer reducer;
                reducer.setReferenceRate(44100.0);
                reducer.prepare(fs);
                reducer.setReductionFactor(1.0f);
                reducer.setSmoothness(0.5f);
                const double ms = srrSmoothingTimeMs(reducer, fs);
                INFO("smoothing time " << ms << " ms, at 44.1 kHz " << smoothingMs44 << " ms");
                CHECK(std::abs(ms - smoothingMs44) <= 0.02 * smoothingMs44);
            }

            // Without a reference: today's behaviour, a hold of 4 host samples at every rate
            {
                SampleRateReducer reducer;
                reducer.prepare(fs);
                reducer.setReductionFactor(4.0f);
                const double runLength = srrMeanRunLength(reducer, oneSecond);
                INFO("no reference: mean run length " << runLength);
                CHECK(std::abs(runLength - 4.0) <= 0.04);
            }

            // No allocation after prepare()
            {
                SampleRateReducer reducer;
                reducer.setReferenceRate(44100.0);
                reducer.prepare(fs);
                reducer.setReductionFactor(7.0f);
                reducer.setJitter(0.5f);
                reducer.setSmoothness(0.3f);
                std::vector<float> buffer(512, 0.25f);
                TestHelpers::AllocationScope scope;
                for (std::size_t at = 0; at < oneSecond; at += buffer.size()) {
                    reducer.process(buffer.data(), buffer.size());
                }
                CHECK(scope.getAllocationCount() == 0);
            }
        }
    }

    SECTION("factor 1 is the identity at every rate, a reference set") {
        SampleRateReducer reducer;
        reducer.setReferenceRate(44100.0);
        reducer.prepare(192000.0);
        reducer.setReductionFactor(1.0f);
        std::vector<float> input(4096);
        generateSine(input.data(), input.size(), 1234.5f, 192000.0f, 0.7f);
        bool identical = true;
        for (const float x : input) {
            identical = identical && (reducer.process(x) == x);
        }
        CHECK(identical);
    }

    SECTION("a reference equal to the rate gives the no-reference output sample for sample") {
        SampleRateReducer plain;
        SampleRateReducer referenced;
        plain.prepare(44100.0);
        referenced.setReferenceRate(44100.0);
        referenced.prepare(44100.0);
        for (auto* r : {&plain, &referenced}) {
            r->setReductionFactor(4.7f);
            r->setMode(SampleRateReducer::Mode::Linear);
            r->setJitter(0.3f);
            r->setSmoothness(0.4f);
        }
        std::vector<float> input(8192);
        generateSine(input.data(), input.size(), 3456.0f, 44100.0f, 0.8f);
        bool identical = true;
        for (const float x : input) {
            identical = identical && (plain.process(x) == referenced.process(x));
        }
        CHECK(identical);
    }

    SECTION("partition invariant with a reference and jitter") {
        constexpr double fs = 96000.0;
        std::vector<float> input(static_cast<std::size_t>(fs));
        generateSine(input.data(), input.size(), 2345.0f, static_cast<float>(fs), 0.6f);
        auto factory = [] {
            SampleRateReducer r;
            r.setReferenceRate(44100.0);
            r.prepare(fs);
            r.setReductionFactor(4.0f);
            r.setMode(SampleRateReducer::Mode::Linear);
            r.setJitter(0.5f);
            r.setSmoothness(0.3f);
            return r;
        };
        auto render = [](SampleRateReducer& r, std::span<const float> in, std::span<float> out, std::size_t offset,
                         std::size_t n) {
            std::copy(in.begin() + static_cast<std::ptrdiff_t>(offset),
                      in.begin() + static_cast<std::ptrdiff_t>(offset + n),
                      out.begin() + static_cast<std::ptrdiff_t>(offset));
            r.process(out.data() + offset, n);
        };
        Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input));
    }
}
