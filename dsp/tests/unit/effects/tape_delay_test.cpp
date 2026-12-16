// ==============================================================================
// Layer 4: User Feature - TapeDelay Tests
// ==============================================================================
// Tests for the TapeDelay user feature (classic tape echo emulation).
// Follows test-first development per Constitution Principle XII.
//
// Feature: 024-tape-delay
// Layer: 4 (User Feature)
// Reference: specs/024-tape-delay/spec.md
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <krate/dsp/effects/tape_delay.h>
#include <krate/dsp/primitives/fft.h>
#include <spectral_analysis.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// Phase 2: Foundational Component Tests
// =============================================================================

TEST_CASE("TapeHead default construction", "[features][tape-delay][tape-head]") {
    TapeHead head;

    SECTION("default values") {
        REQUIRE(head.ratio == Approx(1.0f));
        REQUIRE(head.levelDb == Approx(0.0f));
        REQUIRE(head.pan == Approx(0.0f));
        REQUIRE(head.enabled == true);
    }
}

TEST_CASE("TapeHead configurable construction", "[features][tape-delay][tape-head]") {
    SECTION("head at 1.5x ratio") {
        TapeHead head{1.5f, -6.0f, -50.0f, true};
        REQUIRE(head.ratio == Approx(1.5f));
        REQUIRE(head.levelDb == Approx(-6.0f));
        REQUIRE(head.pan == Approx(-50.0f));
        REQUIRE(head.enabled == true);
    }

    SECTION("disabled head") {
        TapeHead head{2.0f, 0.0f, 50.0f, false};
        REQUIRE(head.enabled == false);
    }
}

TEST_CASE("MotorController basic functionality", "[features][tape-delay][motor-controller]") {
    MotorController motor;

    SECTION("default state") {
        // Not prepared yet, should have reasonable defaults
        REQUIRE(motor.getCurrentDelayMs() >= 0.0f);
    }

    SECTION("prepare initializes state") {
        motor.prepare(44100.0f, 512);
        REQUIRE(motor.getCurrentDelayMs() >= 0.0f);
    }
}

TEST_CASE("MotorController delay time management", "[features][tape-delay][motor-controller]") {
    MotorController motor;
    motor.prepare(44100.0f, 512);

    SECTION("setTargetDelayMs sets target") {
        motor.setTargetDelayMs(500.0f);
        REQUIRE(motor.getTargetDelayMs() == Approx(500.0f));
    }

    SECTION("delay smooths over time (inertia)") {
        motor.setTargetDelayMs(0.0f);
        motor.snapToTarget();

        motor.setTargetDelayMs(500.0f);

        // First sample should not be at target (inertia)
        float firstDelay = motor.process();
        REQUIRE(firstDelay < 500.0f);
        REQUIRE(firstDelay > 0.0f);
    }

    SECTION("snapToTarget bypasses inertia") {
        motor.setTargetDelayMs(500.0f);
        motor.snapToTarget();
        REQUIRE(motor.getCurrentDelayMs() == Approx(500.0f));
    }
}

TEST_CASE("MotorController inertia timing", "[features][tape-delay][motor-controller]") {
    MotorController motor;
    motor.prepare(44100.0f, 512);

    SECTION("default inertia time is tape-realistic (200-500ms)") {
        motor.setTargetDelayMs(0.0f);
        motor.snapToTarget();

        motor.setTargetDelayMs(1000.0f);

        // Process for 200ms worth of samples
        const size_t samples200ms = static_cast<size_t>(44100.0f * 0.2f);
        float delay = 0.0f;
        for (size_t i = 0; i < samples200ms; ++i) {
            delay = motor.process();
        }

        // Should be significantly toward target but not there yet
        REQUIRE(delay > 500.0f);  // Past halfway
        REQUIRE(delay < 990.0f);  // Not at target yet
    }

    SECTION("setInertiaTimeMs changes transition speed") {
        motor.setInertiaTimeMs(100.0f);  // Fast inertia
        motor.setTargetDelayMs(0.0f);
        motor.snapToTarget();

        motor.setTargetDelayMs(1000.0f);

        // Process for 100ms
        const size_t samples100ms = static_cast<size_t>(44100.0f * 0.1f);
        float delay = 0.0f;
        for (size_t i = 0; i < samples100ms; ++i) {
            delay = motor.process();
        }

        // With 100ms inertia, should be near target after 100ms
        REQUIRE(delay > 900.0f);
    }
}

TEST_CASE("MotorController reset", "[features][tape-delay][motor-controller]") {
    MotorController motor;
    motor.prepare(44100.0f, 512);

    motor.setTargetDelayMs(500.0f);
    motor.snapToTarget();

    motor.reset();

    // After reset, current should snap to target
    REQUIRE(motor.getCurrentDelayMs() == Approx(motor.getTargetDelayMs()));
}

// =============================================================================
// Phase 3: TapeDelay Construction and Lifecycle Tests
// =============================================================================

TEST_CASE("TapeDelay construction", "[features][tape-delay][lifecycle]") {
    TapeDelay delay;

    SECTION("default construction succeeds") {
        REQUIRE_FALSE(delay.isPrepared());
    }

    SECTION("constants are correct") {
        REQUIRE(TapeDelay::kNumHeads == 3);
        REQUIRE(TapeDelay::kMinDelayMs == Approx(20.0f));
        REQUIRE(TapeDelay::kMaxDelayMs == Approx(5000.0f));
        REQUIRE(TapeDelay::kHeadRatio1 == Approx(1.0f));
        REQUIRE(TapeDelay::kHeadRatio2 == Approx(1.5f));
        REQUIRE(TapeDelay::kHeadRatio3 == Approx(2.0f));
    }
}

TEST_CASE("TapeDelay prepare", "[features][tape-delay][lifecycle]") {
    TapeDelay delay;

    SECTION("prepare marks as prepared") {
        delay.prepare(44100.0, 512, 2000.0f);
        REQUIRE(delay.isPrepared());
    }

    SECTION("prepare accepts various sample rates") {
        delay.prepare(48000.0, 256, 2000.0f);
        REQUIRE(delay.isPrepared());
    }
}

TEST_CASE("TapeDelay reset", "[features][tape-delay][lifecycle]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    delay.setMotorSpeed(500.0f);
    delay.setFeedback(0.5f);

    SECTION("reset clears delay state") {
        delay.reset();
        // After reset, isPrepared should still be true
        REQUIRE(delay.isPrepared());
    }
}

// =============================================================================
// Phase 3: Motor Speed (Delay Time) Tests
// =============================================================================

TEST_CASE("TapeDelay motor speed control", "[features][tape-delay][motor-speed]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("setMotorSpeed sets target delay") {
        delay.setMotorSpeed(500.0f);
        REQUIRE(delay.getTargetDelayMs() == Approx(500.0f));
    }

    SECTION("delay time clamped to valid range") {
        delay.setMotorSpeed(10.0f);  // Below minimum
        REQUIRE(delay.getTargetDelayMs() >= TapeDelay::kMinDelayMs);

        delay.setMotorSpeed(5000.0f);  // Above maximum
        REQUIRE(delay.getTargetDelayMs() <= TapeDelay::kMaxDelayMs);
    }
}

