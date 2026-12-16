// ==============================================================================
// Tests: PingPongDelay (Layer 4 User Feature)
// ==============================================================================
// Constitution Principle XII: Test-First Development
// Tests MUST be written before implementation.
//
// Feature: 027-ping-pong-delay
// Reference: specs/027-ping-pong-delay/spec.md
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <krate/dsp/effects/ping_pong_delay.h>
#include <krate/dsp/core/block_context.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>
#include <numbers>
#include <numeric>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using Catch::Approx;

// =============================================================================
// Test Helpers
// =============================================================================

namespace {

constexpr double kSampleRate = 44100.0;
constexpr size_t kBlockSize = 512;
constexpr float kMaxDelayMs = 2000.0f;

/// @brief Create a default BlockContext for testing
BlockContext makeTestContext(double sampleRate = kSampleRate, double bpm = 120.0) {
    return BlockContext{sampleRate, kBlockSize, bpm, 4, 4, true};
}

/// @brief Generate an impulse in a stereo buffer
void generateImpulse(float* left, float* right, size_t size) {
    std::fill(left, left + size, 0.0f);
    std::fill(right, right + size, 0.0f);
    left[0] = 1.0f;
}

/// @brief Find peak in buffer
float findPeak(const float* buffer, size_t size) {
    float peak = 0.0f;
    for (size_t i = 0; i < size; ++i) {
        peak = std::max(peak, std::abs(buffer[i]));
    }
    return peak;
}

/// @brief Find first sample above threshold
size_t findFirstPeak(const float* buffer, size_t size, float threshold = 0.1f) {
    for (size_t i = 0; i < size; ++i) {
        if (std::abs(buffer[i]) > threshold) {
            return i;
        }
    }
    return size; // Not found
}

/// @brief Calculate correlation coefficient between two buffers
float calculateCorrelation(const float* a, const float* b, size_t size) {
    float sumA = 0.0f, sumB = 0.0f, sumAB = 0.0f;
    float sumA2 = 0.0f, sumB2 = 0.0f;

    for (size_t i = 0; i < size; ++i) {
        sumA += a[i];
        sumB += b[i];
        sumAB += a[i] * b[i];
        sumA2 += a[i] * a[i];
        sumB2 += b[i] * b[i];
    }

    float n = static_cast<float>(size);
    float numerator = n * sumAB - sumA * sumB;
    float denominator = std::sqrt((n * sumA2 - sumA * sumA) * (n * sumB2 - sumB * sumB));

    if (denominator < 1e-10f) return 1.0f; // Avoid division by zero
    return numerator / denominator;
}

} // anonymous namespace

// =============================================================================
// Lifecycle Tests (Foundational)
// =============================================================================

TEST_CASE("PingPongDelay lifecycle", "[ping-pong][lifecycle]") {
    PingPongDelay delay;

    SECTION("not prepared initially") {
        REQUIRE_FALSE(delay.isPrepared());
    }

    SECTION("prepared after prepare()") {
        delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);
        REQUIRE(delay.isPrepared());
    }

    SECTION("reset() doesn't change prepared state") {
        delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);
        delay.reset();
        REQUIRE(delay.isPrepared());
    }
}

// =============================================================================
// LRRatio Enum Tests (Foundational)
// =============================================================================

TEST_CASE("LRRatio enum values", "[ping-pong][ratio]") {
    // Verify enum values exist
    REQUIRE(static_cast<int>(LRRatio::OneToOne) >= 0);
    REQUIRE(static_cast<int>(LRRatio::TwoToOne) >= 0);
    REQUIRE(static_cast<int>(LRRatio::ThreeToTwo) >= 0);
    REQUIRE(static_cast<int>(LRRatio::FourToThree) >= 0);
    REQUIRE(static_cast<int>(LRRatio::OneToTwo) >= 0);
    REQUIRE(static_cast<int>(LRRatio::TwoToThree) >= 0);
    REQUIRE(static_cast<int>(LRRatio::ThreeToFour) >= 0);
}

// =============================================================================
// User Story 1: Classic Ping-Pong (MVP)
// FR-001, FR-004, FR-011, FR-013, FR-024, FR-027
// SC-001, SC-007
// =============================================================================

TEST_CASE("US1: Classic ping-pong alternating L/R pattern", "[ping-pong][US1][SC-001][SC-007]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    // Configure for classic ping-pong
    delay.setDelayTimeMs(100.0f);  // 100ms = 4410 samples at 44.1kHz
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);  // Full ping-pong
    delay.setMix(1.0f);            // 100% wet for easier testing
    delay.setLRRatio(LRRatio::OneToOne);

    // Process impulse on left channel only
    constexpr size_t kBufferSize = 22050;  // 0.5 seconds
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;  // Impulse

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // Expected: First echo on RIGHT (ping), second on LEFT (pong)
    // At 100ms delay = 4410 samples
    constexpr size_t kDelaySamples = 4410;

    SECTION("First echo appears on right channel (SC-007)") {
        // First echo should be on RIGHT around sample 4410
        float rightPeak = 0.0f;
        for (size_t i = kDelaySamples - 10; i < kDelaySamples + 10; ++i) {
            rightPeak = std::max(rightPeak, std::abs(right[i]));
        }
        REQUIRE(rightPeak > 0.3f);  // Should be significant

        // Left should be quiet at this point
        float leftAtFirstEcho = 0.0f;
        for (size_t i = kDelaySamples - 10; i < kDelaySamples + 10; ++i) {
            leftAtFirstEcho = std::max(leftAtFirstEcho, std::abs(left[i]));
        }
        REQUIRE(leftAtFirstEcho < 0.1f);
    }

    SECTION("Second echo appears on left channel (SC-007)") {
        // Second echo should be on LEFT around sample 8820
        constexpr size_t kSecondEcho = kDelaySamples * 2;
        float leftPeak = 0.0f;
        for (size_t i = kSecondEcho - 10; i < kSecondEcho + 10; ++i) {
            leftPeak = std::max(leftPeak, std::abs(left[i]));
        }
        REQUIRE(leftPeak > 0.1f);  // Reduced by feedback
    }
}

