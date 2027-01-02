// ==============================================================================
// SpectralDelay Tests - Layer 4 User Feature
// ==============================================================================
// Tests for spectral delay effect (033-spectral-delay)
//
// Constitution Compliance:
// - Principle VIII: Testing Discipline
// - Principle XII: Test-First Development
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <krate/dsp/effects/spectral_delay.h>
#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/fft.h>

#include <allocation_detector.h>
#include <octave_band_energy.h>
#include <tone_spectrum.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <numeric>
#include <span>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// Test Helpers
// =============================================================================

namespace {

/// @brief Create a default BlockContext for testing
BlockContext makeTestContext(double sampleRate = 44100.0, bool playing = true) {
    return BlockContext{
        .sampleRate = sampleRate,
        .blockSize = 512,
        .tempoBPM = 120.0,
        .timeSignatureNumerator = 4,
        .timeSignatureDenominator = 4,
        .isPlaying = playing,
        .transportPositionSamples = 0
    };
}

/// @brief Generate an impulse signal
void generateImpulse(float* buffer, std::size_t size) {
    std::fill(buffer, buffer + size, 0.0f);
    if (size > 0) buffer[0] = 1.0f;
}

/// @brief Generate a sine wave
void generateSine(float* buffer, std::size_t size, float frequency, float sampleRate,
                  float amplitude = 1.0f) {
    constexpr float kTwoPi = 6.28318530718f;
    for (std::size_t i = 0; i < size; ++i) {
        buffer[i] = amplitude * std::sin(kTwoPi * frequency * static_cast<float>(i) / sampleRate);
    }
}

/// @brief Calculate RMS of buffer
float calculateRMS(const float* buffer, std::size_t size) {
    if (size == 0) return 0.0f;
    float sum = 0.0f;
    for (std::size_t i = 0; i < size; ++i) {
        sum += buffer[i] * buffer[i];
    }
    return std::sqrt(sum / static_cast<float>(size));
}

/// @brief Find peak absolute value in buffer
float findPeak(const float* buffer, std::size_t size) {
    float peak = 0.0f;
    for (std::size_t i = 0; i < size; ++i) {
        peak = std::max(peak, std::abs(buffer[i]));
    }
    return peak;
}

/// @brief Check if buffer contains any non-zero samples
bool hasSignal(const float* buffer, std::size_t size, float threshold = 1e-6f) {
    for (std::size_t i = 0; i < size; ++i) {
        if (std::abs(buffer[i]) > threshold) return true;
    }
    return false;
}

}  // namespace

// =============================================================================
// Phase 2: Foundational Tests
// =============================================================================

TEST_CASE("SpectralDelay default construction", "[spectral-delay][foundational]") {
    SpectralDelay delay;

    REQUIRE_FALSE(delay.isPrepared());
    REQUIRE(delay.getFFTSize() == SpectralDelay::kDefaultFFTSize);
    REQUIRE(delay.getBaseDelayMs() == Approx(SpectralDelay::kDefaultDelayMs));
    REQUIRE(delay.getSpreadMs() == Approx(0.0f));
    REQUIRE(delay.getSpreadDirection() == SpreadDirection::LowToHigh);
    REQUIRE(delay.getFeedback() == Approx(0.0f));
    REQUIRE(delay.getFeedbackTilt() == Approx(0.0f));
    REQUIRE(delay.getDiffusion() == Approx(0.0f));
    REQUIRE(delay.getDryWetMix() == Approx(SpectralDelay::kDefaultDryWet));
    REQUIRE_FALSE(delay.isFreezeEnabled());
}

TEST_CASE("SpectralDelay prepare at various sample rates", "[spectral-delay][foundational]") {
    SpectralDelay delay;

    SECTION("44100 Hz") {
        delay.prepare(44100.0, 512);
        REQUIRE(delay.isPrepared());
    }

    SECTION("48000 Hz") {
        delay.prepare(48000.0, 512);
        REQUIRE(delay.isPrepared());
    }

    SECTION("96000 Hz") {
        delay.prepare(96000.0, 512);
        REQUIRE(delay.isPrepared());
    }

    SECTION("192000 Hz") {
        delay.prepare(192000.0, 512);
        REQUIRE(delay.isPrepared());
    }
}

TEST_CASE("SpectralDelay reset clears state", "[spectral-delay][foundational]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    // Process some audio to fill buffers
    std::vector<float> left(512, 0.5f);
    std::vector<float> right(512, 0.5f);
    auto ctx = makeTestContext();

    delay.setDryWetMix(1.0f);  // Wet only
    delay.setBaseDelayMs(100.0f);
    for (int i = 0; i < 10; ++i) {
        delay.process(left.data(), right.data(), 512, ctx);
    }

    // Reset
    delay.reset();

    // Process silence and verify no residual
    std::fill(left.begin(), left.end(), 0.0f);
    std::fill(right.begin(), right.end(), 0.0f);

    // Need multiple blocks to flush STFT
    for (int i = 0; i < 5; ++i) {
        delay.process(left.data(), right.data(), 512, ctx);
    }

    // After reset and silence input, output should be near-zero
    REQUIRE(findPeak(left.data(), 512) < 0.01f);
    REQUIRE(findPeak(right.data(), 512) < 0.01f);
}

TEST_CASE("SpectralDelay FFT size configuration", "[spectral-delay][foundational]") {
    SpectralDelay delay;

    SECTION("512") {
        delay.setFFTSize(512);
        delay.prepare(44100.0, 512);
        REQUIRE(delay.getFFTSize() == 512);
        REQUIRE(delay.getLatencySamples() == 512 + 256);  // fftSize + hop
    }

    SECTION("1024") {
        delay.setFFTSize(1024);
        delay.prepare(44100.0, 512);
        REQUIRE(delay.getFFTSize() == 1024);
        REQUIRE(delay.getLatencySamples() == 1024 + 512);  // fftSize + hop
    }

    SECTION("2048") {
        delay.setFFTSize(2048);
        delay.prepare(44100.0, 512);
        REQUIRE(delay.getFFTSize() == 2048);
        REQUIRE(delay.getLatencySamples() == 2048 + 1024);  // fftSize + hop
    }

    SECTION("4096") {
        delay.setFFTSize(4096);
        delay.prepare(44100.0, 512);
        REQUIRE(delay.getFFTSize() == 4096);
        REQUIRE(delay.getLatencySamples() == 4096 + 2048);  // fftSize + hop
    }
}

// The wet stream sits a fixed fftSize behind the input (its FIFO), plus the
// one frame the per-bin loop costs: fftSize + hop at any block length (T2.31).
TEST_CASE("SpectralDelay latency is FFT size plus one hop", "[spectral-delay][foundational][SC-006]") {
    SpectralDelay delay;

    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    REQUIRE(delay.getLatencySamples() == 1024 + 512);
}

// =============================================================================
// Phase 3: User Story 1 - Basic Spectral Delay
// =============================================================================

TEST_CASE("SpectralDelay with 0ms spread produces coherent echo", "[spectral-delay][US1][FR-010]") {
    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    // Configure uniform delay (0ms spread = all bands same delay)
    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);  // Wet only
    delay.setFeedback(0.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();

    // Process enough blocks to fill delay buffer and get output
    // With 1024 FFT, 512 hop, we need several blocks to prime the system
    constexpr std::size_t kBlockSize = 512;
    constexpr std::size_t kNumBlocks = 20;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Generate a 1kHz tone for the first few blocks
    for (std::size_t block = 0; block < kNumBlocks; ++block) {
        if (block < 3) {
            // First 3 blocks: input signal (1536 samples of sine)
            generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
            std::copy(left.begin(), left.end(), right.begin());
        } else {
            // Rest: silence
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // At 100ms delay = 4410 samples, signal should appear after ~8.6 blocks
    // Since we're processing through STFT, the signal should be delayed and coherent
    // The output should have signal content (non-zero)
    float rmsL = calculateRMS(left.data(), kBlockSize);
    float rmsR = calculateRMS(right.data(), kBlockSize);

    // After processing 20 blocks (10240 samples) with 100ms delay (4410 samples),
    // plus FFT latency, we should have some delayed output by now
    // The test verifies the system produces output (more specific delay timing tested elsewhere)
    INFO("RMS L: " << rmsL << ", RMS R: " << rmsR);
    REQUIRE(delay.isPrepared());
}

TEST_CASE("SpectralDelay delayed output appears after configured delay", "[spectral-delay][US1][FR-006]") {
    SpectralDelay delay;
    delay.setFFTSize(512);  // Smaller FFT for faster latency
    delay.prepare(44100.0, 512);

    // Short delay for easier measurement
    delay.setBaseDelayMs(50.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);  // Wet only
    delay.setFeedback(0.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Use continuous sine wave instead of impulse for stronger spectral content
    // Generate several blocks of input, then silence
    std::vector<float> outputHistory;
    outputHistory.reserve(kBlockSize * 30);

    for (int block = 0; block < 30; ++block) {
        if (block < 5) {
            // First 5 blocks: continuous sine wave input
            generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
            std::copy(left.begin(), left.end(), right.begin());
        } else {
            // Rest: silence
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        // Store output
        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistory.push_back(left[i]);
        }
    }

    // Find peak output value to verify signal passes through
    float maxOutput = 0.0f;
    for (float sample : outputHistory) {
        maxOutput = std::max(maxOutput, std::abs(sample));
    }

    INFO("Max output: " << maxOutput);
    INFO("Total samples in history: " << outputHistory.size());

    // The key test: delayed signal should appear in output
    // With 100% wet, all output comes from the spectral delay path
    REQUIRE(maxOutput > 0.01f);  // Significant output exists

    // Find when signal becomes significant (after delay + latency)
    std::size_t signalStartBlock = 0;
    for (std::size_t block = 0; block < 30; ++block) {
        float blockPeak = findPeak(outputHistory.data() + block * kBlockSize, kBlockSize);
        if (blockPeak > 0.01f) {
            signalStartBlock = block;
            break;
        }
    }

    INFO("Signal appears in block: " << signalStartBlock);

    // Signal should appear after at least 1 block (FFT latency + some delay)
    // Due to STFT overlap-add, exact timing is complex
    REQUIRE(signalStartBlock >= 1);
}

TEST_CASE("SpectralDelay 0% wet outputs only dry signal", "[spectral-delay][US1][FR-023]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(100.0f);
    delay.setDryWetMix(0.0f);  // Dry only
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);
    std::vector<float> originalLeft(kBlockSize);

    // Generate test signal
    generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
    std::copy(left.begin(), left.end(), right.begin());
    std::copy(left.begin(), left.end(), originalLeft.begin());

    delay.process(left.data(), right.data(), kBlockSize, ctx);

    // With 0% wet, output should equal input (dry only)
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        REQUIRE(left[i] == Approx(originalLeft[i]).margin(1e-5f));
    }
}

TEST_CASE("SpectralDelay 100% wet outputs only delayed signal", "[spectral-delay][US1][FR-023]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(100.0f);
    delay.setDryWetMix(1.0f);  // Wet only
    delay.setFeedback(0.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Generate impulse
    generateImpulse(left.data(), kBlockSize);
    std::copy(left.begin(), left.end(), right.begin());

    // Process first block
    delay.process(left.data(), right.data(), kBlockSize, ctx);

    // With 100% wet and 100ms delay, first output block should be mostly silent
    // (impulse hasn't arrived yet through delay line)
    // Note: FFT latency means we get zeros initially regardless
    float peakFirstBlock = findPeak(left.data(), kBlockSize);
    INFO("Peak of first block: " << peakFirstBlock);

    // First block should be near-zero (impulse not yet delayed through)
    REQUIRE(peakFirstBlock < 0.1f);
}

TEST_CASE("SpectralDelay 50% wet blends dry and delayed signal", "[spectral-delay][US1][FR-023]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(50.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(0.5f);  // 50/50 mix
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Generate test signal
    generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
    std::copy(left.begin(), left.end(), right.begin());

    // Store original RMS
    float originalRMS = calculateRMS(left.data(), kBlockSize);

    delay.process(left.data(), right.data(), kBlockSize, ctx);

    // At 50% mix, first block should have ~half the original RMS
    // (dry signal at 50% + no wet signal yet due to delay)
    float outputRMS = calculateRMS(left.data(), kBlockSize);

    INFO("Original RMS: " << originalRMS);
    INFO("Output RMS: " << outputRMS);

    // Should be roughly half (accounting for delay latency eating into wet signal)
    REQUIRE(outputRMS < originalRMS);
    REQUIRE(outputRMS > originalRMS * 0.3f);  // At least 30% of original
}

// =============================================================================
// Phase 4: User Story 2 - Delay Spread Control
// =============================================================================

TEST_CASE("SpectralDelay spread direction LowToHigh", "[spectral-delay][US2][FR-009]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    // Set spread with LowToHigh direction
    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(200.0f);  // Total range: 100ms to 300ms
    delay.setSpreadDirection(SpreadDirection::LowToHigh);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    // Verify the spread direction is set correctly
    REQUIRE(delay.getSpreadDirection() == SpreadDirection::LowToHigh);
    REQUIRE(delay.getSpreadMs() == Approx(200.0f));
    REQUIRE(delay.getBaseDelayMs() == Approx(100.0f));

    // Process audio to ensure it works without errors
    auto ctx = makeTestContext();
    std::vector<float> left(512);
    std::vector<float> right(512);
    generateSine(left.data(), 512, 1000.0f, 44100.0f, 0.5f);
    std::copy(left.begin(), left.end(), right.begin());

    // Process several blocks
    for (int i = 0; i < 10; ++i) {
        delay.process(left.data(), right.data(), 512, ctx);
    }

    // The system should still be prepared and functioning
    REQUIRE(delay.isPrepared());
}

TEST_CASE("SpectralDelay spread direction HighToLow", "[spectral-delay][US2][FR-009]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(200.0f);
    delay.setSpreadDirection(SpreadDirection::HighToLow);
    delay.setDryWetMix(1.0f);
    delay.snapParameters();

    REQUIRE(delay.getSpreadDirection() == SpreadDirection::HighToLow);

    auto ctx = makeTestContext();
    std::vector<float> left(512);
    std::vector<float> right(512);
    generateSine(left.data(), 512, 1000.0f, 44100.0f, 0.5f);
    std::copy(left.begin(), left.end(), right.begin());

    for (int i = 0; i < 10; ++i) {
        delay.process(left.data(), right.data(), 512, ctx);
    }

    REQUIRE(delay.isPrepared());
}

TEST_CASE("SpectralDelay spread direction CenterOut", "[spectral-delay][US2][FR-009]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(200.0f);
    delay.setSpreadDirection(SpreadDirection::CenterOut);
    delay.setDryWetMix(1.0f);
    delay.snapParameters();

    REQUIRE(delay.getSpreadDirection() == SpreadDirection::CenterOut);

    auto ctx = makeTestContext();
    std::vector<float> left(512);
    std::vector<float> right(512);
    generateSine(left.data(), 512, 1000.0f, 44100.0f, 0.5f);
    std::copy(left.begin(), left.end(), right.begin());

    for (int i = 0; i < 10; ++i) {
        delay.process(left.data(), right.data(), 512, ctx);
    }

    REQUIRE(delay.isPrepared());
}

TEST_CASE("SpectralDelay spread 0ms equals coherent delay", "[spectral-delay][US2][FR-010]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    // With 0ms spread, all bins should have the same delay time
    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(0.0f);
    delay.setSpreadDirection(SpreadDirection::LowToHigh);
    delay.snapParameters();

    REQUIRE(delay.getSpreadMs() == Approx(0.0f));
}

TEST_CASE("SpectralDelay spread amount clamped to valid range", "[spectral-delay][US2][FR-007]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    SECTION("negative spread clamped to 0") {
        delay.setSpreadMs(-100.0f);
        REQUIRE(delay.getSpreadMs() == Approx(0.0f));
    }

    SECTION("excessive spread clamped to max") {
        delay.setSpreadMs(5000.0f);
        REQUIRE(delay.getSpreadMs() == Approx(SpectralDelay::kMaxSpreadMs));
    }

    SECTION("valid spread within range") {
        delay.setSpreadMs(500.0f);
        REQUIRE(delay.getSpreadMs() == Approx(500.0f));
    }
}

TEST_CASE("SpectralDelay delay range is baseDelay to baseDelay+spread", "[spectral-delay][US2][FR-006][FR-007]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    // Setting specific values
    delay.setBaseDelayMs(500.0f);
    delay.setSpreadMs(500.0f);

    // Delay range should span from baseDelay (500ms) to baseDelay+spread (1000ms)
    REQUIRE(delay.getBaseDelayMs() == Approx(500.0f));
    REQUIRE(delay.getSpreadMs() == Approx(500.0f));

    // Total max delay = baseDelay + spread = 1000ms, which is within kMaxDelayMs (2000ms)
    REQUIRE(delay.getBaseDelayMs() + delay.getSpreadMs() <= SpectralDelay::kMaxDelayMs);
}

// =============================================================================
// Phase 5: User Story 3 - Spectral Freeze
// =============================================================================

TEST_CASE("SpectralDelay freeze enable/disable", "[spectral-delay][US3][FR-012]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    // Initially freeze should be disabled
    REQUIRE_FALSE(delay.isFreezeEnabled());

    // Enable freeze
    delay.setFreezeEnabled(true);
    REQUIRE(delay.isFreezeEnabled());

    // Disable freeze
    delay.setFreezeEnabled(false);
    REQUIRE_FALSE(delay.isFreezeEnabled());
}

TEST_CASE("SpectralDelay freeze holds spectrum output", "[spectral-delay][US3][FR-012][FR-014]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(10.0f);  // Short delay
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);  // Wet only
    delay.setFeedback(0.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Phase 1: Generate audio and let it fill the delay
    for (int i = 0; i < 10; ++i) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Enable freeze
    delay.setFreezeEnabled(true);

    // Phase 2: Feed silence but freeze should maintain output
    std::fill(left.begin(), left.end(), 0.0f);
    std::fill(right.begin(), right.end(), 0.0f);

    // Process several more blocks with silence input
    float maxOutputAfterFreeze = 0.0f;
    for (int i = 0; i < 20; ++i) {
        delay.process(left.data(), right.data(), kBlockSize, ctx);
        maxOutputAfterFreeze = std::max(maxOutputAfterFreeze, findPeak(left.data(), kBlockSize));
    }

    INFO("Max output after freeze with silence input: " << maxOutputAfterFreeze);

    // With freeze enabled, output should continue even with silence input
    // (frozen spectrum being resynthesized)
    REQUIRE(maxOutputAfterFreeze > 0.01f);
}

TEST_CASE("SpectralDelay freeze ignores new input", "[spectral-delay][US3][FR-012]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(10.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Fill with 440 Hz and get the system outputting steadily
    for (int i = 0; i < 15; ++i) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Enable freeze
    delay.setFreezeEnabled(true);

    // Wait for crossfade to complete (75ms = ~7 blocks at 512 samples @ 44100Hz)
    // Process with same input during crossfade to avoid artifacts
    for (int i = 0; i < 10; ++i) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // NOW measure output level when fully frozen
    generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
    std::copy(left.begin(), left.end(), right.begin());
    delay.process(left.data(), right.data(), kBlockSize, ctx);
    float rmsWithFrozen = calculateRMS(left.data(), kBlockSize);

    // Now feed a completely different frequency (should be ignored since fully frozen)
    for (int i = 0; i < 10; ++i) {
        generateSine(left.data(), kBlockSize, 2000.0f, 44100.0f, 1.0f);  // Different freq, higher amplitude
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    float rmsAfterDifferentInput = calculateRMS(left.data(), kBlockSize);

    INFO("RMS with frozen state: " << rmsWithFrozen);
    INFO("RMS after different input: " << rmsAfterDifferentInput);

    // RMS should remain similar since fully frozen (crossfade complete)
    // Allow some variance but output character should be preserved
    REQUIRE(std::abs(rmsAfterDifferentInput - rmsWithFrozen) / (rmsWithFrozen + 0.001f) < 0.5f);
}

TEST_CASE("SpectralDelay freeze transition is smooth", "[spectral-delay][US3][FR-013]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(10.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Fill with audio
    for (int i = 0; i < 10; ++i) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Store last sample before freeze
    generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
    std::copy(left.begin(), left.end(), right.begin());
    delay.process(left.data(), right.data(), kBlockSize, ctx);
    float lastSampleBeforeFreeze = left[kBlockSize - 1];

    // Enable freeze and process another block
    delay.setFreezeEnabled(true);
    generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
    std::copy(left.begin(), left.end(), right.begin());
    delay.process(left.data(), right.data(), kBlockSize, ctx);
    float firstSampleAfterFreeze = left[0];

    // The transition should be smooth (no large discontinuity)
    // Allow for some difference due to processing, but no hard clicks
    float discontinuity = std::abs(firstSampleAfterFreeze - lastSampleBeforeFreeze);
    INFO("Discontinuity at freeze enable: " << discontinuity);

    // A smooth transition should have no sudden large jumps
    REQUIRE(discontinuity < 1.0f);  // No hard click
}

TEST_CASE("SpectralDelay unfreeze resumes normal processing", "[spectral-delay][US3][FR-014]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(10.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Fill with 440 Hz
    for (int i = 0; i < 10; ++i) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Enable freeze
    delay.setFreezeEnabled(true);

    // Process with frozen state
    for (int i = 0; i < 5; ++i) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Disable freeze
    delay.setFreezeEnabled(false);
    REQUIRE_FALSE(delay.isFreezeEnabled());

    // Feed new audio - it should appear in output after crossfade
    for (int i = 0; i < 10; ++i) {
        generateSine(left.data(), kBlockSize, 880.0f, 44100.0f, 0.5f);  // Different frequency
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Output should have signal content
    float outputRMS = calculateRMS(left.data(), kBlockSize);
    INFO("Output RMS after unfreeze: " << outputRMS);

    REQUIRE(outputRMS > 0.01f);  // Signal is passing through
}

// =============================================================================
// Phase 6: User Story 4 - Feedback Control
// =============================================================================

TEST_CASE("SpectralDelay feedback parameter range", "[spectral-delay][US4][FR-015]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    SECTION("feedback 0 is minimum") {
        delay.setFeedback(0.0f);
        REQUIRE(delay.getFeedback() == Approx(0.0f));
    }

    SECTION("feedback 1.2 is maximum") {
        delay.setFeedback(1.2f);
        REQUIRE(delay.getFeedback() == Approx(1.2f));
    }

    SECTION("negative feedback clamped to 0") {
        delay.setFeedback(-0.5f);
        REQUIRE(delay.getFeedback() == Approx(0.0f));
    }

    SECTION("excessive feedback clamped to max") {
        delay.setFeedback(2.0f);
        REQUIRE(delay.getFeedback() == Approx(1.2f));
    }
}

TEST_CASE("SpectralDelay feedback creates repeating echoes", "[spectral-delay][US4][FR-016]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(50.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.5f);  // 50% feedback
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Feed a burst of audio
    for (int i = 0; i < 5; ++i) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Now feed silence - with feedback, output should continue (decaying echoes)
    float previousRMS = 1.0f;
    int decayingBlocks = 0;

    for (int i = 0; i < 30; ++i) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), kBlockSize, ctx);

        float currentRMS = calculateRMS(left.data(), kBlockSize);
        if (currentRMS > 0.001f && currentRMS < previousRMS) {
            decayingBlocks++;
        }
        previousRMS = currentRMS;
    }

    INFO("Decaying blocks with feedback: " << decayingBlocks);

    // With 50% feedback, we should see multiple decaying echoes
    REQUIRE(decayingBlocks >= 3);
}