// R-094 (Ruinae audit): the motor speed range follows prepare()'s maxDelayMs up to 5000 ms.
TEST_CASE("TapeDelay motor speed range follows the prepared maximum",
          "[features][tape-delay][motor-speed]") {
    TapeDelay delay;

    SECTION("prepared for 5000 ms, a 3000 ms time is kept") {
        delay.prepare(44100.0, 512, 5000.0f);
        delay.setMotorSpeed(3000.0f);
        REQUIRE(delay.getTargetDelayMs() == Approx(3000.0f));
        delay.setMotorSpeed(9000.0f);
        REQUIRE(delay.getTargetDelayMs() == Approx(5000.0f));
    }

    SECTION("prepared for 2000 ms, the time still stops at 2000 ms") {
        delay.prepare(44100.0, 512, 2000.0f);
        delay.setMotorSpeed(3000.0f);
        REQUIRE(delay.getTargetDelayMs() == Approx(2000.0f));
    }
}

// =============================================================================
// Phase 3: Feedback Tests
// =============================================================================

TEST_CASE("TapeDelay feedback control", "[features][tape-delay][feedback]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("setFeedback stores value") {
        delay.setFeedback(0.5f);
        REQUIRE(delay.getFeedback() == Approx(0.5f));
    }

    SECTION("feedback clamped to valid range") {
        delay.setFeedback(-0.1f);
        REQUIRE(delay.getFeedback() >= 0.0f);

        delay.setFeedback(1.5f);
        REQUIRE(delay.getFeedback() <= 1.2f);
    }
}

// =============================================================================
// Phase 3: Mix Tests
// =============================================================================

TEST_CASE("TapeDelay mix control", "[features][tape-delay][mix]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("setMix stores value") {
        delay.setMix(0.5f);
        REQUIRE(delay.getMix() == Approx(0.5f));
    }

    SECTION("mix clamped to 0-1 range") {
        delay.setMix(-0.1f);
        REQUIRE(delay.getMix() >= 0.0f);

        delay.setMix(1.1f);
        REQUIRE(delay.getMix() <= 1.0f);
    }
}

// =============================================================================
// Phase 3: Basic Processing Tests
// =============================================================================

TEST_CASE("TapeDelay basic processing", "[features][tape-delay][processing]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    std::array<float, 512> left{};
    std::array<float, 512> right{};

    SECTION("process with silence produces silence initially") {
        delay.process(left.data(), right.data(), 512);

        // With no input and no delay built up, output should be near zero
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
            maxOutput = std::max(maxOutput, std::abs(right[i]));
        }
        REQUIRE(maxOutput < 0.001f);
    }

    SECTION("process handles impulse") {
        left[0] = 1.0f;
        right[0] = 1.0f;

        delay.setMotorSpeed(100.0f);  // 100ms delay
        delay.setFeedback(0.5f);
        delay.setMix(1.0f);  // Full wet

        delay.process(left.data(), right.data(), 512);

        // Impulse should appear after delay time
        // At 44100Hz, 100ms = 4410 samples, but we only have 512
        // So no echo should appear yet in this block
        // (This is just a basic smoke test)
        REQUIRE_FALSE(std::isnan(left[511]));
        REQUIRE_FALSE(std::isnan(right[511]));
    }
}

TEST_CASE("TapeDelay mono processing", "[features][tape-delay][processing]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    std::array<float, 512> buffer{};

    SECTION("mono process handles silence") {
        delay.process(buffer.data(), 512);

        for (size_t i = 0; i < 512; ++i) {
            REQUIRE_FALSE(std::isnan(buffer[i]));
        }
    }
}

// =============================================================================
// Phase 4: Wear (Wow/Flutter) Tests
// =============================================================================

TEST_CASE("TapeDelay wear control", "[features][tape-delay][wear]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("setWear stores value") {
        delay.setWear(0.5f);
        REQUIRE(delay.getWear() == Approx(0.5f));
    }

    SECTION("wear clamped to 0-1 range") {
        delay.setWear(-0.1f);
        REQUIRE(delay.getWear() >= 0.0f);

        delay.setWear(1.5f);
        REQUIRE(delay.getWear() <= 1.0f);
    }
}

// =============================================================================
// Phase 5: Saturation Tests
// =============================================================================

TEST_CASE("TapeDelay saturation control", "[features][tape-delay][saturation]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("setSaturation stores value") {
        delay.setSaturation(0.5f);
        REQUIRE(delay.getSaturation() == Approx(0.5f));
    }

    SECTION("saturation clamped to 0-1 range") {
        delay.setSaturation(-0.1f);
        REQUIRE(delay.getSaturation() >= 0.0f);

        delay.setSaturation(1.5f);
        REQUIRE(delay.getSaturation() <= 1.0f);
    }
}

// =============================================================================
// Phase 6: Echo Heads (Multi-Tap) Tests
// =============================================================================

TEST_CASE("TapeDelay head control", "[features][tape-delay][heads]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("heads enabled by default") {
        for (size_t i = 0; i < TapeDelay::kNumHeads; ++i) {
            REQUIRE(delay.isHeadEnabled(i));
        }
    }

    SECTION("setHeadEnabled toggles head") {
        delay.setHeadEnabled(0, false);
        REQUIRE_FALSE(delay.isHeadEnabled(0));

        delay.setHeadEnabled(0, true);
        REQUIRE(delay.isHeadEnabled(0));
    }

    SECTION("setHeadLevel stores value") {
        delay.setHeadLevel(0, -6.0f);
        auto head = delay.getHead(0);
        REQUIRE(head.levelDb == Approx(-6.0f));
    }

    SECTION("setHeadPan stores value") {
        delay.setHeadPan(1, 50.0f);
        auto head = delay.getHead(1);
        REQUIRE(head.pan == Approx(50.0f));
    }

    SECTION("head ratios are fixed") {
        auto head0 = delay.getHead(0);
        auto head1 = delay.getHead(1);
        auto head2 = delay.getHead(2);

        REQUIRE(head0.ratio == Approx(TapeDelay::kHeadRatio1));
        REQUIRE(head1.ratio == Approx(TapeDelay::kHeadRatio2));
        REQUIRE(head2.ratio == Approx(TapeDelay::kHeadRatio3));
    }

    SECTION("out-of-range head index handled gracefully") {
        // Should not crash
        delay.setHeadEnabled(10, true);
        delay.setHeadLevel(10, 0.0f);
        delay.setHeadPan(10, 0.0f);

        // Querying out of range returns safe defaults
        REQUIRE_FALSE(delay.isHeadEnabled(10));
    }

    SECTION("getActiveHeadCount returns correct count") {
        delay.setHeadEnabled(0, true);
        delay.setHeadEnabled(1, true);
        delay.setHeadEnabled(2, false);
        REQUIRE(delay.getActiveHeadCount() == 2);
    }
}

// =============================================================================
// Phase 7: Age/Degradation Tests
// =============================================================================