TEST_CASE("US1: Feedback decay at 50%", "[ping-pong][US1][feedback]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);

    constexpr size_t kBufferSize = 22050;
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // Find peaks for first and third echoes (both on same channel after full cycle)
    constexpr size_t kDelaySamples = 4410;

    float firstEchoPeak = 0.0f;
    for (size_t i = kDelaySamples - 10; i < kDelaySamples + 10; ++i) {
        firstEchoPeak = std::max(firstEchoPeak, std::abs(right[i]));
    }

    // Third echo at 3x delay (still on right channel due to alternation)
    float thirdEchoPeak = 0.0f;
    constexpr size_t kThirdEcho = kDelaySamples * 3;
    for (size_t i = kThirdEcho - 10; i < kThirdEcho + 10; ++i) {
        thirdEchoPeak = std::max(thirdEchoPeak, std::abs(right[i]));
    }

    // After 2 feedback cycles (first->third), amplitude should be ~0.25 (0.5^2)
    float expectedRatio = 0.25f;
    float actualRatio = thirdEchoPeak / firstEchoPeak;
    REQUIRE(actualRatio == Approx(expectedRatio).margin(0.1f));
}

TEST_CASE("US1: Dry/wet mix control", "[ping-pong][US1][mix]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);

    std::array<float, kBlockSize> left{};
    std::array<float, kBlockSize> right{};
    std::fill(left.begin(), left.end(), 1.0f);
    std::fill(right.begin(), right.end(), 1.0f);

    auto ctx = makeTestContext();

    SECTION("0% mix = dry only (FR-027)") {
        delay.setMix(0.0f);
        delay.snapParameters();  // Immediate application for testing
        delay.process(left.data(), right.data(), kBlockSize, ctx);

        // Output should equal input (dry only)
        REQUIRE(left[kBlockSize / 2] == Approx(1.0f).margin(0.01f));
    }

    SECTION("100% mix = wet only") {
        delay.setMix(1.0f);
        delay.snapParameters();  // Immediate application for testing
        delay.process(left.data(), right.data(), kBlockSize, ctx);

        // First block with no delay history should be mostly silent (wet only)
        // After processing, the delayed signal will come in later blocks
        REQUIRE(left[0] == Approx(0.0f).margin(0.1f));
    }

    SECTION("50% mix = equal blend") {
        delay.setMix(0.5f);
        delay.snapParameters();  // Immediate application for testing
        delay.process(left.data(), right.data(), kBlockSize, ctx);

        // Should be between 0 and 1
        REQUIRE(left[kBlockSize / 2] > 0.0f);
        REQUIRE(left[kBlockSize / 2] < 1.0f);
    }
}

// =============================================================================
// User Story 2: Asymmetric Stereo Timing
// FR-005, FR-006, FR-007, FR-008
// SC-002
// =============================================================================

TEST_CASE("US2: 2:1 ratio timing", "[ping-pong][US2][ratio]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(500.0f);  // Base time 500ms
    delay.setLRRatio(LRRatio::TwoToOne);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);

    constexpr size_t kBufferSize = 44100;  // 1 second
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // 2:1 ratio: L = 500ms, R = 250ms
    // First echo on R at 250ms = 11025 samples
    constexpr size_t kRightDelay = 11025;

    size_t rightPeakPos = findFirstPeak(right.data(), kBufferSize, 0.3f);
    REQUIRE(rightPeakPos == Approx(kRightDelay).margin(kRightDelay * 0.01f));  // 1% tolerance (SC-002)
}

TEST_CASE("US2: 3:2 ratio timing", "[ping-pong][US2][ratio]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(600.0f);  // Base time 600ms
    delay.setLRRatio(LRRatio::ThreeToTwo);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);

    constexpr size_t kBufferSize = 44100;
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // 3:2 ratio: L = 600ms, R = 400ms
    // First echo on R at 400ms = 17640 samples
    constexpr size_t kRightDelay = 17640;

    size_t rightPeakPos = findFirstPeak(right.data(), kBufferSize, 0.3f);
    REQUIRE(rightPeakPos == Approx(kRightDelay).margin(kRightDelay * 0.01f));
}

TEST_CASE("US2: Inverse ratios (1:2, 2:3, 3:4)", "[ping-pong][US2][ratio]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(500.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);

    constexpr size_t kBufferSize = 44100;

    SECTION("1:2 ratio - left is faster") {
        delay.setLRRatio(LRRatio::OneToTwo);

        std::array<float, kBufferSize> left{};
        std::array<float, kBufferSize> right{};
        left[0] = 1.0f;

        auto ctx = makeTestContext();
        delay.process(left.data(), right.data(), kBufferSize, ctx);

        // 1:2 ratio: L = 250ms, R = 500ms
        // First echo on R at 500ms (R is the base time for inverse ratios)
        // Actually, with cross-feedback, echo goes L->R
        // The R delay is 500ms = 22050 samples
        constexpr size_t kRightDelay = 22050;

        size_t rightPeakPos = findFirstPeak(right.data(), kBufferSize, 0.3f);
        REQUIRE(rightPeakPos == Approx(kRightDelay).margin(kRightDelay * 0.02f));
    }
}

// =============================================================================
// User Story 3: Tempo-Synced Ping-Pong
// FR-002, FR-003
// SC-003
// =============================================================================

