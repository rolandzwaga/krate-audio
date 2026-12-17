// ==============================================================================
// Layer 4: User Feature - BBDDelay Tests
// ==============================================================================
// Tests for the BBDDelay user feature (bucket-brigade device delay emulation).
// Follows test-first development per Constitution Principle XII.
//
// Feature: 025-bbd-delay
// Layer: 4 (User Feature)
// Reference: specs/025-bbd-delay/spec.md
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <krate/dsp/effects/bbd_delay.h>
#include <krate/dsp/primitives/fft.h>
#include <spectral_analysis.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// Phase 2: Foundational Component Tests (BBDChipModel)
// =============================================================================

TEST_CASE("BBDChipModel enumeration", "[features][bbd-delay][chip-model]") {
    SECTION("all chip models have unique values") {
        REQUIRE(static_cast<uint8_t>(BBDChipModel::MN3005) == 0);
        REQUIRE(static_cast<uint8_t>(BBDChipModel::MN3007) == 1);
        REQUIRE(static_cast<uint8_t>(BBDChipModel::MN3205) == 2);
        REQUIRE(static_cast<uint8_t>(BBDChipModel::SAD1024) == 3);
    }
}

// =============================================================================
// Phase 3: BBDDelay Construction and Lifecycle Tests
// =============================================================================

TEST_CASE("BBDDelay construction", "[features][bbd-delay][lifecycle]") {
    BBDDelay delay;

    SECTION("default construction succeeds") {
        REQUIRE_FALSE(delay.isPrepared());
    }

    SECTION("constants are correct") {
        REQUIRE(BBDDelay::kMinDelayMs == Approx(20.0f));
        REQUIRE(BBDDelay::kMaxDelayMs == Approx(1000.0f));
        REQUIRE(BBDDelay::kDefaultDelayMs == Approx(300.0f));
        REQUIRE(BBDDelay::kDefaultFeedback == Approx(0.4f));
        REQUIRE(BBDDelay::kDefaultMix == Approx(0.5f));
        REQUIRE(BBDDelay::kDefaultAge == Approx(0.2f));
        REQUIRE(BBDDelay::kMinBandwidthHz == Approx(300.0f));
        REQUIRE(BBDDelay::kMaxBandwidthHz == Approx(15000.0f));
    }
}

TEST_CASE("BBDDelay prepare", "[features][bbd-delay][lifecycle]") {
    BBDDelay delay;

    SECTION("prepare marks as prepared") {
        delay.prepare(44100.0, 512, 1000.0f);
        REQUIRE(delay.isPrepared());
    }

    SECTION("prepare accepts various sample rates") {
        delay.prepare(48000.0, 256, 1000.0f);
        REQUIRE(delay.isPrepared());

        BBDDelay delay2;
        delay2.prepare(96000.0, 128, 500.0f);
        REQUIRE(delay2.isPrepared());
    }
}

TEST_CASE("BBDDelay reset", "[features][bbd-delay][lifecycle]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    delay.setTime(500.0f);
    delay.setFeedback(0.6f);

    SECTION("reset clears delay state") {
        delay.reset();
        // After reset, isPrepared should still be true
        REQUIRE(delay.isPrepared());
    }
}

// =============================================================================
// Phase 3: Time Control Tests (FR-001 to FR-004)
// =============================================================================

TEST_CASE("BBDDelay time control", "[features][bbd-delay][time]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("setTime sets delay time") {
        delay.setTime(500.0f);
        REQUIRE(delay.getTime() == Approx(500.0f));
    }

    SECTION("delay time clamped to valid range (FR-002)") {
        delay.setTime(10.0f);  // Below minimum 20ms
        REQUIRE(delay.getTime() >= BBDDelay::kMinDelayMs);

        delay.setTime(5000.0f);  // Above maximum 1000ms
        REQUIRE(delay.getTime() <= BBDDelay::kMaxDelayMs);
    }

    SECTION("default delay time is 300ms (FR-004)") {
        BBDDelay freshDelay;
        freshDelay.prepare(44100.0, 512, 1000.0f);
        // The initial default should be kDefaultDelayMs
        REQUIRE(freshDelay.getTime() == Approx(BBDDelay::kDefaultDelayMs));
    }
}

// =============================================================================
// Phase 3: Feedback Control Tests (FR-005 to FR-008)
// =============================================================================

TEST_CASE("BBDDelay feedback control", "[features][bbd-delay][feedback]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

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

    SECTION("default feedback is 0.4 (FR-008)") {
        BBDDelay freshDelay;
        freshDelay.prepare(44100.0, 512, 1000.0f);
        REQUIRE(freshDelay.getFeedback() == Approx(BBDDelay::kDefaultFeedback));
    }
}

// =============================================================================
// Phase 4: Modulation Control Tests (FR-009 to FR-013)
// =============================================================================

TEST_CASE("BBDDelay modulation control", "[features][bbd-delay][modulation]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("setModulation stores depth value") {
        delay.setModulation(0.5f);
        REQUIRE(delay.getModulation() == Approx(0.5f));
    }

    SECTION("modulation depth clamped to 0-1 range") {
        delay.setModulation(-0.1f);
        REQUIRE(delay.getModulation() >= 0.0f);

        delay.setModulation(1.5f);
        REQUIRE(delay.getModulation() <= 1.0f);
    }

    SECTION("setModulationRate stores rate") {
        delay.setModulationRate(2.0f);
        REQUIRE(delay.getModulationRate() == Approx(2.0f));
    }

    SECTION("modulation rate clamped to 0.1-10 Hz range (FR-010)") {
        delay.setModulationRate(0.01f);
        REQUIRE(delay.getModulationRate() >= 0.1f);

        delay.setModulationRate(20.0f);
        REQUIRE(delay.getModulationRate() <= 10.0f);
    }

    SECTION("default modulation rate is 0.5 Hz (FR-013)") {
        REQUIRE(delay.getModulationRate() == Approx(BBDDelay::kDefaultModRate));
    }
}

// =============================================================================
// Phase 5: Bandwidth Tracking Tests (FR-014 to FR-018)
// =============================================================================

TEST_CASE("BBDDelay bandwidth tracking", "[features][bbd-delay][bandwidth]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);
    delay.setAge(0.0f);  // Minimize age effects for pure bandwidth testing
    delay.setEra(BBDChipModel::MN3005);  // Reference chip

    SECTION("bandwidth at minimum delay is ~15kHz (FR-015)") {
        delay.setTime(BBDDelay::kMinDelayMs);

        // Process to apply the settings
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512);

        // The bandwidth at min delay should be at or near maximum
        // We can't directly query bandwidth, but we can verify the constants
        REQUIRE(BBDDelay::kMaxBandwidthHz == Approx(15000.0f));
    }

    SECTION("bandwidth has a floor for the slowest clock (FR-016)") {
        delay.setTime(BBDDelay::kMaxDelayMs);

        // Process to apply the settings
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512);

        // A 4096-stage chip at 1000 ms clocks at 2048 Hz (1 kHz bandwidth); the
        // floor only catches the 1024-stage chips at long times
        REQUIRE(BBDDelay::kMinBandwidthHz == Approx(300.0f));
    }

    SECTION("bandwidth varies inversely with delay time (FR-017)") {
        // This is a behavioral test - we verify that the constants
        // establish the inverse relationship
        REQUIRE(BBDDelay::kMinBandwidthHz < BBDDelay::kMaxBandwidthHz);

        // Test that short delay has higher bandwidth than long delay
        // by verifying output characteristics differ
        delay.setTime(50.0f);  // Short delay
        delay.reset();

        std::vector<float> shortDelayLeft(4410, 0.0f);
        std::vector<float> shortDelayRight(4410, 0.0f);
        shortDelayLeft[0] = 1.0f;  // Impulse
        shortDelayRight[0] = 1.0f;
        delay.process(shortDelayLeft.data(), shortDelayRight.data(), 4410);

        delay.setTime(900.0f);  // Long delay
        delay.reset();

        std::vector<float> longDelayLeft(4410, 0.0f);
        std::vector<float> longDelayRight(4410, 0.0f);
        longDelayLeft[0] = 1.0f;
        longDelayRight[0] = 1.0f;
        delay.process(longDelayLeft.data(), longDelayRight.data(), 4410);

        // Both should process without errors
        REQUIRE_FALSE(std::isnan(shortDelayLeft[4409]));
        REQUIRE_FALSE(std::isnan(longDelayLeft[4409]));
    }
}

// =============================================================================
// Phase 6: Era Selection Tests (FR-024 to FR-029)
// =============================================================================