TEST_CASE("TapeDelay age control", "[features][tape-delay][age]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("setAge stores value") {
        delay.setAge(0.5f);
        REQUIRE(delay.getAge() == Approx(0.5f));
    }

    SECTION("age clamped to 0-1 range") {
        delay.setAge(-0.1f);
        REQUIRE(delay.getAge() >= 0.0f);

        delay.setAge(1.5f);
        REQUIRE(delay.getAge() <= 1.0f);
    }
}

// =============================================================================
// Phase 8: Motor Inertia Tests
// =============================================================================

TEST_CASE("TapeDelay motor inertia", "[features][tape-delay][motor-inertia]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("setMotorInertia stores value") {
        delay.setMotorInertia(300.0f);
        // No getter, but verify it doesn't crash
    }

    SECTION("isTransitioning detects motor changes") {
        delay.setMotorSpeed(200.0f);
        delay.reset();  // Snap to target

        delay.setMotorSpeed(500.0f);
        REQUIRE(delay.isTransitioning());
    }
}

// =============================================================================
// Phase 9: Edge Case Tests
// =============================================================================

TEST_CASE("TapeDelay edge case: all heads disabled", "[features][tape-delay][edge-case]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("processing works with all heads disabled") {
        // Disable all heads
        delay.setHeadEnabled(0, false);
        delay.setHeadEnabled(1, false);
        delay.setHeadEnabled(2, false);

        REQUIRE(delay.getActiveHeadCount() == 0);

        // Process should still work without crashing
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;
        right[0] = 1.0f;

        delay.process(left.data(), right.data(), 512);

        // Should produce valid output (no NaN)
        for (size_t i = 0; i < 512; ++i) {
            REQUIRE_FALSE(std::isnan(left[i]));
            REQUIRE_FALSE(std::isnan(right[i]));
        }
    }
}

TEST_CASE("TapeDelay edge case: high feedback self-oscillation", "[features][tape-delay][edge-case]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("feedback >100% produces controlled output") {
        delay.setMotorSpeed(100.0f);  // Short delay
        delay.setFeedback(1.2f);      // >100% feedback (FR-030)
        delay.setMix(1.0f);           // Full wet

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;  // Impulse
        right[0] = 1.0f;

        // Process multiple blocks to allow feedback to build
        for (int block = 0; block < 10; ++block) {
            delay.process(left.data(), right.data(), 512);
        }

        // Output should not explode to infinity (SC-007: controlled self-oscillation)
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
            maxOutput = std::max(maxOutput, std::abs(right[i]));
        }

        // Should be finite and reasonably bounded (not infinite)
        REQUIRE_FALSE(std::isinf(maxOutput));
        REQUIRE_FALSE(std::isnan(maxOutput));
    }

    SECTION("feedback at maximum (120%) is clamped") {
        delay.setFeedback(1.5f);  // Above max
        REQUIRE(delay.getFeedback() <= 1.2f);
    }
}

TEST_CASE("TapeDelay edge case: parameter smoothing", "[features][tape-delay][edge-case]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("mix parameter changes are smooth") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Fill with constant signal
        for (auto& s : left) s = 1.0f;
        for (auto& s : right) s = 1.0f;

        delay.setMix(0.0f);  // Dry
        delay.reset();       // Snap smoothers

        // Jump to 100% wet
        delay.setMix(1.0f);

        // Process a block
        delay.process(left.data(), right.data(), 512);

        // Output should not contain clicks (abrupt changes)
        // Check that consecutive samples don't differ too much
        float maxDiff = 0.0f;
        for (size_t i = 1; i < 512; ++i) {
            maxDiff = std::max(maxDiff, std::abs(left[i] - left[i - 1]));
        }

        // Smoothed parameter should not create abrupt jumps
        // With 20ms smoothing at 44.1kHz, first sample change is ~0.68
        // but subsequent samples should be smoother. A value >1.0 would
        // indicate no smoothing at all (instant jump from 0 to 1).
        REQUIRE(maxDiff < 1.0f);
    }
}

// =============================================================================
// FR-007: Wow Rate Scales with Motor Speed Tests
// =============================================================================

TEST_CASE("FR-007: Wow rate scales inversely with Motor Speed", "[features][tape-delay][wow-rate]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("slow motor (long delay) produces slower wow rate") {
        delay.setMotorSpeed(2000.0f);  // Maximum delay = slowest tape
        delay.setWear(0.5f);           // Enable wow/flutter

        // Slow tape should have slower wow rate
        // Typical tape wow rate: 0.3-0.6 Hz at normal speed
        // At slowest speed, wow rate should be ~0.15-0.3 Hz
        float wowRate = delay.getWowRate();
        REQUIRE(wowRate < 0.5f);
        REQUIRE(wowRate >= 0.1f);
    }

    SECTION("fast motor (short delay) produces faster wow rate") {
        delay.setMotorSpeed(100.0f);   // Short delay = fast tape
        delay.setWear(0.5f);           // Enable wow/flutter

        // Fast tape should have faster wow rate
        // At fastest speed, wow rate should be ~1.0-2.0 Hz
        float wowRate = delay.getWowRate();
        REQUIRE(wowRate > 0.8f);
        REQUIRE(wowRate <= 3.0f);
    }

    SECTION("wow rate changes proportionally with motor speed") {
        delay.setWear(0.5f);

        delay.setMotorSpeed(500.0f);
        float rateAtMedium = delay.getWowRate();

        delay.setMotorSpeed(1000.0f);  // Half speed = slower tape
        float rateAtSlow = delay.getWowRate();

        delay.setMotorSpeed(250.0f);   // Double speed = faster tape
        float rateAtFast = delay.getWowRate();

        // Faster tape should have higher wow rate
        REQUIRE(rateAtFast > rateAtMedium);
        REQUIRE(rateAtMedium > rateAtSlow);
    }

    SECTION("wow rate at zero wear is still calculated but not audible") {
        delay.setMotorSpeed(500.0f);
        delay.setWear(0.0f);

        // Rate calculation should still work even at zero wear
        float wowRate = delay.getWowRate();
        REQUIRE(wowRate > 0.0f);  // Rate is calculated
    }
}

// =============================================================================
// FR-023: Splice Artifacts Tests
// =============================================================================