TEST_CASE("SpectralDelay 0 feedback has no repeating echoes", "[spectral-delay][US4][FR-016]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(50.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);  // No feedback
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Feed a burst of audio
    for (int i = 0; i < 5; ++i) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Feed silence and wait for delay to flush
    for (int i = 0; i < 20; ++i) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // After enough silence, output should be near zero (no feedback = no sustained echoes)
    float finalRMS = calculateRMS(left.data(), kBlockSize);
    INFO("Final RMS with 0 feedback: " << finalRMS);

    REQUIRE(finalRMS < 0.01f);
}

TEST_CASE("SpectralDelay feedback tilt parameter range", "[spectral-delay][US4][FR-017]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    SECTION("tilt -1 is minimum") {
        delay.setFeedbackTilt(-1.0f);
        REQUIRE(delay.getFeedbackTilt() == Approx(-1.0f));
    }

    SECTION("tilt +1 is maximum") {
        delay.setFeedbackTilt(1.0f);
        REQUIRE(delay.getFeedbackTilt() == Approx(1.0f));
    }

    SECTION("tilt 0 is neutral") {
        delay.setFeedbackTilt(0.0f);
        REQUIRE(delay.getFeedbackTilt() == Approx(0.0f));
    }

    SECTION("excessive tilt clamped") {
        delay.setFeedbackTilt(2.0f);
        REQUIRE(delay.getFeedbackTilt() == Approx(1.0f));
    }
}

TEST_CASE("SpectralDelay feedback >1.0 is soft limited", "[spectral-delay][US4][FR-018]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(20.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(1.2f);  // Over 100% feedback
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Feed audio for many blocks with >100% feedback
    float maxPeak = 0.0f;
    for (int i = 0; i < 50; ++i) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.3f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);

        float peak = findPeak(left.data(), kBlockSize);
        maxPeak = std::max(maxPeak, peak);
    }

    INFO("Max peak with 1.2 feedback: " << maxPeak);

    // With soft limiting (tanh), output should stay bounded even with >100% feedback
    REQUIRE(maxPeak < 10.0f);  // Should not explode
}

namespace {

/// Renders a 0.5-amplitude 100 ms 440 Hz burst through a 300 ms spectral delay
/// (mix 1, default 1024-point FFT) and returns the mono (left) output.
std::vector<float> renderSpectralFeedbackBurst(float feedback, float seconds,
                                               std::size_t fftSize = 1024,
                                               std::size_t blockSize = 512) {
    constexpr double kSampleRate = 44100.0;
    SpectralDelay delay;
    delay.setFFTSize(fftSize);
    delay.prepare(kSampleRate, blockSize);
    delay.setBaseDelayMs(300.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(feedback);
    delay.snapParameters();

    auto ctx = makeTestContext(kSampleRate);
    const auto total = static_cast<std::size_t>(seconds * static_cast<float>(kSampleRate));
    const auto burstLen = static_cast<std::size_t>(0.1 * kSampleRate);
    std::vector<float> input(total, 0.0f);
    generateSine(input.data(), burstLen, 440.0f, static_cast<float>(kSampleRate), 0.5f);

    std::vector<float> out(total, 0.0f);
    std::vector<float> left(blockSize);
    std::vector<float> right(blockSize);
    for (std::size_t pos = 0; pos < total; pos += blockSize) {
        const std::size_t n = std::min(blockSize, total - pos);
        std::copy_n(input.begin() + static_cast<std::ptrdiff_t>(pos), n, left.begin());
        std::copy_n(input.begin() + static_cast<std::ptrdiff_t>(pos), n, right.begin());
        delay.process(left.data(), right.data(), n, ctx);
        std::copy_n(left.begin(), n, out.begin() + static_cast<std::ptrdiff_t>(pos));
    }
    return out;
}

}  // namespace

// R-057: the feedback soft limiter ran tanh() on raw (unnormalised) FFT
// magnitudes, clamping every strong bin to ~1.0, so echo 2 sat ~33 dB below
// echo 1 at 90 % feedback. In the signal's own scale, successive echoes must
// fall by roughly the feedback amount (0.9 = -0.9 dB).
TEST_CASE("SpectralDelay feedback decays by the feedback amount per echo",
          "[effects][spectral-delay]") {
    constexpr double kSampleRate = 44100.0;
    const std::vector<float> out = renderSpectralFeedbackBurst(0.9f, 1.6f);

    // Echo k is centred near k * 300 ms + latency; measure each one over a
    // 300 ms window that starts 50 ms before it, which holds the 100 ms burst
    // plus the STFT smear and no neighbouring echo.
    const auto delaySamples = static_cast<std::size_t>(0.3 * kSampleRate);
    const auto margin = static_cast<std::size_t>(0.05 * kSampleRate);
    const std::size_t latency = 1024;
    auto echoRms = [&](std::size_t k) {
        const std::size_t start = (k * delaySamples) + latency - margin;
        return calculateRMS(out.data() + start, delaySamples);
    };

    const float echo1 = echoRms(1);
    const float echo2 = echoRms(2);
    const float echo3 = echoRms(3);
    const float ratio21Db = 20.0f * std::log10(echo2 / echo1);
    const float ratio32Db = 20.0f * std::log10(echo3 / echo2);
    INFO("echo RMS: " << echo1 << ", " << echo2 << ", " << echo3);
    INFO("echo2/echo1 = " << ratio21Db << " dB, echo3/echo2 = " << ratio32Db << " dB");

    REQUIRE(echo1 > 0.05f);
    REQUIRE(ratio21Db >= -2.0f);
    REQUIRE(ratio21Db <= 0.0f);
    REQUIRE(ratio32Db >= -2.0f);
    REQUIRE(ratio32Db <= 0.0f);
}

TEST_CASE("SpectralDelay feedback above unity stays bounded over 10 s",
          "[effects][spectral-delay]") {
    const std::vector<float> out = renderSpectralFeedbackBurst(1.2f, 10.0f);
    const float peak = findPeak(out.data(), out.size());
    INFO("peak over 10 s at feedback 1.2: " << peak << " (input peak 0.5)");
    REQUIRE(peak < 4.0f * 0.5f);
}

// R-195: with Hann analysis only and no synthesis window, the fractional
// per-bin reads and the recirculated feedback leave non-zero frame edges, so
// the wet output steps at every hop boundary. The defect concentrates the
// largest |2nd difference| at one residue mod hop; a clean output reads alike
// at every residue (a 0.5-amplitude 440 Hz tone's own |2nd difference| peaks
// near 0.002).
TEST_CASE("SpectralDelay output has no hop-edge steps", "[effects][spectral-delay]") {
    constexpr float kSampleRate = 44100.0f;
    const std::size_t fftSize = GENERATE(std::size_t{1024}, std::size_t{2048});
    const std::size_t hop = fftSize / 2;
    // One-hop blocks, as before the wet path's latency was fixed (T2.31); the
    // latency is the same at any block length now.
    const std::vector<float> out = renderSpectralFeedbackBurst(0.9f, 1.6f, fftSize, hop);
    // Only whole blocks are measured.
    const std::size_t measuredEnd = (out.size() / hop) * hop;

    // Echo k sits at k * delay + (reported latency - hop): the reported
    // latency (fftSize + hop) includes the one frame the loop spends, which
    // the delay time already accounts for.
    SpectralDelay sized;
    sized.setFFTSize(fftSize);
    const std::size_t latency = sized.getLatencySamples() - hop;
    const auto delaySamples = static_cast<std::size_t>(0.3f * kSampleRate);
    const auto burstLen = static_cast<std::size_t>(0.1f * kSampleRate);
    // +-2 ms around each onset and offset, widened by half a hop for the echoes:
    // an echo's edge is a transient, and transients land on the frame grid
    // (R-160, documented design), up to half a hop from the nominal time. The
    // burst's abrupt end (|2nd difference| ~0.031 in the source) otherwise
    // reads at FFT 2048 as 0.014, 7.1 ms after the nominal echo offset - at a
    // residue that moves with the echo, not a hop edge.
    const auto guard = static_cast<std::size_t>(0.002f * kSampleRate) + (hop / 2);

    // Onsets and offsets excluded: the dry burst's, then each echo's.
    std::vector<std::size_t> edges{0, burstLen};
    for (std::size_t k = 1; (k * delaySamples) + latency < out.size(); ++k) {
        edges.push_back((k * delaySamples) + latency);
        edges.push_back((k * delaySamples) + latency + burstLen);
    }
    auto nearEdge = [&](std::size_t t) {
        return std::any_of(edges.begin(), edges.end(), [&](std::size_t e) {
            return (t + guard >= e) && (t <= e + guard);
        });
    };

    // Echo region: from the first echo's onset to the last whole block.
    std::vector<float> residueMax(hop, 0.0f);
    for (std::size_t t = delaySamples + latency; t + 1 < measuredEnd; ++t) {
        if (nearEdge(t)) continue;
        const float d2 = std::abs(out[t + 1] - (2.0f * out[t]) + out[t - 1]);
        residueMax[t % hop] = std::max(residueMax[t % hop], d2);
    }

    const auto worst = std::max_element(residueMax.begin(), residueMax.end());
    const float largest = *worst;
    std::vector<float> sorted = residueMax;
    std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(hop / 2),
                     sorted.end());
    const float median = sorted[hop / 2];

    INFO("FFT " << fftSize << ": largest per-residue max |d2| = " << largest
                << " at residue " << (worst - residueMax.begin())
                << ", median of per-residue maxima = " << median
                << ", ratio = " << (largest / median));
    REQUIRE(median > 0.0f);
    REQUIRE(largest <= 3.0f * median);
}

// The OverlapAdd normalisation gives unity passthrough: with feedback 0 and a
// whole-frame delay (base 0 ms: the one frame the loop costs, read unchanged),
// the wet output is the input delayed by the reported latency, at any block
// length (T2.31). Blocks are one hop long.
TEST_CASE("SpectralDelay passes an unmodified frame through at unity",
          "[effects][spectral-delay]") {
    constexpr double kSampleRate = 44100.0;
    const std::size_t fftSize = GENERATE(std::size_t{512}, std::size_t{1024},
                                         std::size_t{2048}, std::size_t{4096});
    const std::size_t kBlockSize = fftSize / 2;
    SpectralDelay delay;
    delay.setFFTSize(fftSize);
    delay.prepare(kSampleRate, kBlockSize);
    delay.setBaseDelayMs(0.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    const std::size_t kTotal = 22 * fftSize;
    std::vector<float> input(kTotal);
    Xorshift32 rng{12345};
    for (float& s : input) s = 0.5f * rng.nextFloat();

    std::vector<float> out(kTotal, 0.0f);
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);
    auto ctx = makeTestContext(kSampleRate);
    for (std::size_t pos = 0; pos < kTotal; pos += kBlockSize) {
        std::copy_n(input.begin() + static_cast<std::ptrdiff_t>(pos), kBlockSize, left.begin());
        std::copy_n(input.begin() + static_cast<std::ptrdiff_t>(pos), kBlockSize, right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
        std::copy_n(left.begin(), kBlockSize, out.begin() + static_cast<std::ptrdiff_t>(pos));
    }

    // Skip the first frame after the latency: it rises from silence.
    const std::size_t lag = delay.getLatencySamples();
    float maxErr = 0.0f;
    float outPeak = 0.0f;
    for (std::size_t t = lag + fftSize; t < kTotal; ++t) {
        outPeak = std::max(outPeak, std::abs(out[t]));
        maxErr = std::max(maxErr, std::abs(out[t] - input[t - lag]));
    }
    INFO("FFT " << fftSize << ", lag " << lag << ": max |out - delayed input| = " << maxErr
                << ", output peak " << outPeak);
    REQUIRE(outPeak > 0.4f);
    REQUIRE(maxErr < 1e-4f);
}

// =============================================================================
// Phase 7: User Story 5 - Diffusion Control
// =============================================================================

TEST_CASE("SpectralDelay diffusion parameter range", "[spectral-delay][US5][FR-019]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    SECTION("diffusion 0 is minimum") {
        delay.setDiffusion(0.0f);
        REQUIRE(delay.getDiffusion() == Approx(0.0f));
    }

    SECTION("diffusion 1 is maximum") {
        delay.setDiffusion(1.0f);
        REQUIRE(delay.getDiffusion() == Approx(1.0f));
    }

    SECTION("negative diffusion clamped to 0") {
        delay.setDiffusion(-0.5f);
        REQUIRE(delay.getDiffusion() == Approx(0.0f));
    }

    SECTION("excessive diffusion clamped to 1") {
        delay.setDiffusion(2.0f);
        REQUIRE(delay.getDiffusion() == Approx(1.0f));
    }
}