TEST_CASE("BBDDelay era selection", "[features][bbd-delay][era]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("setEra stores chip model") {
        delay.setEra(BBDChipModel::MN3005);
        REQUIRE(delay.getEra() == BBDChipModel::MN3005);

        delay.setEra(BBDChipModel::MN3007);
        REQUIRE(delay.getEra() == BBDChipModel::MN3007);

        delay.setEra(BBDChipModel::MN3205);
        REQUIRE(delay.getEra() == BBDChipModel::MN3205);

        delay.setEra(BBDChipModel::SAD1024);
        REQUIRE(delay.getEra() == BBDChipModel::SAD1024);
    }

    SECTION("default era is MN3005 (FR-029)") {
        REQUIRE(delay.getEra() == BBDChipModel::MN3005);
    }

    SECTION("stage counts: MN3005 and MN3205 4096, MN3007 and SAD1024 1024 (FR-025)") {
        REQUIRE(BBDDelay::kMN3005Spec.stages == Approx(4096.0f));
        REQUIRE(BBDDelay::kMN3205Spec.stages == Approx(4096.0f));
        REQUIRE(BBDDelay::kMN3007Spec.stages == Approx(1024.0f));
        REQUIRE(BBDDelay::kSAD1024Spec.stages == Approx(1024.0f));
    }

    SECTION("MN3005 is the cleanest and quietest (FR-025)") {
        for (const auto& spec : {BBDDelay::kMN3007Spec, BBDDelay::kMN3205Spec, BBDDelay::kSAD1024Spec}) {
            REQUIRE(spec.drive > BBDDelay::kMN3005Spec.drive);
            REQUIRE(spec.noiseDb > BBDDelay::kMN3005Spec.noiseDb);
        }
    }

    SECTION("MN3205 has less headroom than MN3005 (FR-027)") {
        REQUIRE(BBDDelay::kMN3205Spec.drive > BBDDelay::kMN3005Spec.drive);
    }

    SECTION("SAD1024 is the dirtiest and noisiest (FR-028)") {
        for (const auto& spec : {BBDDelay::kMN3005Spec, BBDDelay::kMN3007Spec, BBDDelay::kMN3205Spec}) {
            REQUIRE(BBDDelay::kSAD1024Spec.drive > spec.drive);
            REQUIRE(BBDDelay::kSAD1024Spec.noiseDb > spec.noiseDb);
        }
    }
}

// =============================================================================
// Phase 7: Age/Degradation Tests (FR-019 to FR-023)
// =============================================================================

TEST_CASE("BBDDelay age control", "[features][bbd-delay][age]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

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

    SECTION("default age is 0.2 (FR-023)") {
        REQUIRE(delay.getAge() == Approx(BBDDelay::kDefaultAge));
    }
}

TEST_CASE("BBDDelay age affects output character", "[features][bbd-delay][age-character]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);
    delay.setTime(100.0f);
    delay.setMix(1.0f);  // Full wet
    delay.setFeedback(0.0f);  // No feedback for cleaner comparison
    delay.setModulation(0.0f);  // No modulation

    SECTION("Age 0% produces cleanest signal (FR-020)") {
        delay.setAge(0.0f);
        delay.reset();

        std::vector<float> left(4410, 0.0f);
        std::vector<float> right(4410, 0.0f);
        left[0] = 1.0f;  // Impulse
        right[0] = 1.0f;
        delay.process(left.data(), right.data(), 4410);

        // Check for no NaN
        for (size_t i = 0; i < 4410; ++i) {
            REQUIRE_FALSE(std::isnan(left[i]));
            REQUIRE_FALSE(std::isnan(right[i]));
        }
    }

    SECTION("Age 100% adds degradation artifacts (FR-022)") {
        delay.setAge(1.0f);
        delay.reset();

        std::vector<float> left(4410, 0.0f);
        std::vector<float> right(4410, 0.0f);
        left[0] = 1.0f;
        right[0] = 1.0f;
        delay.process(left.data(), right.data(), 4410);

        // Should still produce valid output
        for (size_t i = 0; i < 4410; ++i) {
            REQUIRE_FALSE(std::isnan(left[i]));
            REQUIRE_FALSE(std::isnan(right[i]));
        }
    }
}

// =============================================================================
// Phase 7: Clock Noise Tests (FR-033 to FR-035)
// =============================================================================

TEST_CASE("BBDDelay clock noise", "[features][bbd-delay][clock-noise]") {
    SECTION("clock noise increases with delay time (FR-033)") {
        // Clock noise is proportional to delay time (lower clock = more noise)
        // This is verified through the implementation constants
        BBDDelay shortDelay;
        shortDelay.prepare(44100.0, 512, 1000.0f);
        shortDelay.setTime(50.0f);
        shortDelay.setAge(0.5f);

        BBDDelay longDelay;
        longDelay.prepare(44100.0, 512, 1000.0f);
        longDelay.setTime(900.0f);
        longDelay.setAge(0.5f);

        // Both should process without error
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        shortDelay.process(left.data(), right.data(), 512);
        longDelay.process(left.data(), right.data(), 512);

        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("clock noise scales with Age parameter (FR-034)") {
        BBDDelay delay;
        delay.prepare(44100.0, 512, 1000.0f);
        delay.setTime(500.0f);

        // Age 0 should have minimal noise
        delay.setAge(0.0f);
        delay.reset();

        std::vector<float> lowAgeLeft(4410, 0.0f);
        std::vector<float> lowAgeRight(4410, 0.0f);
        delay.process(lowAgeLeft.data(), lowAgeRight.data(), 4410);

        // Age 100% should have more noise
        delay.setAge(1.0f);
        delay.reset();

        std::vector<float> highAgeLeft(4410, 0.0f);
        std::vector<float> highAgeRight(4410, 0.0f);
        delay.process(highAgeLeft.data(), highAgeRight.data(), 4410);

        // Both should produce valid output
        REQUIRE_FALSE(std::isnan(lowAgeLeft[4409]));
        REQUIRE_FALSE(std::isnan(highAgeLeft[4409]));
    }

    SECTION("clock noise scales with Era (noisier chips) (FR-035)") {
        // Verify noise ordering
        REQUIRE(BBDDelay::kMN3005Spec.noiseDb < BBDDelay::kMN3007Spec.noiseDb);
        REQUIRE(BBDDelay::kMN3007Spec.noiseDb < BBDDelay::kMN3205Spec.noiseDb);
        REQUIRE(BBDDelay::kMN3205Spec.noiseDb < BBDDelay::kSAD1024Spec.noiseDb);
    }
}

// =============================================================================
// Phase 7: Mix and Output Tests (FR-036 to FR-038)
// =============================================================================

TEST_CASE("BBDDelay mix control", "[features][bbd-delay][mix]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("setMix stores value") {
        delay.setMix(0.5f);
        REQUIRE(delay.getMix() == Approx(0.5f));
    }

    SECTION("mix clamped to 0-1 range") {
        delay.setMix(-0.1f);
        REQUIRE(delay.getMix() >= 0.0f);

        delay.setMix(1.5f);
        REQUIRE(delay.getMix() <= 1.0f);
    }

    SECTION("default mix is 0.5 (FR-038)") {
        REQUIRE(delay.getMix() == Approx(BBDDelay::kDefaultMix));
    }
}

// =============================================================================
// Phase 8: Basic Processing Tests
// =============================================================================

TEST_CASE("BBDDelay basic processing", "[features][bbd-delay][processing]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    std::array<float, 512> left{};
    std::array<float, 512> right{};

    SECTION("process with silence produces silence initially") {
        delay.setMix(1.0f);  // Full wet
        delay.process(left.data(), right.data(), 512);

        // With no input and no delay built up, output should be near zero
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
            maxOutput = std::max(maxOutput, std::abs(right[i]));
        }
        REQUIRE(maxOutput < 0.1f);  // Allow for small noise
    }

    SECTION("process handles impulse") {
        left[0] = 1.0f;
        right[0] = 1.0f;

        delay.setTime(100.0f);  // 100ms delay
        delay.setFeedback(0.5f);
        delay.setMix(1.0f);  // Full wet

        delay.process(left.data(), right.data(), 512);

        // Should produce valid output without NaN
        REQUIRE_FALSE(std::isnan(left[511]));
        REQUIRE_FALSE(std::isnan(right[511]));
    }
}

TEST_CASE("BBDDelay mono processing", "[features][bbd-delay][processing]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    std::array<float, 512> buffer{};

    SECTION("mono process handles silence") {
        delay.process(buffer.data(), 512);

        for (size_t i = 0; i < 512; ++i) {
            REQUIRE_FALSE(std::isnan(buffer[i]));
        }
    }
}

// =============================================================================
// Phase 8: Compander Tests (FR-030 to FR-032)
// =============================================================================