TEST_CASE("FR-023: Splice artifacts at tape loop point", "[features][tape-delay][splice]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("splice artifacts disabled by default") {
        REQUIRE_FALSE(delay.isSpliceEnabled());
    }

    SECTION("splice artifacts can be enabled/disabled") {
        delay.setSpliceEnabled(true);
        REQUIRE(delay.isSpliceEnabled());

        delay.setSpliceEnabled(false);
        REQUIRE_FALSE(delay.isSpliceEnabled());
    }

    SECTION("splice intensity can be set") {
        delay.setSpliceIntensity(0.5f);
        REQUIRE(delay.getSpliceIntensity() == Approx(0.5f));
    }

    SECTION("splice intensity clamped to 0-1 range") {
        delay.setSpliceIntensity(-0.1f);
        REQUIRE(delay.getSpliceIntensity() >= 0.0f);

        delay.setSpliceIntensity(1.5f);
        REQUIRE(delay.getSpliceIntensity() <= 1.0f);
    }

    SECTION("splice artifacts occur at tape loop interval") {
        delay.reset();
        delay.setMotorSpeed(100.0f);    // 100ms delay = 4410 samples at 44.1kHz
        delay.setSpliceEnabled(true);
        delay.setSpliceIntensity(1.0f); // Full intensity
        delay.setWear(0.0f);            // Disable wow/flutter
        delay.setSaturation(0.0f);      // Disable saturation
        delay.setAge(0.0f);             // Disable hiss
        delay.setMix(1.0f);             // Full wet
        delay.snapParameters();

        // Process silence - splice artifacts should appear periodically
        const size_t totalSamples = 44100;  // 1 second = 10 loop points at 100ms
        std::vector<float> left(totalSamples, 0.0f);
        std::vector<float> right(totalSamples, 0.0f);

        delay.process(left.data(), right.data(), totalSamples);

        // Count peaks that could be splice transients
        size_t peakCount = 0;
        const float threshold = 0.001f;  // Small threshold for splice clicks
        for (size_t i = 1; i < totalSamples; ++i) {
            if (std::abs(left[i]) > threshold && std::abs(left[i]) > std::abs(left[i - 1])) {
                peakCount++;
                // Skip ahead to avoid counting the same peak multiple times
                i += 100;
            }
        }

        // At 100ms loop, we expect ~10 splice points in 1 second
        // Allow some tolerance (8-12)
        REQUIRE(peakCount >= 5);
        REQUIRE(peakCount <= 15);
    }

    SECTION("splice artifacts absent when disabled") {
        delay.reset();
        delay.setMotorSpeed(100.0f);
        delay.setSpliceEnabled(false);  // Disabled
        delay.setMix(1.0f);
        delay.setWear(0.0f);
        delay.setSaturation(0.0f);
        delay.setAge(0.0f);
        delay.snapParameters();

        const size_t totalSamples = 4410;  // One loop
        std::vector<float> left(totalSamples, 0.0f);
        std::vector<float> right(totalSamples, 0.0f);

        delay.process(left.data(), right.data(), totalSamples);

        // With splice disabled and all other character off, output should be near silent
        float maxOutput = 0.0f;
        for (size_t i = 0; i < totalSamples; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
        }
        REQUIRE(maxOutput < 0.001f);
    }
}

// =============================================================================
// Signal Flow: Feedback Network Tests (BUG FIX VALIDATION)
// =============================================================================
// These tests verify that the FeedbackNetwork is actually being used.
// The bug: FeedbackNetwork was configured but never processed.

TEST_CASE("TapeDelay feedback produces multiple repeats", "[features][tape-delay][feedback][signal-flow]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("impulse with feedback produces multiple decaying echoes") {
        // Set up: short delay so we can see multiple echoes in a reasonable buffer
        delay.reset();
        delay.setMotorSpeed(50.0f);  // 50ms delay = 2205 samples at 44.1kHz
        delay.setFeedback(0.5f);     // 50% feedback - each repeat is half amplitude
        delay.setMix(1.0f);          // Full wet
        delay.setWear(0.0f);         // Disable wow/flutter
        delay.setSaturation(0.0f);   // Disable saturation
        delay.setAge(0.0f);          // Disable degradation

        // Disable extra heads so we only test feedback, not multi-tap
        delay.setHeadEnabled(1, false);
        delay.setHeadEnabled(2, false);

        // Need to snap motor to target immediately
        delay.snapParameters();

        // Create input buffer with impulse
        const size_t bufferSize = 22050;  // 500ms = enough for ~10 repeats at 50ms
        std::vector<float> left(bufferSize, 0.0f);
        std::vector<float> right(bufferSize, 0.0f);
        left[0] = 1.0f;   // Impulse
        right[0] = 1.0f;

        // Process
        delay.process(left.data(), right.data(), bufferSize);

        // Verify we get echoes at expected positions
        // At 50ms delay and 44100Hz: echo at sample 2205, 4410, 6615, ...
        const size_t delaySamples = 2205;

        // Find peaks in the output
        std::vector<float> peakAmplitudes;
        for (size_t i = 0; i < bufferSize; i += delaySamples) {
            // Search for peak near expected echo position
            float maxInRegion = 0.0f;
            size_t searchStart = (i > 100) ? i - 100 : 0;
            size_t searchEnd = std::min(i + 100, bufferSize);
            for (size_t j = searchStart; j < searchEnd; ++j) {
                maxInRegion = std::max(maxInRegion, std::abs(left[j]));
            }
            if (maxInRegion > 0.01f) {
                peakAmplitudes.push_back(maxInRegion);
            }
        }

        // With 50% feedback, we should get at least 3-4 audible echoes
        // (1.0 -> 0.5 -> 0.25 -> 0.125 -> 0.0625...)
        REQUIRE(peakAmplitudes.size() >= 3);

        // Verify echoes are decaying (each should be smaller than previous)
        for (size_t i = 1; i < peakAmplitudes.size(); ++i) {
            REQUIRE(peakAmplitudes[i] < peakAmplitudes[i - 1]);
        }
    }

    SECTION("zero feedback produces only one echo") {
        delay.reset();
        delay.setMotorSpeed(50.0f);
        delay.setFeedback(0.0f);     // No feedback
        delay.setMix(1.0f);
        delay.setWear(0.0f);
        delay.setSaturation(0.0f);
        delay.setAge(0.0f);
        delay.setHeadEnabled(1, false);
        delay.setHeadEnabled(2, false);
        delay.snapParameters();

        const size_t bufferSize = 11025;  // 250ms
        std::vector<float> left(bufferSize, 0.0f);
        std::vector<float> right(bufferSize, 0.0f);
        left[0] = 1.0f;
        right[0] = 1.0f;

        delay.process(left.data(), right.data(), bufferSize);

        // Count significant peaks after the first echo
        const size_t delaySamples = 2205;
        size_t echoCount = 0;
        for (size_t i = delaySamples + 500; i < bufferSize; i += delaySamples) {
            float maxInRegion = 0.0f;
            size_t searchStart = (i > 100) ? i - 100 : 0;
            size_t searchEnd = std::min(i + 100, bufferSize);
            for (size_t j = searchStart; j < searchEnd; ++j) {
                maxInRegion = std::max(maxInRegion, std::abs(left[j]));
            }
            if (maxInRegion > 0.05f) {  // Significant echo
                echoCount++;
            }
        }

        // With zero feedback, there should be no additional echoes after first
        REQUIRE(echoCount == 0);
    }

    SECTION("higher feedback produces more audible repeats") {
        // reset() returns every setting to its construction value, so each run sets them all again
        const auto resetAndSet = [&delay](float feedback) {
            delay.reset();
            delay.setMotorSpeed(50.0f);
            delay.setMix(1.0f);
            delay.setWear(0.0f);
            delay.setSaturation(0.0f);
            delay.setAge(0.0f);
            delay.setHeadEnabled(1, false);
            delay.setHeadEnabled(2, false);
            delay.setFeedback(feedback);
            delay.snapParameters();
        };

        const size_t bufferSize = 22050;
        const size_t delaySamples = 2205;

        // Test with low feedback
        resetAndSet(0.25f);
        std::vector<float> lowFbLeft(bufferSize, 0.0f);
        std::vector<float> lowFbRight(bufferSize, 0.0f);
        lowFbLeft[0] = 1.0f;
        lowFbRight[0] = 1.0f;
        delay.process(lowFbLeft.data(), lowFbRight.data(), bufferSize);

        // Test with high feedback
        resetAndSet(0.75f);
        std::vector<float> highFbLeft(bufferSize, 0.0f);
        std::vector<float> highFbRight(bufferSize, 0.0f);
        highFbLeft[0] = 1.0f;
        highFbRight[0] = 1.0f;
        delay.process(highFbLeft.data(), highFbRight.data(), bufferSize);

        // Count audible echoes for each
        auto countEchoes = [&](const std::vector<float>& buffer) {
            size_t count = 0;
            for (size_t i = delaySamples; i < bufferSize; i += delaySamples) {
                float maxInRegion = 0.0f;
                size_t searchStart = (i > 100) ? i - 100 : 0;
                size_t searchEnd = std::min(i + 100, bufferSize);
                for (size_t j = searchStart; j < searchEnd; ++j) {
                    maxInRegion = std::max(maxInRegion, std::abs(buffer[j]));
                }
                if (maxInRegion > 0.02f) {
                    count++;
                }
            }
            return count;
        };

        size_t lowFbEchoes = countEchoes(lowFbLeft);
        size_t highFbEchoes = countEchoes(highFbLeft);

        // Higher feedback should produce more audible echoes
        REQUIRE(highFbEchoes > lowFbEchoes);
    }
}