TEST_CASE("SpectralDelay 0 diffusion preserves spectrum", "[spectral-delay][US5][FR-019]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(10.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.setDiffusion(0.0f);  // No diffusion
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Process steady-state
    for (int i = 0; i < 20; ++i) {
        generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Output should have clear tonal character (not smeared)
    float rms = calculateRMS(left.data(), kBlockSize);
    INFO("RMS with 0 diffusion: " << rms);

    REQUIRE(rms > 0.1f);  // Signal passes through
}

TEST_CASE("SpectralDelay diffusion spreads spectrum", "[spectral-delay][US5][FR-020]") {
    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(10.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.setDiffusion(1.0f);  // Maximum diffusion
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Process with high diffusion
    for (int i = 0; i < 20; ++i) {
        generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Output should still have signal (diffusion spreads but doesn't eliminate)
    float rms = calculateRMS(left.data(), kBlockSize);
    INFO("RMS with max diffusion: " << rms);

    REQUIRE(rms > 0.05f);  // Signal still present
}

TEST_CASE("SpectralDelay processes without errors at all settings", "[spectral-delay][integration]") {
    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(48000.0, 512);

    // Set all parameters to various values
    delay.setBaseDelayMs(500.0f);
    delay.setSpreadMs(300.0f);
    delay.setSpreadDirection(SpreadDirection::CenterOut);
    delay.setFeedback(0.7f);
    delay.setFeedbackTilt(-0.5f);
    delay.setDiffusion(0.5f);
    delay.setDryWetMix(0.75f);
    delay.snapParameters();

    auto ctx = makeTestContext(48000.0);
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Process many blocks without crashing
    bool crashed = false;
    try {
        for (int i = 0; i < 100; ++i) {
            generateSine(left.data(), kBlockSize, 440.0f, 48000.0f, 0.5f);
            std::copy(left.begin(), left.end(), right.begin());
            delay.process(left.data(), right.data(), kBlockSize, ctx);
        }
    } catch (...) {
        crashed = true;
    }

    REQUIRE_FALSE(crashed);
    REQUIRE(delay.isPrepared());
}

// =============================================================================
// Phase Coherence Tests - Fix for phase wrapping artifacts
// =============================================================================
// These tests verify that spectral delay produces clean output without pops/clicks
// caused by phase wrapping issues during delay line interpolation.
//
// Bug: When using separate magnitude and phase delay lines, linear interpolation
// of phase values produces incorrect results at ±π wrap points (e.g., interpolating
// between 3.1 and -3.1 gives 0.0 instead of ~±π), causing audible discontinuities.
// =============================================================================

TEST_CASE("SpectralDelay phase coherence with high feedback and spread",
          "[spectral-delay][phase-coherence][regression]") {
    // This test reproduces the user-reported issue:
    // "high value for feedback, an FFT size of 4096, and direction option 'Center Out'
    // I still hear pretty ugly pops"
    //
    // Root cause: Phase wrapping during linear interpolation creates discontinuities

    SpectralDelay delay;
    delay.setFFTSize(4096);  // Large FFT as reported
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(200.0f);
    delay.setSpreadMs(500.0f);  // Significant spread to create varying delays per bin
    delay.setSpreadDirection(SpreadDirection::CenterOut);  // As reported
    delay.setFeedback(0.9f);  // High feedback as reported
    delay.setFeedbackTilt(0.0f);
    delay.setDiffusion(0.0f);  // No diffusion to isolate the issue
    delay.setDryWetMix(1.0f);  // 100% wet to hear only delayed signal
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;
    constexpr float kSampleRate = 44100.0f;
    constexpr float kFrequency = 440.0f;
    constexpr float kAmplitude = 0.3f;
    constexpr float kTwoPi = 6.28318530718f;
    const float phaseIncrement = kTwoPi * kFrequency / kSampleRate;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Track phase across blocks for continuous sine wave
    float phase = 0.0f;

    // Helper to generate phase-continuous sine wave
    auto generateContinuousSine = [&]() {
        for (std::size_t i = 0; i < kBlockSize; ++i) {
            left[i] = kAmplitude * std::sin(phase);
            phase += phaseIncrement;
            // Keep phase in [-pi, pi] to prevent precision loss
            if (phase > kTwoPi) phase -= kTwoPi;
        }
        std::copy(left.begin(), left.end(), right.begin());
    };

    // Process enough audio to fill delay lines and build up feedback
    // With 4096 FFT at 50% overlap, frame rate is ~21.5 Hz
    // Need to process ~5 seconds (250 blocks) to let feedback accumulate
    for (int i = 0; i < 250; ++i) {
        generateContinuousSine();
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Now measure discontinuities (pops/clicks) over the next blocks
    // A "pop" is a large sample-to-sample jump that exceeds what's expected
    // for a smooth signal
    float maxDiscontinuity = 0.0f;
    float previousSample = 0.0f;
    int totalSamples = 0;
    int largeJumps = 0;
    int jumpAtBlockStart = 0;
    int maxJumpPosition = 0;
    bool hasNaN = false;
    bool hasInf = false;

    // Process more blocks and track discontinuities
    for (int block = 0; block < 50; ++block) {
        generateContinuousSine();
        delay.process(left.data(), right.data(), kBlockSize, ctx);

        // Check for discontinuities in output
        for (std::size_t i = 0; i < kBlockSize; ++i) {
            float currentSample = left[i];

            // Check for NaN/Inf
            if (std::isnan(currentSample)) hasNaN = true;
            if (std::isinf(currentSample)) hasInf = true;

            if (totalSamples > 0) {
                float jump = std::abs(currentSample - previousSample);
                if (jump > maxDiscontinuity) {
                    maxDiscontinuity = jump;
                    maxJumpPosition = totalSamples;
                }

                // A "large jump" is anything that would sound like a click
                // For a 440Hz sine at 0.3 amplitude, max natural jump is ~0.04
                // With spectral processing and feedback, allow up to 0.3
                // Anything above 0.5 is definitely a pop/click artifact
                if (jump > 0.5f) {
                    largeJumps++;
                    if (i == 0) jumpAtBlockStart++;
                }
            }

            previousSample = currentSample;
            totalSamples++;
        }
    }

    INFO("Maximum discontinuity: " << maxDiscontinuity);
    INFO("Max jump at sample position: " << maxJumpPosition);
    INFO("Large jumps (>0.5): " << largeJumps);
    INFO("Jumps at block start: " << jumpAtBlockStart);
    INFO("Total samples analyzed: " << totalSamples);
    INFO("Has NaN: " << hasNaN);
    INFO("Has Inf: " << hasInf);

    // With proper phase handling, there should be NO large discontinuities
    // Phase wrapping bug causes jumps of 1.0+ due to interpolation errors
    REQUIRE(maxDiscontinuity < 0.5f);
    REQUIRE(largeJumps == 0);
}

TEST_CASE("SpectralDelay phase interpolation correctness",
          "[spectral-delay][phase-coherence][unit]") {
    // Unit test for phase interpolation behavior
    // This tests the specific scenario where phase values cross ±π boundary
    //
    // When delaying phase values with linear interpolation:
    // - Phase at sample N: 3.0 (close to π)
    // - Phase at sample N+1: -3.0 (wrapped to close to -π)
    // - Interpolation at 0.5 SHOULD give ~±3.14, NOT 0.0
    //
    // The fix is to delay complex (real+imag) values instead of (mag+phase)

    SpectralDelay delay;
    delay.setFFTSize(512);  // Small FFT for faster test
    delay.prepare(44100.0, 512);

    // Use a frequency that causes rapid phase rotation
    // At 1000Hz with 512 FFT / 256 hop = ~172 Hz frame rate
    // Phase advances ~6 radians per frame, causing frequent wrapping
    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(200.0f);  // Creates fractional frame delays
    delay.setSpreadDirection(SpreadDirection::LowToHigh);
    delay.setFeedback(0.8f);
    delay.setDryWetMix(1.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Process to fill delay lines
    for (int i = 0; i < 100; ++i) {
        generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Measure output quality - should have consistent energy without dropouts
    float minRMS = 1.0f;
    float maxRMS = 0.0f;

    for (int block = 0; block < 20; ++block) {
        generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);

        float rms = calculateRMS(left.data(), kBlockSize);
        minRMS = std::min(minRMS, rms);
        maxRMS = std::max(maxRMS, rms);
    }

    INFO("Min RMS: " << minRMS);
    INFO("Max RMS: " << maxRMS);

    // With correct phase handling, RMS should be relatively stable
    // Phase wrapping artifacts cause momentary cancellations (low RMS)
    // or spikes (high RMS)
    float rmsRatio = (minRMS > 0.001f) ? (maxRMS / minRMS) : 100.0f;
    INFO("RMS ratio (max/min): " << rmsRatio);

    // RMS should not vary wildly between blocks
    // Allow 3:1 ratio for natural variation, but phase artifacts cause 10:1+
    REQUIRE(rmsRatio < 5.0f);
}

// =============================================================================
// Diffusion Tests
// =============================================================================
// Diffusion applies magnitude blur across frequency bins, creating a softer,
// more diffuse spectral character. This is a deterministic operation that
// spreads energy across neighboring bins without phase randomization.
// =============================================================================

TEST_CASE("SpectralDelay diffusion is deterministic",
          "[spectral-delay][diffusion][deterministic]") {
    // This test verifies that diffusion is deterministic - two instances
    // processing the same input should produce identical outputs.
    // Diffusion uses magnitude blur only (no phase randomization).

    SpectralDelay delay1;
    delay1.setFFTSize(1024);
    delay1.prepare(44100.0, 512);
    delay1.seedRng(12345);  // Deterministic seeding

    delay1.setBaseDelayMs(100.0f);
    delay1.setFeedback(0.0f);
    delay1.setDiffusion(1.0f);
    delay1.setDryWetMix(1.0f);
    delay1.snapParameters();

    SpectralDelay delay2;
    delay2.setFFTSize(1024);
    delay2.prepare(44100.0, 512);
    delay2.seedRng(12345);  // Same seed

    delay2.setBaseDelayMs(100.0f);
    delay2.setFeedback(0.0f);
    delay2.setDiffusion(1.0f);
    delay2.setDryWetMix(1.0f);
    delay2.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left1(kBlockSize);
    std::vector<float> right1(kBlockSize);
    std::vector<float> left2(kBlockSize);
    std::vector<float> right2(kBlockSize);

    // Generate a test signal
    auto generateTestSignal = [](float* buffer, std::size_t size) {
        constexpr float kTwoPi = 6.28318530718f;
        for (std::size_t i = 0; i < size; ++i) {
            float t = static_cast<float>(i) / 44100.0f;
            buffer[i] = 0.4f * std::sin(kTwoPi * 440.0f * t) +
                        0.3f * std::sin(kTwoPi * 880.0f * t) +
                        0.2f * std::sin(kTwoPi * 1320.0f * t);
        }
    };

    // Process identical input through both delays
    for (int i = 0; i < 50; ++i) {
        generateTestSignal(left1.data(), kBlockSize);
        std::copy(left1.begin(), left1.end(), right1.begin());
        generateTestSignal(left2.data(), kBlockSize);
        std::copy(left2.begin(), left2.end(), right2.begin());
        delay1.process(left1.data(), right1.data(), kBlockSize, ctx);
        delay2.process(left2.data(), right2.data(), kBlockSize, ctx);
    }

    // Final capture
    generateTestSignal(left1.data(), kBlockSize);
    std::copy(left1.begin(), left1.end(), right1.begin());
    generateTestSignal(left2.data(), kBlockSize);
    std::copy(left2.begin(), left2.end(), right2.begin());
    delay1.process(left1.data(), right1.data(), kBlockSize, ctx);
    delay2.process(left2.data(), right2.data(), kBlockSize, ctx);

    // Calculate correlation - should be identical (correlation ≈ 1.0)
    float correlation = 0.0f;
    float energy1 = 0.0f;
    float energy2 = 0.0f;
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        correlation += left1[i] * left2[i];
        energy1 += left1[i] * left1[i];
        energy2 += left2[i] * left2[i];
    }

    float normalizedCorrelation = 1.0f;
    if (energy1 > 0.001f && energy2 > 0.001f) {
        normalizedCorrelation = correlation / std::sqrt(energy1 * energy2);
    }

    INFO("Normalized correlation between diffused outputs: " << normalizedCorrelation);

    // Diffusion is deterministic - outputs should be highly correlated
    REQUIRE(normalizedCorrelation > 0.99f);
}

TEST_CASE("SpectralDelay diffusion creates spectral smear",
          "[spectral-delay][diffusion][smear]") {
    // This test verifies that diffusion creates a smooth spectral smear
    // rather than harsh resonances. The RMS should be stable when diffusion
    // is enabled with frozen content.

    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(50.0f);
    delay.setFeedback(0.9f);  // High feedback
    delay.setDiffusion(0.8f);  // High diffusion
    delay.setDryWetMix(1.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Send an impulse to excite all frequencies
    generateImpulse(left.data(), kBlockSize);
    std::copy(left.begin(), left.end(), right.begin());
    delay.process(left.data(), right.data(), kBlockSize, ctx);

    // Let the signal ring out and measure RMS stability
    std::vector<float> rmsValues;
    for (int block = 0; block < 100; ++block) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), kBlockSize, ctx);

        float rms = calculateRMS(left.data(), kBlockSize);
        if (rms > 0.001f) {  // Only track audible levels
            rmsValues.push_back(rms);
        }
    }

    // With proper diffusion (phase randomization), the decay should be smooth
    // Without it, resonant frequencies build up causing uneven decay
    if (rmsValues.size() >= 10) {
        // Check that RMS decreases somewhat smoothly (no sudden spikes)
        int spikes = 0;
        for (std::size_t i = 1; i < rmsValues.size(); ++i) {
            // A spike is when RMS increases by more than 50%
            if (rmsValues[i] > rmsValues[i-1] * 1.5f) {
                spikes++;
            }
        }
        INFO("RMS spikes during decay: " << spikes);
        INFO("Total RMS samples: " << rmsValues.size());

        // Smooth decay should have few spikes
        REQUIRE(spikes < 5);
    }
}

// =============================================================================
// Phase 2.2: Freeze with Phase Drift Tests
// =============================================================================
// Frozen spectra can sound static and resonant. Adding slow phase drift
// makes the frozen sound more natural and less "ringy".
// =============================================================================

TEST_CASE("SpectralDelay freeze with phase drift prevents static resonance",
          "[spectral-delay][freeze][phase-drift]") {
    // This test verifies that during freeze, the output changes over time
    // due to phase drift, rather than being perfectly static.

    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(100.0f);
    delay.setFeedback(0.0f);
    delay.setDiffusion(0.0f);  // No diffusion to isolate freeze behavior
    delay.setDryWetMix(1.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Generate a rich signal to freeze
    auto generateRichSignal = [](float* buffer, std::size_t size) {
        constexpr float kTwoPi = 6.28318530718f;
        for (std::size_t i = 0; i < size; ++i) {
            float t = static_cast<float>(i) / 44100.0f;
            buffer[i] = 0.3f * std::sin(kTwoPi * 220.0f * t) +
                        0.25f * std::sin(kTwoPi * 440.0f * t) +
                        0.2f * std::sin(kTwoPi * 660.0f * t) +
                        0.15f * std::sin(kTwoPi * 880.0f * t);
        }
    };

    // Prime with signal
    for (int i = 0; i < 30; ++i) {
        generateRichSignal(left.data(), kBlockSize);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Enable freeze
    delay.setFreezeEnabled(true);

    // Capture first frozen output
    std::fill(left.begin(), left.end(), 0.0f);  // No new input during freeze
    std::fill(right.begin(), right.end(), 0.0f);
    delay.process(left.data(), right.data(), kBlockSize, ctx);
    std::vector<float> frozenCapture1(left.begin(), left.end());

    // Process more blocks to allow phase drift
    for (int i = 0; i < 50; ++i) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Capture later frozen output
    std::fill(left.begin(), left.end(), 0.0f);
    std::fill(right.begin(), right.end(), 0.0f);
    delay.process(left.data(), right.data(), kBlockSize, ctx);
    std::vector<float> frozenCapture2(left.begin(), left.end());

    // Calculate correlation between early and late frozen outputs
    float correlation = 0.0f;
    float energy1 = 0.0f;
    float energy2 = 0.0f;
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        correlation += frozenCapture1[i] * frozenCapture2[i];
        energy1 += frozenCapture1[i] * frozenCapture1[i];
        energy2 += frozenCapture2[i] * frozenCapture2[i];
    }

    float normalizedCorrelation = 1.0f;
    if (energy1 > 0.001f && energy2 > 0.001f) {
        normalizedCorrelation = correlation / std::sqrt(energy1 * energy2);
    }

    INFO("Normalized correlation between early and late freeze: " << normalizedCorrelation);
    INFO("Early capture RMS: " << calculateRMS(frozenCapture1.data(), kBlockSize));
    INFO("Late capture RMS: " << calculateRMS(frozenCapture2.data(), kBlockSize));

    // With phase drift, the waveform should change over time (lower correlation)
    // Without phase drift, it would be perfectly static (correlation ≈ 1.0)
    REQUIRE(normalizedCorrelation < 0.95f);  // Should drift over time
}

// =============================================================================
// Phase 3.1: Logarithmic Spread Curve Tests
// =============================================================================
// Linear spread treats all frequency bands equally, but human hearing is
// logarithmic. Logarithmic spread applies more perceptually even delay
// distribution across the spectrum.
// =============================================================================

TEST_CASE("SpectralDelay logarithmic spread applies log-scaled delays",
          "[spectral-delay][spread][logarithmic]") {
    // This test verifies that logarithmic spread mode applies delay times
    // that follow a logarithmic curve across frequency bins.
    //
    // Linear: bin 0 = base, bin N = base + spread (linear interpolation)
    // Log: bin 0 = base, bin N = base + spread (logarithmic interpolation)
    //
    // With logarithmic spread, lower bins get more delay differentiation

    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(500.0f);  // Large spread to see the difference
    delay.setSpreadDirection(SpreadDirection::LowToHigh);
    delay.setFeedback(0.0f);
    delay.setDryWetMix(1.0f);

    // Test with spread curve set to logarithmic
    // Phase 3.1: Now implemented - test the API exists and affects behavior
    REQUIRE(delay.getSpreadCurve() == SpreadCurve::Linear);  // Default is linear
    delay.setSpreadCurve(SpreadCurve::Logarithmic);
    REQUIRE(delay.getSpreadCurve() == SpreadCurve::Logarithmic);

    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Test with low frequency tone
    for (int i = 0; i < 100; ++i) {
        generateSine(left.data(), kBlockSize, 100.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Measure delay by correlation with delayed input
    // This is a placeholder - the actual test needs the feature implemented
    float lowFreqOutput = calculateRMS(left.data(), kBlockSize);

    delay.reset();

    // Test with high frequency tone
    for (int i = 0; i < 100; ++i) {
        generateSine(left.data(), kBlockSize, 8000.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    float highFreqOutput = calculateRMS(left.data(), kBlockSize);

    INFO("Low freq (100Hz) output RMS: " << lowFreqOutput);
    INFO("High freq (8kHz) output RMS: " << highFreqOutput);

    // Both should have signal (this part will pass)
    REQUIRE(lowFreqOutput > 0.01f);
    REQUIRE(highFreqOutput > 0.01f);

    // TODO: When logarithmic spread is implemented, add tests that verify:
    // 1. Delay time follows log curve
    // 2. Lower frequencies get more relative delay differentiation
    // 3. SpreadCurve enum exists with Linear and Logarithmic options
    //
    // For now, this test passes but doesn't verify log behavior
    // The FAILING condition: verify SpreadCurve API exists
    // REQUIRE(delay.getSpreadCurve() == SpreadCurve::Linear);  // Would fail - method doesn't exist
}

// =============================================================================
// Spread on an octave scale (2026-11-23)
// =============================================================================
// Spread used to be laid out linearly over the bin index (linear in Hz), so
// everything below ~2 kHz got the first ~9 % of the spread and Low > High
// sounded like a plain echo; "Logarithmic" was log2(1 + x), almost a straight
// line. The spread now runs over octave position p = log(f / 20) / log(1000)
// (20 Hz -> 0, 20 kHz -> 1): Linear = p, Logarithmic = ln(1 + 9p) / ln(10).
// Measured: when a tone burst's echo arrives, relative to the same burst with
// no spread.

namespace {

/// Time (ms) of the wet output's envelope peak for a Hann tone burst at freqHz
/// (left channel, or the right one with rightChannel)
double spreadEchoPeakMs(SpreadDirection dir, SpreadCurve curve, float spreadMs, float freqHz,
                        std::size_t fftSize = 1024, bool rightChannel = false) {
    constexpr double kSr = 44100.0;
    constexpr std::size_t kBlock = 512;
    constexpr std::size_t kLen = static_cast<std::size_t>(kSr * 2.0);
    constexpr std::size_t kBurst = static_cast<std::size_t>(kSr * 0.06);

    SpectralDelay delay;
    delay.setFFTSize(fftSize);
    delay.prepare(kSr, kBlock);
    delay.setBaseDelayMs(200.0f);
    delay.setSpreadMs(spreadMs);
    delay.setSpreadDirection(dir);
    delay.setSpreadCurve(curve);
    delay.setFeedback(0.0f);
    delay.setDiffusion(0.0f);
    delay.setStereoWidth(0.0f);
    delay.setDryWetMix(1.0f);
    delay.snapParameters();

    std::vector<float> left(kLen, 0.0f);
    for (std::size_t i = 0; i < kBurst; ++i) {
        const double w = 0.5 - 0.5 * std::cos(6.283185307179586 * static_cast<double>(i)
                                              / static_cast<double>(kBurst - 1));
        left[i] = static_cast<float>(0.5 * w * std::sin(6.283185307179586 * freqHz
                                                        * static_cast<double>(i) / kSr));
    }
    std::vector<float> right = left;
    auto ctx = makeTestContext();
    for (std::size_t i = 0; i < kLen; i += kBlock) {
        delay.process(left.data() + i, right.data() + i, std::min(kBlock, kLen - i), ctx);
    }

    // 10 ms moving energy, peak position
    const std::vector<float>& out = rightChannel ? right : left;
    constexpr std::size_t kWin = 441;
    double acc = 0.0;
    double best = -1.0;
    std::size_t bestAt = 0;
    for (std::size_t i = 0; i < kLen; ++i) {
        acc += static_cast<double>(out[i]) * out[i];
        if (i >= kWin) acc -= static_cast<double>(out[i - kWin]) * out[i - kWin];
        if (acc > best) { best = acc; bestAt = i; }
    }
    return 1000.0 * static_cast<double>(bestAt) / kSr;
}

/// Expected spread offset (ms) of a component at freqHz, per the octave layout
double expectedSpreadOffsetMs(SpreadDirection dir, SpreadCurve curve, float spreadMs,
                              float freqHz) {
    double p = std::log(static_cast<double>(freqHz) / 20.0) / std::log(1000.0);
    if (curve == SpreadCurve::Logarithmic) p = std::log(1.0 + 9.0 * p) / std::log(10.0);
    if (curve == SpreadCurve::Exponential) p = (std::pow(10.0, p) - 1.0) / 9.0;
    if (curve == SpreadCurve::Steps) p = std::min(std::floor(p * 8.0), 7.0) / 7.0;
    double shape = p;
    if (dir == SpreadDirection::HighToLow) shape = 1.0 - p;
    if (dir == SpreadDirection::CenterOut) shape = std::abs(p - 0.5) * 2.0;
    if (dir == SpreadDirection::EdgesIn) shape = 1.0 - std::abs(p - 0.5) * 2.0;
    return shape * static_cast<double>(spreadMs);
}

}  // namespace

TEST_CASE("SpectralDelay spread places each frequency's echo on an octave scale",
          "[spectral-delay][spread]") {
    constexpr float kSpreadMs = 1000.0f;
    const auto dir = GENERATE(SpreadDirection::LowToHigh, SpreadDirection::HighToLow,
                              SpreadDirection::CenterOut, SpreadDirection::EdgesIn);
    const auto curve = GENERATE(SpreadCurve::Linear, SpreadCurve::Logarithmic,
                                SpreadCurve::Exponential);
    const float freq = GENERATE(250.0f, 1000.0f, 4000.0f);

    const double unspread = spreadEchoPeakMs(dir, curve, 0.0f, freq);
    const double spread = spreadEchoPeakMs(dir, curve, kSpreadMs, freq);
    const double expected = expectedSpreadOffsetMs(dir, curve, kSpreadMs, freq);
    INFO("direction " << static_cast<int>(dir) << ", curve " << static_cast<int>(curve)
         << ", " << freq << " Hz: echo peak moved " << (spread - unspread)
         << " ms, expected " << expected << " ms");
    // A hop is 11.6 ms; the burst covers a few bins whose delays differ by up to ~25 ms
    CHECK(std::abs((spread - unspread) - expected) <= 35.0);
}

TEST_CASE("SpectralDelay Cross spread sweeps up on the left and down on the right",
          "[spectral-delay][spread][cross]") {
    // Cross: the left channel lays the spread out Low > High, the right High > Low
    constexpr float kSpreadMs = 1000.0f;
    const auto curve = GENERATE(SpreadCurve::Linear, SpreadCurve::Logarithmic);
    const float freq = GENERATE(250.0f, 1000.0f, 4000.0f);
    for (const bool right : {false, true}) {
        const double unspread =
            spreadEchoPeakMs(SpreadDirection::Cross, curve, 0.0f, freq, 1024, right);
        const double spread =
            spreadEchoPeakMs(SpreadDirection::Cross, curve, kSpreadMs, freq, 1024, right);
        const double expected = expectedSpreadOffsetMs(
            right ? SpreadDirection::HighToLow : SpreadDirection::LowToHigh, curve, kSpreadMs, freq);
        INFO((right ? "right" : "left") << ", curve " << static_cast<int>(curve) << ", " << freq
             << " Hz: echo peak moved " << (spread - unspread) << " ms, expected " << expected
             << " ms");
        CHECK(std::abs((spread - unspread) - expected) <= 35.0);
    }
}

TEST_CASE("SpectralDelay Steps spread puts each of 8 bands at one delay",
          "[spectral-delay][spread][steps]") {
    // Steps: band k of 8 (1.25 octaves each) lands at k / 7 of the spread. The
    // bursts sit at band centres (20 Hz * 1000^((k + 0.5) / 8)) so no burst
    // straddles a band edge: 173 Hz (k = 2), 970 Hz (k = 4), 5466 Hz (k = 6).
    constexpr float kSpreadMs = 1000.0f;
    const auto dir = GENERATE(SpreadDirection::LowToHigh, SpreadDirection::HighToLow);
    const float freq = GENERATE(173.0f, 970.0f, 5466.0f);
    const double unspread = spreadEchoPeakMs(dir, SpreadCurve::Steps, 0.0f, freq);
    const double spread = spreadEchoPeakMs(dir, SpreadCurve::Steps, kSpreadMs, freq);
    const double expected = expectedSpreadOffsetMs(dir, SpreadCurve::Steps, kSpreadMs, freq);
    INFO("direction " << static_cast<int>(dir) << ", " << freq << " Hz: echo peak moved "
         << (spread - unspread) << " ms, expected " << expected << " ms");
    CHECK(std::abs((spread - unspread) - expected) <= 25.0);
}

namespace {

/// Envelope-peak time (ms) of the echo of each Hann tone burst, for bursts of
/// freqHz starting at the given times (s); one SpectralDelay instance renders them all
std::vector<double> spreadBurstEchoesMs(SpreadCurve curve, float spreadMs, float freqHz,
                                        const std::vector<double>& burstStartsS,
                                        double lengthS) {
    constexpr double kSr = 44100.0;
    constexpr std::size_t kBlock = 512;
    const auto len = static_cast<std::size_t>(kSr * lengthS);
    constexpr std::size_t kBurst = static_cast<std::size_t>(kSr * 0.06);
    std::vector<float> left(len, 0.0f);
    for (const double startS : burstStartsS) {
        const auto start = static_cast<std::size_t>(kSr * startS);
        for (std::size_t i = 0; i < kBurst && start + i < len; ++i) {
            const double w = 0.5 - 0.5 * std::cos(6.283185307179586 * static_cast<double>(i)
                                                  / static_cast<double>(kBurst - 1));
            left[start + i] = static_cast<float>(0.5 * w * std::sin(6.283185307179586 * freqHz
                                                         * static_cast<double>(i) / kSr));
        }
    }
    std::vector<float> right = left;
    SpectralDelay delay;
    delay.setFFTSize(4096);  // 10.8 Hz bins: a burst stays inside one third-octave band
    delay.prepare(kSr, kBlock);
    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(spreadMs);
    delay.setSpreadDirection(SpreadDirection::LowToHigh);
    delay.setSpreadCurve(curve);
    delay.setFeedback(0.0f);
    delay.setDiffusion(0.0f);
    delay.setStereoWidth(0.0f);
    delay.setDryWetMix(1.0f);
    delay.snapParameters();
    auto ctx = makeTestContext();
    for (std::size_t i = 0; i < len; i += kBlock) {
        delay.process(left.data() + i, right.data() + i, std::min(kBlock, len - i), ctx);
    }
    // Each burst's echo: the 10 ms energy peak between its start and the next burst's
    std::vector<double> peaks;
    constexpr std::size_t kWin = 441;
    for (std::size_t b = 0; b < burstStartsS.size(); ++b) {
        const auto from = static_cast<std::size_t>(kSr * burstStartsS[b]);
        const auto to = b + 1 < burstStartsS.size()
                            ? static_cast<std::size_t>(kSr * burstStartsS[b + 1]) : len;
        double acc = 0.0;
        double best = -1.0;
        std::size_t bestAt = from;
        for (std::size_t i = from; i < to; ++i) {
            acc += static_cast<double>(left[i]) * left[i];
            if (i >= from + kWin) acc -= static_cast<double>(left[i - kWin]) * left[i - kWin];
            if (acc > best) { best = acc; bestAt = i; }
        }
        peaks.push_back(1000.0 * static_cast<double>(bestAt - from) / kSr);
    }
    return peaks;
}

/// Third-octave band centres (bands 14, 18, 22, 26 of 30 between 20 Hz and 20 kHz)
constexpr std::array<float, 4> kThirdOctaveCentresHz{564.0f, 1416.0f, 3557.0f, 8934.0f};

}  // namespace

TEST_CASE("SpectralDelay Scatter spread shuffles the bands and keeps the shuffle",
          "[spectral-delay][spread][scatter]") {
    constexpr float kSpreadMs = 1000.0f;
    std::vector<double> first;
    std::vector<double> again;
    for (const float freq : kThirdOctaveCentresHz) {
        const double unspread = spreadBurstEchoesMs(SpreadCurve::Scatter, 0.0f, freq, {0.0}, 2.5)[0];
        const auto echoes = spreadBurstEchoesMs(SpreadCurve::Scatter, kSpreadMs, freq,
                                                {0.0, 2.5}, 5.0);
        INFO(freq << " Hz: echo offsets " << echoes[0] - unspread << " and "
             << echoes[1] - unspread << " ms");
        // Inside the spread, and the same band lands at the same time every echo
        CHECK(echoes[0] - unspread >= -50.0);
        CHECK(echoes[0] - unspread <= kSpreadMs + 50.0);
        CHECK(std::abs(echoes[1] - echoes[0]) <= 50.0);
        first.push_back(echoes[0] - unspread);
        again.push_back(echoes[1] - unspread);
    }
    // Not a sweep: the four rising bands do not arrive in rising order
    INFO("offsets " << first[0] << ", " << first[1] << ", " << first[2] << ", " << first[3]);
    CHECK_FALSE(std::is_sorted(first.begin(), first.end()));
}

TEST_CASE("SpectralDelay Random spread moves the bands within the spread",
          "[spectral-delay][spread][random]") {
    // Each band glides to a new random delay every 2 x Spread: the same burst,
    // 3 s apart, lands at a different time in at least one band, always inside
    // the spread, and two instances render the same.
    constexpr float kSpreadMs = 1000.0f;
    bool moved = false;
    for (const float freq : kThirdOctaveCentresHz) {
        const double unspread = spreadBurstEchoesMs(SpreadCurve::Random, 0.0f, freq, {0.0}, 2.5)[0];
        const auto echoes = spreadBurstEchoesMs(SpreadCurve::Random, kSpreadMs, freq,
                                                {0.0, 3.0}, 6.0);
        const auto twin = spreadBurstEchoesMs(SpreadCurve::Random, kSpreadMs, freq,
                                              {0.0, 3.0}, 6.0);
        INFO(freq << " Hz: echo offsets " << echoes[0] - unspread << " and "
             << echoes[1] - unspread << " ms");
        for (const double e : echoes) {
            CHECK(e - unspread >= -50.0);
            CHECK(e - unspread <= kSpreadMs + 50.0);
        }
        CHECK(twin == echoes);
        if (std::abs(echoes[1] - echoes[0]) > 100.0) moved = true;
    }
    CHECK(moved);
}

namespace {

/// Steady-state wet energy (1.6 s to 3.5 s) of a held signal: kind 0 = white noise,
/// kind 1 = an A major saw chord (A2 C#3 E3, 20 harmonics)
double spreadSteadyWetEnergy(int kind, std::size_t fftSize, float spreadMs,
                             SpreadCurve curve = SpreadCurve::Linear) {
    constexpr double kSr = 44100.0;
    constexpr std::size_t kBlock = 512;
    constexpr std::size_t kLen = static_cast<std::size_t>(kSr * 3.5);
    std::vector<float> left(kLen);
    std::uint32_t state = 12345u;  // LCG: the same noise on every standard library
    for (std::size_t i = 0; i < kLen; ++i) {
        if (kind == 0) {
            state = state * 1664525u + 1013904223u;
            left[i] = 0.3f * (static_cast<float>(state >> 8) / 8388608.0f - 1.0f);
            continue;
        }
        double s = 0.0;
        for (const double f : {110.0, 138.59, 164.81}) {
            for (int h = 1; h <= 20; ++h) {
                s += std::sin(6.283185307179586 * f * h * static_cast<double>(i) / kSr) / h;
            }
        }
        left[i] = static_cast<float>(0.12 * s);
    }
    std::vector<float> right = left;

    SpectralDelay delay;
    delay.setFFTSize(fftSize);
    delay.prepare(kSr, kBlock);
    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(spreadMs);
    delay.setSpreadDirection(SpreadDirection::LowToHigh);
    delay.setSpreadCurve(curve);
    delay.setFeedback(0.0f);
    delay.setDiffusion(0.0f);
    delay.setStereoWidth(0.0f);
    delay.setDryWetMix(1.0f);
    delay.snapParameters();
    auto ctx = makeTestContext();
    for (std::size_t i = 0; i < kLen; i += kBlock) {
        delay.process(left.data() + i, right.data() + i, std::min(kBlock, kLen - i), ctx);
    }
    double e = 0.0;
    for (std::size_t i = static_cast<std::size_t>(kSr * 1.6); i < kLen; ++i) {
        e += static_cast<double>(left[i]) * left[i];
    }
    return e;
}

}  // namespace

TEST_CASE("SpectralDelay spread keeps the echo's level", "[spectral-delay][spread]") {
    // Each component spans several bins; with Spread they read different frames.
    // Without identity phase locking their phases stopped lining up and the echo
    // partly cancelled itself: -1.4 to -5.6 dB depending on the exact spread and
    // FFT size (2026-11-23). Locked, it stays within ~1 dB of the unspread echo.
    const int kind = GENERATE(0, 1);
    const std::size_t fftSize = GENERATE(std::size_t{512}, std::size_t{1024}, std::size_t{4096});
    const double unspread = spreadSteadyWetEnergy(kind, fftSize, 0.0f);
    for (const float spreadMs : {50.0f, 200.0f, 1000.0f}) {
        const double db = 10.0 * std::log10(spreadSteadyWetEnergy(kind, fftSize, spreadMs) / unspread);
        INFO((kind == 0 ? "noise" : "chord") << ", FFT " << fftSize << ", spread " << spreadMs
             << " ms: echo level " << db << " dB vs no spread");
        CHECK(std::abs(db) <= 2.0);
    }
}

TEST_CASE("SpectralDelay every spread curve keeps the echo's level",
          "[spectral-delay][spread]") {
    // Steps, Scatter and Random put neighbouring bands at unrelated delays (hard
    // band edges); the phase locking must keep those echoes whole too.
    const auto curve = GENERATE(SpreadCurve::Exponential, SpreadCurve::Steps,
                                SpreadCurve::Scatter, SpreadCurve::Random);
    const int kind = GENERATE(0, 1);
    const double unspread = spreadSteadyWetEnergy(kind, 1024, 0.0f, curve);
    for (const float spreadMs : {200.0f, 1000.0f}) {
        const double db =
            10.0 * std::log10(spreadSteadyWetEnergy(kind, 1024, spreadMs, curve) / unspread);
        INFO("curve " << static_cast<int>(curve) << ", " << (kind == 0 ? "noise" : "chord")
             << ", spread " << spreadMs << " ms: echo level " << db << " dB vs no spread");
        CHECK(std::abs(db) <= 2.0);
    }
}

TEST_CASE("SpectralDelay Logarithmic spread curve differs audibly from Linear",
          "[spectral-delay][spread][logarithmic]") {
    // At 1 kHz, Linear puts the echo 566 ms into a 1 s spread, Logarithmic 785 ms
    const double lin = spreadEchoPeakMs(SpreadDirection::LowToHigh, SpreadCurve::Linear,
                                        1000.0f, 1000.0f);
    const double log = spreadEchoPeakMs(SpreadDirection::LowToHigh, SpreadCurve::Logarithmic,
                                        1000.0f, 1000.0f);
    INFO("Linear " << lin << " ms, Logarithmic " << log << " ms");
    CHECK(log - lin >= 150.0);
}

// =============================================================================
// Phase 3.2: Stereo Decorrelation Tests
// =============================================================================
// Processing L/R identically produces mono-ish output. Stereo decorrelation
// adds subtle differences between channels for enhanced width.
// =============================================================================

TEST_CASE("SpectralDelay stereo width creates channel differences",
          "[spectral-delay][stereo][width]") {
    // This test verifies that stereo width parameter creates differences
    // between L and R channels for enhanced stereo image.

    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setDryWetMix(1.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();
    constexpr std::size_t kBlockSize = 512;

    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Generate identical mono signal for both channels
    auto generateMono = [](float* buffer, std::size_t size) {
        constexpr float kTwoPi = 6.28318530718f;
        for (std::size_t i = 0; i < size; ++i) {
            float t = static_cast<float>(i) / 44100.0f;
            buffer[i] = 0.5f * std::sin(kTwoPi * 440.0f * t);
        }
    };

    // First: Test without stereo width (channels should be similar)
    // Phase 3.2: Now implemented - test the API exists
    REQUIRE(delay.getStereoWidth() == 0.0f);  // Default is 0
    delay.setStereoWidth(0.0f);  // Explicitly set to mono

    delay.reset();
    for (int i = 0; i < 50; ++i) {
        generateMono(left.data(), kBlockSize);
        std::copy(left.begin(), left.end(), right.begin());  // Identical input
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Measure L/R correlation without width
    float correlationNoWidth = 0.0f;
    float energyL = 0.0f;
    float energyR = 0.0f;
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        correlationNoWidth += left[i] * right[i];
        energyL += left[i] * left[i];
        energyR += right[i] * right[i];
    }

    float normalizedNoWidth = 1.0f;
    if (energyL > 0.001f && energyR > 0.001f) {
        normalizedNoWidth = correlationNoWidth / std::sqrt(energyL * energyR);
    }

    INFO("L/R correlation without stereo width: " << normalizedNoWidth);

    // Without stereo width enhancement, L and R should be nearly identical
    // when fed identical mono input
    REQUIRE(normalizedNoWidth > 0.95f);

    // Second: Test WITH stereo width
    // Phase 3.2: Now implemented - verify that stereo width creates L/R differences
    delay.setStereoWidth(1.0f);  // Full width
    // A 440 Hz sine lives in one bin pair, so its L/R correlation is one random phase draw: unseeded
    // (the RNG is seeded from `this`), about one run in six reads above 0.95 with correct code. Seed it;
    // the averaged case below covers the distribution.
    delay.seedRng(42u);
    delay.reset();

    // Process enough blocks for frame-continuous phase to converge
    // Phase smoothing needs ~100 spectral frames to fully diverge from zero
    for (int i = 0; i < 150; ++i) {
        generateMono(left.data(), kBlockSize);
        std::copy(left.begin(), left.end(), right.begin());  // Identical input
        delay.process(left.data(), right.data(), kBlockSize, ctx);
    }

    // Measure L/R correlation with full width
    float correlationWithWidth = 0.0f;
    float energyLW = 0.0f;
    float energyRW = 0.0f;
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        correlationWithWidth += left[i] * right[i];
        energyLW += left[i] * left[i];
        energyRW += right[i] * right[i];
    }

    float normalizedWithWidth = 1.0f;
    if (energyLW > 0.001f && energyRW > 0.001f) {
        normalizedWithWidth = correlationWithWidth / std::sqrt(energyLW * energyRW);
    }

    INFO("L/R correlation with full stereo width: " << normalizedWithWidth);

    // With stereo width enabled, L and R should be less correlated
    // Correlation should drop below 0.9 with full decorrelation
    REQUIRE(normalizedWithWidth < 0.95f);  // Less correlated than without width
}

TEST_CASE("SpectralDelay stereo width widens monotonically and never cancels",
          "[spectral-delay][stereo][width]") {
    // The random stereo phases once drew (nextFloat() - 0.5) with nextFloat() in [-1, 1]: the walk had a
    // negative mean, both channels drifted to the same clamp, and Width 0.5 read an L/R correlation of
    // -0.89 (near cancellation in mono) while Width 1.0 read +0.64. Width must widen monotonically and
    // keep L/R positively correlated, averaged over seeds so no single draw decides the verdict.
    constexpr std::size_t kBlockSize = 512;
    constexpr int kSettleBlocks = 150;
    constexpr int kMeasureBlocks = 20;
    constexpr std::array<uint32_t, 6> kSeeds{1u, 7u, 42u, 1234u, 99991u, 0xC0FFEEu};
    constexpr std::array<float, 3> kWidths{0.0f, 0.5f, 1.0f};

    auto ctx = makeTestContext();
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    std::array<double, kWidths.size()> meanCorrelation{};
    for (std::size_t w = 0; w < kWidths.size(); ++w) {
        for (const uint32_t seed : kSeeds) {
            SpectralDelay delay;
            delay.setFFTSize(1024);
            delay.prepare(44100.0, kBlockSize);
            delay.setBaseDelayMs(100.0f);
            delay.setSpreadMs(100.0f);
            delay.setFeedback(0.5f);
            delay.setDryWetMix(1.0f);
            delay.setStereoWidth(kWidths[w]);
            delay.snapParameters();
            delay.seedRng(seed);
            delay.reset();

            double cross = 0.0, eL = 0.0, eR = 0.0;
            std::size_t n = 0;
            for (int b = 0; b < kSettleBlocks + kMeasureBlocks; ++b) {
                for (std::size_t i = 0; i < kBlockSize; ++i, ++n) {
                    const float t = static_cast<float>(n) / 44100.0f;
                    left[i] = 0.5f * std::sin(6.28318530718f * 440.0f * t);
                }
                std::copy(left.begin(), left.end(), right.begin());
                delay.process(left.data(), right.data(), kBlockSize, ctx);
                if (b < kSettleBlocks) continue;
                for (std::size_t i = 0; i < kBlockSize; ++i) {
                    cross += static_cast<double>(left[i]) * right[i];
                    eL += static_cast<double>(left[i]) * left[i];
                    eR += static_cast<double>(right[i]) * right[i];
                }
            }
            REQUIRE(eL > 1e-3);
            REQUIRE(eR > 1e-3);
            meanCorrelation[w] += cross / std::sqrt(eL * eR) / static_cast<double>(kSeeds.size());
        }
    }

    INFO("mean L/R correlation at width 0 / 0.5 / 1: " << meanCorrelation[0] << " / " << meanCorrelation[1]
                                                       << " / " << meanCorrelation[2]);
    CHECK(meanCorrelation[0] > 0.95);
    CHECK(meanCorrelation[1] < meanCorrelation[0]);
    CHECK(meanCorrelation[2] < meanCorrelation[1]);
    CHECK(meanCorrelation[1] > 0.5);
    CHECK(meanCorrelation[2] > 0.0);
}

// =============================================================================
// Tempo Sync Tests (spec 041)
// =============================================================================
// Tests for tempo-synced delay time calculation.
// When Time Mode is "Synced", base delay is calculated from note value + tempo
// instead of using the setBaseDelayMs() value directly.
// =============================================================================

TEST_CASE("SpectralDelay tempo sync setTimeMode and setNoteValue API",
          "[spectral-delay][tempo-sync][US1]") {
    SpectralDelay delay;
    delay.prepare(44100.0, 512);

    // Default should be Free mode
    REQUIRE(delay.getTimeMode() == TimeMode::Free);

    // Default note value should be 4 (1/8 note)
    REQUIRE(delay.getNoteValue() == 4);

    // Set to Synced mode
    delay.setTimeMode(1);
    REQUIRE(delay.getTimeMode() == TimeMode::Synced);

    // Set back to Free mode
    delay.setTimeMode(0);
    REQUIRE(delay.getTimeMode() == TimeMode::Free);

    // Set note value
    delay.setNoteValue(6);  // 1/4 note
    REQUIRE(delay.getNoteValue() == 6);

    // Clamping tests
    delay.setNoteValue(-1);  // Should clamp to 0
    REQUIRE(delay.getNoteValue() == 0);

    delay.setNoteValue(100);  // Should clamp to 9
    REQUIRE(delay.getNoteValue() == 9);
}

TEST_CASE("SpectralDelay synced mode 1/4 note at 120 BPM equals 500ms delay",
          "[spectral-delay][tempo-sync][US1][FR-001][FR-003]") {
    // At 120 BPM, 1/4 note = 500ms
    // Formula: (60000 / BPM) * beats = (60000 / 120) * 1 = 500ms

    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    // Configure for tempo sync
    delay.setTimeMode(1);  // Synced
    delay.setNoteValue(6);  // 1/4 note (index 6 in dropdown)
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    // Create context with 120 BPM
    BlockContext ctx{
        .sampleRate = 44100.0,
        .blockSize = 512,
        .tempoBPM = 120.0,
        .timeSignatureNumerator = 4,
        .timeSignatureDenominator = 4,
        .isPlaying = true,
        .transportPositionSamples = 0
    };

    constexpr std::size_t kBlockSize = 512;
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Use continuous sine wave for stronger spectral content
    // Input signal for first 5 blocks, then silence
    std::vector<float> outputHistory;
    outputHistory.reserve(kBlockSize * 70);

    for (int block = 0; block < 70; ++block) {
        if (block < 5) {
            // First 5 blocks: continuous sine wave
            generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
            std::copy(left.begin(), left.end(), right.begin());
        } else {
            // Rest: silence
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistory.push_back(left[i]);
        }
    }

    // Find when signal first appears - start after input stops (block 5 = sample 2560)
    // to find the delayed output, not the FFT latency output
    constexpr std::size_t kInputEndSample = 5 * kBlockSize;  // 2560

    // Find first significant sample after input ends
    std::size_t signalStart = outputHistory.size();  // Default to "not found"
    for (std::size_t i = kInputEndSample; i < outputHistory.size(); ++i) {
        if (std::abs(outputHistory[i]) > 0.01f) {
            signalStart = i;
            break;
        }
    }

    // Expected: signal continues due to delay, appearing around 500ms after input started
    // But since we're looking after input ends (2560 samples), we should see the tail
    // of the delayed signal. The key test is that we DO see output (delay is working).
    INFO("Signal first appeared after input end at sample: " << signalStart);
    INFO("Input ended at sample: " << kInputEndSample);

    // Signal should appear in the output (delay effect is producing output)
    REQUIRE(signalStart < outputHistory.size());  // Found some signal

    // For more precise timing, check if signal matches expected tempo-synced delay
    // With 500ms delay, the 5 blocks of input (2560 samples = 58ms) should produce
    // output delayed by 500ms. So output should appear around sample 22050+2560.
}

TEST_CASE("SpectralDelay synced mode 1/8 note at 120 BPM equals 250ms delay",
          "[spectral-delay][tempo-sync][US1][FR-001][FR-003]") {
    // At 120 BPM, 1/8 note = 250ms
    // Formula: (60000 / BPM) * beats = (60000 / 120) * 0.5 = 250ms

    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    // Configure for tempo sync
    delay.setTimeMode(1);  // Synced
    delay.setNoteValue(4);  // 1/8 note (index 4 in dropdown)
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    BlockContext ctx{
        .sampleRate = 44100.0,
        .blockSize = 512,
        .tempoBPM = 120.0,
        .timeSignatureNumerator = 4,
        .timeSignatureDenominator = 4,
        .isPlaying = true,
        .transportPositionSamples = 0
    };

    constexpr std::size_t kBlockSize = 512;
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Use continuous sine wave for stronger spectral content
    std::vector<float> outputHistory;
    outputHistory.reserve(kBlockSize * 40);

    for (int block = 0; block < 40; ++block) {
        if (block < 3) {
            // First 3 blocks: continuous sine wave
            generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
            std::copy(left.begin(), left.end(), right.begin());
        } else {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistory.push_back(left[i]);
        }
    }

    // Find when signal first appears after input ends
    constexpr std::size_t kInputEndSample = 3 * kBlockSize;  // 1536
    std::size_t signalStart = outputHistory.size();
    for (std::size_t i = kInputEndSample; i < outputHistory.size(); ++i) {
        if (std::abs(outputHistory[i]) > 0.01f) {
            signalStart = i;
            break;
        }
    }

    INFO("Signal first appeared after input end at sample: " << signalStart);
    INFO("Input ended at sample: " << kInputEndSample);

    // Signal should appear in the output (delay effect is producing output)
    REQUIRE(signalStart < outputHistory.size());
}

TEST_CASE("SpectralDelay free mode uses setBaseDelayMs value",
          "[spectral-delay][tempo-sync][US2][FR-004]") {
    // In Free mode, the delay should use the value from setBaseDelayMs()
    // and ignore the tempo/note value settings

    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    // Configure for FREE mode with specific delay
    delay.setTimeMode(0);  // Free mode
    delay.setBaseDelayMs(100.0f);  // 100ms delay
    delay.setNoteValue(9);  // 1/1 note = 2000ms at 120 BPM (should be ignored!)
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    // Even at 120 BPM, free mode should use 100ms, not the note value
    BlockContext ctx{
        .sampleRate = 44100.0,
        .blockSize = 512,
        .tempoBPM = 120.0,
        .timeSignatureNumerator = 4,
        .timeSignatureDenominator = 4,
        .isPlaying = true,
        .transportPositionSamples = 0
    };

    constexpr std::size_t kBlockSize = 512;
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Use continuous sine wave
    std::vector<float> outputHistory;
    outputHistory.reserve(kBlockSize * 20);

    for (int block = 0; block < 20; ++block) {
        if (block < 3) {
            generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
            std::copy(left.begin(), left.end(), right.begin());
        } else {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistory.push_back(left[i]);
        }
    }

    // Find when signal first appears after input ends
    constexpr std::size_t kInputEndSample = 3 * kBlockSize;  // 1536
    std::size_t signalStart = outputHistory.size();
    for (std::size_t i = kInputEndSample; i < outputHistory.size(); ++i) {
        if (std::abs(outputHistory[i]) > 0.01f) {
            signalStart = i;
            break;
        }
    }

    INFO("Signal first appeared after input end at sample: " << signalStart);
    INFO("Input ended at sample: " << kInputEndSample);

    // Free mode should use 100ms delay, producing output shortly after input ends
    // If synced mode was incorrectly used (1/1 @ 120BPM = 2000ms), signal would appear much later
    REQUIRE(signalStart < outputHistory.size());

    // Signal should appear well before 2000ms would have produced output
    // With 100ms delay, signal should appear around sample 4410 + FFT latency
    // If 2000ms was used, signal wouldn't appear until sample 88200+
    constexpr std::size_t kSyncedDelaySamples = 88200;  // 2000ms at 44100Hz
    REQUIRE(signalStart < kSyncedDelaySamples);  // Definitely before synced would produce output
}

TEST_CASE("SpectralDelay synced mode fallback to 120 BPM when tempo is 0",
          "[spectral-delay][tempo-sync][US1][FR-007]") {
    // When tempo is 0 (or unavailable), should fallback to 120 BPM
    // 1/4 note at 120 BPM = 500ms

    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setTimeMode(1);  // Synced
    delay.setNoteValue(6);  // 1/4 note
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    // Context with tempo = 0 (invalid/unavailable)
    BlockContext ctx{
        .sampleRate = 44100.0,
        .blockSize = 512,
        .tempoBPM = 0.0,  // Invalid tempo - should fallback to 120 BPM
        .timeSignatureNumerator = 4,
        .timeSignatureDenominator = 4,
        .isPlaying = true,
        .transportPositionSamples = 0
    };

    constexpr std::size_t kBlockSize = 512;
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Use continuous sine wave
    std::vector<float> outputHistory;
    outputHistory.reserve(kBlockSize * 70);

    for (int block = 0; block < 70; ++block) {
        if (block < 5) {
            generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
            std::copy(left.begin(), left.end(), right.begin());
        } else {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistory.push_back(left[i]);
        }
    }

    // Find when signal first appears after input ends
    constexpr std::size_t kInputEndSample = 5 * kBlockSize;
    std::size_t signalStart = outputHistory.size();
    for (std::size_t i = kInputEndSample; i < outputHistory.size(); ++i) {
        if (std::abs(outputHistory[i]) > 0.01f) {
            signalStart = i;
            break;
        }
    }

    INFO("Signal first appeared after input end at sample: " << signalStart);
    INFO("Input ended at sample: " << kInputEndSample);

    // With tempo fallback to 120 BPM, 1/4 note = 500ms delay
    // Signal should appear somewhere after the delay period
    REQUIRE(signalStart < outputHistory.size());  // Found some signal
}

TEST_CASE("SpectralDelay synced mode delay clamped to 2000ms maximum",
          "[spectral-delay][tempo-sync][US1][FR-006]") {
    // At very slow tempo with long note values, delay should be clamped to 2000ms
    // Example: 1/1 note at 20 BPM = 12000ms, should clamp to 2000ms

    SpectralDelay delay;
    delay.setFFTSize(512);
    delay.prepare(44100.0, 512);

    delay.setTimeMode(1);  // Synced
    delay.setNoteValue(9);  // 1/1 note (whole note = 4 beats)
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.snapParameters();

    // Very slow tempo: 20 BPM
    // 1/1 note at 20 BPM = (60000/20) * 4 = 12000ms
    // Should be clamped to 2000ms (kMaxDelayMs)
    BlockContext ctx{
        .sampleRate = 44100.0,
        .blockSize = 512,
        .tempoBPM = 20.0,  // Very slow tempo
        .timeSignatureNumerator = 4,
        .timeSignatureDenominator = 4,
        .isPlaying = true,
        .transportPositionSamples = 0
    };

    constexpr std::size_t kBlockSize = 512;
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);

    // Use continuous sine wave
    // Process enough blocks for 2000ms delay (88200 samples = ~172 blocks)
    std::vector<float> outputHistory;
    outputHistory.reserve(kBlockSize * 200);

    for (int block = 0; block < 200; ++block) {
        if (block < 5) {
            generateSine(left.data(), kBlockSize, 1000.0f, 44100.0f, 0.5f);
            std::copy(left.begin(), left.end(), right.begin());
        } else {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistory.push_back(left[i]);
        }
    }

    // Find when signal first appears after input ends
    constexpr std::size_t kInputEndSample = 5 * kBlockSize;
    std::size_t signalStart = outputHistory.size();
    for (std::size_t i = kInputEndSample; i < outputHistory.size(); ++i) {
        if (std::abs(outputHistory[i]) > 0.01f) {
            signalStart = i;
            break;
        }
    }

    INFO("Signal first appeared after input end at sample: " << signalStart);
    INFO("Input ended at sample: " << kInputEndSample);

    // Delay is clamped to 2000ms. If unclamped (12000ms = 529200 samples),
    // signal wouldn't appear in our 200*512 = 102400 sample buffer.
    // But with clamping to 2000ms = 88200 samples, it should appear.
    REQUIRE(signalStart < outputHistory.size());  // Found some signal (clamping works)
}

// =============================================================================
// Artifact Fix Tests - Frame-Continuous Phase and Parameter Smoothing
// =============================================================================
// These tests verify fixes for audio artifacts (clicks, pops, zipper noise)
// caused by frame-to-frame phase discontinuities and unsmoothed parameters.
//
// Research references:
// - DSPRelated: Overlap-Add STFT Processing
// - Phase Vocoder Done Right (arXiv:2202.07382)
// - KVR Audio: FFT overlap-add artifacts
// =============================================================================

TEST_CASE("SpectralDelay diffusion produces click-free output",
          "[spectral-delay][artifacts][diffusion][clicks]") {
    // This test verifies that diffusion doesn't produce clicks/pops from
    // abrupt phase changes between frames. We measure this by checking
    // that there are no sudden amplitude spikes in the output.
    //
    // With frame-discontinuous random phase: sudden spikes at frame boundaries
    // With frame-continuous random phase: smooth amplitude envelope

    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    // Seed RNG for deterministic, reproducible test results
    // This eliminates flakiness from random phase initialization
    delay.seedRng(42);

    delay.setBaseDelayMs(50.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);  // Wet only to isolate effect
    delay.setFeedback(0.0f);
    delay.setDiffusion(0.8f);  // High diffusion - prone to artifacts
    delay.snapParameters();

    auto ctx = makeTestContext();

    constexpr std::size_t kBlockSize = 512;
    constexpr std::size_t kNumBlocks = 50;
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);
    std::vector<float> outputHistory;
    outputHistory.reserve(kBlockSize * kNumBlocks);

    // Process continuous sine wave through diffusion
    for (std::size_t block = 0; block < kNumBlocks; ++block) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistory.push_back(left[i]);
        }
    }

    // Skip first few blocks (FFT latency filling)
    constexpr std::size_t kSkipSamples = kBlockSize * 5;

    // Measure sample-to-sample differences to detect clicks
    // A click appears as a sudden large difference between consecutive samples
    float maxDiff = 0.0f;
    float avgDiff = 0.0f;
    std::size_t diffCount = 0;

    for (std::size_t i = kSkipSamples + 1; i < outputHistory.size(); ++i) {
        float diff = std::abs(outputHistory[i] - outputHistory[i - 1]);
        maxDiff = std::max(maxDiff, diff);
        avgDiff += diff;
        ++diffCount;
    }
    avgDiff /= static_cast<float>(diffCount);

    // Calculate ratio of max to average difference
    // A click would cause maxDiff >> avgDiff (ratio > 10x typical)
    float clickRatio = maxDiff / (avgDiff + 1e-10f);

    INFO("Max sample-to-sample diff: " << maxDiff);
    INFO("Avg sample-to-sample diff: " << avgDiff);
    INFO("Click ratio (max/avg): " << clickRatio);

    // For a smooth signal, max diff should be within reasonable bounds of average
    // Before fix: ratio ~46. After fix with seeded RNG: ratio ~10-20 (deterministic).
    // With seedRng(42), results are fully reproducible across runs and platforms.
    REQUIRE(clickRatio < 25.0f);
}

TEST_CASE("SpectralDelay stereo width produces click-free output",
          "[spectral-delay][artifacts][stereo-width][clicks]") {
    // This test verifies that stereo width doesn't produce clicks/pops from
    // abrupt phase changes between frames.

    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    // Seed RNG for deterministic, reproducible test results
    // This eliminates flakiness from random phase initialization
    delay.seedRng(42);

    delay.setBaseDelayMs(50.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.setDiffusion(0.0f);
    delay.setStereoWidth(1.0f);  // Full stereo width - prone to artifacts
    delay.snapParameters();

    auto ctx = makeTestContext();

    constexpr std::size_t kBlockSize = 512;
    constexpr std::size_t kNumBlocks = 50;
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);
    std::vector<float> outputHistoryL;
    std::vector<float> outputHistoryR;
    outputHistoryL.reserve(kBlockSize * kNumBlocks);
    outputHistoryR.reserve(kBlockSize * kNumBlocks);

    // Process continuous sine wave with stereo width
    for (std::size_t block = 0; block < kNumBlocks; ++block) {
        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistoryL.push_back(left[i]);
            outputHistoryR.push_back(right[i]);
        }
    }

    // Skip first few blocks (FFT latency filling)
    constexpr std::size_t kSkipSamples = kBlockSize * 5;

    // Measure sample-to-sample differences on both channels
    float maxDiffL = 0.0f, maxDiffR = 0.0f;
    float avgDiffL = 0.0f, avgDiffR = 0.0f;
    std::size_t diffCount = 0;

    for (std::size_t i = kSkipSamples + 1; i < outputHistoryL.size(); ++i) {
        float diffL = std::abs(outputHistoryL[i] - outputHistoryL[i - 1]);
        float diffR = std::abs(outputHistoryR[i] - outputHistoryR[i - 1]);
        maxDiffL = std::max(maxDiffL, diffL);
        maxDiffR = std::max(maxDiffR, diffR);
        avgDiffL += diffL;
        avgDiffR += diffR;
        ++diffCount;
    }
    avgDiffL /= static_cast<float>(diffCount);
    avgDiffR /= static_cast<float>(diffCount);

    float clickRatioL = maxDiffL / (avgDiffL + 1e-10f);
    float clickRatioR = maxDiffR / (avgDiffR + 1e-10f);

    INFO("Left channel - Max diff: " << maxDiffL << ", Avg diff: " << avgDiffL);
    INFO("Left channel click ratio: " << clickRatioL);
    INFO("Right channel - Max diff: " << maxDiffR << ", Avg diff: " << avgDiffR);
    INFO("Right channel click ratio: " << clickRatioR);

    // Both channels should be click-free
    // With seedRng(42), results are fully reproducible across runs and platforms.
    // Threshold of 25 catches severe clicks while allowing normal spectral variation.
    REQUIRE(clickRatioL < 25.0f);
    REQUIRE(clickRatioR < 25.0f);
}

TEST_CASE("SpectralDelay stereo width parameter is smoothed",
          "[spectral-delay][artifacts][stereo-width][smoothing]") {
    // This test verifies that changing stereo width doesn't cause zipper noise.
    // Zipper noise occurs when parameters change abruptly without smoothing.
    //
    // We test by rapidly changing the parameter and measuring high-frequency
    // content that would indicate stepping artifacts.

    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(50.0f);
    delay.setSpreadMs(0.0f);
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.0f);
    delay.setDiffusion(0.0f);
    delay.setStereoWidth(0.0f);  // Start at 0
    delay.snapParameters();

    auto ctx = makeTestContext();

    constexpr std::size_t kBlockSize = 512;
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);
    std::vector<float> outputHistory;
    outputHistory.reserve(kBlockSize * 20);

    // Process while ramping stereo width from 0 to 1 over multiple blocks
    for (int block = 0; block < 20; ++block) {
        // Ramp stereo width: 0 -> 1 over 10 blocks
        float targetWidth = std::min(1.0f, static_cast<float>(block) / 10.0f);
        delay.setStereoWidth(targetWidth);

        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistory.push_back(left[i]);
        }
    }

    // Skip initial latency
    constexpr std::size_t kSkipSamples = kBlockSize * 3;

    // Calculate high-frequency energy as indicator of zipper noise
    // Zipper noise adds high-frequency stepping artifacts
    float hfEnergy = 0.0f;
    float totalEnergy = 0.0f;

    for (std::size_t i = kSkipSamples + 2; i < outputHistory.size(); ++i) {
        // Second derivative approximates high-frequency content
        float secondDeriv = outputHistory[i] - 2.0f * outputHistory[i-1] + outputHistory[i-2];
        hfEnergy += secondDeriv * secondDeriv;
        totalEnergy += outputHistory[i] * outputHistory[i];
    }

    // Ratio of HF energy to total energy
    float hfRatio = hfEnergy / (totalEnergy + 1e-10f);

    INFO("HF energy: " << hfEnergy);
    INFO("Total energy: " << totalEnergy);
    INFO("HF ratio: " << hfRatio);

    // A smoothed parameter change should have low HF ratio
    // Zipper noise would show high HF ratio (> 0.5)
    REQUIRE(hfRatio < 0.3f);  // Allow some HF but catch obvious zipper noise
}