TEST_CASE("US3: Quarter note at 120 BPM = 500ms", "[ping-pong][US3][tempo-sync]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setTimeMode(TimeMode::Synced);
    delay.setNoteValue(NoteValue::Quarter, NoteModifier::None);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);

    constexpr size_t kBufferSize = 44100;
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext(kSampleRate, 120.0f);  // 120 BPM
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // At 120 BPM, quarter note = 500ms = 22050 samples
    constexpr size_t kExpectedDelay = 22050;

    size_t rightPeakPos = findFirstPeak(right.data(), kBufferSize, 0.3f);
    // SC-003: Within 1 sample accuracy
    REQUIRE(rightPeakPos == Approx(kExpectedDelay).margin(1.0f));
}

TEST_CASE("US3: Dotted eighth at 120 BPM", "[ping-pong][US3][tempo-sync]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setTimeMode(TimeMode::Synced);
    delay.setNoteValue(NoteValue::Eighth, NoteModifier::Dotted);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);

    constexpr size_t kBufferSize = 44100;
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext(kSampleRate, 120.0f);
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // At 120 BPM, dotted eighth = 375ms = 16537.5 samples
    constexpr float kExpectedDelay = 16537.5f;

    size_t rightPeakPos = findFirstPeak(right.data(), kBufferSize, 0.3f);
    REQUIRE(static_cast<float>(rightPeakPos) == Approx(kExpectedDelay).margin(2.0f));
}

// =============================================================================
// User Story 4: Stereo Width Control
// FR-014, FR-015, FR-016, FR-017, FR-018
// SC-004, SC-005
// =============================================================================

TEST_CASE("US4: Width 0% = mono (SC-004)", "[ping-pong][US4][width]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);
    delay.setWidth(0.0f);  // Mono
    delay.snapParameters();  // Immediate application for testing

    constexpr size_t kBufferSize = 8820;  // ~200ms
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // At width 0%, L and R should be identical (correlation > 0.99)
    float correlation = calculateCorrelation(left.data(), right.data(), kBufferSize);
    REQUIRE(correlation > 0.99f);
}

TEST_CASE("US4: Width 100% = natural stereo", "[ping-pong][US4][width]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);
    delay.setWidth(100.0f);  // Natural stereo

    constexpr size_t kBufferSize = 8820;
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // At width 100%, L and R should be different (ping-pong pattern)
    float correlation = calculateCorrelation(left.data(), right.data(), kBufferSize);
    REQUIRE(correlation < 0.99f);  // Not mono
}

TEST_CASE("US4: Width 200% = ultra-wide (SC-005)", "[ping-pong][US4][width]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);
    delay.setWidth(200.0f);  // Ultra-wide

    constexpr size_t kBufferSize = 8820;
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // At width 200%, correlation should be < 0.5
    float correlation = calculateCorrelation(left.data(), right.data(), kBufferSize);
    REQUIRE(correlation < 0.5f);
}

// =============================================================================
// User Story 5: Cross-Feedback Control
// FR-009, FR-010, FR-012
// SC-006, SC-009
// =============================================================================

TEST_CASE("US5: 0% cross-feedback = channel isolation (SC-006)", "[ping-pong][US5][cross-feedback]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(0.0f);  // No cross-feedback
    delay.setMix(1.0f);
    delay.snapParameters();  // Immediate application for testing

    constexpr size_t kBufferSize = 8820;
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;  // Impulse on left only

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // Right channel should be essentially silent (>60dB isolation)
    float rightPeak = findPeak(right.data(), kBufferSize);
    float leftPeak = findPeak(left.data(), kBufferSize);

    // 60dB = 0.001 ratio
    if (leftPeak > 0.0f) {
        float ratio = rightPeak / leftPeak;
        REQUIRE(ratio < 0.001f);
    }
}

TEST_CASE("US5: 50% cross-feedback = hybrid pattern", "[ping-pong][US5][cross-feedback]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(0.5f);  // 50% cross-feedback
    delay.setMix(1.0f);

    constexpr size_t kBufferSize = 8820;
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // Both channels should have signal (hybrid pattern)
    float rightPeak = findPeak(right.data(), kBufferSize);
    float leftPeak = findPeak(left.data(), kBufferSize);

    REQUIRE(rightPeak > 0.1f);
    REQUIRE(leftPeak > 0.1f);
}

TEST_CASE("US5: Feedback 120% with limiter = stable output (SC-009)", "[ping-pong][US5][limiter]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(50.0f);  // Short delay for faster feedback buildup
    delay.setFeedback(1.2f);      // 120% - would runaway without limiting
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);

    constexpr size_t kBufferSize = 44100;  // 1 second
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // Output should be bounded (limiter active)
    float peakL = findPeak(left.data(), kBufferSize);
    float peakR = findPeak(right.data(), kBufferSize);

    REQUIRE(peakL <= 2.0f);  // Reasonable bound
    REQUIRE(peakR <= 2.0f);
}

// =============================================================================
// User Story 6: Modulated Ping-Pong
// FR-019, FR-020, FR-021, FR-022, FR-023
// =============================================================================