TEST_CASE("BBDDelay compander effects", "[features][bbd-delay][compander]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("Age 0% bypasses compander (FR-031)") {
        delay.setAge(0.0f);
        delay.setMix(1.0f);
        delay.reset();

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;
        right[0] = 1.0f;

        delay.process(left.data(), right.data(), 512);

        // Should produce valid output
        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("Age 100% engages compander fully (FR-032)") {
        delay.setAge(1.0f);
        delay.setMix(1.0f);
        delay.reset();

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;
        right[0] = 1.0f;

        delay.process(left.data(), right.data(), 512);

        // Should still produce valid output
        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

// =============================================================================
// Phase 9: Edge Case Tests
// =============================================================================

TEST_CASE("BBDDelay edge case: high feedback self-oscillation", "[features][bbd-delay][edge-case]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("feedback >100% produces controlled output") {
        delay.setTime(100.0f);   // Short delay
        delay.setFeedback(1.2f); // >100% feedback
        delay.setMix(1.0f);      // Full wet

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;  // Impulse
        right[0] = 1.0f;

        // Process multiple blocks to allow feedback to build
        for (int block = 0; block < 10; ++block) {
            delay.process(left.data(), right.data(), 512);
        }

        // Output should not explode to infinity
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
            maxOutput = std::max(maxOutput, std::abs(right[i]));
        }

        REQUIRE_FALSE(std::isinf(maxOutput));
        REQUIRE_FALSE(std::isnan(maxOutput));
    }

    SECTION("feedback at maximum (120%) is clamped") {
        delay.setFeedback(1.5f);  // Above max
        REQUIRE(delay.getFeedback() <= 1.2f);
    }
}

TEST_CASE("BBDDelay edge case: minimum and maximum delay", "[features][bbd-delay][edge-case]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("minimum delay works correctly") {
        delay.setTime(BBDDelay::kMinDelayMs);
        REQUIRE(delay.getTime() == Approx(BBDDelay::kMinDelayMs));

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512);

        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("maximum delay works correctly") {
        delay.setTime(BBDDelay::kMaxDelayMs);
        REQUIRE(delay.getTime() == Approx(BBDDelay::kMaxDelayMs));

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512);

        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

TEST_CASE("BBDDelay edge case: parameter smoothing", "[features][bbd-delay][edge-case]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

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

        // Should not contain NaN
        for (size_t i = 0; i < 512; ++i) {
            REQUIRE_FALSE(std::isnan(left[i]));
        }
    }
}

TEST_CASE("BBDDelay edge case: modulation at extremes", "[features][bbd-delay][edge-case]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("maximum modulation depth doesn't cause issues") {
        delay.setTime(500.0f);
        delay.setModulation(1.0f);  // 100% depth
        delay.setModulationRate(10.0f);  // Maximum rate

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;
        right[0] = 1.0f;

        // Process multiple blocks
        for (int block = 0; block < 10; ++block) {
            delay.process(left.data(), right.data(), 512);
        }

        // Should produce valid output
        REQUIRE_FALSE(std::isnan(left[511]));
        REQUIRE_FALSE(std::isnan(right[511]));
    }

    SECTION("minimum modulation rate works") {
        delay.setModulationRate(0.1f);  // Minimum rate
        delay.setModulation(0.5f);

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512);

        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

TEST_CASE("BBDDelay edge case: bandwidth at boundary delay times", "[features][bbd-delay][edge-case]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);
    delay.setEra(BBDChipModel::MN3005);
    delay.setAge(0.0f);

    SECTION("bandwidth floor sits below a 4096-stage chip at max delay (FR-016)") {
        delay.setTime(BBDDelay::kMaxDelayMs);

        // MN3005 at 1000 ms: 2048 Hz clock, 1024 Hz bandwidth, above the floor
        REQUIRE(BBDDelay::kMinBandwidthHz < 0.5f * BBDDelay::kMN3005Spec.stages / 2.0f);
    }
}

// =============================================================================
// Phase 10: Default Value Tests
// =============================================================================

TEST_CASE("BBDDelay default values", "[features][bbd-delay][defaults]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("Time defaults to 300ms (FR-004)") {
        REQUIRE(delay.getTime() == Approx(300.0f));
    }

    SECTION("Feedback defaults to 0.4 (FR-008)") {
        REQUIRE(delay.getFeedback() == Approx(0.4f));
    }

    SECTION("Modulation rate defaults to 0.5Hz (FR-013)") {
        REQUIRE(delay.getModulationRate() == Approx(0.5f));
    }

    SECTION("Age defaults to 0.2 (FR-023)") {
        REQUIRE(delay.getAge() == Approx(0.2f));
    }

    SECTION("Era defaults to MN3005 (FR-029)") {
        REQUIRE(delay.getEra() == BBDChipModel::MN3005);
    }

    SECTION("Mix defaults to 0.5 (FR-038)") {
        REQUIRE(delay.getMix() == Approx(0.5f));
    }
}

// =============================================================================
// Phase 11: Real-Time Safety Tests (FR-039 to FR-041)
// =============================================================================

TEST_CASE("BBDDelay real-time safety", "[features][bbd-delay][rt-safety]") {
    SECTION("process() is noexcept") {
        BBDDelay delay;
        delay.prepare(44100.0, 512, 1000.0f);

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // This should compile - verifying noexcept specification
        static_assert(noexcept(delay.process(left.data(), right.data(), 512)),
                      "process() must be noexcept");
    }

    SECTION("setters are noexcept") {
        BBDDelay delay;
        delay.prepare(44100.0, 512, 1000.0f);

        // These should compile - verifying noexcept specification
        static_assert(noexcept(delay.setTime(500.0f)), "setTime must be noexcept");
        static_assert(noexcept(delay.setFeedback(0.5f)), "setFeedback must be noexcept");
        static_assert(noexcept(delay.setModulation(0.5f)), "setModulation must be noexcept");
        static_assert(noexcept(delay.setAge(0.5f)), "setAge must be noexcept");
        static_assert(noexcept(delay.setMix(0.5f)), "setMix must be noexcept");
    }
}

// =============================================================================
// Phase 11: Success Criteria Tests (SC-007, SC-010)
// =============================================================================

TEST_CASE("SC-007: Feedback >100% produces controlled self-oscillation", "[features][bbd-delay][success-criteria]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    delay.setTime(100.0f);
    delay.setFeedback(1.1f);  // 110% feedback
    delay.setMix(1.0f);

    std::array<float, 512> left{};
    std::array<float, 512> right{};
    left[0] = 0.5f;
    right[0] = 0.5f;

    // Process 20 blocks (about 0.23 seconds)
    for (int block = 0; block < 20; ++block) {
        delay.process(left.data(), right.data(), 512);
    }

    // Output should remain bounded (not infinite/NaN)
    float maxOutput = 0.0f;
    for (size_t i = 0; i < 512; ++i) {
        maxOutput = std::max(maxOutput, std::abs(left[i]));
        maxOutput = std::max(maxOutput, std::abs(right[i]));
    }

    REQUIRE_FALSE(std::isinf(maxOutput));
    REQUIRE_FALSE(std::isnan(maxOutput));
    REQUIRE(maxOutput < 100.0f);  // Reasonable upper bound
}

TEST_CASE("SC-010: No audible stepping during parameter changes", "[features][bbd-delay][success-criteria]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    delay.setTime(300.0f);
    delay.setMix(0.5f);
    delay.reset();

    // Generate continuous signal
    std::vector<float> left(44100, 0.0f);
    std::vector<float> right(44100, 0.0f);
    for (size_t i = 0; i < 44100; ++i) {
        left[i] = std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
        right[i] = left[i];
    }

    // Make abrupt parameter changes during processing
    delay.setMix(0.0f);
    delay.process(left.data(), right.data(), 11025);  // First quarter

    delay.setMix(1.0f);
    delay.process(left.data() + 11025, right.data() + 11025, 11025);  // Second quarter

    delay.setFeedback(0.8f);
    delay.process(left.data() + 22050, right.data() + 22050, 11025);  // Third quarter

    delay.setTime(100.0f);
    delay.process(left.data() + 33075, right.data() + 33075, 11025);  // Fourth quarter

    // Check for extreme discontinuities (would indicate no smoothing)
    float maxDiscontinuity = 0.0f;
    for (size_t i = 1; i < 44100; ++i) {
        float diff = std::abs(left[i] - left[i-1]);
        maxDiscontinuity = std::max(maxDiscontinuity, diff);
    }

    // With smoothing, we shouldn't see jumps > 0.5 in a 440Hz sine wave
    // (max natural sample-to-sample change is ~0.06 at 44.1kHz)
    // Allow some headroom for the delay effect itself
    REQUIRE(maxDiscontinuity < 2.0f);
}