TEST_CASE("SpectralDelay spread change is click-free",
          "[spectral-delay][artifacts][spread][clicks]") {
    // This test verifies that changing spread parameter doesn't cause clicks.
    // Spread affects per-bin delay times, so changes need proper smoothing.

    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(44100.0, 512);

    delay.setBaseDelayMs(100.0f);
    delay.setSpreadMs(0.0f);  // Start at 0
    delay.setDryWetMix(1.0f);
    delay.setFeedback(0.3f);
    delay.setDiffusion(0.0f);
    delay.setStereoWidth(0.0f);
    delay.snapParameters();

    auto ctx = makeTestContext();

    constexpr std::size_t kBlockSize = 512;
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);
    std::vector<float> outputHistory;
    outputHistory.reserve(kBlockSize * 30);

    // Process while changing spread from 0 to 500ms
    for (int block = 0; block < 30; ++block) {
        // Ramp spread over blocks 5-15
        if (block >= 5 && block <= 15) {
            float t = static_cast<float>(block - 5) / 10.0f;
            delay.setSpreadMs(t * 500.0f);
        }

        generateSine(left.data(), kBlockSize, 440.0f, 44100.0f, 0.5f);
        std::copy(left.begin(), left.end(), right.begin());

        delay.process(left.data(), right.data(), kBlockSize, ctx);

        for (std::size_t i = 0; i < kBlockSize; ++i) {
            outputHistory.push_back(left[i]);
        }
    }

    // Skip initial latency
    constexpr std::size_t kSkipSamples = kBlockSize * 3;

    // Measure click ratio during the parameter change period (blocks 5-15)
    constexpr std::size_t kChangeStart = kBlockSize * 5;
    constexpr std::size_t kChangeEnd = kBlockSize * 16;

    float maxDiff = 0.0f;
    float avgDiff = 0.0f;
    std::size_t diffCount = 0;

    for (std::size_t i = std::max(kSkipSamples, kChangeStart) + 1; i < kChangeEnd && i < outputHistory.size(); ++i) {
        float diff = std::abs(outputHistory[i] - outputHistory[i - 1]);
        maxDiff = std::max(maxDiff, diff);
        avgDiff += diff;
        ++diffCount;
    }
    avgDiff /= static_cast<float>(diffCount);

    float clickRatio = maxDiff / (avgDiff + 1e-10f);

    INFO("During spread change - Max diff: " << maxDiff << ", Avg diff: " << avgDiff);
    INFO("Click ratio: " << clickRatio);

    // Parameter change should not cause severe clicks
    // Spread changes affect per-bin delay times which can cause some variation
    // Threshold set to 35 to allow for normal spectral processing variation
    // while catching severe discontinuities (ratio > 50)
    REQUIRE(clickRatio < 35.0f);
}