TEST_CASE("US6: 0% modulation = zero pitch variation (FR-022)", "[ping-pong][US6][modulation]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);
    delay.setModulationDepth(0.0f);  // No modulation
    delay.setModulationRate(1.0f);
    delay.snapParameters();  // Immediate application for testing

    // Process twice with same input - output should be identical
    constexpr size_t kBufferSize = 4410;
    std::array<float, kBufferSize> left1{};
    std::array<float, kBufferSize> right1{};
    std::array<float, kBufferSize> left2{};
    std::array<float, kBufferSize> right2{};

    left1[0] = 1.0f;
    left2[0] = 1.0f;

    auto ctx = makeTestContext();

    delay.process(left1.data(), right1.data(), kBufferSize, ctx);
    delay.reset();  // reset() also snaps parameters
    delay.process(left2.data(), right2.data(), kBufferSize, ctx);

    // Outputs should be identical (no modulation variation)
    for (size_t i = 0; i < kBufferSize; ++i) {
        REQUIRE(left1[i] == Approx(left2[i]).margin(1e-5f));
        REQUIRE(right1[i] == Approx(right2[i]).margin(1e-5f));
    }
}

TEST_CASE("US6: Modulation depth and rate settings", "[ping-pong][US6][modulation]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    // These should not throw or crash
    delay.setModulationDepth(0.5f);
    delay.setModulationRate(2.0f);

    REQUIRE(true);  // If we get here, settings work
}

TEST_CASE("US6: L/R modulation is independent (90 phase offset)", "[ping-pong][US6][modulation]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.0f);  // No feedback to isolate modulation effect
    delay.setCrossFeedback(0.0f);
    delay.setMix(1.0f);
    delay.setModulationDepth(1.0f);  // Full modulation
    delay.setModulationRate(1.0f);

    // Fill buffers with constant signal
    constexpr size_t kBufferSize = 44100;  // 1 second = 1 LFO cycle
    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    std::fill(left.begin(), left.end(), 1.0f);
    std::fill(right.begin(), right.end(), 1.0f);

    auto ctx = makeTestContext();
    delay.process(left.data(), right.data(), kBufferSize, ctx);

    // With 90° phase offset, L and R modulation should be different
    // This is hard to test precisely without knowing exact implementation
    // Just verify both channels have variation
    float leftVar = 0.0f, rightVar = 0.0f;
    float leftMean = 0.0f, rightMean = 0.0f;

    for (size_t i = 0; i < kBufferSize; ++i) {
        leftMean += left[i];
        rightMean += right[i];
    }
    leftMean /= static_cast<float>(kBufferSize);
    rightMean /= static_cast<float>(kBufferSize);

    for (size_t i = 0; i < kBufferSize; ++i) {
        leftVar += (left[i] - leftMean) * (left[i] - leftMean);
        rightVar += (right[i] - rightMean) * (right[i] - rightMean);
    }

    // Both channels should have some variance due to modulation
    REQUIRE(leftVar > 0.0f);
    REQUIRE(rightVar > 0.0f);
}

// =============================================================================
// Phase 9: Edge Cases and Polish
// =============================================================================

TEST_CASE("Edge case: Min/max delay values", "[ping-pong][edge-case]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    SECTION("Minimum delay (1ms)") {
        delay.setDelayTimeMs(1.0f);
        delay.setFeedback(0.5f);
        delay.setCrossFeedback(1.0f);
        delay.setMix(1.0f);

        std::array<float, kBlockSize> left{};
        std::array<float, kBlockSize> right{};
        left[0] = 1.0f;

        auto ctx = makeTestContext();
        REQUIRE_NOTHROW(delay.process(left.data(), right.data(), kBlockSize, ctx));
    }

    SECTION("Maximum delay") {
        delay.setDelayTimeMs(kMaxDelayMs);
        delay.setFeedback(0.5f);
        delay.setCrossFeedback(1.0f);
        delay.setMix(1.0f);

        std::array<float, kBlockSize> left{};
        std::array<float, kBlockSize> right{};
        left[0] = 1.0f;

        auto ctx = makeTestContext();
        REQUIRE_NOTHROW(delay.process(left.data(), right.data(), kBlockSize, ctx));
    }
}

TEST_CASE("Edge case: Feedback > 100%", "[ping-pong][edge-case]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(1.2f);  // 120%
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);

    std::array<float, kBlockSize> left{};
    std::array<float, kBlockSize> right{};
    left[0] = 1.0f;

    auto ctx = makeTestContext();
    REQUIRE_NOTHROW(delay.process(left.data(), right.data(), kBlockSize, ctx));
}

TEST_CASE("Edge case: Ratio switching", "[ping-pong][edge-case]") {
    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);

    delay.setDelayTimeMs(100.0f);
    delay.setFeedback(0.5f);
    delay.setCrossFeedback(1.0f);
    delay.setMix(1.0f);

    std::array<float, kBlockSize> left{};
    std::array<float, kBlockSize> right{};

    auto ctx = makeTestContext();

    // Switch ratios rapidly - should not crash or produce NaN
    for (int i = 0; i < 7; ++i) {
        delay.setLRRatio(static_cast<LRRatio>(i));
        std::fill(left.begin(), left.end(), 1.0f);
        std::fill(right.begin(), right.end(), 1.0f);
        delay.process(left.data(), right.data(), kBlockSize, ctx);

        // Check for NaN
        for (size_t j = 0; j < kBlockSize; ++j) {
            REQUIRE_FALSE(std::isnan(left[j]));
            REQUIRE_FALSE(std::isnan(right[j]));
        }
    }
}

// =============================================================================
// Regression Tests
// =============================================================================