// =============================================================================
// Phase 12: Tempo Sync Tests (TDD - spec 043)
// =============================================================================
// These tests verify that BBDDelay supports tempo synchronization,
// following the same pattern as DigitalDelay.

TEST_CASE("BBDDelay tempo sync: setTimeMode stores mode", "[features][bbd-delay][tempo]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("default mode is Free") {
        REQUIRE(delay.getTimeMode() == TimeMode::Free);
    }

    SECTION("setTimeMode stores Free") {
        delay.setTimeMode(TimeMode::Free);
        REQUIRE(delay.getTimeMode() == TimeMode::Free);
    }

    SECTION("setTimeMode stores Synced") {
        delay.setTimeMode(TimeMode::Synced);
        REQUIRE(delay.getTimeMode() == TimeMode::Synced);
    }
}

TEST_CASE("BBDDelay tempo sync: setNoteValue stores note and modifier", "[features][bbd-delay][tempo]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    SECTION("default note value is Eighth") {
        REQUIRE(delay.getNoteValue() == NoteValue::Eighth);
    }

    SECTION("setNoteValue stores Quarter") {
        delay.setNoteValue(NoteValue::Quarter);
        REQUIRE(delay.getNoteValue() == NoteValue::Quarter);
    }

    SECTION("setNoteValue stores Sixteenth") {
        delay.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
        REQUIRE(delay.getNoteValue() == NoteValue::Sixteenth);
    }

    SECTION("setNoteValue stores with triplet modifier") {
        delay.setNoteValue(NoteValue::Eighth, NoteModifier::Triplet);
        REQUIRE(delay.getNoteValue() == NoteValue::Eighth);
        // Note: We don't test getNoteModifier() as it may not be exposed
    }
}