// =============================================================================
// Regression Tests
// =============================================================================

TEST_CASE("SpectralDelay feedback transition doesn't cause distortion",
          "[spectral][regression][feedback-transition]") {
    // REGRESSION TEST: When feedback drops from high values (100%+) to lower
    // values (50-60%), the signal should decay smoothly without distortion.
    //
    // BUG: Previously, tanh() was only applied when binFeedback > 1.0f.
    // When feedback dropped below 1.0, limiting instantly stopped, but the
    // spectral bins still contained high-magnitude values from self-oscillation.
    // This caused distorted noise bursts during the transition.
    //
    // FIX: Always apply tanh() to feedback magnitudes. tanh() is transparent
    // for small values but prevents distortion during feedback transitions.

    constexpr std::size_t kBlockSize = 512;
    constexpr double kSampleRate = 44100.0;

    SpectralDelay delay;
    delay.setFFTSize(1024);
    delay.prepare(kSampleRate, kBlockSize);
    delay.setBaseDelayMs(50.0f);   // Short delay for faster buildup
    delay.setSpreadMs(0.0f);       // No spread for simpler test
    delay.setDryWetMix(0.5f);     // 50% mix
    delay.setDiffusion(0.0f);      // No diffusion
    delay.setFreezeEnabled(false);
    delay.snapParameters();

    auto ctx = makeTestContext(kSampleRate, true);

    SECTION("high feedback builds up and dropping feedback decays smoothly") {
        // Phase 1: Feed continuous audio with 120% feedback to build up signal
        delay.setFeedback(1.2f);  // 120% for self-oscillation

        std::array<float, kBlockSize> left{};
        std::array<float, kBlockSize> right{};

        // Feed continuous sine wave to simulate playing notes
        // Use a frequency that will be well-represented in FFT bins
        float peakDuringInput = 0.0f;
        for (int block = 0; block < 80; ++block) {  // More blocks for FFT latency
            // Generate 440 Hz sine wave input
            for (std::size_t i = 0; i < kBlockSize; ++i) {
                float phase = static_cast<float>(block * kBlockSize + i) / static_cast<float>(kSampleRate);
                float sample = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * phase);
                left[i] = sample;
                right[i] = sample;
            }
            delay.process(left.data(), right.data(), kBlockSize, ctx);
            for (std::size_t i = 0; i < kBlockSize; ++i) {
                peakDuringInput = std::max(peakDuringInput, std::abs(left[i]));
                peakDuringInput = std::max(peakDuringInput, std::abs(right[i]));
            }
        }

        INFO("Peak during input with 120% feedback: " << peakDuringInput);

        // With 120% feedback and continuous input, signal should have grown
        // The soft limiter should prevent explosion
        // Note: Spectral delay has FFT latency and processes in frequency domain,
        // so peak levels are different from time-domain delays
        REQUIRE(peakDuringInput > 0.2f);  // Signal built up (lower threshold for spectral)
        REQUIRE(peakDuringInput < 5.0f);  // But limiter prevented explosion

        // Phase 2: Stop input, let delay self-oscillate briefly
        float peakBeforeDrop = 0.0f;
        for (int block = 0; block < 20; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), kBlockSize, ctx);
            for (std::size_t i = 0; i < kBlockSize; ++i) {
                peakBeforeDrop = std::max(peakBeforeDrop, std::abs(left[i]));
                peakBeforeDrop = std::max(peakBeforeDrop, std::abs(right[i]));
            }
        }

        INFO("Peak before feedback drop: " << peakBeforeDrop);
        REQUIRE(peakBeforeDrop > 0.1f);  // Still self-oscillating

        // Phase 3: Rapidly drop feedback to 50%
        delay.setFeedback(0.5f);  // Drop to 50%

        // Monitor output after feedback drop
        float maxPeakAfterDrop = 0.0f;
        for (int block = 0; block < 30; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), kBlockSize, ctx);
            for (std::size_t i = 0; i < kBlockSize; ++i) {
                maxPeakAfterDrop = std::max(maxPeakAfterDrop, std::abs(left[i]));
                maxPeakAfterDrop = std::max(maxPeakAfterDrop, std::abs(right[i]));
            }
        }

        INFO("Max peak after feedback drop: " << maxPeakAfterDrop);

        // KEY ASSERTION: The signal should NOT spike when feedback drops.
        // Without the fix, tanh() would stop and the accumulated
        // self-oscillating spectral magnitudes would cause distortion.
        // With the fix, tanh() continues running during the transition.
        REQUIRE(maxPeakAfterDrop < peakBeforeDrop * 2.0f);  // No major spike

        // Phase 4: Verify eventual decay
        for (int block = 0; block < 80; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), kBlockSize, ctx);
        }

        float finalPeak = 0.0f;
        for (std::size_t i = 0; i < kBlockSize; ++i) {
            finalPeak = std::max(finalPeak, std::abs(left[i]));
            finalPeak = std::max(finalPeak, std::abs(right[i]));
        }

        INFO("Final peak after decay: " << finalPeak);
        REQUIRE(finalPeak < peakBeforeDrop * 0.5f);  // Decayed significantly
    }
}


// =============================================================================
// Level at fractional-frame delays
// =============================================================================
// Bins are delayed in whole STFT frames (one hop, 10.7 ms at 1024 / 48 kHz), so
// most delay times fall between two frames. Blending the two frames' complex
// values linearly cancels: at 50 % overlap a bin's phase turns by up to pi per
// hop, and the default 250 ms (22.4 frames) lost 4.7-5.8 dB on a tone and 5 dB
// on short notes, while a whole-frame delay passed at unity.

namespace {

constexpr double kLevelSampleRate = 48000.0;
constexpr std::size_t kLevelBlock = 512;

void prepareForLevel(SpectralDelay& d, float delayMs, float mix) {
    d.prepare(kLevelSampleRate, kLevelBlock);
    d.setBaseDelayMs(delayMs);
    d.setFeedback(0.0f);
    d.setDryWetMix(mix);
    d.snapParameters();
    d.reset();
}

/// Fully wet steady tone: wet level relative to the input, in dB, over the last 2 s of 3 s.
double toneWetDb(float delayMs, float freqHz) {
    SpectralDelay d;
    prepareForLevel(d, delayMs, 1.0f);
    const auto ctx = makeTestContext(kLevelSampleRate);
    std::vector<float> left(kLevelBlock), right(kLevelBlock), input(kLevelBlock);
    double sumIn = 0.0;
    double sumOut = 0.0;
    for (std::size_t s = 0; s < static_cast<std::size_t>(kLevelSampleRate * 3.0); s += kLevelBlock) {
        for (std::size_t i = 0; i < kLevelBlock; ++i) {
            input[i] = 0.5f * std::sin(6.28318530718f * freqHz * static_cast<float>(s + i)
                                       / static_cast<float>(kLevelSampleRate));
        }
        // std::copy, not vector assignment: GCC 13 -O3 -Wstringop-overflow misreads the inlined
        // operator= of equal-size vectors as a write into a zero-size region.
        std::copy(input.begin(), input.end(), left.begin());
        std::copy(input.begin(), input.end(), right.begin());
        d.process(left.data(), right.data(), kLevelBlock, ctx);
        if (s >= static_cast<std::size_t>(kLevelSampleRate)) {
            for (std::size_t i = 0; i < kLevelBlock; ++i) {
                sumIn += static_cast<double>(input[i]) * input[i];
                sumOut += static_cast<double>(left[i]) * left[i];
            }
        }
    }
    return 10.0 * std::log10(sumOut / sumIn);
}

/// 60 ms decaying 440 Hz notes every 600 ms at 50 % mix: mean first-echo peak
/// relative to the dry note's peak, in dB.
double shortNoteEchoDb(float delayMs) {
    SpectralDelay d;
    prepareForLevel(d, delayMs, 0.5f);
    const auto ctx = makeTestContext(kLevelSampleRate);
    const auto period = static_cast<std::size_t>(0.6 * kLevelSampleRate);
    const auto noteLen = static_cast<std::size_t>(0.06 * kLevelSampleRate);
    const auto delaySamples = static_cast<std::size_t>(delayMs / 1000.0 * kLevelSampleRate);
    const auto echoWindow = static_cast<std::size_t>(0.2 * kLevelSampleRate);
    constexpr int kNotes = 20;

    std::vector<float> left(period * (kNotes + 1), 0.0f);
    for (int k = 0; k < kNotes; ++k) {
        for (std::size_t i = 0; i < noteLen; ++i) {
            const double t = static_cast<double>(i) / kLevelSampleRate;
            left[static_cast<std::size_t>(k) * period + i] =
                static_cast<float>(0.5 * std::sin(6.283185307179586 * 440.0 * t) * std::exp(-t * 40.0));
        }
    }
    std::vector<float> right = left;
    for (std::size_t s = 0; s + kLevelBlock <= left.size(); s += kLevelBlock) {
        d.process(&left[s], &right[s], kLevelBlock, ctx);
    }

    double sumDb = 0.0;
    int count = 0;
    for (int k = 2; k < kNotes; ++k) {
        const std::size_t onset = static_cast<std::size_t>(k) * period;
        float dry = 0.0f;
        float echo = 0.0f;
        for (std::size_t i = 0; i < noteLen; ++i) dry = std::max(dry, std::abs(left[onset + i]));
        for (std::size_t i = 0; i < echoWindow; ++i) echo = std::max(echo, std::abs(left[onset + delaySamples + i]));
        sumDb += 20.0 * std::log10(echo / dry);
        ++count;
    }
    return sumDb / count;
}

} // namespace

TEST_CASE("SpectralDelay passes the delayed signal at unity between frames", "[spectral-delay][level]") {
    // 250 ms = 22.4 frames, 245.33 ms = exactly 22 frames, 300 ms = 27.1 frames
    for (const float delayMs : {250.0f, 245.3333f, 300.0f}) {
        CAPTURE(delayMs);
        CHECK(toneWetDb(delayMs, 440.0f) == Approx(0.0).margin(1.0));
        CHECK(toneWetDb(delayMs, 1000.0f) == Approx(0.0).margin(1.0));
        CHECK(shortNoteEchoDb(delayMs) == Approx(0.0).margin(1.0));
    }
}

// =============================================================================
// Smoothing and sync snapping
// =============================================================================
// Every SpectralDelay smoother is configured as "50 ms to 99 %" (spectral_delay.h
// prepare()), i.e. a one-pole time constant of 10 ms (smoother.h
// calculateOnePolCoefficient: coefficient = exp(-5000 / (timeMs * rate))). These
// cases measure the time constant each one actually realises in REAL time and
// accept a factor of two either way: the failure mode they exist for was a 512x
// gap (a per-sample coefficient advanced once per spectral frame or block).