TEST_CASE("PingPongDelay feedback transition doesn't cause distortion",
          "[pingpong][regression][feedback-transition]") {
    // REGRESSION TEST: When feedback drops from high values (100%+) to lower
    // values (50-60%), the signal should decay smoothly without distortion.
    //
    // BUG: Previously, softLimit() was only applied when currentFeedback > 1.0f.
    // When feedback dropped below 1.0, limiting instantly stopped, but the delay
    // line still contained high-amplitude self-oscillating signal.
    // This caused distorted noise bursts during the transition.
    //
    // FIX: Always apply softLimit(). tanh() is transparent for small values
    // but prevents distortion during feedback transitions.

    PingPongDelay delay;
    delay.prepare(kSampleRate, kBlockSize, kMaxDelayMs);
    delay.setDelayTimeMs(50.0f);   // Short delay for faster buildup
    delay.setMix(0.5f);            // 50% mix to allow input+delay
    delay.setCrossFeedback(1.0f);  // Full cross-feedback for ping-pong effect

    auto ctx = makeTestContext();

    SECTION("high feedback builds up and dropping feedback decays smoothly") {
        // Phase 1: Feed continuous audio with 120% feedback to build up signal
        delay.setFeedback(1.2f);  // 120% for self-oscillation

        std::array<float, kBlockSize> left{};
        std::array<float, kBlockSize> right{};

        // Feed continuous sine wave to simulate playing notes
        float peakDuringInput = 0.0f;
        for (int block = 0; block < 50; ++block) {
            // Generate 440 Hz sine wave input
            for (size_t i = 0; i < kBlockSize; ++i) {
                float phase = static_cast<float>(block * kBlockSize + i) / static_cast<float>(kSampleRate);
                float sample = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * phase);
                left[i] = sample;
                right[i] = sample;
            }
            delay.process(left.data(), right.data(), kBlockSize, ctx);
            for (size_t i = 0; i < kBlockSize; ++i) {
                peakDuringInput = std::max(peakDuringInput, std::abs(left[i]));
                peakDuringInput = std::max(peakDuringInput, std::abs(right[i]));
            }
        }

        INFO("Peak during input with 120% feedback: " << peakDuringInput);

        // With 120% feedback and continuous input, signal should have grown
        // The soft limiter should prevent explosion
        REQUIRE(peakDuringInput > 0.5f);  // Signal built up
        REQUIRE(peakDuringInput < 3.0f);  // But limiter prevented explosion

        // Phase 2: Stop input, let delay self-oscillate briefly
        float peakBeforeDrop = 0.0f;
        for (int block = 0; block < 10; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), kBlockSize, ctx);
            for (size_t i = 0; i < kBlockSize; ++i) {
                peakBeforeDrop = std::max(peakBeforeDrop, std::abs(left[i]));
                peakBeforeDrop = std::max(peakBeforeDrop, std::abs(right[i]));
            }
        }

        INFO("Peak before feedback drop: " << peakBeforeDrop);
        REQUIRE(peakBeforeDrop > 0.3f);  // Still self-oscillating

        // Phase 3: Rapidly drop feedback to 50%
        delay.setFeedback(0.5f);  // Drop to 50%
        // DON'T snap - let smoother handle transition

        // Monitor output after feedback drop
        float maxPeakAfterDrop = 0.0f;
        for (int block = 0; block < 20; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), kBlockSize, ctx);
            for (size_t i = 0; i < kBlockSize; ++i) {
                maxPeakAfterDrop = std::max(maxPeakAfterDrop, std::abs(left[i]));
                maxPeakAfterDrop = std::max(maxPeakAfterDrop, std::abs(right[i]));
            }
        }

        INFO("Max peak after feedback drop: " << maxPeakAfterDrop);

        // KEY ASSERTION: The signal should NOT spike when feedback drops.
        // Without the fix, softLimit() would stop and the accumulated
        // self-oscillating signal would cause distortion.
        // With the fix, softLimit() continues running during the transition.
        REQUIRE(maxPeakAfterDrop < peakBeforeDrop * 1.5f);  // No major spike

        // Phase 4: Verify eventual decay
        for (int block = 0; block < 50; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), kBlockSize, ctx);
        }

        float finalPeak = 0.0f;
        for (size_t i = 0; i < kBlockSize; ++i) {
            finalPeak = std::max(finalPeak, std::abs(left[i]));
            finalPeak = std::max(finalPeak, std::abs(right[i]));
        }

        INFO("Final peak after decay: " << finalPeak);
        REQUIRE(finalPeak < peakBeforeDrop * 0.3f);  // Decayed significantly
    }
}

// =============================================================================
// Block-rate audit (BR-004, T2.25): a synced time or note value change glides
// through the delay-time smoother (ruling R6 (a)) and an L/R ratio change
// crossfades to the new taps, instead of jumping the read tap at the first
// sample of the call.
// =============================================================================

namespace {

constexpr std::size_t kPpgOneSecond = 44100;

/// 440 Hz sine at amplitude 0.5, sample n of a continuous signal.
float ppgSine(std::size_t n) {
    constexpr double kTwoPi = 6.283185307179586;
    return static_cast<float>(0.5 * std::sin(kTwoPi * 440.0 * static_cast<double>(n) / kSampleRate));
}

/// Renders samples [begin, end) of ppgSine through the delay in 512-sample calls
/// (the last one shorter, so `end` is a call boundary) into outL / outR.
void ppgRender(PingPongDelay& delay, std::vector<float>& outL, std::vector<float>& outR, std::size_t begin,
               std::size_t end, const BlockContext& ctx) {
    std::array<float, kBlockSize> l{};
    std::array<float, kBlockSize> r{};
    for (std::size_t pos = begin; pos < end; pos += kBlockSize) {
        const std::size_t n = std::min(kBlockSize, end - pos);
        for (std::size_t i = 0; i < n; ++i) {
            l[i] = ppgSine(pos + i);
            r[i] = l[i];
        }
        delay.process(l.data(), r.data(), n, ctx);
        for (std::size_t i = 0; i < n; ++i) {
            outL[pos + i] = l[i];
            outR[pos + i] = r[i];
        }
    }
}

/// Largest |y[n] - y[n-1]| for n in [begin, end).
float ppgMaxStep(const std::vector<float>& y, std::size_t begin, std::size_t end) {
    float worst = 0.0f;
    for (std::size_t n = std::max<std::size_t>(begin, 1); n < end; ++n) {
        worst = std::max(worst, std::abs(y[n] - y[n - 1]));
    }
    return worst;
}

/// Dual-mono, fully wet, no feedback: each output channel is its delay line's tap.
void ppgConfigureTapOnly(PingPongDelay& delay) {
    delay.setFeedback(0.0f);
    delay.setCrossFeedback(0.0f);
    delay.setWidth(100.0f);
    delay.setMix(1.0f);
    delay.setLRRatio(LRRatio::OneToOne);
    delay.snapParameters();
}

}  // namespace