TEST_CASE("TapeDelay produces delayed output", "[features][tape-delay][signal-flow]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("impulse appears at correct delay time") {
        delay.reset();
        delay.setMotorSpeed(100.0f);  // 100ms delay
        delay.setFeedback(0.0f);
        delay.setMix(1.0f);           // Full wet to see only delayed signal
        delay.setWear(0.0f);
        delay.setSaturation(0.0f);
        delay.setAge(0.0f);
        delay.setHeadEnabled(1, false);
        delay.setHeadEnabled(2, false);
        delay.snapParameters();

        // Need enough samples to see the echo (100ms = 4410 samples)
        const size_t bufferSize = 8820;  // 200ms
        std::vector<float> left(bufferSize, 0.0f);
        std::vector<float> right(bufferSize, 0.0f);
        left[0] = 1.0f;
        right[0] = 1.0f;

        delay.process(left.data(), right.data(), bufferSize);

        // Find the peak (echo position)
        size_t peakPos = 0;
        float peakValue = 0.0f;
        for (size_t i = 1000; i < bufferSize; ++i) {  // Skip initial samples
            if (std::abs(left[i]) > peakValue) {
                peakValue = std::abs(left[i]);
                peakPos = i;
            }
        }

        // Expected echo at ~4410 samples (100ms at 44.1kHz)
        // Allow ±5% tolerance for motor inertia and interpolation
        const size_t expectedPos = 4410;
        const size_t tolerance = 220;  // 5ms tolerance

        // Echo should be significant (attenuation through processing chain is normal)
        REQUIRE(peakValue > 0.2f);
        REQUIRE(peakPos >= expectedPos - tolerance);
        REQUIRE(peakPos <= expectedPos + tolerance);
    }
}

// =============================================================================
// REGRESSION TESTS: Dry/Wet Mix Bug Fix
// =============================================================================
// These tests prevent reintroduction of a critical bug where the dry signal
// was being read AFTER TapManager had overwritten the buffers with wet signal.
// Result was that mix=50% still produced 100% wet output.
//
// Bug fix: Save dry signal to temp buffers BEFORE processing, then use
// saved dry signal for mixing.
// =============================================================================

TEST_CASE("REGRESSION: Dry/wet mix parameter works correctly", "[features][tape-delay][mix][regression]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    // Use long delay so wet signal doesn't appear in our test buffer
    delay.reset();
    delay.setMotorSpeed(500.0f);  // 500ms delay
    delay.setFeedback(0.0f);
    delay.setWear(0.0f);
    delay.setSaturation(0.0f);
    delay.setAge(0.0f);
    delay.setHeadEnabled(1, false);
    delay.setHeadEnabled(2, false);

    SECTION("Mix=0 (dry): output equals input exactly") {
        delay.setMix(0.0f);  // 100% dry
        delay.snapParameters();

        // Create input with known values
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        for (size_t i = 0; i < 512; ++i) {
            left[i] = 0.5f;
            right[i] = 0.5f;
        }

        delay.process(left.data(), right.data(), 512);

        // At mix=0, output should equal input (no wet signal yet, delay is 500ms)
        for (size_t i = 0; i < 512; ++i) {
            REQUIRE(left[i] == Approx(0.5f).margin(0.01f));
            REQUIRE(right[i] == Approx(0.5f).margin(0.01f));
        }
    }

    SECTION("Mix=1 (wet): dry signal is completely absent") {
        delay.setMix(1.0f);  // 100% wet
        delay.snapParameters();

        // Input constant signal
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        for (size_t i = 0; i < 512; ++i) {
            left[i] = 0.5f;
            right[i] = 0.5f;
        }

        delay.process(left.data(), right.data(), 512);

        // At mix=1, output should be near zero (no delayed signal yet)
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
            maxOutput = std::max(maxOutput, std::abs(right[i]));
        }
        // Should be nearly silent (only wet, which hasn't arrived yet)
        REQUIRE(maxOutput < 0.05f);
    }

    SECTION("Mix=0.5: both dry and wet present with correct proportions") {
        delay.setMix(0.5f);  // 50% dry, 50% wet
        delay.snapParameters();

        // Input constant signal
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        for (size_t i = 0; i < 512; ++i) {
            left[i] = 1.0f;
            right[i] = 1.0f;
        }

        delay.process(left.data(), right.data(), 512);

        // At mix=0.5: output = 0.5*dry + 0.5*wet
        // Wet is ~0 (delay hasn't arrived), so output ≈ 0.5*1.0 = 0.5
        // Allow for parameter smoothing
        float avgOutput = 0.0f;
        for (size_t i = 256; i < 512; ++i) {  // Skip first half for smoothing
            avgOutput += left[i];
        }
        avgOutput /= 256.0f;

        // Should be approximately 0.5 (half of dry signal)
        // THE BUG: Before fix, this was ~0 because dry was overwritten
        REQUIRE(avgOutput == Approx(0.5f).margin(0.1f));
    }
}