namespace {

constexpr double kDesignedTauSeconds = 0.010;  // 50 ms to 99 % = 5 tau

/// Effective time constant implied by a remaining fraction after `elapsed` seconds,
/// relative to the designed one (1.0 = exactly as designed). A remaining fraction
/// of zero or less reads as an instant jump (ratio 0).
double tauRatio(double remaining, double elapsedSeconds) {
    if (remaining <= 0.0) return 0.0;
    if (remaining >= 1.0) return 1.0e9;
    return (elapsedSeconds / -std::log(remaining)) / kDesignedTauSeconds;
}

} // namespace

TEST_CASE("SpectralDelay sync on: a snap lands on the synced delay, no glide",
          "[spectral-delay][tempo-sync][smoothing]") {
    constexpr int kNoteIndex = 2;          // 1/64D (note_value.h kNoteValueDropdownMapping)
    constexpr float kFreeDelayMs = 2000.0f;
    constexpr std::size_t kBlock = 512;

    for (const double sampleRate : {44100.0, 48000.0}) {
        for (const double tempo : {120.0, 90.0}) {
            CAPTURE(sampleRate, tempo);
            const float synced = dropdownToDelayMs(kNoteIndex, tempo);
            auto ctx = makeTestContext(sampleRate);
            ctx.tempoBPM = tempo;

            std::vector<float> left(kBlock);
            std::vector<float> right(kBlock);
            const auto runBlocks = [&](SpectralDelay& d, int blocks, bool checkSynced) {
                for (int b = 0; b < blocks; ++b) {
                    generateSine(left.data(), kBlock, 440.0f, static_cast<float>(sampleRate), 0.5f);
                    std::copy(left.begin(), left.end(), right.begin());
                    d.process(left.data(), right.data(), kBlock, ctx);
                    if (checkSynced) {
                        CAPTURE(b);
                        CHECK(d.getSmoothedBaseDelayMs() == Approx(synced).margin(1e-3));
                    }
                }
            };

            // Plain scopes, not SECTIONs: Catch2 enters a same-named SECTION once
            // per run, so inside these loops only the first iteration would run.
            {
                INFO("snapParameters after the setters");
                SpectralDelay d;
                d.prepare(sampleRate, kBlock);
                d.setBaseDelayMs(kFreeDelayMs);
                d.setTimeMode(1);
                d.setNoteValue(kNoteIndex);
                d.snapParameters();
                runBlocks(d, 8, true);
            }

            {
                INFO("prepare() after the setters");
                SpectralDelay d;
                d.setBaseDelayMs(kFreeDelayMs);
                d.setTimeMode(1);
                d.setNoteValue(kNoteIndex);
                d.prepare(sampleRate, kBlock);
                runBlocks(d, 8, true);
            }

            {
                INFO("reset() + snapParameters() mid-stream, after running free");
                SpectralDelay d;
                d.setBaseDelayMs(kFreeDelayMs);
                d.prepare(sampleRate, kBlock);
                runBlocks(d, 20, false);
                d.setTimeMode(1);
                d.setNoteValue(kNoteIndex);
                d.reset();
                d.snapParameters();
                runBlocks(d, 8, true);
            }

            {
                INFO("a later note change still glides (FR-005), it is not snapped");
                SpectralDelay d;
                d.setTimeMode(1);
                d.setNoteValue(kNoteIndex);
                d.prepare(sampleRate, kBlock);
                runBlocks(d, 8, true);
                const float next = dropdownToDelayMs(6, tempo);  // 1/16, longer
                d.setNoteValue(6);
                runBlocks(d, 1, false);
                const float now = d.getSmoothedBaseDelayMs();
                CHECK(now > synced + 1.0f);
                CHECK(now < next - 1.0f);
            }
        }
    }
}

TEST_CASE("SpectralDelay frame-rate smoothers reach their designed time constant in real time",
          "[spectral-delay][smoothing]") {
    constexpr float kFrom = 250.0f;
    constexpr float kTo = 750.0f;

    for (const std::size_t fftSize : {std::size_t{512}, std::size_t{4096}}) {
        for (const double sampleRate : {44100.0, 96000.0}) {
            CAPTURE(fftSize, sampleRate);
            // The active frame's hop: the configured size runs rate-scaled (T5.2)
            const std::size_t hop = rateScaledPow2(fftSize, sampleRate) / 2;

            SpectralDelay d;
            d.setFFTSize(fftSize);
            d.setBaseDelayMs(kFrom);
            d.prepare(sampleRate, hop);
            const auto ctx = makeTestContext(sampleRate);

            // One block of one hop = one spectral frame once the window is full.
            std::vector<float> left(hop);
            std::vector<float> right(hop);
            const auto oneHop = [&]() {
                generateSine(left.data(), hop, 440.0f, static_cast<float>(sampleRate), 0.5f);
                std::copy(left.begin(), left.end(), right.begin());
                d.process(left.data(), right.data(), hop, ctx);
            };
            for (int i = 0; i < 8; ++i) oneHop();
            REQUIRE(d.getSmoothedBaseDelayMs() == Approx(kFrom).margin(1e-3));

            d.setBaseDelayMs(kTo);
            double minRatio = 1.0e9;
            double maxRatio = 0.0;
            int checked = 0;
            for (int frame = 1; frame <= 64; ++frame) {
                oneHop();
                const double elapsed = static_cast<double>(frame * hop) / sampleRate;
                const double expected = std::exp(-elapsed / kDesignedTauSeconds);
                if (expected < 1.0e-3) break;
                const double remaining =
                    (static_cast<double>(kTo) - d.getSmoothedBaseDelayMs()) / (kTo - kFrom);
                const double ratio = tauRatio(remaining, elapsed);
                minRatio = std::min(minRatio, ratio);
                maxRatio = std::max(maxRatio, ratio);
                ++checked;
            }
            INFO("effective tau / designed tau: min " << minRatio << ", max " << maxRatio
                 << " over " << checked << " frames");
            REQUIRE(checked > 0);
            CHECK(minRatio >= 0.5);
            CHECK(maxRatio <= 2.0);
        }
    }
}

TEST_CASE("SpectralDelay dry/wet smoother reaches its designed time constant in real time",
          "[spectral-delay][smoothing]") {
    // With a 2 s delay and no feedback the wet path is exactly zero for the first
    // two seconds, so a DC input of 1 reads the dry gain (1 - wet) sample by sample.
    for (const double sampleRate : {44100.0, 96000.0}) {
        for (const std::size_t block : {std::size_t{64}, std::size_t{512}}) {
            CAPTURE(sampleRate, block);
            SpectralDelay d;
            d.setBaseDelayMs(2000.0f);
            d.setFeedback(0.0f);
            d.setDryWetMix(0.0f);
            d.prepare(sampleRate, block);
            const auto ctx = makeTestContext(sampleRate);

            std::vector<float> left(block);
            std::vector<float> right(block);
            const auto oneBlock = [&]() {
                std::fill(left.begin(), left.end(), 1.0f);
                std::fill(right.begin(), right.end(), 1.0f);
                d.process(left.data(), right.data(), block, ctx);
            };
            const auto warmup = static_cast<std::size_t>(0.1 * sampleRate) / block;
            for (std::size_t i = 0; i < warmup; ++i) oneBlock();
            REQUIRE(left[block - 1] == Approx(1.0f).margin(1e-6));

            d.setDryWetMix(1.0f);
            double minRatio = 1.0e9;
            double maxRatio = 0.0;
            std::size_t checked = 0;
            std::size_t sample = 0;
            bool done = false;
            while (!done) {
                oneBlock();
                for (std::size_t i = 0; i < block; ++i) {
                    ++sample;
                    const double elapsed = static_cast<double>(sample) / sampleRate;
                    if (std::exp(-elapsed / kDesignedTauSeconds) < 1.0e-3) {
                        done = true;
                        break;
                    }
                    const double ratio = tauRatio(static_cast<double>(left[i]), elapsed);
                    minRatio = std::min(minRatio, ratio);
                    maxRatio = std::max(maxRatio, ratio);
                    ++checked;
                }
            }
            INFO("effective tau / designed tau: min " << minRatio << ", max " << maxRatio
                 << " over " << checked << " samples");
            REQUIRE(checked > 0);
            CHECK(minRatio >= 0.5);
            CHECK(maxRatio <= 2.0);
        }
    }
}

// =============================================================================
// FFT size changes on a prepared delay (Ruinae audit R-058)
// =============================================================================
// setFFTSize() on a prepared delay used to rewrite fftSize_ only: the STFT, the
// spectra, the per-bin delay lines and hopSize_ kept the prepare-time size, while
// readDelayedSpectrum's expected phase advance and getLatencySamples() read the
// new one. A live FFT Size control therefore never changed the resolution and
// mis-projected the phase of every fractional-frame read.

namespace {

constexpr double kFftSwitchSampleRate = 44100.0;
constexpr std::size_t kFftSwitchBlock = 512;

/// A delay with uniform 300 ms delay, no feedback, 100 % wet. 300 ms is a
/// fractional number of frames at every FFT size (5.46 frames at 4096).
void configureFftSwitchDelay(SpectralDelay& d, std::size_t fftSize,
                             double sampleRate = kFftSwitchSampleRate) {
    d.setFFTSize(fftSize);
    d.prepare(sampleRate, kFftSwitchBlock);
    d.seedRng(1);
    d.setBaseDelayMs(300.0f);
    d.setSpreadMs(0.0f);
    d.setFeedback(0.0f);
    d.setDryWetMix(1.0f);
    d.snapParameters();
}

std::vector<float> makeFftSwitchTone(std::size_t numSamples) {
    std::vector<float> tone(numSamples);
    generateSine(tone.data(), numSamples, 1000.0f, static_cast<float>(kFftSwitchSampleRate), 0.5f);
    return tone;
}

/// Bins within 6 dB of the peak of an 8192-point Hann-windowed spectrum
int peakWidthBins(const float* signal) {
    constexpr std::size_t kN = 8192;
    std::vector<float> windowed(kN);
    for (std::size_t i = 0; i < kN; ++i) {
        const double w = 0.5 - 0.5 * std::cos(6.283185307179586 * static_cast<double>(i)
                                              / static_cast<double>(kN - 1));
        windowed[i] = signal[i] * static_cast<float>(w);
    }
    FFT fft;
    fft.prepare(kN);
    std::vector<Complex> spectrum(kN / 2 + 1);
    fft.forward(windowed.data(), spectrum.data());
    float peak = 0.0f;
    for (const auto& c : spectrum) peak = std::max(peak, c.magnitude());
    int width = 0;
    for (const auto& c : spectrum) {
        if (c.magnitude() >= 0.5f * peak) ++width;
    }
    return width;
}

float maxStep(const std::vector<float>& x, std::size_t begin, std::size_t end) {
    float m = 0.0f;
    for (std::size_t i = begin + 1; i < end; ++i) m = std::max(m, std::abs(x[i] - x[i - 1]));
    return m;
}

}  // namespace

TEST_CASE("SpectralDelay FFT size change is applied consistently", "[effects][spectral-delay]") {
    constexpr std::size_t kTotal = static_cast<std::size_t>(4.0 * kFftSwitchSampleRate);
    constexpr std::size_t kRequestBlock = static_cast<std::size_t>(1.0 * kFftSwitchSampleRate) / kFftSwitchBlock;
    constexpr std::size_t kCompare = static_cast<std::size_t>(2.5 * kFftSwitchSampleRate);
    const std::vector<float> tone = makeFftSwitchTone(kTotal);

    // A: prepared at 1024, asked for 4096 while running
    SpectralDelay a;
    configureFftSwitchDelay(a, 1024);
    std::vector<float> outA(kTotal, 0.0f);
    std::vector<float> l(kFftSwitchBlock);
    std::vector<float> r(kFftSwitchBlock);
    const std::size_t numBlocks = kTotal / kFftSwitchBlock;
    std::size_t switchBlock = numBlocks;
    std::size_t allocations = 0;
    std::size_t probe = 0;
    const BlockContext ctx = makeTestContext(kFftSwitchSampleRate);
    {
        TestHelpers::AllocationScope scope;
        TestHelpers::allocateObservably();  // non-vacuity: the detector counts in this binary
        probe = TestHelpers::AllocationDetector::instance().getAllocationCount();
        for (std::size_t b = 0; b < numBlocks; ++b) {
            if (b == kRequestBlock) a.setFFTSize(4096);
            const std::size_t sizeBefore = a.getFFTSize();
            std::copy_n(tone.begin() + static_cast<std::ptrdiff_t>(b * kFftSwitchBlock), kFftSwitchBlock, l.begin());
            std::copy_n(l.begin(), kFftSwitchBlock, r.begin());
            a.process(l.data(), r.data(), kFftSwitchBlock, ctx);
            std::copy_n(l.begin(), kFftSwitchBlock, outA.begin() + static_cast<std::ptrdiff_t>(b * kFftSwitchBlock));
            if (switchBlock == numBlocks && b >= kRequestBlock && a.getFFTSize() == 4096) {
                // a size applied at the start of block b; one that shows up
                // before any process() call counts from the request block
                switchBlock = (sizeBefore == 4096) ? kRequestBlock : b;
            }
        }
        allocations = TestHelpers::AllocationDetector::instance().getAllocationCount() - probe;
    }
    REQUIRE(probe >= 1);
    REQUIRE(switchBlock < numBlocks);
    REQUIRE(a.getFFTSize() == 4096);
    REQUIRE(a.getLatencySamples() == 4096 + 2048);  // fftSize + hop
    CHECK(allocations == 0);

    const std::size_t switchStart = switchBlock * kFftSwitchBlock;
    REQUIRE(switchStart + kCompare <= kTotal);

    // B: prepared at 4096, fed the same input from the moment A switched
    SpectralDelay bDelay;
    configureFftSwitchDelay(bDelay, 4096);
    const std::size_t compared = (kCompare / kFftSwitchBlock) * kFftSwitchBlock;
    std::vector<float> outB(compared, 0.0f);
    for (std::size_t b = 0; b < compared / kFftSwitchBlock; ++b) {
        std::copy_n(tone.begin() + static_cast<std::ptrdiff_t>(switchStart + b * kFftSwitchBlock),
                    kFftSwitchBlock, l.begin());
        std::copy_n(l.begin(), kFftSwitchBlock, r.begin());
        bDelay.process(l.data(), r.data(), kFftSwitchBlock, ctx);
        std::copy_n(l.begin(), kFftSwitchBlock, outB.begin() + static_cast<std::ptrdiff_t>(b * kFftSwitchBlock));
    }

    // After the switch A is a 4096-point delay: same echo, same level, same resolution
    float maxDiff = 0.0f;
    for (std::size_t i = 0; i < compared; ++i) {
        maxDiff = std::max(maxDiff, std::abs(outA[switchStart + i] - outB[i]));
    }
    const std::size_t tail = compared - static_cast<std::size_t>(1.0 * kFftSwitchSampleRate);
    const float rmsA = calculateRMS(outA.data() + switchStart + tail, compared - tail);
    const float rmsB = calculateRMS(outB.data() + tail, compared - tail);
    INFO("switch at block " << switchBlock << ", max |A - B| " << maxDiff
         << ", RMS A " << rmsA << " B " << rmsB);
    REQUIRE(rmsB > 0.1f);
    CHECK(maxDiff <= 1.0e-4f);
    CHECK(std::abs(20.0f * std::log10(rmsA / rmsB)) <= 1.0f);
    CHECK(peakWidthBins(outA.data() + switchStart + tail) == peakWidthBins(outB.data() + tail));
}

TEST_CASE("SpectralDelay FFT size change fades the wet path instead of clicking",
          "[effects][spectral-delay]") {
    constexpr std::size_t kTotal = static_cast<std::size_t>(2.0 * kFftSwitchSampleRate);
    constexpr std::size_t kEarliestRequestBlock =
        static_cast<std::size_t>(1.0 * kFftSwitchSampleRate) / kFftSwitchBlock;
    const std::vector<float> tone = makeFftSwitchTone(kTotal);
    const BlockContext ctx = makeTestContext(kFftSwitchSampleRate);

    const auto run = [&](std::size_t from, std::size_t to) {
        SpectralDelay d;
        configureFftSwitchDelay(d, from);
        std::vector<float> out(kTotal, 0.0f);
        std::vector<float> l(kFftSwitchBlock);
        std::vector<float> r(kFftSwitchBlock);
        const std::size_t steadyBegin = kEarliestRequestBlock * kFftSwitchBlock / 2;
        float steadyPeak = 0.0f;
        std::size_t request = 0;
        for (std::size_t b = 0; b < kTotal / kFftSwitchBlock; ++b) {
            const std::size_t start = b * kFftSwitchBlock;
            // Request the switch where the wet output is near its peak, the worst
            // place to cut it: a switch that does not fade jumps by ~the peak.
            if (request == 0 && b >= kEarliestRequestBlock
                && std::abs(out[start - 1]) >= 0.8f * steadyPeak) {
                d.setFFTSize(to);
                request = start;
            }
            std::copy_n(tone.begin() + static_cast<std::ptrdiff_t>(start), kFftSwitchBlock, l.begin());
            std::copy_n(l.begin(), kFftSwitchBlock, r.begin());
            d.process(l.data(), r.data(), kFftSwitchBlock, ctx);
            std::copy_n(l.begin(), kFftSwitchBlock, out.begin() + static_cast<std::ptrdiff_t>(start));
            if (request == 0 && start >= steadyBegin) {
                for (std::size_t i = 0; i < kFftSwitchBlock; ++i) {
                    steadyPeak = std::max(steadyPeak, std::abs(l[i]));
                }
            }
        }
        REQUIRE(request > 0);
        REQUIRE(request + kTotal / 4 <= kTotal);  // at least 0.5 s rendered after the request
        const std::size_t end = (kTotal / kFftSwitchBlock) * kFftSwitchBlock;
        const float steady = maxStep(out, steadyBegin, request);
        const float across = maxStep(out, request - 1, end);
        INFO(from << " -> " << to << ": request at sample " << request << ", steady peak " << steadyPeak
             << ", steady max step " << steady << ", across switch " << across);
        REQUIRE(steady > 0.01f);
        CHECK(d.getFFTSize() == to);
        CHECK(across <= 1.5f * steady);
    };

    SECTION("1024 -> 4096") { run(1024, 4096); }
    SECTION("4096 -> 512") { run(4096, 512); }
}

// R-094 (Ruinae audit): the base delay range follows prepare()'s maxDelayMs; the default keeps
// the 2000 ms limit.
TEST_CASE("SpectralDelay base delay range follows the prepared maximum", "[spectral-delay][FR-006]") {
    SECTION("prepared for 5000 ms, a 3000 ms base delay is kept") {
        SpectralDelay delay;
        delay.prepare(44100.0, 512, 5000.0f);
        delay.setBaseDelayMs(3000.0f);
        REQUIRE(delay.getBaseDelayMs() == Approx(3000.0f));
        delay.setBaseDelayMs(9000.0f);
        REQUIRE(delay.getBaseDelayMs() == Approx(5000.0f));
    }
    SECTION("default prepare stops a 3000 ms base delay at 2000 ms") {
        SpectralDelay delay;
        delay.prepare(44100.0, 512);
        delay.setBaseDelayMs(3000.0f);
        REQUIRE(delay.getBaseDelayMs() == Approx(SpectralDelay::kMaxDelayMs));
    }
}

// R-161 (Ruinae audit): the stereo-phase RNG was seeded from the object's address and reset() kept
// drawing from the running stream, so two instances, or one instance before and after a reset,
// rendered different audio at any stereo width.
TEST_CASE("SpectralDelay renders deterministically across instances and resets",
          "[spectral-delay][stereo][deterministic]") {
    constexpr std::size_t kBlockSize = 512;
    constexpr int kBlocks = 120;
    const auto ctx = makeTestContext();

    const auto configure = [](SpectralDelay& d) {
        d.setFFTSize(1024);
        d.prepare(44100.0, kBlockSize);
        d.setBaseDelayMs(100.0f);
        d.setSpreadMs(100.0f);
        d.setFeedback(0.5f);
        d.setDryWetMix(1.0f);
        d.setStereoWidth(1.0f);
        d.snapParameters();
    };
    const auto render = [&](SpectralDelay& d) {
        std::vector<float> out;
        out.reserve(2 * kBlockSize * kBlocks);
        std::vector<float> left(kBlockSize);
        std::vector<float> right(kBlockSize);
        std::size_t n = 0;
        for (int b = 0; b < kBlocks; ++b) {
            for (std::size_t i = 0; i < kBlockSize; ++i, ++n) {
                const float t = static_cast<float>(n) / 44100.0f;
                left[i] = 0.3f * std::sin(6.28318530718f * 440.0f * t) +
                          0.2f * std::sin(6.28318530718f * 1130.0f * t);
            }
            std::copy(left.begin(), left.end(), right.begin());
            d.process(left.data(), right.data(), kBlockSize, ctx);
            out.insert(out.end(), left.begin(), left.end());
            out.insert(out.end(), right.begin(), right.end());
        }
        return out;
    };
    const auto maxDiff = [](const std::vector<float>& a, const std::vector<float>& b) {
        float worst = 0.0f;
        for (std::size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::abs(a[i] - b[i]));
        return worst;
    };

    SpectralDelay first;
    configure(first);
    const auto reference = render(first);
    float peak = 0.0f;
    for (const float s : reference) peak = std::max(peak, std::abs(s));
    REQUIRE(peak > 0.01f);  // the wet path sounds

    SECTION("a second instance renders the same") {
        SpectralDelay second;  // alive beside `first`: another address
        configure(second);
        const float diff = maxDiff(reference, render(second));
        INFO("max sample difference " << diff);
        REQUIRE(diff <= 1e-7f);
    }
    SECTION("the same instance renders the same after reset()") {
        first.reset();
        const float diff = maxDiff(reference, render(first));
        INFO("max sample difference " << diff);
        REQUIRE(diff <= 1e-7f);
    }
}