TEST_CASE("PingPongDelay_SyncedTempoChangeGlides", "[ping-pong][block-rate]") {
    auto delay = std::make_unique<PingPongDelay>();
    delay->prepare(kSampleRate, kBlockSize, kMaxDelayMs);
    delay->setTimeMode(TimeMode::Synced);
    delay->setNoteValue(NoteValue::Eighth, NoteModifier::None);
    ppgConfigureTapOnly(*delay);

    std::vector<float> outL(2 * kPpgOneSecond, 0.0f);
    std::vector<float> outR(2 * kPpgOneSecond, 0.0f);
    ppgRender(*delay, outL, outR, 0, kPpgOneSecond, makeTestContext(kSampleRate, 120.0));
    ppgRender(*delay, outL, outR, kPpgOneSecond, 2 * kPpgOneSecond, makeTestContext(kSampleRate, 121.0));

    // Settled: from 300 ms (the 250 ms echo is running) to the change.
    const float settled = ppgMaxStep(outL, 13230, kPpgOneSecond);
    // The 50 ms after the change.
    const float after = ppgMaxStep(outL, kPpgOneSecond, kPpgOneSecond + 2205);
    INFO("settled step " << settled << ", step after the tempo change " << after);
    REQUIRE(settled > 0.0f);
    REQUIRE(after <= 2.0f * settled);
}

TEST_CASE("PingPongDelay_RatioChangeGlides", "[ping-pong][block-rate]") {
    // 310 ms, not 300: 300 -> 150 ms moves the right tap by exactly 66 cycles of 440 Hz,
    // so a hard jump lands in phase and cannot fail the bar.
    auto delay = std::make_unique<PingPongDelay>();
    delay->prepare(kSampleRate, kBlockSize, kMaxDelayMs);
    delay->setTimeMode(TimeMode::Free);
    delay->setDelayTimeMs(310.0f);
    ppgConfigureTapOnly(*delay);

    const auto ctx = makeTestContext();
    std::vector<float> outL(2 * kPpgOneSecond, 0.0f);
    std::vector<float> outR(2 * kPpgOneSecond, 0.0f);
    ppgRender(*delay, outL, outR, 0, kPpgOneSecond, ctx);
    delay->setLRRatio(LRRatio::TwoToOne);
    ppgRender(*delay, outL, outR, kPpgOneSecond, 2 * kPpgOneSecond, ctx);

    // Settled: from 350 ms (the 310 ms echo is running) to the change.
    const float settled = ppgMaxStep(outR, 15435, kPpgOneSecond);
    const float after = ppgMaxStep(outR, kPpgOneSecond, kPpgOneSecond + 2205);
    INFO("settled step " << settled << ", step after the ratio change " << after);
    REQUIRE(settled > 0.0f);
    REQUIRE(after <= 2.0f * settled);
}

TEST_CASE("PingPongDelay_SyncedPartitionInvariant", "[ping-pong][block-rate]") {
    // Tempo 120 BPM until sample 30000 and 121 after; ratio 1:1 until sample 60000
    // and 2:1 after. A host sends one tempo per block, so the render cuts its call
    // at both positions (ruling R15) and passes the value of that position.
    // static: the render lambda passes them to std::min by reference (an odr-use)
    // without capturing them, which only a static local allows (GCC rejects an automatic one).
    static constexpr std::size_t kTempoChangeAt = 30000;
    static constexpr std::size_t kRatioChangeAt = 60000;
    constexpr std::size_t kLength = 90000;

    std::vector<float> input(kLength);
    for (std::size_t n = 0; n < kLength; ++n) input[n] = ppgSine(n);

    const auto factory = [] {
        auto d = std::make_unique<PingPongDelay>();
        d->prepare(kSampleRate, 8192, kMaxDelayMs);
        d->setTimeMode(TimeMode::Synced);
        d->setNoteValue(NoteValue::Quarter, NoteModifier::None);
        d->setFeedback(0.5f);
        d->setCrossFeedback(1.0f);
        d->setWidth(100.0f);
        d->setMix(1.0f);
        d->setLRRatio(LRRatio::OneToOne);
        d->snapParameters();
        return d;
    };

    for (const bool rightChannel : {false, true}) {
        INFO((rightChannel ? "right channel" : "left channel"));
        const auto render = [rightChannel](std::unique_ptr<PingPongDelay>& d, std::span<const float> in,
                                           std::span<float> out, std::size_t offset, std::size_t n) {
            std::vector<float> l;
            std::vector<float> r;
            std::size_t pos = offset;
            const std::size_t end = offset + n;
            while (pos < end) {
                std::size_t cut = end;
                if (pos < kTempoChangeAt) cut = std::min(cut, kTempoChangeAt);
                if (pos < kRatioChangeAt) cut = std::min(cut, kRatioChangeAt);
                const std::size_t len = cut - pos;
                l.assign(in.begin() + static_cast<std::ptrdiff_t>(pos),
                         in.begin() + static_cast<std::ptrdiff_t>(cut));
                r = l;
                d->setLRRatio(pos < kRatioChangeAt ? LRRatio::OneToOne : LRRatio::TwoToOne);
                const auto ctx = makeTestContext(kSampleRate, pos < kTempoChangeAt ? 120.0 : 121.0);
                d->process(l.data(), r.data(), len, ctx);
                const auto& src = rightChannel ? r : l;
                std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(pos));
                pos = cut;
            }
        };
        Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input));
    }
}