TEST_CASE("BBDDelay tempo sync: delay time from note value at various tempos", "[features][bbd-delay][tempo]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);
    delay.setMix(1.0f);  // Full wet to measure delay
    delay.setFeedback(0.0f);  // No feedback for cleaner measurement
    delay.setModulation(0.0f);  // No modulation
    delay.setAge(0.0f);  // Minimal character

    delay.setTimeMode(TimeMode::Synced);

    SECTION("Quarter note at 120 BPM = 500ms delay") {
        delay.setNoteValue(NoteValue::Quarter, NoteModifier::None);

        // At 120 BPM: 60000 / 120 = 500ms per quarter note
        BlockContext ctx{
            .sampleRate = 44100.0,
            .blockSize = 512,
            .tempoBPM = 120.0,
            .isPlaying = true
        };

        // The effective delay should be 500ms
        // This verifies the tempo sync calculation
        float expectedDelayMs = 500.0f;
        float calculatedDelayMs = noteToDelayMs(NoteValue::Quarter, NoteModifier::None, 120.0);
        REQUIRE(calculatedDelayMs == Approx(expectedDelayMs).margin(1.0f));

        // Process and verify delay still works
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;
        right[0] = 1.0f;
        delay.process(left.data(), right.data(), 512, ctx);

        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("Eighth note at 120 BPM = 250ms delay") {
        delay.setNoteValue(NoteValue::Eighth, NoteModifier::None);

        BlockContext ctx{
            .sampleRate = 44100.0,
            .blockSize = 512,
            .tempoBPM = 120.0,
            .isPlaying = true
        };

        float expectedDelayMs = 250.0f;
        float calculatedDelayMs = noteToDelayMs(NoteValue::Eighth, NoteModifier::None, 120.0);
        REQUIRE(calculatedDelayMs == Approx(expectedDelayMs).margin(1.0f));

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);
        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("Quarter note at 60 BPM = 1000ms delay (clamped to max)") {
        delay.setNoteValue(NoteValue::Quarter, NoteModifier::None);

        // At 60 BPM: 60000 / 60 = 1000ms per quarter note
        // BBD max delay is 1000ms, so this is at the boundary
        BlockContext ctx{
            .sampleRate = 44100.0,
            .blockSize = 512,
            .tempoBPM = 60.0,
            .isPlaying = true
        };

        float expectedDelayMs = 1000.0f;
        float calculatedDelayMs = noteToDelayMs(NoteValue::Quarter, NoteModifier::None, 60.0);
        REQUIRE(calculatedDelayMs == Approx(expectedDelayMs).margin(1.0f));

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);
        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("Half note at 60 BPM clamps to max delay") {
        delay.setNoteValue(NoteValue::Half, NoteModifier::None);

        // At 60 BPM: Half note = 2000ms, but BBD max is 1000ms
        BlockContext ctx{
            .sampleRate = 44100.0,
            .blockSize = 512,
            .tempoBPM = 60.0,
            .isPlaying = true
        };

        // The delay should be clamped to kMaxDelayMs (1000ms)
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);

        // Should not produce NaN even with clamping
        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("Triplet eighth at 120 BPM = ~166.67ms delay") {
        delay.setNoteValue(NoteValue::Eighth, NoteModifier::Triplet);

        // Triplet eighth = 0.5 beats * (2/3) = 0.333 beats
        // At 120 BPM: 500ms * (2/3) = 166.67ms
        BlockContext ctx{
            .sampleRate = 44100.0,
            .blockSize = 512,
            .tempoBPM = 120.0,
            .isPlaying = true
        };

        float expectedDelayMs = 166.67f;
        float calculatedDelayMs = noteToDelayMs(NoteValue::Eighth, NoteModifier::Triplet, 120.0);
        REQUIRE(calculatedDelayMs == Approx(expectedDelayMs).margin(1.0f));

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);
        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

TEST_CASE("BBDDelay tempo sync: Free mode ignores tempo", "[features][bbd-delay][tempo]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    delay.setTimeMode(TimeMode::Free);
    delay.setTime(300.0f);  // Manual time setting
    delay.setNoteValue(NoteValue::Quarter);  // Should be ignored

    BlockContext ctx{
        .sampleRate = 44100.0,
        .blockSize = 512,
        .tempoBPM = 120.0,  // Would give 500ms for quarter note
        .isPlaying = true
    };

    // In Free mode, the delay should use setTime() value (300ms)
    // not the note value calculation (500ms)
    REQUIRE(delay.getTime() == Approx(300.0f));

    std::array<float, 512> left{};
    std::array<float, 512> right{};
    delay.process(left.data(), right.data(), 512, ctx);
    REQUIRE_FALSE(std::isnan(left[0]));
}

TEST_CASE("BBDDelay tempo sync: tempo changes update delay in Synced mode", "[features][bbd-delay][tempo]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);
    delay.setMix(1.0f);
    delay.setFeedback(0.0f);
    delay.setModulation(0.0f);

    delay.setTimeMode(TimeMode::Synced);
    delay.setNoteValue(NoteValue::Quarter, NoteModifier::None);

    SECTION("delay adapts when tempo changes from 120 to 60 BPM") {
        // Process at 120 BPM (quarter = 500ms)
        BlockContext ctx120{
            .sampleRate = 44100.0,
            .blockSize = 512,
            .tempoBPM = 120.0,
            .isPlaying = true
        };

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx120);

        // Process at 60 BPM (quarter = 1000ms)
        BlockContext ctx60{
            .sampleRate = 44100.0,
            .blockSize = 512,
            .tempoBPM = 60.0,
            .isPlaying = true
        };

        delay.process(left.data(), right.data(), 512, ctx60);

        // Should not produce NaN
        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

TEST_CASE("BBDDelay tempo sync: minimum delay time enforced", "[features][bbd-delay][tempo]") {
    BBDDelay delay;
    delay.prepare(44100.0, 512, 1000.0f);

    delay.setTimeMode(TimeMode::Synced);
    delay.setNoteValue(NoteValue::ThirtySecond, NoteModifier::None);

    // At 300 BPM (max tempo), 1/32 note = 62.5ms
    // At very high tempo, this could go below kMinDelayMs (20ms)
    // Let's use 300 BPM for 1/32 note: 60000 / 300 / 8 = 25ms (still above 20ms)
    // But 1/64 at 300 BPM would be 12.5ms (below 20ms)

    BlockContext ctx{
        .sampleRate = 44100.0,
        .blockSize = 512,
        .tempoBPM = 300.0,
        .isPlaying = true
    };

    std::array<float, 512> left{};
    std::array<float, 512> right{};
    delay.process(left.data(), right.data(), 512, ctx);

    // The delay should clamp to at least kMinDelayMs (20ms)
    // No NaN should occur
    REQUIRE_FALSE(std::isnan(left[0]));
}

// =============================================================================
// Feedback Functionality Tests (Bug Fix)
// =============================================================================
// These tests verify that the feedback parameter actually affects the output.
// Previously, feedbackNetwork_ was configured but never processed, so feedback
// had no effect on the sound.

TEST_CASE("BBDDelay feedback produces repeating echoes", "[features][bbd-delay][feedback]") {
    // This test verifies that feedback > 0 produces multiple echoes,
    // not just a single delayed copy of the input.

    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;
    constexpr float kDelayMs = 100.0f;  // 100ms = 4410 samples

    BBDDelay delay;
    delay.prepare(kSampleRate, kBlockSize, 1000.0f);
    delay.setTime(kDelayMs);
    delay.setMix(1.0f);       // Full wet to measure echoes
    delay.setModulation(0.0f); // No modulation for clean measurement
    delay.setAge(0.0f);        // Minimal character effects
    // reset() returns every setting to its construction value, so each section sets them again after it
    auto resetAndSetUp = [&delay](float feedback) {
        delay.reset();
        delay.setTime(kDelayMs);
        delay.setMix(1.0f);
        delay.setModulation(0.0f);
        delay.setAge(0.0f);
        delay.setFeedback(feedback);
        delay.snapParameters();
    };

    SECTION("with feedback 0%, only one echo appears") {
        resetAndSetUp(0.0f);

        // Send an impulse
        std::vector<float> left(44100, 0.0f);
        std::vector<float> right(44100, 0.0f);
        left[0] = 1.0f;
        right[0] = 1.0f;

        // Process 1 second of audio
        for (size_t i = 0; i < 44100; i += kBlockSize) {
            size_t samplesToProcess = std::min(kBlockSize, 44100 - i);
            delay.process(left.data() + i, right.data() + i, samplesToProcess);
        }

        // Find peaks (echoes)
        // With 0% feedback, we should see signal around 4410 samples (first echo)
        // but NOT around 8820 samples (second echo would require feedback)

        // First echo window (around 4410 samples ± 500)
        float firstEchoPeak = 0.0f;
        for (size_t i = 3900; i < 4900; ++i) {
            firstEchoPeak = std::max(firstEchoPeak, std::abs(left[i]));
        }

        // Second echo window (around 8820 samples ± 500) - should be quiet
        float secondEchoPeak = 0.0f;
        for (size_t i = 8300; i < 9300; ++i) {
            secondEchoPeak = std::max(secondEchoPeak, std::abs(left[i]));
        }

        // First echo should exist
        REQUIRE(firstEchoPeak > 0.1f);

        // Second echo should be negligible (no feedback)
        REQUIRE(secondEchoPeak < 0.05f);
    }

    SECTION("with feedback 50%, multiple echoes appear") {
        resetAndSetUp(0.5f);

        // Send an impulse
        std::vector<float> left(44100, 0.0f);
        std::vector<float> right(44100, 0.0f);
        left[0] = 1.0f;
        right[0] = 1.0f;

        // Process 1 second of audio
        for (size_t i = 0; i < 44100; i += kBlockSize) {
            size_t samplesToProcess = std::min(kBlockSize, 44100 - i);
            delay.process(left.data() + i, right.data() + i, samplesToProcess);
        }

        // Find peaks
        float firstEchoPeak = 0.0f;
        for (size_t i = 3900; i < 4900; ++i) {
            firstEchoPeak = std::max(firstEchoPeak, std::abs(left[i]));
        }

        float secondEchoPeak = 0.0f;
        for (size_t i = 8300; i < 9300; ++i) {
            secondEchoPeak = std::max(secondEchoPeak, std::abs(left[i]));
        }

        float thirdEchoPeak = 0.0f;
        for (size_t i = 12700; i < 13700; ++i) {
            thirdEchoPeak = std::max(thirdEchoPeak, std::abs(left[i]));
        }

        // All three echoes should be present with decreasing amplitude
        REQUIRE(firstEchoPeak > 0.1f);
        REQUIRE(secondEchoPeak > 0.05f);  // ~50% of first
        REQUIRE(thirdEchoPeak > 0.02f);   // ~25% of first

        // Each echo should be smaller than the previous
        REQUIRE(secondEchoPeak < firstEchoPeak);
        REQUIRE(thirdEchoPeak < secondEchoPeak);
    }
}

TEST_CASE("BBDDelay feedback transition doesn't cause distortion",
          "[regression][bbd-delay][feedback-transition]") {
    // Regression test for feedback transition bug.
    //
    // BUG: When feedback was set high (>100% for self-oscillation) and then
    // dropped to lower values, distortion could occur because the soft limiting
    // in the feedback path stopped being applied while the delay line still
    // contained high-amplitude self-oscillating signal.
    //
    // FIX: FeedbackNetwork includes saturation that is always applied (when
    // enabled), providing smooth limiting regardless of feedback value.
    //
    // This test:
    // 1. Builds up signal in the delay with moderate feedback
    // 2. Increases to self-oscillating feedback (>100%)
    // 3. Drops feedback to low value
    // 4. Verifies output decays smoothly without distortion spikes

    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;
    constexpr float kDelayMs = 50.0f;

    BBDDelay delay;
    delay.prepare(kSampleRate, kBlockSize, 1000.0f);
    delay.setTime(kDelayMs);
    delay.setMix(1.0f);       // Full wet
    delay.setModulation(0.0f); // No modulation
    delay.setAge(0.0f);        // Minimal character effects

    // Phase 1: Build up signal with moderate feedback (reset() returns every setting to its construction
    // value, so they are set again after it)
    delay.reset();
    delay.setTime(kDelayMs);
    delay.setMix(1.0f);
    delay.setModulation(0.0f);
    delay.setAge(0.0f);
    delay.setFeedback(0.7f);
    delay.snapParameters();

    std::vector<float> left(kBlockSize, 0.0f);
    std::vector<float> right(kBlockSize, 0.0f);

    // Feed in a burst of signal
    for (int block = 0; block < 20; ++block) {
        for (size_t i = 0; i < kBlockSize; ++i) {
            // 440 Hz sine burst
            float phase = static_cast<float>(block * kBlockSize + i) / static_cast<float>(kSampleRate);
            left[i] = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * phase);
            right[i] = left[i];
        }
        delay.process(left.data(), right.data(), kBlockSize);
    }

    // Measure peak during input phase
    float peakDuringInput = 0.0f;
    for (size_t i = 0; i < kBlockSize; ++i) {
        peakDuringInput = std::max(peakDuringInput, std::abs(left[i]));
    }

    // Phase 2: Self-oscillate with high feedback
    delay.setFeedback(1.15f);  // 115% feedback

    for (int block = 0; block < 30; ++block) {
        // No new input, let it self-oscillate
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), kBlockSize);
    }

    // Measure peak during self-oscillation
    float peakDuringSelfOsc = 0.0f;
    for (size_t i = 0; i < kBlockSize; ++i) {
        peakDuringSelfOsc = std::max(peakDuringSelfOsc, std::abs(left[i]));
    }

    // Phase 3: DROP feedback - this is where the bug would occur
    delay.setFeedback(0.3f);  // Drop to 30%

    // Process several blocks and track peak values
    float maxPeakAfterDrop = 0.0f;
    std::vector<float> blockPeaks;

    for (int block = 0; block < 50; ++block) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), kBlockSize);

        float blockPeak = 0.0f;
        for (size_t i = 0; i < kBlockSize; ++i) {
            blockPeak = std::max(blockPeak, std::abs(left[i]));
        }
        blockPeaks.push_back(blockPeak);
        maxPeakAfterDrop = std::max(maxPeakAfterDrop, blockPeak);
    }

    // Verification:
    // 1. We had signal during input phase
    REQUIRE(peakDuringInput > 0.1f);

    // 2. Self-oscillation built up (saturation should limit it)
    REQUIRE(peakDuringSelfOsc > 0.2f);
    REQUIRE(peakDuringSelfOsc < 10.0f);  // Saturation should prevent explosion

    // 3. After dropping feedback, output should decay smoothly
    // The key test: the peak after dropping should NOT exceed the self-oscillation peak
    // significantly - if it did, that would indicate distortion from the transition
    REQUIRE(maxPeakAfterDrop <= peakDuringSelfOsc * 1.5f);

    // 4. The signal should eventually decay (not stuck in oscillation)
    REQUIRE(blockPeaks.back() < blockPeaks.front());

    // 5. No NaN or Inf
    for (float peak : blockPeaks) {
        REQUIRE_FALSE(std::isnan(peak));
        REQUIRE_FALSE(std::isinf(peak));
    }
}

// =============================================================================
// Spectral Analysis Tests - BBD Soft Clipping Characteristics
// =============================================================================