TEST_CASE("REGRESSION: Dry signal passes through immediately", "[features][tape-delay][mix][regression]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    delay.reset();
    delay.setMotorSpeed(100.0f);  // 100ms delay = 4410 samples
    delay.setFeedback(0.0f);
    delay.setMix(0.5f);  // 50/50 mix
    delay.setWear(0.0f);
    delay.setSaturation(0.0f);
    delay.setAge(0.0f);
    delay.setHeadEnabled(1, false);
    delay.setHeadEnabled(2, false);
    delay.snapParameters();

    SECTION("Impulse produces immediate output (dry path)") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;  // Impulse at sample 0
        right[0] = 1.0f;

        delay.process(left.data(), right.data(), 512);

        // The dry portion of the impulse should appear at sample 0
        // (not delayed by 100ms like the wet portion)
        // With 50% mix and unity gain: output[0] ≈ 0.5 * 1.0 + 0.5 * 0 = 0.5
        // THE BUG: Before fix, output[0] was ~0 because dry signal was lost
        REQUIRE(left[0] > 0.3f);  // Should have significant immediate output
        REQUIRE(right[0] > 0.3f);
    }

    SECTION("Wet echo appears at correct delay time while dry passes immediately") {
        const size_t bufferSize = 8820;  // 200ms worth of samples
        std::vector<float> left(bufferSize, 0.0f);
        std::vector<float> right(bufferSize, 0.0f);
        left[0] = 1.0f;  // Impulse
        right[0] = 1.0f;

        delay.process(left.data(), right.data(), bufferSize);

        // Check for immediate dry response at sample 0
        REQUIRE(left[0] > 0.3f);

        // Check for delayed wet response around sample 4410 (100ms)
        // Find peak in delayed region
        float peakValue = 0.0f;
        for (size_t i = 4000; i < 5000; ++i) {
            peakValue = std::max(peakValue, std::abs(left[i]));
        }
        // Should have echo (wet portion arriving at delay time)
        REQUIRE(peakValue > 0.1f);
    }
}

TEST_CASE("REGRESSION: Mono processing dry/wet mix works", "[features][tape-delay][mix][mono][regression]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    delay.reset();
    delay.setMotorSpeed(500.0f);  // Long delay
    delay.setFeedback(0.0f);
    delay.setWear(0.0f);
    delay.setSaturation(0.0f);
    delay.setAge(0.0f);
    delay.setHeadEnabled(1, false);
    delay.setHeadEnabled(2, false);

    SECTION("Mono: Mix=0 passes dry signal") {
        delay.setMix(0.0f);
        delay.snapParameters();

        std::array<float, 512> buffer{};
        for (auto& s : buffer) s = 0.5f;

        delay.process(buffer.data(), 512);

        // At mix=0, output should equal input
        for (size_t i = 100; i < 512; ++i) {  // Skip initial smoothing
            REQUIRE(buffer[i] == Approx(0.5f).margin(0.01f));
        }
    }

    SECTION("Mono: Mix=0.5 produces half amplitude (dry only, wet hasn't arrived)") {
        delay.setMix(0.5f);
        delay.snapParameters();

        std::array<float, 512> buffer{};
        for (auto& s : buffer) s = 1.0f;

        delay.process(buffer.data(), 512);

        // At mix=0.5, output ≈ 0.5 (dry portion only)
        float avgOutput = 0.0f;
        for (size_t i = 256; i < 512; ++i) {
            avgOutput += buffer[i];
        }
        avgOutput /= 256.0f;

        REQUIRE(avgOutput == Approx(0.5f).margin(0.1f));
    }
}

// =============================================================================
// FR-024: Age Control Affects Artifact Intensity
// =============================================================================

TEST_CASE("FR-024: Age control affects splice artifact intensity", "[features][tape-delay][age-splice]") {
    TapeDelay delay;
    delay.prepare(44100.0, 512, 2000.0f);

    SECTION("Age at 0% produces no splice artifacts") {
        delay.setAge(0.0f);
        delay.setSpliceEnabled(true);

        // At Age=0, even with splice enabled, intensity should be zero
        REQUIRE(delay.getSpliceIntensity() == Approx(0.0f));
    }

    SECTION("Age increase raises splice artifact intensity") {
        delay.setSpliceEnabled(true);

        delay.setAge(0.5f);
        float intensity50 = delay.getSpliceIntensity();

        delay.setAge(1.0f);
        float intensity100 = delay.getSpliceIntensity();

        // Higher age = higher intensity
        REQUIRE(intensity100 > intensity50);
        REQUIRE(intensity50 > 0.0f);
    }

    SECTION("Age at 100% produces maximum artifact intensity") {
        delay.setSpliceEnabled(true);
        delay.setAge(1.0f);

        // At Age=100%, splice intensity should be at or near maximum
        REQUIRE(delay.getSpliceIntensity() >= 0.8f);
    }

    SECTION("Age simultaneously affects hiss, rolloff, and artifacts") {
        // reset() returns every setting to its construction value, so each run sets them all again
        const auto resetAndSet = [&delay](float age) {
            delay.reset();
            delay.setSpliceEnabled(true);
            delay.setMotorSpeed(500.0f);
            delay.setMix(1.0f);
            delay.setAge(age);
            delay.snapParameters();
        };

        // At Age=0, minimal degradation
        resetAndSet(0.0f);

        std::vector<float> clean(4410, 0.0f);
        clean[0] = 1.0f;  // Impulse
        std::vector<float> cleanR(4410, 0.0f);
        cleanR[0] = 1.0f;
        delay.process(clean.data(), cleanR.data(), 4410);

        // At Age=100%, maximum degradation
        resetAndSet(1.0f);

        std::vector<float> aged(4410, 0.0f);
        aged[0] = 1.0f;
        std::vector<float> agedR(4410, 0.0f);
        agedR[0] = 1.0f;
        delay.process(aged.data(), agedR.data(), 4410);

        // Aged signal should have more noise (higher RMS in silent sections)
        float cleanNoise = 0.0f;
        float agedNoise = 0.0f;
        // Check samples after initial transient
        for (size_t i = 1000; i < 4410; ++i) {
            cleanNoise += clean[i] * clean[i];
            agedNoise += aged[i] * aged[i];
        }

        // Aged should have more residual noise/artifacts
        REQUIRE(agedNoise > cleanNoise);
    }
}

// =============================================================================
// Spectral Analysis Tests - Tape Saturation Characteristics
// =============================================================================