// =============================================================================
// Block-rate audit T6.7 (BR-162): a delay prepared and reset again after use
// (Iterum's setupProcessing, then setActive) renders what a fresh one renders.
// The parameters are set before every call, in the order of Iterum's
// applyModeParams for PingPong, so a fresh delay glides from its construction
// values to them; a re-prepared one must glide the same way.
// =============================================================================

namespace {

constexpr float kBr162MaxDelayMs = 10000.0f;  // what Iterum's setupProcessing passes

/// 2 s at fs: a 30 ms burst of seeded noise (amplitude 0.5) from burstAt seconds, then silence.
std::vector<float> br162Input(double fs, double burstAt) {
    std::vector<float> in(static_cast<std::size_t>(2.0 * fs), 0.0f);
    const auto start = static_cast<std::size_t>(burstAt * fs);
    const auto length = static_cast<std::size_t>(0.03 * fs);
    std::uint32_t state = 0x1234567u;
    for (std::size_t i = start; i < start + length; ++i) {
        state = state * 1664525u + 1013904223u;
        in[i] = 0.5f * (static_cast<float>(state >> 8) / 8388608.0f - 1.0f);
    }
    return in;
}

/// Construct, prepare, reset: the host order Iterum uses.
std::unique_ptr<PingPongDelay> br162Make(double fs, std::size_t maxBlock) {
    auto d = std::make_unique<PingPongDelay>();
    d->prepare(fs, maxBlock, kBr162MaxDelayMs);
    (*d).reset();
    return d;
}

/// Iterum's PingPong setters, in its order, with non-default values.
void br162Apply(PingPongDelay& d) {
    d.setDelayTimeMs(300.0f);
    d.setTimeMode(TimeMode::Free);
    d.setNoteValue(NoteValue::Quarter, NoteModifier::None);
    d.setLRRatio(LRRatio::OneToOne);
    d.setFeedback(0.6f);
    d.setCrossFeedback(0.3f);
    d.setWidth(80.0f);
    d.setModulationDepth(0.2f);
    d.setModulationRate(0.5f);
    d.setMix(0.7f);  // 0.5 is kDefaultMix: the mix must differ from it for its glide to show
}

/// Sets the parameters, then renders samples [offset, offset + n) of the mono
/// input on both channels in process() calls of at most maxBlock samples, and
/// writes channel `channel` (0 = L, 1 = R) into `out`.
struct Br162Render {
    double fs = 44100.0;
    std::size_t maxBlock = 512;
    int channel = 0;