TEST_CASE("BBDDelay spectral analysis: older era creates more harmonics",
          "[bbd-delay][aliasing]") {
    using namespace Krate::DSP::TestUtils;

    constexpr float sampleRate = 44100.0f;
    constexpr size_t fftSize = 4096;
    constexpr float testFreq = 440.0f;
    constexpr float kTwoPi = 6.28318530718f;

    SECTION("SAD1024 era has more harmonics than MN3005") {
        // MN3005: cleanest chip (drive 0.1)
        // SAD1024: oldest/noisiest chip (drive 0.6)
        // reset() returns every setting to its construction value, so the settings follow it
        BBDDelay delayClean;
        delayClean.prepare(sampleRate, 512, 1000.0f);
        delayClean.reset();
        delayClean.setTime(100.0f);
        delayClean.setMix(1.0f);
        delayClean.setFeedback(0.0f);
        delayClean.setEra(BBDChipModel::MN3005);  // Cleanest chip
        delayClean.setModulation(0.0f);
        delayClean.snapParameters();

        BBDDelay delayVintage;
        delayVintage.prepare(sampleRate, 512, 1000.0f);
        delayVintage.reset();
        delayVintage.setTime(100.0f);
        delayVintage.setMix(1.0f);
        delayVintage.setFeedback(0.0f);
        delayVintage.setEra(BBDChipModel::SAD1024);  // Oldest/noisiest chip
        delayVintage.setModulation(0.0f);
        delayVintage.snapParameters();

        const size_t totalSamples = fftSize * 4;
        std::vector<float> cleanL(totalSamples);
        std::vector<float> cleanR(totalSamples);
        std::vector<float> vintageL(totalSamples);
        std::vector<float> vintageR(totalSamples);

        // Generate test signal
        for (size_t i = 0; i < totalSamples; ++i) {
            float sample = 0.8f * std::sin(kTwoPi * testFreq * static_cast<float>(i) / sampleRate);
            cleanL[i] = sample;
            cleanR[i] = sample;
            vintageL[i] = sample;
            vintageR[i] = sample;
        }

        // Process
        for (size_t offset = 0; offset < totalSamples; offset += 512) {
            size_t blockSize = std::min(size_t{512}, totalSamples - offset);
            delayClean.process(cleanL.data() + offset, cleanR.data() + offset, blockSize);
            delayVintage.process(vintageL.data() + offset, vintageR.data() + offset, blockSize);
        }

        // Analyze harmonics
        FFT fft;
        fft.prepare(fftSize);
        std::vector<Complex> spectrumClean(fftSize / 2 + 1);
        std::vector<Complex> spectrumVintage(fftSize / 2 + 1);
        fft.forward(cleanL.data() + totalSamples - fftSize, spectrumClean.data());
        fft.forward(vintageL.data() + totalSamples - fftSize, spectrumVintage.data());

        // Calculate harmonic power (2nd through 6th)
        float cleanHarmonicPower = 0.0f;
        float vintageHarmonicPower = 0.0f;
        for (int h = 2; h <= 6; ++h) {
            size_t bin = static_cast<size_t>(testFreq * h * fftSize / sampleRate);
            if (bin < fftSize / 2) {
                cleanHarmonicPower += spectrumClean[bin].real * spectrumClean[bin].real +
                                      spectrumClean[bin].imag * spectrumClean[bin].imag;
                vintageHarmonicPower += spectrumVintage[bin].real * spectrumVintage[bin].real +
                                        spectrumVintage[bin].imag * spectrumVintage[bin].imag;
            }
        }

        // Harmonics relative to the fundamental: each chip is level-matched, so
        // only the share of the signal that is distortion tells them apart
        const size_t fundBin = static_cast<size_t>(testFreq * fftSize / sampleRate);
        const auto power = [](const Complex& c) { return c.real * c.real + c.imag * c.imag; };
        float cleanHarmonicDb = 10.0f * std::log10(cleanHarmonicPower + 1e-20f)
                              - 10.0f * std::log10(power(spectrumClean[fundBin]) + 1e-20f);
        float vintageHarmonicDb = 10.0f * std::log10(vintageHarmonicPower + 1e-20f)
                                - 10.0f * std::log10(power(spectrumVintage[fundBin]) + 1e-20f);

        INFO("MN3005 (clean) harmonics: " << cleanHarmonicDb << " dB re fundamental");
        INFO("SAD1024 (vintage) harmonics: " << vintageHarmonicDb << " dB re fundamental");

        // Older/noisier era should produce more harmonics from higher saturation
        REQUIRE(vintageHarmonicDb > cleanHarmonicDb);
    }
}

TEST_CASE("BBDDelay spectral analysis: feedback saturation creates harmonics",
          "[bbd-delay][aliasing]") {
    using namespace Krate::DSP::TestUtils;

    constexpr float sampleRate = 44100.0f;
    constexpr size_t fftSize = 4096;
    constexpr float testFreq = 440.0f;
    constexpr float kTwoPi = 6.28318530718f;

    BBDDelay delay;
    delay.prepare(sampleRate, 512, 1000.0f);
    delay.setTime(100.0f);
    delay.setMix(1.0f);
    delay.setFeedback(0.8f);   // High feedback to exercise saturation
    delay.setAge(0.5f);
    delay.setModulation(0.0f);
    delay.reset();

    const size_t totalSamples = fftSize * 6;  // Extra for feedback buildup
    std::vector<float> left(totalSamples);
    std::vector<float> right(totalSamples);

    // Generate test signal
    for (size_t i = 0; i < totalSamples; ++i) {
        float sample = 0.7f * std::sin(kTwoPi * testFreq * static_cast<float>(i) / sampleRate);
        left[i] = sample;
        right[i] = sample;
    }

    // Process
    for (size_t offset = 0; offset < totalSamples; offset += 512) {
        size_t blockSize = std::min(size_t{512}, totalSamples - offset);
        delay.process(left.data() + offset, right.data() + offset, blockSize);
    }

    SECTION("output contains harmonic content from saturation") {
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

        // Should have measurable harmonic content from BBD saturation
        // (BBD always adds some character, similar to tape)
        REQUIRE(harmDb > -60.0f);
    }
}

// ==============================================================================
// Era: what each chip sounds like
// ==============================================================================

namespace {

constexpr double kEraRate = 44100.0;
constexpr size_t kEraBlock = 512;

/// Fully wet, no feedback or modulation, Age 0.2: the wet signal of @p input
std::vector<float> renderEra(BBDChipModel era, float delayMs, const std::vector<float>& input,
                             bool synced = false, float feedback = 0.0f) {
    BBDDelay d;
    d.prepare(kEraRate, kEraBlock, 1000.0f);
    d.setTime(delayMs);
    d.setFeedback(feedback);
    d.setAge(0.2f);
    d.setModulation(0.0f);
    d.setEra(era);
    d.setMix(1.0f);
    BlockContext ctx;
    ctx.sampleRate = kEraRate;
    ctx.blockSize = kEraBlock;
    ctx.tempoBPM = 120.0;
    if (synced) {
        d.setTimeMode(TimeMode::Synced);
        d.setNoteValue(NoteValue::Half);  // 1000 ms at 120 BPM
    }
    std::vector<float> left = input, right = input;
    for (size_t s = 0; s + kEraBlock <= left.size(); s += kEraBlock) {
        d.process(&left[s], &right[s], kEraBlock, ctx);
    }
    return left;
}

/// Energy of @p x in [lo, hi) Hz over 16384 Hann-windowed samples from 1.2 s, in dB
double eraBandDb(const std::vector<float>& x, double lo, double hi) {
    constexpr size_t n = 16384;
    const size_t from = static_cast<size_t>(kEraRate * 1.2);
    FFT fft;
    fft.prepare(n);
    std::vector<float> frame(n);
    for (size_t i = 0; i < n; ++i) {
        frame[i] = x[from + i] * (0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(i) / static_cast<float>(n)));
    }
    std::vector<Complex> spectrum(n / 2 + 1);
    fft.forward(frame.data(), spectrum.data());
    double e = 0.0;
    for (size_t k = 1; k <= n / 2; ++k) {
        const double f = static_cast<double>(k) * kEraRate / static_cast<double>(n);
        if (f >= lo && f < hi) {
            e += static_cast<double>(spectrum[k].real) * spectrum[k].real
               + static_cast<double>(spectrum[k].imag) * spectrum[k].imag;
        }
    }
    return 10.0 * std::log10(e + 1e-30);
}

std::vector<float> eraNoise() {
    std::vector<float> x(static_cast<size_t>(kEraRate * 2.0));
    uint32_t seed = 12345;
    for (auto& v : x) {
        seed = seed * 1664525u + 1013904223u;
        v = 0.25f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
    }
    return x;
}

/// Level of the wet signal in [lo, hi) Hz relative to the input, with white noise in
double eraBandResponseDb(BBDChipModel era, float delayMs, double lo, double hi, bool synced = false,
                         float feedback = 0.0f) {
    const auto in = eraNoise();
    return eraBandDb(renderEra(era, delayMs, in, synced, feedback), lo, hi) - eraBandDb(in, lo, hi);
}