TEST_CASE("TapeDelay spectral analysis: saturation creates harmonics",
          "[tape-delay][aliasing]") {
    using namespace Krate::DSP::TestUtils;

    constexpr float sampleRate = 44100.0f;
    constexpr size_t fftSize = 4096;
    constexpr float testFreq = 1000.0f;
    constexpr float kTwoPi = 6.28318530718f;

    SECTION("high saturation creates more harmonics than low saturation") {
        TapeDelay delayLow;
        delayLow.prepare(sampleRate, 512, 2000.0f);
        delayLow.reset();
        delayLow.setMotorSpeed(100.0f);
        delayLow.setMix(1.0f);
        delayLow.setFeedback(0.0f);  // No feedback to isolate saturation
        delayLow.setSaturation(0.1f);  // Low saturation
        delayLow.setAge(0.0f);  // Minimal age effects
        delayLow.setWear(0.0f);  // No wow/flutter/hiss
        delayLow.setSpliceEnabled(false);
        delayLow.snapParameters();

        TapeDelay delayHigh;
        delayHigh.prepare(sampleRate, 512, 2000.0f);
        delayHigh.reset();
        delayHigh.setMotorSpeed(100.0f);
        delayHigh.setMix(1.0f);
        delayHigh.setFeedback(0.0f);
        delayHigh.setSaturation(0.9f);  // High saturation
        delayHigh.setAge(0.0f);
        delayHigh.setWear(0.0f);  // No wow/flutter/hiss
        delayHigh.setSpliceEnabled(false);
        delayHigh.snapParameters();

        const size_t totalSamples = fftSize * 4;
        std::vector<float> lowL(totalSamples);
        std::vector<float> lowR(totalSamples);
        std::vector<float> highL(totalSamples);
        std::vector<float> highR(totalSamples);

        // Generate high-amplitude sine wave to exercise saturation
        for (size_t i = 0; i < totalSamples; ++i) {
            float sample = 0.9f * std::sin(kTwoPi * testFreq * static_cast<float>(i) / sampleRate);
            lowL[i] = sample;
            lowR[i] = sample;
            highL[i] = sample;
            highR[i] = sample;
        }

        // Process
        for (size_t offset = 0; offset < totalSamples; offset += 512) {
            size_t blockSize = std::min(size_t{512}, totalSamples - offset);
            delayLow.process(lowL.data() + offset, lowR.data() + offset, blockSize);
            delayHigh.process(highL.data() + offset, highR.data() + offset, blockSize);
        }

        // Analyze harmonics in the output
        FFT fft;
        fft.prepare(fftSize);
        std::vector<Complex> spectrumLow(fftSize / 2 + 1);
        std::vector<Complex> spectrumHigh(fftSize / 2 + 1);
        fft.forward(lowL.data() + totalSamples - fftSize, spectrumLow.data());
        fft.forward(highL.data() + totalSamples - fftSize, spectrumHigh.data());

        // Calculate total harmonic power (2nd through 6th harmonic)
        float lowHarmonicPower = 0.0f;
        float highHarmonicPower = 0.0f;
        for (int h = 2; h <= 6; ++h) {
            size_t bin = static_cast<size_t>(testFreq * h * fftSize / sampleRate);
            if (bin < fftSize / 2) {
                lowHarmonicPower += spectrumLow[bin].real * spectrumLow[bin].real +
                                    spectrumLow[bin].imag * spectrumLow[bin].imag;
                highHarmonicPower += spectrumHigh[bin].real * spectrumHigh[bin].real +
                                     spectrumHigh[bin].imag * spectrumHigh[bin].imag;
            }
        }

        float lowHarmonicDb = 10.0f * std::log10(lowHarmonicPower + 1e-20f);
        float highHarmonicDb = 10.0f * std::log10(highHarmonicPower + 1e-20f);

        INFO("Low saturation harmonics: " << lowHarmonicDb << " dB");
        INFO("High saturation harmonics: " << highHarmonicDb << " dB");

        // High saturation should create more harmonics
        REQUIRE(highHarmonicDb > lowHarmonicDb);
    }
}

TEST_CASE("TapeDelay spectral analysis: zero saturation is cleaner",
          "[tape-delay][aliasing]") {
    using namespace Krate::DSP::TestUtils;

    constexpr float sampleRate = 44100.0f;
    constexpr size_t fftSize = 4096;
    constexpr float testFreq = 1000.0f;
    constexpr float kTwoPi = 6.28318530718f;

    TapeDelay delay;
    delay.prepare(sampleRate, 512, 2000.0f);
    delay.reset();
    delay.setMotorSpeed(100.0f);
    delay.setMix(1.0f);
    delay.setFeedback(0.0f);
    delay.setSaturation(0.0f);  // No saturation
    delay.setAge(0.0f);
    delay.setWear(0.0f);  // No wow/flutter/hiss
    delay.setSpliceEnabled(false);
    delay.snapParameters();

    const size_t totalSamples = fftSize * 4;
    std::vector<float> left(totalSamples);
    std::vector<float> right(totalSamples);

    for (size_t i = 0; i < totalSamples; ++i) {
        float sample = 0.9f * std::sin(kTwoPi * testFreq * static_cast<float>(i) / sampleRate);
        left[i] = sample;
        right[i] = sample;
    }

    for (size_t offset = 0; offset < totalSamples; offset += 512) {
        size_t blockSize = std::min(size_t{512}, totalSamples - offset);
        delay.process(left.data() + offset, right.data() + offset, blockSize);
    }

    SECTION("minimal harmonic content at zero saturation") {
        FFT fft;
        fft.prepare(fftSize);
        std::vector<Complex> spectrum(fftSize / 2 + 1);
        fft.forward(left.data() + totalSamples - fftSize, spectrum.data());

        size_t fundBin = static_cast<size_t>(testFreq * fftSize / sampleRate);
        float fundPower = spectrum[fundBin].real * spectrum[fundBin].real +
                          spectrum[fundBin].imag * spectrum[fundBin].imag;

        // Calculate harmonic power
        float harmonicPower = 0.0f;
        for (int h = 2; h <= 5; ++h) {
            size_t bin = static_cast<size_t>(testFreq * h * fftSize / sampleRate);
            if (bin < fftSize / 2) {
                harmonicPower += spectrum[bin].real * spectrum[bin].real +
                                 spectrum[bin].imag * spectrum[bin].imag;
            }
        }

        float fundDb = 10.0f * std::log10(fundPower + 1e-20f);
        float harmDb = 10.0f * std::log10(harmonicPower + 1e-20f);

        INFO("Fundamental power: " << fundDb << " dB");
        INFO("Harmonic power: " << harmDb << " dB");

        // Harmonics should be significantly below fundamental
        // (TapeDelay has some internal processing that may add minor harmonics)
        REQUIRE(fundDb > harmDb + 15.0f);
    }
}

// TapeDelay saved its dry signal in a 4096-sample stack buffer and mixed only those samples (until 2026-11): every
// sample of a longer block stayed 100 % wet whatever the Mix.
TEST_CASE("TapeDelay mixes every sample of a block longer than 4096", "[features][tape-delay][mix]") {
    constexpr size_t kLong = 8192;
    TapeDelay delay;
    delay.prepare(44100.0, kLong, 2000.0f);
    delay.reset();
    delay.setMotorSpeed(300.0f);
    delay.setFeedback(0.5f);
    delay.setMix(0.0f);
    delay.snapParameters();

    std::vector<float> left(kLong);
    std::vector<float> right(kLong);
    for (size_t i = 0; i < kLong; ++i) {
        left[i] = 0.5f * std::sin(0.01f * static_cast<float>(i));
        right[i] = 0.5f * std::cos(0.013f * static_cast<float>(i));
    }
    const std::vector<float> inL = left;
    const std::vector<float> inR = right;
    delay.process(left.data(), right.data(), kLong);

    float worst = 0.0f;
    for (size_t i = 0; i < kLong; ++i) {
        worst = std::max({worst, std::abs(left[i] - inL[i]), std::abs(right[i] - inR[i])});
    }
    INFO("largest |out - dry| at Mix 0 " << worst);
    CHECK(worst < 1e-4f);
}

// =============================================================================
// Tape hiss is silent at Wear 0 and Age 0 (R-154, fix plan T3.6a)
// =============================================================================
// The hiss sat at -80 dB with Wear and Age both at 0, so a Tape delay never reached digital silence. It is now off
// there; any Wear or Age above 0 keeps the old -80 + wear*40 + age*10 dB curve.