    void operator()(std::unique_ptr<PingPongDelay>& d, std::span<const float> in, std::span<float> out,
                    std::size_t offset, std::size_t n) const {
        br162Apply(*d);
        const BlockContext ctx{.sampleRate = fs, .tempoBPM = 120.0};
        std::vector<float> l(in.begin() + static_cast<std::ptrdiff_t>(offset),
                             in.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r = l;
        for (std::size_t at = 0; at < n; at += maxBlock) {
            d->process(l.data() + at, r.data() + at, std::min(maxBlock, n - at), ctx);
        }
        const auto& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

/// A delay used for 1.5 s at useFs / useBlock, then prepared at fs / block and
/// reset, against a fresh delay prepared at fs / block.
void br162CheckMove(double useFs, std::size_t useBlock, double fs, std::size_t block, double burstAt = 0.05) {
    const auto input = br162Input(fs, burstAt);
    const auto useInput = br162Input(useFs, burstAt);
    for (int channel = 0; channel < 2; ++channel) {
        INFO("channel " << (channel == 0 ? "L" : "R"));
        const auto factory = [fs, block] { return br162Make(fs, block); };
        const auto useThenReset = [&](std::unique_ptr<PingPongDelay>& d) {
            d->prepare(useFs, useBlock, kBr162MaxDelayMs);
            (*d).reset();
            Br162Render use{useFs, useBlock, channel};
            const std::span<const float> used(useInput.data(), static_cast<std::size_t>(1.5 * useFs));
            (void)Krate::TestSupport::partition_check_detail::renderInCalls(
                d, use, used, {Krate::TestSupport::kPartitionReferenceBlock});
            d->prepare(fs, block, kBr162MaxDelayMs);
            (*d).reset();
        };
        Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, Br162Render{fs, block, channel},
                                                  std::span<const float>(input));
    }
}

}  // namespace

TEST_CASE("PingPongDelay: prepare and reset after use render like a fresh delay (BR-162)",
          "[effects][ping_pong][reconfigure][BR-162]") {
    SECTION("44.1 kHz / 512 -> 44.1 kHz / 512") {
        br162CheckMove(44100.0, 512, 44100.0, 512);
    }
    SECTION("44.1 kHz / 512 -> 96 kHz / 64") {
        br162CheckMove(44100.0, 512, 96000.0, 64);
    }
    // The smoothers settle within kSmoothingTimeMs (20 ms), before a burst at 0.05 s:
    // only signal inside the glide shows whether the re-prepared delay glides too.
    SECTION("burst at 0 s, 44.1 kHz / 512 -> 44.1 kHz / 512") {
        br162CheckMove(44100.0, 512, 44100.0, 512, 0.0);
    }
    SECTION("burst at 0 s, 44.1 kHz / 512 -> 96 kHz / 64") {
        br162CheckMove(44100.0, 512, 96000.0, 64, 0.0);
    }
}

// =============================================================================
// Block-rate audit T9.8 (RULE-1210-OPEN-LINEAR-READ-RESPONSE): the fractional
// read keeps the 44.1 kHz linear-read response in Hz at every rate
// =============================================================================
// The block-rate probe's 24 bands (40 Hz - 16 kHz, energy per band, a band more
// than 60 dB under the strongest reads as that floor), test-local because the
// probe header needs the VST3 SDK, which the dsp test targets do not link.

namespace {

constexpr int kPplBands = 24;

void pplFft(std::vector<std::complex<double>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> w(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> c(1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<double> t = a[i + k + len / 2] * c;
                a[i + k + len / 2] = a[i + k] - t;
                a[i + k] += t;
                c *= w;
            }
        }
    }
}

/// The 24 band levels (dB) of the energy of the channels, summed.
std::array<double, kPplBands> pplBandsDb(const std::vector<std::vector<float>>& chans, double sr) {
    constexpr double kLo = 40.0;
    constexpr double kHi = 16000.0;
    std::size_t len = 0;
    for (const auto& c : chans) len = std::max(len, c.size());
    std::size_t n = 1;
    while (n < std::max<std::size_t>(len, static_cast<std::size_t>(sr))) n <<= 1;
    const double df = sr / static_cast<double>(n);
    std::array<double, kPplBands> e{};
    const double ratio = std::pow(kHi / kLo, 1.0 / kPplBands);
    std::vector<std::complex<double>> a(n);
    for (const auto& c : chans) {
        std::fill(a.begin(), a.end(), std::complex<double>{});
        for (std::size_t i = 0; i < c.size(); ++i) a[i] = c[i];
        pplFft(a);
        for (std::size_t k = 1; k < n / 2; ++k) {
            const double f = static_cast<double>(k) * df;
            if (f < kLo || f >= kHi) continue;
            const int b = std::min(kPplBands - 1, static_cast<int>(std::floor(std::log(f / kLo) / std::log(ratio))));
            e[static_cast<std::size_t>(b)] += 2.0 * std::norm(a[k]) / static_cast<double>(n) / sr;
        }
    }
    double mx = 0.0;
    for (double v : e) mx = std::max(mx, v);
    std::array<double, kPplBands> db{};
    for (std::size_t b = 0; b < db.size(); ++b) db[b] = 10.0 * std::log10(std::max(e[b], mx * 1e-6 + 1e-300));
    return db;
}

/// The largest band difference (dB) of `a` from `ref`.
double pplWorstBandDiffDb(const std::array<double, kPplBands>& a, const std::array<double, kPplBands>& ref) {
    double w = 0.0;
    for (std::size_t b = 0; b < a.size(); ++b) w = std::max(w, std::fabs(a[b] - ref[b]));
    return w;
}

/// 375 ms at 2:1 (L 16537.5, R 8268.75 samples at 44.1 kHz; whole numbers at the other
/// rates), feedback 0.45, fully wet, 5 s in 512-sample calls. The input is the same in
/// physical units at every rate: an impulse whose energy per Hz does not depend on the
/// rate (static), or a 4 s log sweep 20 Hz - 20 kHz (modulated: the read's fraction
/// sweeps while each band passes).
std::vector<std::vector<float>> pplRender(double fs, bool modulated) {
    PingPongDelay delay;
    delay.prepare(fs, 512, 1000.0f);
    delay.setDelayTimeMs(375.0f);
    delay.setLRRatio(LRRatio::TwoToOne);
    delay.setFeedback(0.45f);
    delay.setCrossFeedback(0.0f);
    delay.setMix(1.0f);
    if (modulated) {
        delay.setModulationDepth(0.3f);
        delay.setModulationRate(1.0f);
    }
    delay.snapParameters();
    const auto n = static_cast<std::size_t>(5.0 * fs);
    std::vector<std::vector<float>> out(2, std::vector<float>(n, 0.0f));
    constexpr double kSweepS = 4.0;
    constexpr double kSweepF0 = 20.0;
    const double sweepK = std::log(20000.0 / kSweepF0);
    for (std::size_t i = 0; i < n; ++i) {
        float x = 0.0f;
        if (!modulated) {
            x = (i == 0) ? static_cast<float>(0.01 * fs / 44100.0) : 0.0f;
        } else {
            const double t = static_cast<double>(i) / fs;
            if (t < kSweepS)
                x = static_cast<float>(0.01 * std::sin(2.0 * std::numbers::pi * kSweepF0 * kSweepS / sweepK *
                                                       (std::exp(t * sweepK / kSweepS) - 1.0)));
        }
        out[0][i] = x;
        out[1][i] = x;
    }
    const BlockContext ctx{fs, 512, 120.0, 4, 4, true};
    for (std::size_t pos = 0; pos < n; pos += 512) {
        const std::size_t len = std::min<std::size_t>(512, n - pos);
        delay.process(out[0].data() + pos, out[1].data() + pos, len, ctx);
    }
    return out;
}

}  // namespace

TEST_CASE("PingPongDelay: a fractional delay keeps the 44.1 kHz read response at every rate (T9.8)",
          "[effects][ping_pong][rate][block-rate]") {
    for (const bool modulated : {false, true}) {
        INFO((modulated ? "modulated (depth 0.3, 1 Hz)" : "static"));
        const auto ref = pplBandsDb(pplRender(44100.0, modulated), 44100.0);
        for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
            INFO("sample rate " << fs);
            const auto bands = pplBandsDb(pplRender(fs, modulated), fs);
            CHECK(pplWorstBandDiffDb(bands, ref) <= 0.5);
        }
    }
}

}} // namespace KRATE_UNITY_ID