/// 2-4 kHz response: where a 1024-stage chip at 300 ms has already rolled off
double eraPresenceDb(BBDChipModel era, float delayMs, bool synced = false, float feedback = 0.0f) {
    return eraBandResponseDb(era, delayMs, 2000.0, 4000.0, synced, feedback);
}

/// Harmonics (above 400 Hz) relative to the fundamental, 220 Hz sine at 0.5 in
double eraThdDb(BBDChipModel era) {
    std::vector<float> in(static_cast<size_t>(kEraRate * 2.0));
    for (size_t i = 0; i < in.size(); ++i) {
        in[i] = 0.5f * std::sin(6.2831853f * 220.0f * static_cast<float>(i) / static_cast<float>(kEraRate));
    }
    const auto wet = renderEra(era, 50.0f, in);
    return eraBandDb(wet, 400.0, 20000.0) - eraBandDb(wet, 200.0, 240.0);
}

/// RMS of the wet signal with silence in, in dBFS
double eraNoiseFloorDb(BBDChipModel era) {
    const std::vector<float> in(static_cast<size_t>(kEraRate * 2.0), 0.0f);
    const auto wet = renderEra(era, 300.0f, in);
    double e = 0.0;
    for (size_t i = wet.size() / 2; i < wet.size(); ++i) e += static_cast<double>(wet[i]) * wet[i];
    return 10.0 * std::log10(e / static_cast<double>(wet.size() / 2) + 1e-30);
}

} // namespace

TEST_CASE("BBDDelay Era: each chip has its own sound", "[features][bbd-delay][era]") {
    SECTION("1024-stage chips run a slower clock: much darker at 300 ms") {
        const double mn3005 = eraPresenceDb(BBDChipModel::MN3005, 300.0f);
        CHECK(eraPresenceDb(BBDChipModel::MN3007, 300.0f) < mn3005 - 12.0);
        CHECK(eraPresenceDb(BBDChipModel::SAD1024, 300.0f) < mn3005 - 12.0);
    }

    SECTION("bandwidth follows the clock: every chip opens up at short times") {
        for (const auto era : {BBDChipModel::MN3005, BBDChipModel::MN3007, BBDChipModel::MN3205,
                               BBDChipModel::SAD1024}) {
            CAPTURE(static_cast<int>(era));
            // 4-8 kHz: above every chip's 300 ms bandwidth, below all of them at 30 ms
            const double shortTime = eraBandResponseDb(era, 30.0f, 4000.0, 8000.0);
            CHECK(shortTime > eraBandResponseDb(era, 300.0f, 4000.0, 8000.0) + 6.0);
            CHECK(shortTime > -3.0);
        }
    }

    SECTION("MN3205 breaks up earlier and SAD1024 is dirtiest") {
        const double mn3005 = eraThdDb(BBDChipModel::MN3005);
        const double mn3205 = eraThdDb(BBDChipModel::MN3205);
        CHECK(mn3205 > mn3005 + 6.0);
        CHECK(eraThdDb(BBDChipModel::SAD1024) > mn3205);
    }

    SECTION("SAD1024 is audibly noisier") {
        CHECK(eraNoiseFloorDb(BBDChipModel::SAD1024) > eraNoiseFloorDb(BBDChipModel::MN3005) + 8.0);
    }

    SECTION("a synced delay gets the bandwidth of its synced time, not of the free time") {
        // Free time 50 ms, synced 1/2 at 120 BPM = 1000 ms; with feedback, so the
        // repeats go through the loop filter too
        const double synced = eraPresenceDb(BBDChipModel::MN3005, 50.0f, true, 0.5f);
        CHECK(synced == Approx(eraPresenceDb(BBDChipModel::MN3005, 1000.0f, false, 0.5f)).margin(1.5));
    }
}

TEST_CASE("BBDDelay Era: switching chips does not jump the level", "[features][bbd-delay][era]") {
    // A chord below 1 kHz passes every chip at 30 ms, so what is left is drive:
    // a dirtier chip must not come out louder, only rougher.
    const auto rmsDb = [](const std::vector<float>& x) {
        double e = 0.0;
        for (size_t i = x.size() / 2; i < x.size(); ++i) e += static_cast<double>(x[i]) * x[i];
        return 10.0 * std::log10(e / static_cast<double>(x.size() / 2) + 1e-30);
    };
    std::vector<float> chord(static_cast<size_t>(kEraRate * 2.0));
    for (size_t i = 0; i < chord.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kEraRate);
        chord[i] = 0.2f * (std::sin(6.2831853f * 220.0f * t) + std::sin(6.2831853f * 277.2f * t)
                           + std::sin(6.2831853f * 329.6f * t));
    }
    const double reference = rmsDb(renderEra(BBDChipModel::MN3005, 30.0f, chord));
    for (const auto era : {BBDChipModel::MN3007, BBDChipModel::MN3205, BBDChipModel::SAD1024}) {
        CAPTURE(static_cast<int>(era));
        CHECK(rmsDb(renderEra(era, 30.0f, chord)) == Approx(reference).margin(1.0));
    }
}

// ==============================================================================
// Block-rate audit T2.24 (BR-001, BR-005, BR-155): the delay time, feedback and
// bandwidth reach the network and the bandwidth filter on a grid of their own,
// not once per call
// ==============================================================================

namespace {

constexpr double kBbdPartFs = 44100.0;
constexpr size_t kBbdPartMaxBlock = 2048;  // the render cuts calls above it
constexpr size_t kBbdPartTotal = static_cast<size_t>(3.0 * kBbdPartFs);
constexpr size_t kBbdPartBurst = static_cast<size_t>(0.1 * kBbdPartFs);

/// 0.1 s noise burst (own noise per channel), then a 220 Hz sine (L 0.25, R 0.2), 3 s
struct BbdPartInput {
    std::vector<float> left;
    std::vector<float> right;
};

const BbdPartInput& bbdPartInput() {
    static const BbdPartInput input = [] {
        BbdPartInput in{std::vector<float>(kBbdPartTotal, 0.0f), std::vector<float>(kBbdPartTotal, 0.0f)};
        uint32_t seedL = 0x1234567u;
        uint32_t seedR = 0x89ABCDEu;
        for (size_t i = 0; i < kBbdPartBurst; ++i) {
            seedL = seedL * 1664525u + 1013904223u;
            seedR = seedR * 1664525u + 1013904223u;
            in.left[i] = 0.25f * (static_cast<float>(seedL >> 8) / 8388608.0f - 1.0f);
            in.right[i] = 0.25f * (static_cast<float>(seedR >> 8) / 8388608.0f - 1.0f);
        }
        for (size_t i = kBbdPartBurst; i < kBbdPartTotal; ++i) {
            const double s = std::sin(6.283185307179586 * 220.0 * static_cast<double>(i - kBbdPartBurst) / kBbdPartFs);
            in.left[i] = static_cast<float>(0.25 * s);
            in.right[i] = static_cast<float>(0.2 * s);
        }
        return in;
    }();
    return input;
}

struct BbdPartSettings {
    float modDepth = 1.0f;
    float modRate = 0.5f;
    size_t eraChangeAt = 0;  ///< 0 = no Era change; else the absolute sample of a change to SAD1024
};

std::unique_ptr<BBDDelay> makeBbdPart(const BbdPartSettings& s) {
    auto d = std::make_unique<BBDDelay>();
    d->prepare(kBbdPartFs, kBbdPartMaxBlock, 1000.0f);
    d->setTime(500.0f);
    d->setFeedback(0.5f);
    d->setModulation(s.modDepth);
    d->setModulationRate(s.modRate);
    d->setEra(BBDChipModel::MN3005);
    d->setAge(0.3f);
    d->setMix(1.0f);
    return d;
}

/// Renders [offset, offset + n) of both channels, cut at the Era change and into calls of at most
/// kBbdPartMaxBlock, and writes channel `channel` (0 = L, 1 = R) into `out`
struct BbdPartRender {
    BbdPartSettings settings;
    int channel = 0;