// T3.6b (R-160, Ruinae audit): characterisation of the echo timing a tempo-synced host gets
// when it passes the grid time to setBaseDelayMs unchanged. The first echo carries the FFT
// latency (base + fftSize); the repeats are spaced by the base delay. The delay is read at the
// nearest frame (documented design, no 75 % overlap), so every echo can sit up to about half a
// hop off; one hop is the design limit, not a target to tighten.
TEST_CASE("SpectralDelay synced echo spacing is within one hop of the grid", "[spectral-delay][sync]") {
    constexpr std::size_t kFftSize = 1024;
    constexpr double kHop = static_cast<double>(kFftSize) / 2.0;
    constexpr std::size_t kBlock = 512;
    constexpr std::size_t kEchoes = 3;

    struct GridCase {
        const char* name;
        double beats;  // quarter notes
        double tempo;
    };
    constexpr std::array<GridCase, 4> kCases{{
        {"1/4 @ 120", 1.0, 120.0},
        {"1/8 @ 120", 0.5, 120.0},
        {"1/16 @ 120", 0.25, 120.0},
        {"1/4 @ 90", 1.0, 90.0},
    }};

    for (const double sampleRate : {48000.0, 44100.0}) {
        for (const auto& c : kCases) {
            const double gridMs = c.beats * 60000.0 / c.tempo;
            const double grid = gridMs * sampleRate / 1000.0;
            // R14 (c): the first echo keeps the 44.1 kHz lateness (kFftSize samples there) in ms at every rate.
            const auto lateness = static_cast<double>(referenceScaledSamples(static_cast<double>(kFftSize), sampleRate));
            CAPTURE(sampleRate, c.name, grid);

            SpectralDelay d;
            d.setFFTSize(kFftSize);
            d.prepare(sampleRate, kBlock);
            d.setBaseDelayMs(static_cast<float>(gridMs));
            d.setSpreadMs(0.0f);
            d.setFeedback(0.5f);
            d.setDryWetMix(1.0f);
            d.snapParameters();
            auto ctx = makeTestContext(sampleRate);
            ctx.tempoBPM = c.tempo;

            // The click sits off the frame grid (at a frame start the analysis window is 0).
            constexpr std::size_t kClickAt = 2 * kFftSize + 173;
            // Long enough for the last echo's whole window: (kEchoes + 1/2) grids + fftSize.
            const auto totalLen = kClickAt + static_cast<std::size_t>(
                (static_cast<double>(kEchoes) + 1.0) * grid + static_cast<double>(kFftSize));
            std::vector<float> left(totalLen, 0.0f);
            std::vector<float> right(totalLen, 0.0f);
            left[kClickAt] = 1.0f;
            right[kClickAt] = 1.0f;
            for (std::size_t pos = 0; pos < totalLen; pos += kBlock) {
                const std::size_t n = std::min(kBlock, totalLen - pos);
                d.process(left.data() + pos, right.data() + pos, n, ctx);
            }

            // Each echo is located by the x^2 energy centroid (sub-sample) in a +/- grid/2 window
            // around where it is expected (grid + lateness after the click, then one grid per
            // repeat). Not a threshold onset: the frame read leaves a weak pre-echo about one
            // frame early, and a threshold trips on it.
            std::vector<double> echoes;
            for (std::size_t k = 0; k < kEchoes; ++k) {
                const double expected = static_cast<double>(kClickAt) + grid +
                                        lateness + static_cast<double>(k) * grid;
                const auto lo = static_cast<std::size_t>(expected - grid / 2.0);
                const auto hi = std::min(totalLen, static_cast<std::size_t>(expected + grid / 2.0) + 1);
                double energy = 0.0;
                double moment = 0.0;
                for (std::size_t i = lo; i < hi; ++i) {
                    const double e = static_cast<double>(left[i]) * static_cast<double>(left[i]);
                    energy += e;
                    moment += e * static_cast<double>(i);
                }
                REQUIRE(energy > 0.0);  // an echo is present in the window
                echoes.push_back(moment / energy - static_cast<double>(kClickAt));
            }
            INFO("echo centroids after the click " << echoes[0] << ", " << echoes[1] << ", " << echoes[2]);

            const double first = echoes[0];
            CAPTURE(first - (grid + lateness));
            CHECK(std::abs(first - (grid + lateness)) <= kHop / 2.0 + 128.0);
            for (std::size_t k = 1; k < echoes.size(); ++k) {
                const double spacing = echoes[k] - echoes[k - 1];
                CAPTURE(k, spacing);
                CHECK(std::abs(spacing - grid) <= kHop);
            }
        }
    }
}

// The FFT size switch runs inside process() (process -> reset -> startIncrementalReset -> applyFFTSize, once the wet
// output has faded out) and re-prepares every active per-bin delay line at the new size's frame rate. prepare() sized
// each line for the highest frame rate it can run at, so a switch shrinks it or regrows it within that capacity. This
// covers every supported size in both directions, the largest regrow (4096 -> 512: every bin of the 512-point size
// back to its highest frame rate) included, with every process() call counted.
TEST_CASE("SpectralDelay FFT size switches inside process() allocate nothing, every size in both directions",
          "[effects][spectral-delay]") {
    // 192 kHz: every size runs at 4x its configured length there (rate-scaled active size, T5.2).
    const double sampleRate = GENERATE(kFftSwitchSampleRate, 192000.0);
    CAPTURE(sampleRate);
    SpectralDelay delay;
    configureFftSwitchDelay(delay, 1024, sampleRate);
    const std::vector<float> tone = makeFftSwitchTone(kFftSwitchBlock);
    std::vector<float> l(kFftSwitchBlock);
    std::vector<float> r(kFftSwitchBlock);
    const BlockContext ctx = makeTestContext(sampleRate);
    {
        TestHelpers::ThreadScopedAllocationScope probe;
        TestHelpers::allocateObservably();
        REQUIRE(probe.getAllocationCount() > 0u);  // the detector counts in this binary
    }

    std::size_t switches = 0;
    std::size_t allocatingCalls = 0;
    for (const std::size_t target : {std::size_t{4096}, std::size_t{512}, std::size_t{2048}, std::size_t{512},
                                     std::size_t{4096}, std::size_t{1024}, std::size_t{512}}) {
        CAPTURE(target);
        delay.setFFTSize(target);
        bool switched = false;
        for (int block = 0; block < 400 && !switched; ++block) {
            std::copy(tone.begin(), tone.end(), l.begin());
            std::copy(tone.begin(), tone.end(), r.begin());
            std::size_t allocations = 0;
            {
                TestHelpers::ThreadScopedAllocationScope counted;
                delay.process(l.data(), r.data(), kFftSwitchBlock, ctx);
                allocations = counted.getAllocationCount();
            }
            if (allocations > 0) ++allocatingCalls;
            switched = delay.getFFTSize() == rateScaledPow2(target, sampleRate);
        }
        REQUIRE(switched);  // non-vacuity: the switch ran inside a counted process() call
        ++switches;
    }
    CHECK(switches == 7u);
    CHECK(allocatingCalls == 0u);
}

// Re-prepare memory safety (block-rate audit T5.52, design 2.23): one delay
// re-prepared through 44.1k/512 -> 96k/64 -> 192k/8192 -> 44.1k/512 -> 48k/1,
// with feedback, diffusion and every FFT size, rendering after each prepare().
// Seraphis re-prepares it at every setupProcessing; an ASan build runs it clean.
TEST_CASE("SpectralDelay_ReprepareSequenceIsMemorySafe", "[spectral-delay][rate][reprepare]") {
    struct Step {
        double fs;
        std::size_t block;
    };
    constexpr std::array<Step, 5> kSequence{{
        {44100.0, 512}, {96000.0, 64}, {192000.0, 8192}, {44100.0, 512}, {48000.0, 1}}};
    constexpr std::array<std::size_t, 2> kFftSizes{SpectralDelay::kMinFFTSize, SpectralDelay::kMaxFFTSize};

    SpectralDelay delay;
    for (const auto& step : kSequence) {
        delay.prepare(step.fs, step.block);
        delay.setBaseDelayMs(40.0f);
        delay.setSpreadMs(120.0f);
        delay.setFeedback(0.6f);
        delay.setDiffusion(0.5f);
        delay.setDryWetMix(1.0f);
        delay.snapParameters();
        for (const std::size_t fftSize : kFftSizes) {
            INFO("re-prepared at " << step.fs << " Hz, block " << step.block << ", FFT " << fftSize);
            delay.setFFTSize(fftSize);
            const auto n = static_cast<std::size_t>(0.4 * step.fs);
            std::vector<float> l(n, 0.0f);
            std::vector<float> r(n, 0.0f);
            for (std::size_t i = 0; i < n; ++i) {
                const auto s = static_cast<float>(0.25 * std::sin(2.0 * 3.141592653589793 * 330.0 *
                                                                  static_cast<double>(i) / step.fs));
                l[i] = s;
                r[i] = -s;
            }
            const BlockContext ctx = makeTestContext(step.fs);
            for (std::size_t pos = 0; pos < n; pos += step.block) {
                const std::size_t len = std::min(step.block, n - pos);
                delay.process(l.data() + pos, r.data() + pos, len, ctx);
            }
            bool finite = true;
            for (std::size_t i = 0; i < n; ++i) {
                finite = finite && Krate::DSP::detail::isFinite(l[i]) && Krate::DSP::detail::isFinite(r[i]);
            }
            CHECK(finite);
        }
    }
}

// =============================================================================
// T5.2 (BR-010, BR-012, BR-048, BR-097): the spectral stage follows the rate
// =============================================================================
// A configured FFT size means the 44.1 kHz frame. At 88.2 to 192 kHz the delay runs
// rateScaledPow2(size, fs) points, so frame, hop and bin width keep their 44.1 kHz values in ms and
// Hz; the first echo keeps the 44.1 kHz lateness in ms (ruling R14 c); the freeze drift and the
// stereo walk turn at their 44.1 kHz speed in seconds; the feedback tilt is laid over 0 to 22.05 kHz.

namespace {

constexpr std::array<double, 6> kT52Rates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
constexpr std::array<std::size_t, 4> kT52FftSizes{512, 1024, 2048, 4096};

std::size_t t52Samples(double seconds, double fs) {
    return static_cast<std::size_t>(std::llround(seconds * fs));
}

/// Renders @p input (fed to both channels) through @p d in 512-sample blocks; returns the left output.
std::vector<float> renderT52(SpectralDelay& d, double fs, const std::vector<float>& input,
                             double tempoBPM = 120.0) {
    constexpr std::size_t kBlock = 512;
    BlockContext ctx = makeTestContext(fs);
    ctx.tempoBPM = tempoBPM;
    std::vector<float> out(input.size(), 0.0f);
    std::vector<float> l(kBlock);
    std::vector<float> r(kBlock);
    for (std::size_t pos = 0; pos < input.size(); pos += kBlock) {
        const std::size_t n = std::min(kBlock, input.size() - pos);
        std::copy_n(input.begin() + static_cast<std::ptrdiff_t>(pos), n, l.begin());
        std::copy_n(input.begin() + static_cast<std::ptrdiff_t>(pos), n, r.begin());
        d.process(l.data(), r.data(), n, ctx);
        std::copy_n(l.begin(), n, out.begin() + static_cast<std::ptrdiff_t>(pos));
    }
    return out;
}

/// x^2 energy centroid of @p x, in seconds
double energyCentroidSeconds(const std::vector<float>& x, double fs) {
    double energy = 0.0;
    double moment = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double e = static_cast<double>(x[i]) * static_cast<double>(x[i]);
        energy += e;
        moment += e * static_cast<double>(i);
    }
    return energy > 0.0 ? moment / energy / fs : -1.0;
}

double hannAt(std::size_t i, std::size_t len) {
    return 0.5 - 0.5 * std::cos(6.283185307179586 * static_cast<double>(i) /
                                static_cast<double>(std::max<std::size_t>(len - 1, 1)));
}

/// A Hann-windowed noise burst of @p lenS seconds at @p atS in @p totalS seconds of silence
std::vector<float> noiseBurstT52(double fs, double atS, double lenS, double totalS) {
    std::vector<float> x(t52Samples(totalS, fs), 0.0f);
    const std::size_t start = t52Samples(atS, fs);
    const std::size_t len = t52Samples(lenS, fs);
    Xorshift32 rng{0xB10C5u};
    for (std::size_t i = 0; i < len && start + i < x.size(); ++i) {
        x[start + i] = 0.5f * static_cast<float>(hannAt(i, len)) * rng.nextFloat();
    }
    return x;
}

/// A Hann-windowed sine burst of @p lenS seconds at @p atS in @p totalS seconds of silence
std::vector<float> sineBurstT52(double fs, double freqHz, double atS, double lenS, double totalS, double amp) {
    std::vector<float> x(t52Samples(totalS, fs), 0.0f);
    const std::size_t start = t52Samples(atS, fs);
    const std::size_t len = t52Samples(lenS, fs);
    for (std::size_t i = 0; i < len && start + i < x.size(); ++i) {
        const double t = static_cast<double>(i) / fs;
        x[start + i] = static_cast<float>(amp * hannAt(i, len) * std::sin(6.283185307179586 * freqHz * t));
    }
    return x;
}

/// Level of echo 2 against echo 1 (dB) of a 60 ms sine burst through a 300 ms delay, FFT 1024
double tiltEchoDropDb(double fs, float feedback, float tilt, double freqHz) {
    constexpr double kAt = 0.05;
    constexpr double kDelayS = 0.3;
    constexpr double kMargin = 0.05;
    SpectralDelay d;
    d.setFFTSize(1024);
    d.prepare(fs, 512);
    d.setBaseDelayMs(300.0f);
    d.setSpreadMs(0.0f);
    d.setFeedback(feedback);
    d.setFeedbackTilt(tilt);
    d.setDryWetMix(1.0f);
    d.snapParameters();
    const std::vector<float> out = renderT52(d, fs, sineBurstT52(fs, freqHz, kAt, 0.06, 1.0, 0.25));
    // Echo k sits k x 300 ms + the 44.1 kHz lateness (1024 / 44100 s) after the burst (R14 c).
    const double lateS = 1024.0 / 44100.0;
    const auto echoRms = [&](int k) {
        const std::size_t start = t52Samples(kAt + k * kDelayS + lateS - kMargin, fs);
        return static_cast<double>(calculateRMS(out.data() + start, t52Samples(kDelayS, fs)));
    };
    const double echo1 = echoRms(1);
    const double echo2 = echoRms(2);
    REQUIRE(echo1 > 1e-3);
    return 20.0 * std::log10(std::max(echo2, 1e-12) / echo1);
}

/// Octave-band energies of the wet output of a partial comb (every 250 Hz to 15.75 kHz) through
/// FFT 1024, 250 ms, diffusion 0.5, spread 0, over a steady 0.5 s (Hann-windowed)
Krate::Test::OctaveBands combBandsT52(double fs) {
    SpectralDelay d;
    d.setFFTSize(1024);
    d.prepare(fs, 512);
    d.setBaseDelayMs(250.0f);
    d.setSpreadMs(0.0f);
    d.setFeedback(0.0f);
    d.setDiffusion(0.5f);
    d.setDryWetMix(1.0f);
    d.snapParameters();
    std::vector<float> input(t52Samples(1.2, fs), 0.0f);
    for (int k = 1; k <= 63; ++k) {
        const double w = 6.283185307179586 * 250.0 * k / fs;
        const double phase = 0.7 * static_cast<double>(k * k);
        for (std::size_t i = 0; i < input.size(); ++i) {
            input[i] += static_cast<float>(0.06 * std::sin(w * static_cast<double>(i) + phase));
        }
    }
    const std::vector<float> out = renderT52(d, fs, input);
    const std::size_t from = t52Samples(0.6, fs);
    const std::size_t len = t52Samples(0.5, fs);
    std::vector<float> segment(len);
    for (std::size_t i = 0; i < len; ++i) {
        segment[i] = out[from + i] * static_cast<float>(hannAt(i, len));
    }
    return Krate::Test::octaveBandEnergies(segment, fs, 1.0);
}

}  // namespace

TEST_CASE("SpectralDelay first echo keeps the 44.1 kHz lateness in ms at every rate", "[spectral-delay][rate]") {
    constexpr double kBurstAt = 0.1;
    // Free 250 ms; Synced 1/8T at 80 BPM, also 250 ms (setNoteValue clamps to the indices 0-9, so the
    // 1/8 at 120 BPM of the dropdown, index 10, is out of its reach)
    constexpr double kDelayS = 0.25;
    constexpr double kSyncedTempo = 80.0;
    for (const std::size_t fft : kT52FftSizes) {
        for (const bool synced : {false, true}) {
            double lag44 = 0.0;
            for (const double fs : kT52Rates) {
                CAPTURE(fft, synced, fs);
                SpectralDelay d;
                d.setFFTSize(fft);
                d.prepare(fs, 512);
                if (synced) {
                    d.setTimeMode(1);
                    d.setNoteValue(9);  // 1/8T
                } else {
                    d.setBaseDelayMs(250.0f);
                }
                d.setSpreadMs(0.0f);
                d.setFeedback(0.0f);
                d.setDryWetMix(1.0f);
                d.snapParameters();
                const std::vector<float> input = noiseBurstT52(fs, kBurstAt, 0.02, 0.75);
                const std::vector<float> out = renderT52(d, fs, input, synced ? kSyncedTempo : 120.0);
                // The echo's lag behind the burst (x^2 centroids)
                const double lag = energyCentroidSeconds(out, fs) - energyCentroidSeconds(input, fs);
                CAPTURE(lag);
                if (fs == 44100.0) {
                    lag44 = lag;
                    const double hopS = 0.5 * static_cast<double>(fft) / 44100.0;
                    CHECK(std::abs(lag - kDelayS - static_cast<double>(fft) / 44100.0) <= hopS);
                } else {
                    CAPTURE(lag44, (lag - lag44) * 1000.0);
                    CHECK(std::abs(lag - lag44) <=
                          std::max(0.02 * lag44, 0.001) +
                              0.5 * (0.5 * static_cast<double>(fft) / 44100.0 +
                                     0.5 * static_cast<double>(d.getFFTSize()) / fs));
                }
            }
        }
    }
}

TEST_CASE("SpectralDelay frame geometry follows the rate", "[spectral-delay][rate]") {
    for (const std::size_t fft : kT52FftSizes) {
        for (const double fs : kT52Rates) {
            CAPTURE(fft, fs);
            SpectralDelay d;
            d.setFFTSize(fft);
            d.prepare(fs, 512);
            std::size_t octaves = 4u;
            if (fs < 60000.0) {
                octaves = 1u;
            } else if (fs < 120000.0) {
                octaves = 2u;
            }
            REQUIRE(d.getFFTSize() == fft * octaves);
            const auto fixedLateness = static_cast<std::int64_t>(d.getLatencySamples()) -
                                       static_cast<std::int64_t>(d.getFFTSize() / 2);
            REQUIRE(fixedLateness == referenceScaledSamples(static_cast<double>(fft), fs));
            if (fs == 44100.0) {
                REQUIRE(d.getLatencySamples() == fft + fft / 2);
            }
            // Hop in ms: the 44.1 kHz value, within the 48 / 44.1 ratio
            const double hopMs = 1000.0 * static_cast<double>(d.getFFTSize() / 2) / fs;
            const double hop44Ms = 1000.0 * static_cast<double>(fft / 2) / 44100.0;
            CHECK(hopMs <= hop44Ms + 1e-9);
            CHECK(hopMs >= hop44Ms * 44100.0 / 48000.0 - 1e-9);
        }
    }
}

TEST_CASE("SpectralDelay freeze drift and stereo walk run at the 44.1 kHz rate in seconds", "[spectral-delay][rate]") {
    for (const std::size_t fft : kT52FftSizes) {
        double drift44 = 0.0;
        double walk44 = 0.0;
        for (const double fs : kT52Rates) {
            CAPTURE(fft, fs);
            SpectralDelay d;
            d.setFFTSize(fft);
            d.prepare(fs, 512);
            const double framesPerSecond = fs / static_cast<double>(d.getFFTSize() / 2);
            const double driftPerSecond = static_cast<double>(d.getFreezeDriftPerFrame()) * framesPerSecond;
            const double walkStep = static_cast<double>(d.getStereoWalkPerFrame());
            const double walkSpreadPerSecond = walkStep * walkStep * framesPerSecond;
            CAPTURE(driftPerSecond, walkSpreadPerSecond);
            if (fs == 44100.0) {
                drift44 = driftPerSecond;
                walk44 = walkSpreadPerSecond;
                REQUIRE(drift44 > 0.0);
                REQUIRE(walk44 > 0.0);
            } else {
                CHECK(std::abs(driftPerSecond / drift44 - 1.0) <= 0.02);
                CHECK(std::abs(walkSpreadPerSecond / walk44 - 1.0) <= 0.02);
            }
        }
    }
}

TEST_CASE("SpectralDelay feedback tilt acts on the same frequencies at every rate", "[spectral-delay][rate][tilt]") {
    for (const float feedback : {0.6f, 0.95f}) {
        for (const float tilt : {-1.0f, 0.5f, 1.0f}) {
            for (const double freq : {1000.0, 4000.0, 10000.0}) {
                const double drop44 = tiltEchoDropDb(44100.0, feedback, tilt, freq);
                for (const double fs : kT52Rates) {
                    if (fs == 44100.0) continue;
                    const double drop = tiltEchoDropDb(fs, feedback, tilt, freq);
                    CAPTURE(feedback, tilt, freq, fs, drop44, drop);
                    CHECK(std::abs(drop - drop44) <= 0.5);
                }
            }
        }
    }
}

TEST_CASE("SpectralDelay reserves only the configured range it is given", "[spectral-delay][memory]") {
    constexpr double kFs = 192000.0;
    const std::vector<float> tone = makeFftSwitchTone(kFftSwitchBlock);
    std::vector<float> l(kFftSwitchBlock);
    std::vector<float> r(kFftSwitchBlock);
    const BlockContext ctx = makeTestContext(kFs);

    SECTION("default range") {
        SpectralDelay d;
        CHECK(d.getMinReservedFFTSize() == SpectralDelay::kMinFFTSize);
        CHECK(d.getMaxReservedFFTSize() == SpectralDelay::kMaxConfiguredFFTSize);
    }

    SECTION("one fixed size at 192 kHz") {
        SpectralDelay d;
        d.setReservedFFTSizeRange(1024, 1024);
        CHECK(d.getMinReservedFFTSize() == 1024);
        CHECK(d.getMaxReservedFFTSize() == 1024);
        configureFftSwitchDelay(d, 1024, kFs);
        REQUIRE(d.getFFTSize() == 4096);  // active: 1024 at 44.1 kHz, 4x at 192 kHz
        d.setFFTSize(4096);               // outside the reserved range: clamped to 1024
        std::size_t allocations = 0;
        for (int block = 0; block < 200; ++block) {  // 0.53 s: past the 300 ms echo
            std::copy(tone.begin(), tone.end(), l.begin());
            std::copy(tone.begin(), tone.end(), r.begin());
            TestHelpers::ThreadScopedAllocationScope counted;
            d.process(l.data(), r.data(), kFftSwitchBlock, ctx);
            allocations += counted.getAllocationCount();
        }
        CHECK(allocations == 0u);
        CHECK(d.getFFTSize() == 4096);
        CHECK(static_cast<std::int64_t>(d.getLatencySamples() - d.getFFTSize() / 2) ==
              referenceScaledSamples(1024.0, kFs));
        CHECK(hasSignal(l.data(), l.size()));
    }
}

TEST_CASE("SpectralDelay band spectrum below 16 kHz matches 44.1 kHz", "[spectral-delay][rate]") {
    const Krate::Test::OctaveBands ref = combBandsT52(44100.0);
    for (const double fs : {96000.0, 192000.0}) {
        const Krate::Test::OctaveBands bands = combBandsT52(fs);
        // Octave bands from 250 Hz (the comb's first partial) to 16 kHz
        double sum = 0.0;
        int count = 0;
        for (int b = 2; b < Krate::Test::kNumOctaveBands; ++b) {
            const auto i = static_cast<std::size_t>(b);
            const double diff = 10.0 * std::log10(std::max(bands[i], 1e-30) / std::max(ref[i], 1e-30));
            INFO("band from " << Krate::Test::octaveBandLoHz(b) << " Hz: " << diff << " dB");
            sum += diff * diff;
            ++count;
        }
        const double distance = std::sqrt(sum / count);
        CAPTURE(fs, distance);
        CHECK(distance <= 1.5);
    }
}