namespace {

constexpr double kHissSampleRate = 48000.0;
constexpr size_t kHissBlock = 512;

void prepareHissProbe(TapeDelay& delay) {
    delay.prepare(kHissSampleRate, kHissBlock, 2000.0f);
    delay.setMotorSpeed(50.0f);
    delay.setSaturation(0.0f);
    delay.setMix(1.0f);
    delay.setFeedback(0.0f);
    delay.setHeadEnabled(0, true);
    delay.setHeadLevel(0, 0.0f);
}

/// Process @p seconds of digital silence; return the RMS of both channels after the first @p skipSeconds.
float hissRmsOnSilence(TapeDelay& delay, double seconds, double skipSeconds) {
    const auto total = static_cast<size_t>(seconds * kHissSampleRate);
    const auto skip = static_cast<size_t>(skipSeconds * kHissSampleRate);
    std::vector<float> left(kHissBlock);
    std::vector<float> right(kHissBlock);
    double sum = 0.0;
    size_t counted = 0;
    for (size_t done = 0; done < total; done += kHissBlock) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), kHissBlock);
        for (size_t i = 0; i < kHissBlock; ++i) {
            if (done + i < skip) continue;
            sum += static_cast<double>(left[i]) * left[i] + static_cast<double>(right[i]) * right[i];
            counted += 2;
        }
    }
    return static_cast<float>(std::sqrt(sum / static_cast<double>(std::max<size_t>(counted, 1))));
}

float toDb(float linear) {
    return 20.0f * std::log10(std::max(linear, 1e-12f));
}

} // namespace

TEST_CASE("TapeDelay is silent at Wear 0 and Age 0 with no input", "[tape-delay][hiss]") {
    SECTION("default state, Wear and Age never set") {
        TapeDelay delay;
        prepareHissProbe(delay);
        const float rms = hissRmsOnSilence(delay, 2.0, 0.5);
        INFO("RMS " << rms << " (" << toDb(rms) << " dBFS)");
        REQUIRE(rms <= 1e-6f);
    }
    SECTION("Wear raised and returned to 0") {
        TapeDelay delay;
        prepareHissProbe(delay);
        delay.setWear(0.5f);
        delay.setWear(0.0f);
        const float rms = hissRmsOnSilence(delay, 2.0, 0.5);
        INFO("RMS " << rms << " (" << toDb(rms) << " dBFS)");
        REQUIRE(rms <= 1e-6f);
    }
}

TEST_CASE("TapeDelay keeps today's hiss once Wear or Age is above 0", "[tape-delay][hiss]") {
    struct Setting {
        float wear;
        float age;
        float baselineDb;  // dBFS RMS, measured on the code before T3.6a (2026-11-22, Windows MSVC Release)
    };
    const std::array<Setting, 4> settings{{
        {0.01f, 0.0f, -87.97f},
        {0.0f, 0.01f, -88.27f},
        {0.5f, 0.0f, -68.37f},
        {1.0f, 1.0f, -38.37f},
    }};
    for (const auto& s : settings) {
        TapeDelay delay;
        prepareHissProbe(delay);
        delay.setWear(s.wear);
        delay.setAge(s.age);
        const float db = toDb(hissRmsOnSilence(delay, 2.0, 0.5));
        INFO("wear " << s.wear << " age " << s.age << ": " << db << " dBFS RMS, baseline " << s.baselineDb);
        CHECK(std::abs(db - s.baselineDb) <= 1.0f);
    }
}

TEST_CASE("TapeDelay hiss switch-on and switch-off do not click", "[tape-delay][hiss]") {
    TapeDelay delay;
    prepareHissProbe(delay);
    // Settle the mix smoother and the delay on silence first
    (void)hissRmsOnSilence(delay, 0.5, 0.0);

    constexpr int kSweepBlocks = 40;
    constexpr int kTailBlocks = 10;
    std::vector<float> left(kHissBlock);
    std::vector<float> right(kHissBlock);
    float prevL = 0.0f;
    float prevR = 0.0f;
    float worst = 0.0f;
    for (int b = 0; b < kSweepBlocks + kTailBlocks; ++b) {
        // 0 -> 0.05 -> 0 over the sweep, then Wear 0 for the tail
        const int up = kSweepBlocks / 2;
        float wear = 0.0f;
        if (b <= up) {
            wear = 0.05f * static_cast<float>(b) / static_cast<float>(up);
        } else if (b < kSweepBlocks) {
            wear = 0.05f * static_cast<float>(kSweepBlocks - 1 - b) / static_cast<float>(kSweepBlocks - 1 - up);
        }
        delay.setWear(wear);
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), kHissBlock);
        for (size_t i = 0; i < kHissBlock; ++i) {
            worst = std::max({worst, std::abs(left[i] - prevL), std::abs(right[i] - prevR)});
            prevL = left[i];
            prevR = right[i];
        }
    }
    INFO("largest sample-to-sample step " << worst << " (" << toDb(worst) << " dBFS)");
    REQUIRE(worst <= 3e-4f);
}

// ==============================================================================
// BR-166: the splice click keeps its 44.1 kHz level and spectrum at every rate
// (block-rate audit bars B2 / B3). The click's spectrum is evaluated on a
// 10 Hz grid by a direct DTFT; the energy is the physical energy per second
// of audio, (1 / fs^2) |X(f)|^2 df, so the rates compare in the same units.
// ==============================================================================

TEST_CASE("BR-166 tape splice click keeps its 44.1 kHz level and spectrum at every rate",
          "[effects][tape][sample_rate]") {
    struct ClickBand {
        double levelDb;
        double centroidHz;
    };
    const auto measureClick = [](double fs) {
        auto tape = std::make_unique<TapeDelay>();
        tape->prepare(fs, 512, 2000.0f);
        tape->setSpliceIntensity(0.9f);  // Splice_Madness
        // 1024 samples hold the click at every rate up to 192 kHz; the
        // accessor returns 0 past the click's end.
        std::vector<double> click(1024);
        for (std::size_t i = 0; i < click.size(); ++i)
            click[i] = static_cast<double>(tape->spliceClickSample(i));

        constexpr double kPi = 3.14159265358979323846;
        double energy = 0.0;
        double weighted = 0.0;
        for (double f = 20.0; f <= 16000.0; f += 10.0) {
            const double w = 2.0 * kPi * f / fs;
            double re = 0.0;
            double im = 0.0;
            for (std::size_t n = 0; n < click.size(); ++n) {
                re += click[n] * std::cos(w * static_cast<double>(n));
                im -= click[n] * std::sin(w * static_cast<double>(n));
            }
            const double p = (re * re + im * im) / (fs * fs);
            energy += p;
            weighted += p * f;
        }
        REQUIRE(energy > 0.0);
        return ClickBand{10.0 * std::log10(energy), weighted / energy};
    };

    const ClickBand ref = measureClick(44100.0);
    for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        const ClickBand c = measureClick(fs);
        INFO("fs " << fs << " Hz: in-band level " << (c.levelDb - ref.levelDb)
                   << " dB against 44.1 kHz, centroid " << c.centroidHz << " Hz against "
                   << ref.centroidHz << " Hz");
        CHECK(std::abs(c.levelDb - ref.levelDb) <= 0.5);
        CHECK(std::abs(c.centroidHz / ref.centroidHz - 1.0) <= 0.05);
    }
}

}} // namespace KRATE_UNITY_ID