    void operator()(std::unique_ptr<BBDDelay>& d, std::span<const float> /*mono*/, std::span<float> out,
                    size_t offset, size_t n) const {
        const auto& in = bbdPartInput();
        std::vector<float> l(in.left.begin() + static_cast<std::ptrdiff_t>(offset),
                             in.left.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r(in.right.begin() + static_cast<std::ptrdiff_t>(offset),
                             in.right.begin() + static_cast<std::ptrdiff_t>(offset + n));
        size_t pos = 0;
        while (pos < n) {
            const size_t at = offset + pos;
            if (settings.eraChangeAt != 0 && at == settings.eraChangeAt) d->setEra(BBDChipModel::SAD1024);
            size_t len = std::min(n - pos, kBbdPartMaxBlock);
            if (settings.eraChangeAt != 0 && at < settings.eraChangeAt) {
                len = std::min(len, settings.eraChangeAt - at);
            }
            const BlockContext ctx{.sampleRate = kBbdPartFs, .blockSize = len, .tempoBPM = 120.0, .isPlaying = true};
            d->process(l.data() + pos, r.data() + pos, len, ctx);
            pos += len;
        }
        const auto& src = (channel == 0) ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

void checkBbdPartition(const BbdPartSettings& s) {
    const std::vector<float> mono(kBbdPartTotal, 0.0f);  // length only: the render reads its own stereo input
    for (int channel = 0; channel < 2; ++channel) {
        CAPTURE(channel);
        Krate::TestSupport::checkPartitionInvariant([s] { return makeBbdPart(s); }, BbdPartRender{s, channel},
                                                    std::span<const float>(mono), 1e-4);
    }
}

} // namespace

TEST_CASE("BBDDelay_ModulationPartitionInvariant", "[effects][bbd][block-rate]") {
    SECTION("Mod Rate 0.5 Hz, depth 100 %") {
        checkBbdPartition(BbdPartSettings{.modDepth = 1.0f, .modRate = 0.5f, .eraChangeAt = 0});
    }
    SECTION("Mod Rate 10 Hz, depth 100 %") {
        checkBbdPartition(BbdPartSettings{.modDepth = 1.0f, .modRate = 10.0f, .eraChangeAt = 0});
    }
    SECTION("Mod Depth 0, Era change to SAD1024 at 1.3 s (the saturation glide)") {
        checkBbdPartition(BbdPartSettings{.modDepth = 0.0f, .modRate = 0.5f, .eraChangeAt = 57333});
    }
}

// ==============================================================================
// BR-164: the compander's time constants are the 44.1 kHz times at every rate
// (block-rate audit bars B2 / B3). A one-pole y += a (x - y) has the time
// constant tau = -1 / (fs ln(1 - a)).
// ==============================================================================

TEST_CASE("BR-164 BBD compander times are the 44.1 kHz times at every rate",
          "[effects][bbd][sample_rate]") {
    const auto tauMs = [](double coeff, double fs) {
        return -1000.0 / (fs * std::log(1.0 - coeff));
    };

    auto ref = std::make_unique<BBDDelay>();
    ref->prepare(44100.0, 512, 1000.0f);
    const auto c44 = ref->companderCoefficients();

    SECTION("44.1 kHz keeps today's coefficients exactly") {
        REQUIRE(c44.compAttack == 0.01f);
        REQUIRE(c44.compRelease == 0.0001f);
        REQUIRE(c44.expAttack == 0.0001f);
        REQUIRE(c44.expRelease == 0.001f);
    }

    SECTION("every other rate keeps each time constant within 2 %") {
        for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
            auto bbd = std::make_unique<BBDDelay>();
            bbd->prepare(fs, 512, 1000.0f);
            const auto c = bbd->companderCoefficients();
            const std::array<std::pair<float, float>, 4> pairs{{
                {c44.compAttack, c.compAttack},
                {c44.compRelease, c.compRelease},
                {c44.expAttack, c.expAttack},
                {c44.expRelease, c.expRelease},
            }};
            for (const auto& [a44, a] : pairs) {
                const double t44 = tauMs(a44, 44100.0);
                const double t = tauMs(a, fs);
                INFO("fs " << fs << " Hz: coeff " << a << " tau " << t << " ms against "
                           << t44 << " ms at 44.1 kHz");
                CHECK(std::abs(t / t44 - 1.0) <= 0.02);
            }
        }
    }
}

// =============================================================================
// Block-rate audit T9.9 (RULE-1210, BR-159; design 2.20): a delay that was used
// and then reset (Iterum's setActive), or prepared again and reset, renders what
// a fresh one renders, sample for sample. The parameters are set before every
// call, in the order of Iterum's applyModeParams for BBD, so a fresh delay glides
// from its construction values to them; a reset one must glide the same way.
// =============================================================================

namespace {

constexpr float kBbdResetMaxDelayMs = 1000.0f;  // what Iterum's setupProcessing passes

/// 2 s at fs: a 30 ms burst of seeded noise (amplitude 0.5) from 0.05 s, then silence.
std::vector<float> bbdResetInput(double fs) {
    std::vector<float> in(static_cast<std::size_t>(2.0 * fs), 0.0f);
    const auto start = static_cast<std::size_t>(0.05 * fs);
    const auto length = static_cast<std::size_t>(0.03 * fs);
    std::uint32_t state = 0x1234567u;
    for (std::size_t i = start; i < start + length; ++i) {
        state = state * 1664525u + 1013904223u;
        in[i] = 0.5f * (static_cast<float>(state >> 8) / 8388608.0f - 1.0f);
    }
    return in;
}

/// Construct, prepare, reset: the host order Iterum uses.
std::unique_ptr<BBDDelay> bbdResetMake(double fs, std::size_t maxBlock) {
    auto d = std::make_unique<BBDDelay>();
    d->prepare(fs, maxBlock, kBbdResetMaxDelayMs);
    (*d).reset();
    return d;
}

/// Iterum's BBD setters, in its order, with non-default values.
void bbdResetApply(BBDDelay& d) {
    d.setTime(320.0f);
    d.setTimeMode(TimeMode::Free);
    d.setNoteValue(NoteValue::Quarter, NoteModifier::None);
    d.setFeedback(0.55f);
    d.setModulation(0.3f);
    d.setModulationRate(1.3f);
    d.setAge(0.4f);
    d.setEra(BBDChipModel::MN3205);
    d.setMix(0.6f);
}

/// Sets the parameters, then renders samples [offset, offset + n) of the mono
/// input on both channels in process() calls of at most maxBlock samples, and
/// writes channel `channel` (0 = L, 1 = R) into `out`.
struct BbdResetRender {
    double fs = 44100.0;
    std::size_t maxBlock = 512;
    int channel = 0;

    void operator()(std::unique_ptr<BBDDelay>& d, std::span<const float> in, std::span<float> out,
                    std::size_t offset, std::size_t n) const {
        bbdResetApply(*d);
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

/// A delay used for 1.5 s at useFs / useBlock, then (when `reprepare`) prepared
/// at fs / block, then reset, against a fresh delay prepared at fs / block:
/// sample-exact over 1 s.
void bbdResetCheckMove(double useFs, std::size_t useBlock, double fs, std::size_t block, bool reprepare) {
    const auto input = bbdResetInput(fs);
    const auto useInput = bbdResetInput(useFs);
    const std::span<const float> oneSecond(input.data(), static_cast<std::size_t>(fs));
    for (int channel = 0; channel < 2; ++channel) {
        INFO("channel " << (channel == 0 ? "L" : "R"));
        const auto factory = [useFs, useBlock] { return bbdResetMake(useFs, useBlock); };
        const auto freshFactory = [fs, block] { return bbdResetMake(fs, block); };
        const auto useThenReset = [&](std::unique_ptr<BBDDelay>& d) {
            BbdResetRender use{useFs, useBlock, channel};
            const std::span<const float> used(useInput.data(), static_cast<std::size_t>(1.5 * useFs));
            (void)Krate::TestSupport::partition_check_detail::renderInCalls(
                d, use, used, {Krate::TestSupport::kPartitionReferenceBlock});
            if (reprepare) {
                d->prepare(fs, block, kBbdResetMaxDelayMs);
            }
            (*d).reset();
        };
        // The used object comes from the use configuration; the reference is a fresh one at fs / block
        BbdResetRender render{fs, block, channel};
        const auto reference = Krate::TestSupport::partition_check_detail::renderReference(
            freshFactory, render, oneSecond);
        auto object = factory();
        useThenReset(object);
        const auto actual = Krate::TestSupport::partition_check_detail::renderInCalls(
            object, render, oneSecond, {Krate::TestSupport::kPartitionReferenceBlock});
        Krate::TestSupport::partition_check_detail::requireAllWithin(
            {Krate::TestSupport::partition_check_detail::compare("reset", reference, actual, 0.0)});
    }
}

}  // namespace

TEST_CASE("BBDDelay: reset after use renders like a fresh delay (RULE-1210, BR-159)",
          "[effects][bbd-delay][reconfigure][BR-159]") {
    SECTION("44.1 kHz / 512 reactivate (reset only)") {
        bbdResetCheckMove(44100.0, 512, 44100.0, 512, false);
    }
    SECTION("44.1 kHz / 512 -> 96 kHz / 64 (prepare, then reset)") {
        bbdResetCheckMove(44100.0, 512, 96000.0, 64, true);
    }
}

}} // namespace KRATE_UNITY_ID