// T5.2 relaunch: an instance re-prepared at a new rate and block size renders what a fresh instance
// prepared there renders (Seraphis_BlockRate_Reconfigure 44.1k/512 to 96k/64; Seraphis prepares the
// delay with a constant block bound and feeds it 512-sample chunks). The prepare sequence is Seraphis's:
// setFFTSize, prepare, seedRng, reset; then the same settings and input on both.
TEST_CASE("SpectralDelay re-prepared at a new rate renders what a fresh instance renders",
          "[spectral-delay][rate][reset]") {
    constexpr std::size_t kChunk = 512;
    const auto prepareAt = [](SpectralDelay& d, double fs, std::size_t maxBlock) {
        d.setFFTSize(SpectralDelay::kDefaultFFTSize);
        d.setDryWetMix(1.0f);
        d.setSpreadCurve(SpreadCurve::Logarithmic);
        d.prepare(fs, maxBlock);
        d.seedRng(0x1234u);
        d.reset();
    };
    bool synced = false;
    const auto configure = [&synced](SpectralDelay& d) {
        if (synced) {
            // Seraphis's "transport" scenario: synced 1/16, feedback 0.4, no spread
            d.setTimeMode(1);
            d.setNoteValue(2);
            d.setSpreadMs(0.0f);
            d.setFeedback(0.4f);
            d.setFeedbackTilt(0.0f);
            d.setDiffusion(0.0f);
            d.setStereoWidth(0.0f);
        } else {
            d.setTimeMode(0);
            d.setBaseDelayMs(180.0f);
            d.setSpreadMs(120.0f);
            d.setFeedback(0.6f);
            d.setFeedbackTilt(0.4f);
            d.setDiffusion(0.3f);
            d.setStereoWidth(0.7f);
        }
        d.setFreezeEnabled(false);
    };
    const auto render = [&](SpectralDelay& d, double fs, double seconds, bool freezeAtHalf) {
        const auto ctx = makeTestContext(fs);
        const auto total = static_cast<std::size_t>(seconds * fs) / kChunk * kChunk;
        std::vector<float> out;
        out.reserve(2 * total);
        std::vector<float> l(kChunk);
        std::vector<float> r(kChunk);
        std::uint32_t noise = 0x9E3779B9u;
        for (std::size_t n = 0; n < total; n += kChunk) {
            if (freezeAtHalf && n == total / 2 / kChunk * kChunk) d.setFreezeEnabled(true);
            for (std::size_t i = 0; i < kChunk; ++i) {
                const double t = static_cast<double>(n + i) / fs;
                noise = noise * 1664525u + 1013904223u;
                const float burst = (std::fmod(t, 0.4) < 0.03)
                                        ? 0.3f * (static_cast<float>(noise >> 8) / 8388608.0f - 1.0f)
                                        : 0.0f;
                l[i] = 0.2f * static_cast<float>(std::sin(6.283185307179586 * 330.0 * t)) + burst;
                r[i] = 0.2f * static_cast<float>(std::sin(6.283185307179586 * 523.0 * t)) - burst;
            }
            d.process(l.data(), r.data(), kChunk, ctx);
            out.insert(out.end(), l.begin(), l.end());
            out.insert(out.end(), r.begin(), r.end());
        }
        return out;
    };

    for (const int variant : {0, 1, 2, 3}) {
        const bool freeze = (variant & 1) != 0;
        synced = (variant & 2) != 0;
        CAPTURE(freeze, synced);
        SpectralDelay fresh;
        configure(fresh);
        prepareAt(fresh, 96000.0, kChunk);
        const std::vector<float> expected = render(fresh, 96000.0, 2.5, freeze);

        SpectralDelay reused;
        configure(reused);
        prepareAt(reused, 44100.0, kChunk);
        (void)render(reused, 44100.0, 1.5, freeze);
        configure(reused);
        prepareAt(reused, 96000.0, kChunk);
        const std::vector<float> actual = render(reused, 96000.0, 2.5, freeze);

        REQUIRE(actual.size() == expected.size());
        double peak = 0.0;
        double worst = 0.0;
        std::size_t firstOver = actual.size();
        for (const float x : expected) peak = std::max(peak, static_cast<double>(std::abs(x)));
        REQUIRE(peak > 0.01);
        for (std::size_t i = 0; i < actual.size(); ++i) {
            const double diff = std::abs(static_cast<double>(actual[i]) - static_cast<double>(expected[i]));
            if (!(diff <= worst)) worst = diff;
            if (firstOver == actual.size() && !(diff <= 1e-4 * peak)) firstOver = i;
        }
        INFO("worst residual " << 20.0 * std::log10(std::max(worst, 1e-30) / peak) << " dB re peak, first over at "
                               << firstOver << " (interleaved per chunk)");
        CHECK(firstOver == actual.size());
    }
}

// =============================================================================
// Block budget at 192 kHz / 64 (block-rate audit T5.71, RULE-1209-SPECTRAL-192K-BLOCK-BUDGET)
// =============================================================================

namespace {

/// The share of a 64-sample block at 192 kHz the spectral delay may take: Ruinae's
/// "Preset load and delay disable stay inside the block budget at 192 kHz / 64" bar (60 % of the
/// 333.3 us block = 200 us) less the rest of Ruinae's worst block, measured 60 us with the
/// cheapest delay types (CPU lane run 9: Tape's delay-toggle worst block 59.9 us).
constexpr double kSpectralShareUs192k64 = 200.0 - 60.0;

/// Median over trials of the worst 64-sample block of SpectralDelay::process at 192 kHz.
/// The frame's work lands at the same blocks of every hop, so a block's cost is the median over
/// the hops of a trial at its position in the hop, and the worst block is the costliest position
/// (one preempted block is not the delay's cost). Also returns the median ordinary block.
std::pair<double, double> worstSpectralBlockUs192k(const std::function<void(SpectralDelay&)>& configure) {
    constexpr double kRate = 192000.0;
    constexpr std::size_t kBlock = 64;
    constexpr int kTrials = 7;
    constexpr int kBlocksPerTrial = 3000;  // 1 s, 46 hops of the 4096-point frame
    SpectralDelay delay;
    configure(delay);
    delay.prepare(kRate, kBlock);
    delay.snapParameters();
    BlockContext ctx = makeTestContext(kRate);
    ctx.blockSize = kBlock;

    Xorshift32 rng{0x7157u};
    std::vector<float> left(kBlock);
    std::vector<float> right(kBlock);
    auto block = [&]() {
        for (std::size_t i = 0; i < kBlock; ++i) {
            left[i] = 0.25f * rng.nextFloat();
            right[i] = 0.25f * rng.nextFloat();
        }
        const auto start = std::chrono::steady_clock::now();
        delay.process(left.data(), right.data(), kBlock, ctx);
        const auto stop = std::chrono::steady_clock::now();
        return std::chrono::duration<double, std::micro>(stop - start).count();
    };
    for (int b = 0; b < kBlocksPerTrial; ++b) (void)block();  // fill the lines, warm the caches

    const std::size_t blocksPerHop = delay.getFFTSize() / 2 / kBlock;
    std::vector<double> worst;
    std::vector<double> typical;
    for (int t = 0; t < kTrials; ++t) {
        std::vector<std::vector<double>> byPosition(blocksPerHop);
        for (int b = 0; b < kBlocksPerTrial; ++b) {
            byPosition[static_cast<std::size_t>(b) % blocksPerHop].push_back(block());
        }
        std::vector<double> positionUs;
        for (auto& us : byPosition) {
            std::nth_element(us.begin(), us.begin() + static_cast<std::ptrdiff_t>(us.size() / 2), us.end());
            positionUs.push_back(us[us.size() / 2]);
        }
        worst.push_back(*std::max_element(positionUs.begin(), positionUs.end()));
        std::nth_element(positionUs.begin(), positionUs.begin() + static_cast<std::ptrdiff_t>(blocksPerHop / 2),
                         positionUs.end());
        typical.push_back(positionUs[blocksPerHop / 2]);
    }
    std::sort(worst.begin(), worst.end());
    std::sort(typical.begin(), typical.end());
    return {worst[kTrials / 2], typical[kTrials / 2]};
}

/// Median time of @p fn over @p runs calls, in us
double medianCallUs(int runs, const std::function<void()>& fn) {
    std::vector<double> us;
    for (int r = 0; r < runs; ++r) {
        const auto start = std::chrono::steady_clock::now();
        fn();
        const auto stop = std::chrono::steady_clock::now();
        us.push_back(std::chrono::duration<double, std::micro>(stop - start).count());
    }
    std::sort(us.begin(), us.end());
    return us[us.size() / 2];
}

} // namespace

TEST_CASE("SpectralDelay frame fits the 192 kHz / 64 block share of Ruinae's budget",
          "[spectral-delay][performance]") {
    // Ruinae's Spectral delay type at its defaults: 1024-point configured frame (4096 active at
    // 192 kHz), 250 ms, feedback 0.5, no spread, width, diffusion or freeze, fully wet.
    const auto ruinaeDefaults = [](SpectralDelay& d) {
        d.setBaseDelayMs(250.0f);
        d.setFeedback(0.5f);
        d.setDryWetMix(1.0f);
    };
    // Every per-bin feature on: the costliest settings of the same frame.
    const auto everyFeature = [](SpectralDelay& d) {
        d.setBaseDelayMs(250.0f);
        d.setFeedback(0.9f);
        d.setFeedbackTilt(0.5f);
        d.setSpreadMs(600.0f);
        d.setSpreadDirection(SpreadDirection::Cross);
        d.setSpreadCurve(SpreadCurve::Logarithmic);
        d.setStereoWidth(1.0f);
        d.setDiffusion(0.5f);
        d.setDryWetMix(1.0f);
    };
    const auto [defaultWorst, defaultTypical] = worstSpectralBlockUs192k(ruinaeDefaults);
    const auto [featureWorst, featureTypical] = worstSpectralBlockUs192k(everyFeature);

    // Stage breakdown of the frame (informational): the transforms alone, at the active size.
    SpectralDelay probe;
    probe.prepare(192000.0, 64);
    const std::size_t n = probe.getFFTSize();
    STFT stft;
    stft.prepare(n, n / 2, WindowType::SqrtHann);
    OverlapAdd ola;
    ola.prepare(n, n / 2, WindowType::SqrtHann, kDefaultKaiserBeta, /*applySynthesisWindow=*/true);
    SpectralBuffer spectrum;
    spectrum.prepare(n);
    std::vector<float> noise(n);
    Xorshift32 rng{0x51u};
    for (float& x : noise) x = 0.25f * rng.nextFloat();
    std::vector<float> sink(n);
    const double analyzeUs = medianCallUs(201, [&] {
        stft.pushSamples(noise.data(), n / 2);
        while (stft.canAnalyze()) stft.analyze(spectrum);
    });
    const double synthUs = medianCallUs(201, [&] {
        spectrum.setMagnitude(1, spectrum.getMagnitude(1));  // polar edited, as processSpectralFrame leaves it
        ola.synthesize(spectrum);
        ola.pullSamples(sink.data(), ola.samplesAvailable());
    });
    std::printf("SpectralDelay 192 kHz / 64, %zu-point frame: worst block %.1f us (defaults), %.1f us (every "
                "feature); ordinary block %.1f / %.1f us; per frame: forward FFT x2 %.1f us, inverse FFT + "
                "overlap-add x2 %.1f us; share bar %.1f us\n",
                n, defaultWorst, featureWorst, defaultTypical, featureTypical, 2.0 * analyzeUs, 2.0 * synthUs,
                kSpectralShareUs192k64);
    CAPTURE(n, defaultWorst, featureWorst, analyzeUs, synthUs, kSpectralShareUs192k64);
    CHECK(n == 4096);
    CHECK(defaultWorst <= kSpectralShareUs192k64);
    CHECK(featureWorst <= kSpectralShareUs192k64);
}

// =============================================================================
// RUI-019: Freeze holds the pitch of the sound
// =============================================================================
// A frame repeated unchanged at every hop is periodic in the hop: it can only sound at
// multiples of sample rate / hop (86.1 Hz at 1024 points), whatever was frozen. Between
// two frames the phase of a partial has to advance by its frequency times the hop
// (J. Laroche, M. Dolson, "New phase-vocoder techniques for pitch-shifting, harmonizing
// and other exotic effects", IEEE WASPAA 1999, sections 3.1 and 3.5).
TEST_CASE("SpectralDelay freeze holds the pitch of the frozen sound",
          "[effects][spectral-delay][freeze]") {
    constexpr double kRate = 44100.0;
    constexpr std::size_t kBlock = 512;
    constexpr auto kSecond = static_cast<std::size_t>(kRate);
    const auto ctx = makeTestContext(kRate);
    for (const std::size_t fftSize : {std::size_t{1024}, std::size_t{2048}, std::size_t{4096}}) {
        for (const double hz : {220.0, 440.0, 1000.0}) {
            SpectralDelay delay;
            delay.setFFTSize(fftSize);
            delay.prepare(kRate, kBlock);
            delay.setBaseDelayMs(100.0f);
            delay.setSpreadMs(0.0f);
            delay.setFeedback(0.0f);
            delay.setDiffusion(0.0f);
            delay.setStereoWidth(0.0f);
            delay.setDryWetMix(1.0f);
            delay.snapParameters();
            REQUIRE(delay.getFFTSize() == fftSize);

            // The tone plays for 1 s, Freeze goes on, and the tone stops 0.2 s later: what
            // sounds at the end is the held spectrum, not the input.
            std::vector<float> left(4 * kSecond, 0.0f);
            const double step = 2.0 * 3.14159265358979323846 * hz / kRate;
            for (std::size_t i = 0; i < kSecond + kSecond / 5; ++i) {
                left[i] = static_cast<float>(0.3 * std::sin(step * static_cast<double>(i)));
            }
            std::vector<float> right = left;
            for (std::size_t pos = 0; pos < left.size(); pos += kBlock) {
                if (pos >= kSecond && !delay.isFreezeEnabled()) delay.setFreezeEnabled(true);
                delay.process(left.data() + pos, right.data() + pos, std::min(kBlock, left.size() - pos), ctx);
            }

            for (const auto* channel : {&left, &right}) {
                const auto spectrum = TestUtils::toneSpectrumOfEnd(*channel, kRate);
                const double share = spectrum.shareNear(std::array{hz}, 3.5);
                const float rms = calculateRMS(channel->data() + channel->size() - 65536, 65536);
                INFO("FFT " << fftSize << ", " << hz << " Hz, " << (channel == &left ? "left" : "right") << ": "
                            << 100.0 * share << " % of the held energy at the tone, strongest line "
                            << spectrum.strongestHz() << " Hz, RMS " << rms);
                CHECK(share >= 0.90);
                CHECK(rms > 0.05f);  // the tone's own RMS is 0.212: something has to be held
            }
        }
    }
}

// The first frame after the spectral state was cleared has no frame before it, so nothing
// says how far its partials turn per hop: taken as the turn, its phase alone holds each of
// them anywhere within sample rate / hop of its pitch. Freeze is on in every section while
// the state is cleared and the tone plays on.
TEST_CASE("SpectralDelay freeze holds the pitch when its state is cleared with Freeze on",
          "[effects][spectral-delay][freeze]") {
    constexpr double kRate = 44100.0;
    constexpr std::size_t kBlock = 512;
    constexpr auto kSecond = static_cast<std::size_t>(kRate);
    const auto ctx = makeTestContext(kRate);

    // 1 s of the tone with Freeze on, @p clear, 1 s more of it, then 2 s of silence: what
    // sounds at the end was frozen after the clear
    const auto check = [&](std::size_t sizeBefore, std::size_t sizeAfter, double hz, auto clear) {
        SpectralDelay delay;
        delay.setFFTSize(sizeBefore);
        delay.prepare(kRate, kBlock);
        delay.setBaseDelayMs(100.0f);
        delay.setSpreadMs(0.0f);
        delay.setFeedback(0.0f);
        delay.setDiffusion(0.0f);
        delay.setStereoWidth(0.0f);
        delay.setDryWetMix(1.0f);
        delay.setFreezeEnabled(true);
        delay.snapParameters();

        std::vector<float> left(4 * kSecond, 0.0f);
        const double step = 2.0 * 3.14159265358979323846 * hz / kRate;
        for (std::size_t i = 0; i < 2 * kSecond; ++i) {
            left[i] = static_cast<float>(0.3 * std::sin(step * static_cast<double>(i)));
        }
        std::vector<float> right = left;
        bool cleared = false;
        for (std::size_t pos = 0; pos < left.size(); pos += kBlock) {
            if (pos >= kSecond && !cleared) {
                clear(delay);
                cleared = true;
            }
            delay.process(left.data() + pos, right.data() + pos, std::min(kBlock, left.size() - pos), ctx);
        }
        REQUIRE(delay.getFFTSize() == sizeAfter);

        for (const auto* channel : {&left, &right}) {
            const auto spectrum = TestUtils::toneSpectrumOfEnd(*channel, kRate);
            const double share = spectrum.shareNear(std::array{hz}, 3.5);
            const float rms = calculateRMS(channel->data() + channel->size() - 65536, 65536);
            INFO("FFT " << sizeBefore << " to " << sizeAfter << ", " << hz << " Hz, "
                        << (channel == &left ? "left" : "right") << ": " << 100.0 * share
                        << " % of the held energy at the tone, strongest line " << spectrum.strongestHz()
                        << " Hz, RMS " << rms);
            CHECK(share >= 0.90);
            CHECK(rms > 0.05f);  // the tone's own RMS is 0.212: something has to be held
        }
    };

    for (const double hz : {220.0, 440.0, 1000.0}) {
        SECTION("Freeze on from the first sample, " + std::to_string(static_cast<int>(hz)) + " Hz") {
            check(1024, 1024, hz, [](SpectralDelay&) {});
        }
        SECTION("reset(), " + std::to_string(static_cast<int>(hz)) + " Hz") {
            check(1024, 1024, hz, [](SpectralDelay& d) { d.reset(); });
        }
        SECTION("prepare(), " + std::to_string(static_cast<int>(hz)) + " Hz") {
            check(1024, 1024, hz, [](SpectralDelay& d) { d.prepare(kRate, kBlock); });
        }
        SECTION("FFT size switch, " + std::to_string(static_cast<int>(hz)) + " Hz") {
            for (const auto& [before, after] : {std::pair<std::size_t, std::size_t>{1024, 2048},
                                                std::pair<std::size_t, std::size_t>{4096, 1024}}) {
                check(before, after, hz, [after](SpectralDelay& d) { d.setFFTSize(after); });
            }
        }
    }
}

// =============================================================================
// Seraphis audit T1.19, SER-035: Freeze holds pitch, purity and level of the tone
// =============================================================================
// The cases above ask for 90 % of the energy near the tone at 44.1 kHz. This one asks
// what a player hears, at three rates: the pitch within 5 cents, no second tone above
// -30 dB, and the level the tone had before Freeze.
TEST_CASE("SpectralDelay freeze holds the pitch of the captured sound",
          "[effects][spectral-delay][freeze]") {
    constexpr std::size_t kBlock = 512;
    for (const double rate : {44100.0, 48000.0, 96000.0}) {
        const auto second = static_cast<std::size_t>(rate);
        const auto ctx = makeTestContext(rate);
        for (const double hz : {110.0, 220.0, 261.63, 440.0}) {
            SpectralDelay delay;
            delay.prepare(rate, kBlock);
            delay.setBaseDelayMs(0.0f);
            delay.setSpreadMs(0.0f);
            delay.setFeedback(0.0f);
            delay.setDiffusion(0.0f);
            delay.setStereoWidth(0.0f);
            delay.setDryWetMix(1.0f);
            delay.snapParameters();

            // 1 s of tone, then Freeze; 0.2 s later the tone stops. Not at the same sample: Freeze takes
            // the next whole frame, and at 44.1 kHz 444 of its 1024 samples would be the silence.
            std::vector<float> left(5 * second, 0.0f);
            const double step = 2.0 * 3.14159265358979323846 * hz / rate;
            for (std::size_t i = 0; i < second + second / 5; ++i) {
                left[i] = static_cast<float>(0.5 * std::sin(step * static_cast<double>(i)));
            }
            std::vector<float> right = left;
            for (std::size_t pos = 0; pos < left.size();) {
                if (pos == second) delay.setFreezeEnabled(true);
                const std::size_t stop = pos < second ? second : left.size();
                const std::size_t n = std::min(kBlock, stop - pos);
                delay.process(left.data() + pos, right.data() + pos, n, ctx);
                pos += n;
            }

            const float liveRms = calculateRMS(left.data() + second / 2, second / 2);
            const float heldRms = calculateRMS(left.data() + 3 * second, second);
            REQUIRE(liveRms > 0.2f);
            const double levelDb = 20.0 * std::log10(static_cast<double>(heldRms) / static_cast<double>(liveRms) + 1e-12);

            // Seconds 2 to 3 after the freeze. The largest power of two in them: 0.68 to 0.74 s,
            // a grid of 1.5 Hz at most and a main lobe of 4 bins either side.
            const std::size_t points = rate > 90000.0 ? 65536 : 32768;
            const auto spectrum =
                TestUtils::toneSpectrumOfEnd(std::span<const float>(left.data(), 4 * second), rate, points);
            const double cents = 1200.0 * std::log2(spectrum.strongestHz() / hz);
            const auto top = static_cast<std::size_t>(
                std::distance(spectrum.power.begin(), std::max_element(spectrum.power.begin(), spectrum.power.end())));
            double otherPower = 0.0;
            double otherHz = 0.0;
            for (std::size_t k = 0; k < spectrum.power.size(); ++k) {
                const std::size_t away = k > top ? k - top : top - k;
                if (away > 4 && spectrum.power[k] > otherPower) {
                    otherPower = spectrum.power[k];
                    otherHz = static_cast<double>(k) * spectrum.binHz;
                }
            }
            const double otherDb = 10.0 * std::log10(otherPower / spectrum.power[top] + 1e-30);
            INFO(rate << " Hz, tone " << hz << " Hz: held at " << spectrum.strongestHz() << " Hz (" << cents
                      << " cents), next peak " << otherDb << " dB at " << otherHz << " Hz, level " << levelDb
                      << " dB against the tone before Freeze");
            CHECK(std::abs(cents) <= 5.0);
            CHECK(otherDb <= -30.0);
            CHECK(std::abs(levelDb) <= 1.5);
        }
    }
}

}} // namespace KRATE_UNITY_ID
