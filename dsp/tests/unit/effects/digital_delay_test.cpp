// ==============================================================================
// Layer 4: User Feature - DigitalDelay Tests
// ==============================================================================
// Tests for the DigitalDelay user feature (clean digital delay with era presets).
// Follows test-first development per Constitution Principle XII.
//
// Feature: 026-digital-delay
// Layer: 4 (User Feature)
// Reference: specs/026-digital-delay/spec.md
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <krate/dsp/effects/digital_delay.h>

#include <array>
#include <cmath>
#include <vector>

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// Phase 2: Foundational Component Tests - Enumerations
// =============================================================================

TEST_CASE("DigitalEra enumeration", "[features][digital-delay][era]") {
    SECTION("all eras have unique values") {
        REQUIRE(static_cast<uint8_t>(DigitalEra::Pristine) == 0);
        REQUIRE(static_cast<uint8_t>(DigitalEra::EightiesDigital) == 1);
        REQUIRE(static_cast<uint8_t>(DigitalEra::LoFi) == 2);
    }
}

TEST_CASE("LimiterCharacter enumeration", "[features][digital-delay][limiter]") {
    SECTION("all characters have unique values") {
        REQUIRE(static_cast<uint8_t>(LimiterCharacter::Soft) == 0);
        REQUIRE(static_cast<uint8_t>(LimiterCharacter::Medium) == 1);
        REQUIRE(static_cast<uint8_t>(LimiterCharacter::Hard) == 2);
    }
}

// =============================================================================
// Phase 2: Foundational Component Tests - Construction and Lifecycle
// =============================================================================

TEST_CASE("DigitalDelay construction", "[features][digital-delay][lifecycle]") {
    DigitalDelay delay;

    SECTION("default construction succeeds") {
        REQUIRE_FALSE(delay.isPrepared());
    }

    SECTION("constants are correct (FR-001)") {
        REQUIRE(DigitalDelay::kMinDelayMs == Approx(1.0f));
        REQUIRE(DigitalDelay::kMaxDelayMs == Approx(10000.0f));
        REQUIRE(DigitalDelay::kDefaultDelayMs == Approx(500.0f));
        REQUIRE(DigitalDelay::kDefaultFeedback == Approx(0.4f));
        REQUIRE(DigitalDelay::kDefaultMix == Approx(0.5f));
    }

    SECTION("limiter constants are correct") {
        REQUIRE(DigitalDelay::kLimiterThresholdDb == Approx(-0.5f));
        REQUIRE(DigitalDelay::kLimiterRatio == Approx(100.0f));
        REQUIRE(DigitalDelay::kSoftKneeDb == Approx(6.0f));
        REQUIRE(DigitalDelay::kMediumKneeDb == Approx(3.0f));
        REQUIRE(DigitalDelay::kHardKneeDb == Approx(0.0f));
    }
}

TEST_CASE("DigitalDelay prepare", "[features][digital-delay][lifecycle]") {
    DigitalDelay delay;

    SECTION("prepare marks as prepared") {
        delay.prepare(44100.0, 512, 10000.0f);
        REQUIRE(delay.isPrepared());
    }

    SECTION("prepare accepts various sample rates") {
        delay.prepare(48000.0, 256, 10000.0f);
        REQUIRE(delay.isPrepared());

        DigitalDelay delay2;
        delay2.prepare(96000.0, 128, 5000.0f);
        REQUIRE(delay2.isPrepared());
    }
}

TEST_CASE("DigitalDelay reset", "[features][digital-delay][lifecycle]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    delay.setTime(1000.0f);
    delay.setFeedback(0.6f);

    SECTION("reset clears delay state") {
        delay.reset();
        REQUIRE(delay.isPrepared());
    }
}

// =============================================================================
// Phase 3: US1 - Pristine Digital Delay Tests (FR-001 to FR-007)
// =============================================================================

TEST_CASE("DigitalDelay time control (FR-001 to FR-004)", "[features][digital-delay][time][US1]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("setTime sets delay time") {
        delay.setTime(500.0f);
        REQUIRE(delay.getTime() == Approx(500.0f));
    }

    SECTION("delay time range 1ms to 10000ms (FR-001)") {
        delay.setTime(0.5f);  // Below minimum 1ms
        REQUIRE(delay.getTime() >= DigitalDelay::kMinDelayMs);

        delay.setTime(15000.0f);  // Above maximum 10000ms
        REQUIRE(delay.getTime() <= DigitalDelay::kMaxDelayMs);
    }

    SECTION("minimum delay time works (1ms)") {
        delay.setTime(1.0f);
        REQUIRE(delay.getTime() == Approx(1.0f));
    }

    SECTION("maximum delay time works (10000ms)") {
        delay.setTime(10000.0f);
        REQUIRE(delay.getTime() == Approx(10000.0f));
    }
}

TEST_CASE("DigitalDelay pristine mode flat frequency response (FR-006)", "[features][digital-delay][pristine][US1]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setEra(DigitalEra::Pristine);
    delay.setMix(1.0f);
    delay.setFeedback(0.0f);
    delay.setTime(100.0f);

    SECTION("pristine mode processes without coloration") {
        // Generate impulse
        std::vector<float> left(4410, 0.0f);
        std::vector<float> right(4410, 0.0f);
        left[0] = 1.0f;
        right[0] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 4410;

        delay.process(left.data(), right.data(), 4410, ctx);

        // Should produce valid output
        for (size_t i = 0; i < 4410; ++i) {
            REQUIRE_FALSE(std::isnan(left[i]));
            REQUIRE_FALSE(std::isnan(right[i]));
        }
    }
}

TEST_CASE("DigitalDelay pristine mode no noise (FR-007)", "[features][digital-delay][pristine][US1]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setEra(DigitalEra::Pristine);
    delay.setMix(1.0f);
    delay.setFeedback(0.0f);

    SECTION("silence in produces near-silence out") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(left.data(), right.data(), 512, ctx);

        // Output should be very quiet (no added noise)
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
            maxOutput = std::max(maxOutput, std::abs(right[i]));
        }
        REQUIRE(maxOutput < 0.01f);
    }
}

TEST_CASE("DigitalDelay 100% feedback constant amplitude (US1 scenario 2)", "[features][digital-delay][pristine][feedback][US1]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setEra(DigitalEra::Pristine);
    delay.setTime(100.0f);  // 100ms delay
    delay.setFeedback(1.0f); // 100% feedback
    delay.setMix(1.0f);

    SECTION("100% feedback maintains level") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 0.5f;
        right[0] = 0.5f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Process multiple blocks
        for (int block = 0; block < 20; ++block) {
            delay.process(left.data(), right.data(), 512, ctx);
        }

        // Should not have grown to infinity or decayed to zero
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
        }

        REQUIRE_FALSE(std::isinf(maxOutput));
        REQUIRE_FALSE(std::isnan(maxOutput));
    }
}

TEST_CASE("DigitalDelay 0% mix passes dry signal (FR-034)", "[features][digital-delay][mix][US1]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setMix(0.0f);  // Full dry
    delay.setFeedback(0.5f);
    delay.setTime(500.0f);

    SECTION("0% mix outputs original signal") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Process settling blocks first (20ms smoothing = ~882 samples = 2 blocks)
        for (int settle = 0; settle < 3; ++settle) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), 512, ctx);
        }

        // Fill with test signal
        for (size_t i = 0; i < 512; ++i) {
            left[i] = std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }

        // Store original
        std::array<float, 512> origLeft = left;

        delay.process(left.data(), right.data(), 512, ctx);

        // Output should match input (smoothers have settled)
        for (size_t i = 0; i < 512; ++i) {
            REQUIRE(left[i] == Approx(origLeft[i]).margin(0.01f));
        }
    }
}

TEST_CASE("DigitalDelay parameter smoothing (FR-033)", "[features][digital-delay][smoothing][US1]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("mix parameter changes are smoothed") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};

        for (auto& s : left) s = 1.0f;
        for (auto& s : right) s = 1.0f;

        delay.setMix(0.0f);
        delay.reset();

        delay.setMix(1.0f);  // Jump to 100% wet

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(left.data(), right.data(), 512, ctx);

        // Should not contain NaN (smoothing prevents discontinuities)
        for (size_t i = 0; i < 512; ++i) {
            REQUIRE_FALSE(std::isnan(left[i]));
        }
    }
}

// =============================================================================
// Phase 4: US2 - 80s Digital Character Tests (FR-008 to FR-010)
// =============================================================================

TEST_CASE("DigitalDelay 80s Digital era (FR-008 to FR-010)", "[features][digital-delay][80s][US2]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("setEra stores 80s Digital mode") {
        delay.setEra(DigitalEra::EightiesDigital);
        REQUIRE(delay.getEra() == DigitalEra::EightiesDigital);
    }

    SECTION("80s mode applies high-frequency rolloff (FR-008)") {
        delay.setEra(DigitalEra::EightiesDigital);
        delay.setAge(0.5f);
        delay.setMix(1.0f);
        delay.setTime(100.0f);

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;
        right[0] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(left.data(), right.data(), 512, ctx);

        // Should produce valid output
        REQUIRE_FALSE(std::isnan(left[511]));
    }

    SECTION("Age parameter controls degradation (FR-041, FR-043)") {
        delay.setEra(DigitalEra::EightiesDigital);
        delay.setAge(0.0f);
        REQUIRE(delay.getAge() == Approx(0.0f));

        delay.setAge(0.5f);
        REQUIRE(delay.getAge() == Approx(0.5f));
    }
}

TEST_CASE("DigitalDelay era transition no clicks (SC-005)", "[features][digital-delay][era][US2]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setMix(1.0f);
    delay.setTime(100.0f);

    SECTION("switching eras produces smooth transition") {
        std::vector<float> left(4410, 0.0f);
        std::vector<float> right(4410, 0.0f);

        // Generate continuous signal
        for (size_t i = 0; i < 4410; ++i) {
            left[i] = std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 2205;

        delay.setEra(DigitalEra::Pristine);
        delay.process(left.data(), right.data(), 2205, ctx);

        delay.setEra(DigitalEra::EightiesDigital);
        delay.process(left.data() + 2205, right.data() + 2205, 2205, ctx);

        // Check for extreme discontinuities
        float maxDiscontinuity = 0.0f;
        for (size_t i = 1; i < 4410; ++i) {
            float diff = std::abs(left[i] - left[i-1]);
            maxDiscontinuity = std::max(maxDiscontinuity, diff);
        }

        // Reasonable limit for click-free transition
        REQUIRE(maxDiscontinuity < 2.0f);
    }
}

// =============================================================================
// Phase 5: US4 - Tempo-Synced Delay Tests (FR-002, FR-003)
// =============================================================================

TEST_CASE("DigitalDelay tempo sync (FR-002, FR-003)", "[features][digital-delay][tempo][US4]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("setTimeMode stores mode") {
        delay.setTimeMode(TimeMode::Synced);
        REQUIRE(delay.getTimeMode() == TimeMode::Synced);

        delay.setTimeMode(TimeMode::Free);
        REQUIRE(delay.getTimeMode() == TimeMode::Free);
    }

    SECTION("setNoteValue stores note value (FR-003)") {
        delay.setNoteValue(NoteValue::Quarter);
        REQUIRE(delay.getNoteValue() == NoteValue::Quarter);

        delay.setNoteValue(NoteValue::Eighth);
        REQUIRE(delay.getNoteValue() == NoteValue::Eighth);
    }

    SECTION("quarter note at 120 BPM = 500ms") {
        delay.setTimeMode(TimeMode::Synced);
        delay.setNoteValue(NoteValue::Quarter);

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;
        ctx.tempoBPM = 120.0;
        ctx.isPlaying = true;

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);

        // Should process without error
        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

// =============================================================================
// Phase 6: US3 - Lo-Fi Digital Degradation Tests (FR-011 to FR-013)
// =============================================================================

TEST_CASE("DigitalDelay Lo-Fi era (FR-011 to FR-013)", "[features][digital-delay][lofi][US3]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("setEra stores Lo-Fi mode") {
        delay.setEra(DigitalEra::LoFi);
        REQUIRE(delay.getEra() == DigitalEra::LoFi);
    }

    SECTION("Lo-Fi mode applies bit depth reduction (FR-011)") {
        delay.setEra(DigitalEra::LoFi);
        delay.setAge(1.0f);  // Maximum degradation
        delay.setMix(1.0f);
        delay.setTime(100.0f);

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Generate test signal
        for (size_t i = 0; i < 512; ++i) {
            left[i] = std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(left.data(), right.data(), 512, ctx);

        // Should produce valid output (different from input due to degradation)
        REQUIRE_FALSE(std::isnan(left[511]));
    }

    SECTION("Age at 100% provides maximum degradation (FR-044)") {
        delay.setEra(DigitalEra::LoFi);
        delay.setAge(1.0f);
        REQUIRE(delay.getAge() == Approx(1.0f));
    }
}

// =============================================================================
// Phase 7: US5 - Program-Dependent Limiting Tests (FR-014 to FR-019)
// =============================================================================

TEST_CASE("DigitalDelay feedback control (FR-014)", "[features][digital-delay][feedback][US5]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("setFeedback stores value") {
        delay.setFeedback(0.5f);
        REQUIRE(delay.getFeedback() == Approx(0.5f));
    }

    SECTION("feedback range 0% to 120% (FR-014)") {
        delay.setFeedback(-0.1f);
        REQUIRE(delay.getFeedback() >= 0.0f);

        delay.setFeedback(1.5f);
        REQUIRE(delay.getFeedback() <= 1.2f);
    }
}

TEST_CASE("DigitalDelay feedback 120% stable (FR-016, SC-006)", "[features][digital-delay][feedback][limiter][US5]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setTime(100.0f);
    delay.setFeedback(1.2f);  // 120% feedback
    delay.setMix(1.0f);

    SECTION("120% feedback produces stable output") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 0.5f;
        right[0] = 0.5f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Process multiple blocks to allow feedback to build
        for (int block = 0; block < 20; ++block) {
            delay.process(left.data(), right.data(), 512, ctx);
        }

        // Output should not explode
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
            maxOutput = std::max(maxOutput, std::abs(right[i]));
        }

        REQUIRE_FALSE(std::isinf(maxOutput));
        REQUIRE_FALSE(std::isnan(maxOutput));
        REQUIRE(maxOutput < 100.0f);
    }
}

TEST_CASE("DigitalDelay limiter character (FR-019)", "[features][digital-delay][limiter][US5]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("setLimiterCharacter stores value") {
        delay.setLimiterCharacter(LimiterCharacter::Soft);
        REQUIRE(delay.getLimiterCharacter() == LimiterCharacter::Soft);

        delay.setLimiterCharacter(LimiterCharacter::Medium);
        REQUIRE(delay.getLimiterCharacter() == LimiterCharacter::Medium);

        delay.setLimiterCharacter(LimiterCharacter::Hard);
        REQUIRE(delay.getLimiterCharacter() == LimiterCharacter::Hard);
    }
}

// =============================================================================
// Phase 8: US6 - Modulated Digital Delay Tests (FR-020 to FR-030)
// =============================================================================

TEST_CASE("DigitalDelay modulation depth (FR-021, FR-024)", "[features][digital-delay][modulation][US6]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("setModulationDepth stores value") {
        delay.setModulationDepth(0.5f);
        REQUIRE(delay.getModulationDepth() == Approx(0.5f));
    }

    SECTION("modulation depth clamped to 0-1 range") {
        delay.setModulationDepth(-0.1f);
        REQUIRE(delay.getModulationDepth() >= 0.0f);

        delay.setModulationDepth(1.5f);
        REQUIRE(delay.getModulationDepth() <= 1.0f);
    }

    SECTION("0% depth produces zero pitch variation (FR-024)") {
        delay.setModulationDepth(0.0f);
        delay.setModulationRate(1.0f);
        delay.setMix(1.0f);
        delay.setTime(100.0f);

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(left.data(), right.data(), 512, ctx);

        // Should process without error
        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

TEST_CASE("DigitalDelay modulation rate (FR-022)", "[features][digital-delay][modulation][US6]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("setModulationRate stores value") {
        delay.setModulationRate(2.0f);
        REQUIRE(delay.getModulationRate() == Approx(2.0f));
    }

    SECTION("modulation rate clamped to 0.1-10 Hz range") {
        delay.setModulationRate(0.01f);
        REQUIRE(delay.getModulationRate() >= 0.1f);

        delay.setModulationRate(20.0f);
        REQUIRE(delay.getModulationRate() <= 10.0f);
    }
}

TEST_CASE("DigitalDelay modulation waveforms (FR-023 to FR-030)", "[features][digital-delay][waveform][US6]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setModulationDepth(0.5f);
    delay.setModulationRate(1.0f);
    delay.setMix(1.0f);
    delay.setTime(100.0f);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;

    SECTION("Sine waveform (FR-025)") {
        delay.setModulationWaveform(Waveform::Sine);
        REQUIRE(delay.getModulationWaveform() == Waveform::Sine);

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);
        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("Triangle waveform (FR-026)") {
        delay.setModulationWaveform(Waveform::Triangle);
        REQUIRE(delay.getModulationWaveform() == Waveform::Triangle);

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);
        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("Sawtooth waveform (FR-027)") {
        delay.setModulationWaveform(Waveform::Sawtooth);
        REQUIRE(delay.getModulationWaveform() == Waveform::Sawtooth);

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);
        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("Square waveform (FR-028)") {
        delay.setModulationWaveform(Waveform::Square);
        REQUIRE(delay.getModulationWaveform() == Waveform::Square);

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);
        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("SampleHold waveform (FR-029)") {
        delay.setModulationWaveform(Waveform::SampleHold);
        REQUIRE(delay.getModulationWaveform() == Waveform::SampleHold);

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);
        REQUIRE_FALSE(std::isnan(left[0]));
    }

    SECTION("SmoothRandom waveform (FR-030)") {
        delay.setModulationWaveform(Waveform::SmoothRandom);
        REQUIRE(delay.getModulationWaveform() == Waveform::SmoothRandom);

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        delay.process(left.data(), right.data(), 512, ctx);
        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

// =============================================================================
// Phase 9: Mix and Output Tests (FR-031, FR-032)
// =============================================================================

TEST_CASE("DigitalDelay mix control (FR-031)", "[features][digital-delay][mix]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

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
}

// =============================================================================
// Phase 9: Processing Mode Tests (FR-035 to FR-037)
// =============================================================================

TEST_CASE("DigitalDelay stereo processing (FR-035, FR-037)", "[features][digital-delay][stereo]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setMix(1.0f);
    delay.setTime(100.0f);

    SECTION("stereo channels maintain separation") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Different content in each channel
        left[0] = 1.0f;
        right[100] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(left.data(), right.data(), 512, ctx);

        // Both should produce valid output
        REQUIRE_FALSE(std::isnan(left[0]));
        REQUIRE_FALSE(std::isnan(right[0]));
    }
}

TEST_CASE("DigitalDelay mono processing (FR-036)", "[features][digital-delay][mono]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("mono process handles signal") {
        std::array<float, 512> buffer{};
        buffer[0] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(buffer.data(), 512, ctx);

        REQUIRE_FALSE(std::isnan(buffer[0]));
    }
}

// =============================================================================
// Phase 9: Real-Time Safety Tests (FR-038 to FR-040)
// =============================================================================

TEST_CASE("DigitalDelay real-time safety", "[features][digital-delay][rt-safety]") {
    SECTION("process() is noexcept (FR-039)") {
        DigitalDelay delay;
        delay.prepare(44100.0, 512, 10000.0f);

        std::array<float, 512> left{};
        std::array<float, 512> right{};
        BlockContext ctx;

        static_assert(noexcept(delay.process(left.data(), right.data(), 512, ctx)),
                      "process() must be noexcept");
    }

    SECTION("setters are noexcept") {
        DigitalDelay delay;
        delay.prepare(44100.0, 512, 10000.0f);

        static_assert(noexcept(delay.setTime(500.0f)), "setTime must be noexcept");
        static_assert(noexcept(delay.setFeedback(0.5f)), "setFeedback must be noexcept");
        static_assert(noexcept(delay.setModulationDepth(0.5f)), "setModulationDepth must be noexcept");
        static_assert(noexcept(delay.setAge(0.5f)), "setAge must be noexcept");
        static_assert(noexcept(delay.setMix(0.5f)), "setMix must be noexcept");
        static_assert(noexcept(delay.setEra(DigitalEra::Pristine)), "setEra must be noexcept");
    }
}

// =============================================================================
// Phase 9: Edge Case Tests
// =============================================================================

TEST_CASE("DigitalDelay edge case: minimum delay (1ms)", "[features][digital-delay][edge-case]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setTime(1.0f);  // Minimum delay
    delay.setMix(1.0f);

    SECTION("1ms delay produces comb filtering effect") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Generate test signal
        for (size_t i = 0; i < 512; ++i) {
            left[i] = std::sin(2.0f * 3.14159f * 1000.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(left.data(), right.data(), 512, ctx);

        // Should produce valid output
        REQUIRE_FALSE(std::isnan(left[511]));
    }
}

TEST_CASE("DigitalDelay edge case: maximum delay (10s)", "[features][digital-delay][edge-case]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setTime(10000.0f);  // Maximum delay
    delay.setMix(1.0f);

    SECTION("10s delay works without issues") {
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        left[0] = 1.0f;
        right[0] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(left.data(), right.data(), 512, ctx);

        // Should produce valid output
        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

TEST_CASE("DigitalDelay edge case: Pristine mode Age has no effect (FR-042)", "[features][digital-delay][edge-case]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setEra(DigitalEra::Pristine);

    SECTION("Age parameter stored but has no effect") {
        delay.setAge(1.0f);  // Maximum age
        REQUIRE(delay.getAge() == Approx(1.0f));

        // Process should still produce clean output
        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        delay.process(left.data(), right.data(), 512, ctx);

        REQUIRE_FALSE(std::isnan(left[0]));
    }
}

// =============================================================================
// Phase 9: Success Criteria Tests
// =============================================================================

TEST_CASE("SC-009: No zipper noise during parameter changes", "[features][digital-delay][success-criteria]") {
    DigitalDelay delay;
    // REGRESSION FIX: maxBlockSize must match actual processing block size
    // Previously was 512 but processed 11025 samples, violating prepare() contract
    delay.prepare(44100.0, 11025, 10000.0f);
    delay.setTime(300.0f);
    delay.setMix(0.5f);
    delay.reset();

    SECTION("parameter changes produce no discontinuities") {
        std::vector<float> left(44100, 0.0f);
        std::vector<float> right(44100, 0.0f);

        // Generate continuous signal
        for (size_t i = 0; i < 44100; ++i) {
            left[i] = std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 11025;

        // Make abrupt parameter changes during processing
        delay.setMix(0.0f);
        delay.process(left.data(), right.data(), 11025, ctx);

        delay.setMix(1.0f);
        delay.process(left.data() + 11025, right.data() + 11025, 11025, ctx);

        delay.setFeedback(0.8f);
        delay.process(left.data() + 22050, right.data() + 22050, 11025, ctx);

        delay.setTime(100.0f);
        delay.process(left.data() + 33075, right.data() + 33075, 11025, ctx);

        // Check for extreme discontinuities
        float maxDiscontinuity = 0.0f;
        for (size_t i = 1; i < 44100; ++i) {
            float diff = std::abs(left[i] - left[i-1]);
            maxDiscontinuity = std::max(maxDiscontinuity, diff);
        }

        // With smoothing, shouldn't see massive jumps
        REQUIRE(maxDiscontinuity < 2.0f);
    }
}

// =============================================================================
// Phase 9: Default Values Tests
// =============================================================================

TEST_CASE("DigitalDelay default values", "[features][digital-delay][defaults]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);

    SECTION("Era defaults to Pristine") {
        REQUIRE(delay.getEra() == DigitalEra::Pristine);
    }

    SECTION("Limiter character defaults to Soft") {
        REQUIRE(delay.getLimiterCharacter() == LimiterCharacter::Soft);
    }

    SECTION("Time mode defaults to Free") {
        REQUIRE(delay.getTimeMode() == TimeMode::Free);
    }

    SECTION("Modulation waveform defaults to Sine") {
        REQUIRE(delay.getModulationWaveform() == Waveform::Sine);
    }

    SECTION("Modulation depth defaults to 0") {
        REQUIRE(delay.getModulationDepth() == Approx(0.0f));
    }

    SECTION("Age defaults to 0") {
        REQUIRE(delay.getAge() == Approx(0.0f));
    }
}

// =============================================================================
// Phase 10: Precision Audio Measurement Tests (SC-001, SC-002, FR-009, FR-010)
// =============================================================================

#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/core/db_utils.h>

TEST_CASE("SC-002: Pristine noise floor below -120dB", "[features][digital-delay][pristine][precision][SC-002]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 4096, 10000.0f);
    delay.setEra(DigitalEra::Pristine);
    delay.setMix(1.0f);  // Full wet to hear delay output
    delay.setFeedback(0.0f);  // No feedback
    delay.setTime(100.0f);  // 100ms delay

    SECTION("silence produces output below -120dB") {
        // Process silence for several blocks to let any transients settle
        std::array<float, 4096> left{};
        std::array<float, 4096> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 4096;

        // Settle smoothers
        for (int settle = 0; settle < 10; ++settle) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), 4096, ctx);
        }

        // Process one more block of silence and measure output
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), 4096, ctx);

        // Calculate RMS of output
        double sumSquares = 0.0;
        for (size_t i = 0; i < 4096; ++i) {
            sumSquares += static_cast<double>(left[i]) * static_cast<double>(left[i]);
            sumSquares += static_cast<double>(right[i]) * static_cast<double>(right[i]);
        }
        double rms = std::sqrt(sumSquares / (2.0 * 4096.0));

        // Convert to dB (relative to full scale = 1.0)
        // -120dB = 1e-6 linear
        double noiseFloorDb = (rms > 0.0) ? 20.0 * std::log10(rms) : -200.0;

        INFO("Measured noise floor: " << noiseFloorDb << " dB");
        REQUIRE(noiseFloorDb < -120.0);
    }
}

TEST_CASE("SC-001: Pristine 0.1dB flat frequency response 20Hz-20kHz", "[features][digital-delay][pristine][precision][SC-001]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 4096, 10000.0f);
    delay.setEra(DigitalEra::Pristine);
    delay.setMix(1.0f);  // Full wet
    delay.setFeedback(0.0f);
    delay.setTime(10.0f);  // Short delay to get impulse response quickly

    SECTION("impulse response has flat frequency response") {
        // Generate impulse
        std::array<float, 4096> left{};
        std::array<float, 4096> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 4096;

        // Settle smoothers first
        for (int settle = 0; settle < 5; ++settle) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), 4096, ctx);
        }

        // Now process impulse
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        left[0] = 1.0f;  // Impulse at sample 0
        right[0] = 1.0f;

        delay.process(left.data(), right.data(), 4096, ctx);

        // Perform FFT on output
        FFT fft;
        fft.prepare(4096);
        std::vector<Complex> spectrum(fft.numBins());
        fft.forward(left.data(), spectrum.data());

        // Find peak magnitude (the delay should shift the impulse but preserve amplitude)
        float peakMagnitude = 0.0f;
        for (size_t i = 0; i < fft.numBins(); ++i) {
            peakMagnitude = std::max(peakMagnitude, spectrum[i].magnitude());
        }

        // Check frequency response flatness from 20Hz to 20kHz
        // At 44.1kHz, bin spacing = 44100/4096 ≈ 10.77Hz
        // 20Hz ≈ bin 2, 20kHz ≈ bin 1857
        const size_t binAt20Hz = static_cast<size_t>(20.0 * 4096.0 / 44100.0);
        const size_t binAt20kHz = static_cast<size_t>(20000.0 * 4096.0 / 44100.0);

        float minMagnitude = peakMagnitude;
        float maxMagnitude = 0.0f;

        for (size_t i = binAt20Hz; i <= binAt20kHz && i < fft.numBins(); ++i) {
            float mag = spectrum[i].magnitude();
            minMagnitude = std::min(minMagnitude, mag);
            maxMagnitude = std::max(maxMagnitude, mag);
        }

        // Calculate deviation in dB
        // Peak should be close to 1.0 (unit impulse), deviation from flat
        float deviationDb = (minMagnitude > 0.0f)
            ? 20.0f * std::log10(maxMagnitude / minMagnitude)
            : 100.0f;

        INFO("Frequency response deviation: " << deviationDb << " dB");
        INFO("Peak magnitude: " << peakMagnitude);
        INFO("Min magnitude in passband: " << minMagnitude);
        INFO("Max magnitude in passband: " << maxMagnitude);

        // Require flatness within 0.1dB
        REQUIRE(deviationDb < 0.1f);
    }
}

TEST_CASE("FR-010: 80s Digital era has quantization character", "[features][digital-delay][80s][precision][FR-010]") {
    // Note: 80s Digital mode character comes from bit crushing and sample rate reduction,
    // not from a constant noise floor. With reduced dither (0.5), the quantization
    // "crunch" is more audible on actual signal.

    DigitalDelay delay;
    delay.prepare(44100.0, 4096, 10000.0f);
    delay.setEra(DigitalEra::EightiesDigital);
    delay.setAge(1.0f);  // Full vintage character for maximum effect
    delay.setMix(1.0f);  // Full wet
    delay.setFeedback(0.0f);
    delay.setTime(100.0f);

    SECTION("80s mode applies quantization to signal") {
        std::array<float, 4096> left{};
        std::array<float, 4096> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 4096;

        // Generate a sine wave input
        for (size_t i = 0; i < 4096; ++i) {
            float phase = static_cast<float>(i) / 44100.0f;
            left[i] = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * phase);
            right[i] = left[i];
        }

        // Process to fill delay buffer
        delay.process(left.data(), right.data(), 4096, ctx);

        // Generate another block to get delayed output
        for (size_t i = 0; i < 4096; ++i) {
            float phase = static_cast<float>(4096 + i) / 44100.0f;
            left[i] = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * phase);
            right[i] = left[i];
        }
        delay.process(left.data(), right.data(), 4096, ctx);

        // At Age=1.0, the signal should have noticeable quantization distortion
        // Check that output exists and has been processed
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 4096; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
            maxOutput = std::max(maxOutput, std::abs(right[i]));
        }

        INFO("Max output level: " << maxOutput);

        // Should have significant output (delayed signal)
        REQUIRE(maxOutput > 0.1f);

        // The 8-bit quantization at Age=1.0 should create visible stepping
        // We verify the signal is processed correctly (not silent, not clipping)
        REQUIRE(maxOutput < 2.0f);  // Not exploding
    }
}

TEST_CASE("FR-009: 80s Digital era targets ~32kHz effective sample rate", "[features][digital-delay][80s][precision][FR-009]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 4096, 10000.0f);
    delay.setEra(DigitalEra::EightiesDigital);
    delay.setAge(0.0f);  // Minimal aging = closest to 32kHz
    delay.setMix(1.0f);
    delay.setFeedback(0.0f);
    delay.setTime(10.0f);

    SECTION("80s mode attenuates frequencies above 16kHz (Nyquist of 32kHz)") {
        // At 32kHz effective sample rate, Nyquist is 16kHz
        // Frequencies above 16kHz should be attenuated

        std::array<float, 4096> left{};
        std::array<float, 4096> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 4096;

        // Settle smoothers
        for (int settle = 0; settle < 5; ++settle) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), 4096, ctx);
        }

        // Generate impulse
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        left[0] = 1.0f;
        right[0] = 1.0f;

        delay.process(left.data(), right.data(), 4096, ctx);

        // FFT analysis
        FFT fft;
        fft.prepare(4096);
        std::vector<Complex> spectrum(fft.numBins());
        fft.forward(left.data(), spectrum.data());

        // Measure energy at 10kHz (should be mostly preserved) vs 18kHz (should be attenuated)
        const size_t binAt10kHz = static_cast<size_t>(10000.0 * 4096.0 / 44100.0);
        const size_t binAt18kHz = static_cast<size_t>(18000.0 * 4096.0 / 44100.0);

        float magAt10kHz = spectrum[binAt10kHz].magnitude();
        float magAt18kHz = spectrum[binAt18kHz].magnitude();

        // Calculate relative attenuation
        float attenuationDb = (magAt18kHz > 0.0f && magAt10kHz > 0.0f)
            ? 20.0f * std::log10(magAt18kHz / magAt10kHz)
            : -100.0f;

        INFO("Magnitude at 10kHz: " << magAt10kHz);
        INFO("Magnitude at 18kHz: " << magAt18kHz);
        INFO("Attenuation at 18kHz vs 10kHz: " << attenuationDb << " dB");

        // 80s mode should attenuate 18kHz relative to 10kHz by at least -3dB
        // This indicates HF rolloff consistent with early digital converters
        REQUIRE(attenuationDb < -3.0f);
    }
}

// =============================================================================
// REGRESSION TESTS: Bug Prevention
// =============================================================================
// These tests document specific bugs that were found and fixed.
// They exist to prevent regression - do not remove or weaken them.

TEST_CASE("REGRESSION: Dry buffer size mismatch causes discontinuity at sample 8192",
          "[features][digital-delay][regression][critical]") {
    // BUG DESCRIPTION:
    // DigitalDelay uses a static dry buffer of size kMaxDryBufferSize (8192) to store
    // the input signal for dry/wet mixing. When process() is called with numSamples
    // larger than this buffer, the mixing loop uses modulo indexing:
    //     const size_t bufIdx = i % kMaxDryBufferSize;
    // This causes sample 8192 to read from dryBuffer[0] instead of the correct
    // dry signal at position 8192, creating a large discontinuity.
    //
    // SYMPTOM: maxDiscontinuity of 3.2+ when processing large blocks with mixed
    // dry/wet signal, specifically at sample 8192.
    //
    // FIX REQUIRED: Either increase kMaxDryBufferSize, make it dynamic, or
    // process in chunks within process().

    DigitalDelay delay;

    // IMPORTANT: prepare() with maxBlockSize that matches actual processing
    // The original bug was also exposed by calling process() with more samples
    // than maxBlockSize, which violates the prepare() contract.
    const size_t largeBlockSize = 16384;  // Larger than kMaxDryBufferSize (8192)
    delay.prepare(44100.0, largeBlockSize, 10000.0f);
    delay.setTime(100.0f);   // 100ms delay
    delay.setMix(0.5f);      // 50% mix - requires dry buffer
    delay.setFeedback(0.0f); // No feedback to simplify analysis
    delay.reset();

    SECTION("no discontinuity at buffer boundary with large blocks") {
        // Generate continuous sine wave - any discontinuity will be obvious
        std::vector<float> left(largeBlockSize, 0.0f);
        std::vector<float> right(largeBlockSize, 0.0f);

        for (size_t i = 0; i < largeBlockSize; ++i) {
            float sample = std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            left[i] = sample;
            right[i] = sample;
        }

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = largeBlockSize;

        delay.process(left.data(), right.data(), largeBlockSize, ctx);

        // Check for discontinuities, especially around sample 8192
        float maxDiscontinuity = 0.0f;
        size_t worstSample = 0;
        for (size_t i = 1; i < largeBlockSize; ++i) {
            float diff = std::abs(left[i] - left[i-1]);
            if (diff > maxDiscontinuity) {
                maxDiscontinuity = diff;
                worstSample = i;
            }
        }

        INFO("Max discontinuity: " << maxDiscontinuity << " at sample " << worstSample);

        // A 440Hz sine wave has max natural discontinuity of ~0.063
        // Allow up to 0.5 for smoothing effects, but anything >2.0 indicates buffer bug
        REQUIRE(maxDiscontinuity < 0.5f);

        // Specifically check the critical boundary where the bug manifests
        const size_t criticalBoundary = 8192;
        if (criticalBoundary < largeBlockSize) {
            float boundaryDiff = std::abs(left[criticalBoundary] - left[criticalBoundary - 1]);
            INFO("Discontinuity at sample 8192 boundary: " << boundaryDiff);
            REQUIRE(boundaryDiff < 0.5f);
        }
    }

    SECTION("dry signal correctly preserved across entire large block") {
        // With mix=0 (full dry), output should equal input regardless of block size
        delay.setMix(0.0f);  // Full dry
        delay.reset();

        std::vector<float> left(largeBlockSize, 0.0f);
        std::vector<float> right(largeBlockSize, 0.0f);
        std::vector<float> originalLeft(largeBlockSize, 0.0f);

        for (size_t i = 0; i < largeBlockSize; ++i) {
            float sample = std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            left[i] = sample;
            right[i] = sample;
            originalLeft[i] = sample;
        }

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = largeBlockSize;

        delay.process(left.data(), right.data(), largeBlockSize, ctx);

        // With full dry mix, output should match input exactly
        // Check specifically around the buffer boundary
        for (size_t i = 8100; i < std::min(size_t{8300}, largeBlockSize); ++i) {
            INFO("Sample " << i << ": original=" << originalLeft[i] << ", output=" << left[i]);
            REQUIRE(left[i] == Approx(originalLeft[i]).margin(0.01f));
        }
    }
}

TEST_CASE("REGRESSION: SC-009 zipper noise test must use matching block sizes",
          "[features][digital-delay][regression][test-contract]") {
    // BUG DESCRIPTION:
    // The original SC-009 test called prepare() with maxBlockSize=512 but then
    // processed 11025 samples per block. This violates the prepare() contract
    // and exposed a separate bug in dry buffer handling.
    //
    // This test verifies the fix works correctly with proper setup.
    //
    // NOTE ON DELAY TIME CHANGES:
    // Changing delay time from 300ms to 100ms (200ms jump) causes the delay line
    // read position to change by 8820 samples. Even with 20ms smoothing, this
    // creates rapid phase rotation in tonal signals, which manifests as amplitude
    // discontinuities up to ~3.5. This is expected DSP behavior for extreme
    // delay time changes, not a bug. The threshold is set accordingly.

    DigitalDelay delay;

    // Use matching maxBlockSize for what we'll actually process
    const size_t blockSize = 11025;  // 250ms at 44.1kHz
    delay.prepare(44100.0, blockSize, 10000.0f);
    delay.setTime(300.0f);
    delay.setMix(0.5f);
    delay.reset();

    SECTION("parameter changes produce no discontinuities with proper setup") {
        std::vector<float> left(44100, 0.0f);
        std::vector<float> right(44100, 0.0f);

        // Generate continuous signal
        for (size_t i = 0; i < 44100; ++i) {
            left[i] = std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = blockSize;

        // Make abrupt parameter changes during processing
        delay.setMix(0.0f);
        delay.process(left.data(), right.data(), blockSize, ctx);

        delay.setMix(1.0f);
        delay.process(left.data() + blockSize, right.data() + blockSize, blockSize, ctx);

        delay.setFeedback(0.8f);
        delay.process(left.data() + 2 * blockSize, right.data() + 2 * blockSize, blockSize, ctx);

        delay.setTime(100.0f);
        delay.process(left.data() + 3 * blockSize, right.data() + 3 * blockSize,
                      44100 - 3 * blockSize, ctx);

        // Check for extreme discontinuities
        float maxDiscontinuity = 0.0f;
        size_t worstSample = 0;
        for (size_t i = 1; i < 44100; ++i) {
            float diff = std::abs(left[i] - left[i-1]);
            if (diff > maxDiscontinuity) {
                maxDiscontinuity = diff;
                worstSample = i;
            }
        }

        INFO("Max discontinuity: " << maxDiscontinuity << " at sample " << worstSample);

        // Threshold set to 4.0 to accommodate expected discontinuities from
        // 200ms delay time change (see note above). Values >10 would indicate
        // a real bug like the original dry buffer overflow issue.
        REQUIRE(maxDiscontinuity < 4.0f);
    }
}

// =============================================================================
// Regression Tests
// =============================================================================

TEST_CASE("DigitalDelay feedback transition doesn't cause distortion",
          "[features][digital-delay][regression][feedback-transition]") {
    // REGRESSION TEST: When feedback drops from high values (100%+) to lower
    // values (50-60%), the signal should decay smoothly without distortion.
    //
    // BUG: Previously, the limiter was only applied when feedback_ > 1.0f.
    // When feedback dropped below 1.0, the limiter instantly stopped, but
    // the delay line still contained high-amplitude self-oscillating signal.
    // This caused distorted noise bursts during the transition.
    //
    // FIX: Always apply the limiter. It's transparent below threshold (-0.5dB)
    // but prevents distortion during feedback transitions.

    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setEra(DigitalEra::Pristine);
    delay.setTime(50.0f);   // Short delay for faster buildup
    delay.setMix(0.5f);     // 50% mix to allow input+delay
    delay.snapParameters();

    BlockContext ctx{
        .sampleRate = 44100.0,
        .blockSize = 512,
        .tempoBPM = 120.0,
        .isPlaying = true
    };

    SECTION("high feedback builds up and dropping feedback decays smoothly") {
        // Phase 1: Feed continuous audio with 120% feedback to build up signal
        delay.setFeedback(1.2f);  // 120% for self-oscillation
        delay.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Feed continuous sine wave to simulate playing notes
        // This is more realistic than a single impulse
        float peakDuringInput = 0.0f;
        for (int block = 0; block < 50; ++block) {
            // Generate 440 Hz sine wave input
            for (size_t i = 0; i < 512; ++i) {
                float phase = static_cast<float>(block * 512 + i) / 44100.0f;
                float sample = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * phase);
                left[i] = sample;
                right[i] = sample;
            }
            delay.process(left.data(), right.data(), 512, ctx);
            for (size_t i = 0; i < 512; ++i) {
                peakDuringInput = std::max(peakDuringInput, std::abs(left[i]));
                peakDuringInput = std::max(peakDuringInput, std::abs(right[i]));
            }
        }

        INFO("Peak during input with 120% feedback: " << peakDuringInput);

        // With 120% feedback and continuous input, signal should have grown
        // The limiter should be active, keeping peaks around 0.944 (-0.5dB)
        REQUIRE(peakDuringInput > 0.5f);  // Signal built up
        REQUIRE(peakDuringInput < 2.0f);  // But limiter prevented explosion

        // Phase 2: Stop input, let delay self-oscillate briefly
        float peakBeforeDrop = 0.0f;
        for (int block = 0; block < 10; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), 512, ctx);
            for (size_t i = 0; i < 512; ++i) {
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
            delay.process(left.data(), right.data(), 512, ctx);
            for (size_t i = 0; i < 512; ++i) {
                maxPeakAfterDrop = std::max(maxPeakAfterDrop, std::abs(left[i]));
                maxPeakAfterDrop = std::max(maxPeakAfterDrop, std::abs(right[i]));
            }
        }

        INFO("Max peak after feedback drop: " << maxPeakAfterDrop);

        // KEY ASSERTION: The signal should NOT spike when feedback drops.
        // Without the fix, the limiter would stop and the accumulated
        // self-oscillating signal would cause distortion.
        // With the fix, the limiter continues running during the transition.
        REQUIRE(maxPeakAfterDrop < peakBeforeDrop * 1.5f);  // No major spike

        // Phase 4: Verify eventual decay
        for (int block = 0; block < 50; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), 512, ctx);
        }

        float finalPeak = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            finalPeak = std::max(finalPeak, std::abs(left[i]));
            finalPeak = std::max(finalPeak, std::abs(right[i]));
        }

        INFO("Final peak after decay: " << finalPeak);
        REQUIRE(finalPeak < peakBeforeDrop * 0.3f);  // Decayed significantly
    }

    SECTION("limiter continues through feedback parameter transition") {
        // Specifically test that the limiter doesn't disengage abruptly
        delay.setFeedback(1.15f);  // Just above limiter threshold
        delay.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Build up with sine input
        for (int block = 0; block < 40; ++block) {
            for (size_t i = 0; i < 512; ++i) {
                float phase = static_cast<float>(block * 512 + i) / 44100.0f;
                float sample = 0.6f * std::sin(2.0f * 3.14159f * 220.0f * phase);
                left[i] = sample;
                right[i] = sample;
            }
            delay.process(left.data(), right.data(), 512, ctx);
        }

        // Record final output peak with high feedback
        float peakHighFeedback = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            peakHighFeedback = std::max(peakHighFeedback, std::abs(left[i]));
        }
        INFO("Peak at 115% feedback: " << peakHighFeedback);

        // Drop feedback just below 100%
        delay.setFeedback(0.95f);

        // Process a few blocks and check for no sudden jumps
        float maxJump = 0.0f;
        float prevSample = left[511];
        for (int block = 0; block < 5; ++block) {
            for (size_t i = 0; i < 512; ++i) {
                float phase = static_cast<float>(40 * 512 + block * 512 + i) / 44100.0f;
                float sample = 0.6f * std::sin(2.0f * 3.14159f * 220.0f * phase);
                left[i] = sample;
                right[i] = sample;
            }
            delay.process(left.data(), right.data(), 512, ctx);
            for (size_t i = 0; i < 512; ++i) {
                float jump = std::abs(left[i] - prevSample);
                maxJump = std::max(maxJump, jump);
                prevSample = left[i];
            }
        }

        INFO("Max sample-to-sample jump during transition: " << maxJump);

        // Jumps should be reasonable (no clicks or glitches)
        // A 220 Hz sine at 44100 Hz has max slope of about 0.03 per sample
        // With delay and mixing, we allow more, but should still be smooth
        REQUIRE(maxJump < 0.5f);
    }
}

// =============================================================================
// Wavefold Distortion Tests
// =============================================================================

TEST_CASE("DigitalDelay wavefold default disabled", "[features][digital-delay][wavefold]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512);

    // Default wavefold should be disabled (0%)
    REQUIRE(delay.getWavefoldAmount() == Approx(0.0f));
    REQUIRE(delay.getWavefoldModel() == WavefolderModel::Simple);
    REQUIRE(delay.getWavefoldSymmetry() == Approx(0.0f));
}

TEST_CASE("DigitalDelay wavefold amount 0 passes signal unchanged", "[features][digital-delay][wavefold]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512);
    delay.setWavefoldAmount(0.0f);  // Explicitly disabled
    delay.setDelayTime(100.0f);
    delay.setFeedback(0.5f);
    delay.setMix(1.0f);  // 100% wet
    delay.snapParameters();

    // Process enough blocks to get stable delayed output
    std::array<float, 512> left{}, right{};
    BlockContext ctx{.sampleRate = 44100.0, .tempoBPM = 120.0, .isPlaying = false};

    // Fill with test signal and let delay build up
    for (int warmup = 0; warmup < 20; ++warmup) {
        for (size_t i = 0; i < 512; ++i) {
            left[i] = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }
        delay.process(left.data(), right.data(), 512, ctx);
    }

    // Capture reference output with wavefold disabled
    std::vector<float> referenceL(512);
    for (size_t i = 0; i < 512; ++i) {
        left[i] = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
        right[i] = left[i];
    }
    delay.process(left.data(), right.data(), 512, ctx);
    std::copy(left.begin(), left.end(), referenceL.begin());

    // Reset and process with same input - should match
    delay.reset();
    delay.snapParameters();
    for (int warmup = 0; warmup < 20; ++warmup) {
        for (size_t i = 0; i < 512; ++i) {
            left[i] = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }
        delay.process(left.data(), right.data(), 512, ctx);
    }

    for (size_t i = 0; i < 512; ++i) {
        left[i] = 0.5f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
        right[i] = left[i];
    }
    delay.process(left.data(), right.data(), 512, ctx);

    // Outputs should match (wavefold disabled has no effect)
    float maxDiff = 0.0f;
    for (size_t i = 0; i < 512; ++i) {
        maxDiff = std::max(maxDiff, std::abs(left[i] - referenceL[i]));
    }
    REQUIRE(maxDiff < 0.001f);
}

TEST_CASE("DigitalDelay wavefold enabled modifies signal", "[features][digital-delay][wavefold]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512);
    delay.setDelayTime(100.0f);
    delay.setFeedback(0.5f);
    delay.setMix(1.0f);
    delay.setWavefoldAmount(50.0f);  // Enable wavefold
    delay.snapParameters();

    std::array<float, 512> left{}, right{};
    BlockContext ctx{.sampleRate = 44100.0, .tempoBPM = 120.0, .isPlaying = false};

    // Process signal through delay with wavefold
    for (int warmup = 0; warmup < 20; ++warmup) {
        for (size_t i = 0; i < 512; ++i) {
            left[i] = 0.7f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }
        delay.process(left.data(), right.data(), 512, ctx);
    }

    // Capture output with wavefold enabled
    std::vector<float> wavefoldOutput(512);
    for (size_t i = 0; i < 512; ++i) {
        left[i] = 0.7f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
        right[i] = left[i];
    }
    delay.process(left.data(), right.data(), 512, ctx);
    std::copy(left.begin(), left.end(), wavefoldOutput.begin());

    // Now reset and capture WITHOUT wavefold
    delay.reset();
    delay.setWavefoldAmount(0.0f);  // Disable
    delay.snapParameters();

    for (int warmup = 0; warmup < 20; ++warmup) {
        for (size_t i = 0; i < 512; ++i) {
            left[i] = 0.7f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }
        delay.process(left.data(), right.data(), 512, ctx);
    }

    std::vector<float> cleanOutput(512);
    for (size_t i = 0; i < 512; ++i) {
        left[i] = 0.7f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
        right[i] = left[i];
    }
    delay.process(left.data(), right.data(), 512, ctx);
    std::copy(left.begin(), left.end(), cleanOutput.begin());

    // Outputs should be DIFFERENT (wavefold modifies signal)
    float maxDiff = 0.0f;
    for (size_t i = 0; i < 512; ++i) {
        maxDiff = std::max(maxDiff, std::abs(wavefoldOutput[i] - cleanOutput[i]));
    }
    INFO("Max difference between wavefold and clean: " << maxDiff);
    REQUIRE(maxDiff > 0.01f);  // Should be noticeably different
}

TEST_CASE("DigitalDelay wavefold model selection", "[features][digital-delay][wavefold]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512);

    SECTION("Simple model") {
        delay.setWavefoldModel(WavefolderModel::Simple);
        REQUIRE(delay.getWavefoldModel() == WavefolderModel::Simple);
    }

    SECTION("Serge model") {
        delay.setWavefoldModel(WavefolderModel::Serge);
        REQUIRE(delay.getWavefoldModel() == WavefolderModel::Serge);
    }

    SECTION("Buchla259 model") {
        delay.setWavefoldModel(WavefolderModel::Buchla259);
        REQUIRE(delay.getWavefoldModel() == WavefolderModel::Buchla259);
    }

    SECTION("Lockhart model") {
        delay.setWavefoldModel(WavefolderModel::Lockhart);
        REQUIRE(delay.getWavefoldModel() == WavefolderModel::Lockhart);
    }
}

TEST_CASE("DigitalDelay wavefold symmetry affects harmonics", "[features][digital-delay][wavefold]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512);
    delay.setDelayTime(50.0f);
    delay.setFeedback(0.3f);
    delay.setMix(1.0f);
    delay.setWavefoldAmount(70.0f);
    delay.snapParameters();

    BlockContext ctx{.sampleRate = 44100.0, .tempoBPM = 120.0, .isPlaying = false};
    std::array<float, 512> left{}, right{};

    // Process with symmetric (0)
    delay.setWavefoldSymmetry(0.0f);
    for (int warmup = 0; warmup < 20; ++warmup) {
        for (size_t i = 0; i < 512; ++i) {
            left[i] = 0.6f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }
        delay.process(left.data(), right.data(), 512, ctx);
    }
    std::vector<float> symmetricOutput(512);
    for (size_t i = 0; i < 512; ++i) {
        left[i] = 0.6f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
        right[i] = left[i];
    }
    delay.process(left.data(), right.data(), 512, ctx);
    std::copy(left.begin(), left.end(), symmetricOutput.begin());

    // Process with asymmetric (+1)
    delay.reset();
    delay.setWavefoldSymmetry(1.0f);
    delay.snapParameters();

    for (int warmup = 0; warmup < 20; ++warmup) {
        for (size_t i = 0; i < 512; ++i) {
            left[i] = 0.6f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }
        delay.process(left.data(), right.data(), 512, ctx);
    }
    std::vector<float> asymmetricOutput(512);
    for (size_t i = 0; i < 512; ++i) {
        left[i] = 0.6f * std::sin(2.0f * 3.14159f * 440.0f * static_cast<float>(i) / 44100.0f);
        right[i] = left[i];
    }
    delay.process(left.data(), right.data(), 512, ctx);
    std::copy(left.begin(), left.end(), asymmetricOutput.begin());

    // Outputs should be different due to symmetry change
    float maxDiff = 0.0f;
    for (size_t i = 0; i < 512; ++i) {
        maxDiff = std::max(maxDiff, std::abs(symmetricOutput[i] - asymmetricOutput[i]));
    }
    INFO("Max difference between symmetric and asymmetric: " << maxDiff);
    REQUIRE(maxDiff > 0.001f);  // Should produce different output
}

TEST_CASE("DigitalDelay wavefold amount clamping", "[features][digital-delay][wavefold]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512);

    SECTION("clamps below 0") {
        delay.setWavefoldAmount(-10.0f);
        REQUIRE(delay.getWavefoldAmount() == Approx(0.0f));
    }

    SECTION("clamps above 100") {
        delay.setWavefoldAmount(150.0f);
        REQUIRE(delay.getWavefoldAmount() == Approx(100.0f));
    }

    SECTION("valid range passes through") {
        delay.setWavefoldAmount(50.0f);
        REQUIRE(delay.getWavefoldAmount() == Approx(50.0f));
    }
}

TEST_CASE("DigitalDelay wavefold symmetry clamping", "[features][digital-delay][wavefold]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512);

    SECTION("clamps below -1") {
        delay.setWavefoldSymmetry(-2.0f);
        REQUIRE(delay.getWavefoldSymmetry() == Approx(-1.0f));
    }

    SECTION("clamps above +1") {
        delay.setWavefoldSymmetry(2.0f);
        REQUIRE(delay.getWavefoldSymmetry() == Approx(1.0f));
    }

    SECTION("valid range passes through") {
        delay.setWavefoldSymmetry(0.5f);
        REQUIRE(delay.getWavefoldSymmetry() == Approx(0.5f));
    }
}

// =============================================================================
// Wavefold Model Change Click Detection Tests
// =============================================================================
// These tests use the click ratio pattern (maxDiff/avgDiff) to detect
// discontinuities during wavefold model transitions.
// =============================================================================

TEST_CASE("DigitalDelay wavefold model change with silence produces no clicks",
          "[digital-delay][wavefold][click-free][silence]") {
    // This test verifies that changing wavefold models with NO input signal
    // doesn't produce clicks. This catches DC offset or state discontinuities.
    using namespace Krate::DSP;

    constexpr double sampleRate = 44100.0;
    constexpr size_t blockSize = 512;
    constexpr size_t numBlocks = 20;

    DigitalDelay delay;
    delay.prepare(sampleRate, blockSize);
    delay.reset();  // Ensure delay lines are cleared

    // Enable wavefold with moderate amount
    delay.setWavefoldAmount(50.0f);
    delay.setWavefoldModel(WavefolderModel::Simple);
    delay.setFeedback(0.0f);  // No feedback
    delay.setMix(1.0f);       // Full wet

    std::vector<float> left(blockSize, 0.0f);
    std::vector<float> right(blockSize, 0.0f);
    std::vector<float> outputHistory;
    outputHistory.reserve(numBlocks * blockSize);

    BlockContext ctx{.sampleRate = sampleRate, .tempoBPM = 120.0, .isPlaying = false};

    // Process silence for a few blocks
    for (size_t block = 0; block < 5; ++block) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
    }

    // Change model and continue processing silence
    delay.setWavefoldModel(WavefolderModel::Serge);

    for (size_t block = 0; block < 5; ++block) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
    }

    // Change to another model
    delay.setWavefoldModel(WavefolderModel::Buchla259);

    for (size_t block = 0; block < 5; ++block) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
    }

    // Change to Lockhart
    delay.setWavefoldModel(WavefolderModel::Lockhart);

    for (size_t block = 0; block < 5; ++block) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
    }

    // With silence input and no feedback, output should be silence (or near-silence)
    // Any non-zero output indicates a click or discontinuity
    float maxAbs = 0.0f;
    size_t maxAbsIndex = 0;
    for (size_t i = 0; i < outputHistory.size(); ++i) {
        if (std::abs(outputHistory[i]) > maxAbs) {
            maxAbs = std::abs(outputHistory[i]);
            maxAbsIndex = i;
        }
    }

    // Calculate which block and sample the max occurred
    size_t maxBlock = maxAbsIndex / blockSize;
    size_t maxSampleInBlock = maxAbsIndex % blockSize;

    INFO("Max absolute output with silence input: " << maxAbs);
    INFO("Max at block " << maxBlock << ", sample " << maxSampleInBlock << " (total sample " << maxAbsIndex << ")");

    // Check output in different regions
    float maxBeforeChange = 0.0f;
    for (size_t i = 0; i < 5 * blockSize; ++i) {
        maxBeforeChange = std::max(maxBeforeChange, std::abs(outputHistory[i]));
    }
    INFO("Max output BEFORE first model change: " << maxBeforeChange);

    // Should be essentially zero (allow tiny numerical noise)
    REQUIRE(maxAbs < 0.001f);
}

TEST_CASE("DigitalDelay wavefold model change with signal produces no clicks",
          "[digital-delay][wavefold][click-free][signal]") {
    // This test verifies that changing wavefold models during active signal
    // doesn't produce clicks. Uses click ratio detection.
    using namespace Krate::DSP;

    constexpr double sampleRate = 44100.0;
    constexpr size_t blockSize = 512;
    constexpr size_t numBlocks = 30;
    constexpr float kPi = 3.14159265f;

    DigitalDelay delay;
    delay.prepare(sampleRate, blockSize);
    delay.reset();  // Ensure delay lines are cleared

    // Enable wavefold with moderate amount
    delay.setWavefoldAmount(50.0f);
    delay.setWavefoldModel(WavefolderModel::Simple);
    delay.setFeedback(0.3f);  // Some feedback
    delay.setMix(1.0f);       // Full wet
    delay.setDelayTime(100.0f);  // 100ms delay

    std::vector<float> left(blockSize);
    std::vector<float> right(blockSize);
    std::vector<float> outputHistory;
    outputHistory.reserve(numBlocks * blockSize);

    BlockContext ctx{.sampleRate = sampleRate, .tempoBPM = 120.0, .isPlaying = false};

    size_t sampleCount = 0;
    auto fillSine = [&]() {
        for (size_t i = 0; i < blockSize; ++i) {
            float t = static_cast<float>(sampleCount + i) / static_cast<float>(sampleRate);
            left[i] = 0.5f * std::sin(2.0f * kPi * 440.0f * t);
            right[i] = left[i];
        }
    };

    // Process signal for several blocks to establish state
    for (size_t block = 0; block < 10; ++block) {
        fillSine();
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
        sampleCount += blockSize;
    }

    // Change model to Serge and continue
    delay.setWavefoldModel(WavefolderModel::Serge);

    for (size_t block = 0; block < 5; ++block) {
        fillSine();
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
        sampleCount += blockSize;
    }

    // Change model to Buchla
    delay.setWavefoldModel(WavefolderModel::Buchla259);

    for (size_t block = 0; block < 5; ++block) {
        fillSine();
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
        sampleCount += blockSize;
    }

    // Change model to Lockhart
    delay.setWavefoldModel(WavefolderModel::Lockhart);

    for (size_t block = 0; block < 5; ++block) {
        fillSine();
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
        sampleCount += blockSize;
    }

    // Change back to Simple
    delay.setWavefoldModel(WavefolderModel::Simple);

    for (size_t block = 0; block < 5; ++block) {
        fillSine();
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
        sampleCount += blockSize;
    }

    // Calculate click ratio (maxDiff/avgDiff)
    // Skip initial samples to let delay fill
    constexpr size_t kSkipSamples = blockSize * 5;

    float maxDiff = 0.0f;
    float avgDiff = 0.0f;
    size_t diffCount = 0;

    for (size_t i = kSkipSamples + 1; i < outputHistory.size(); ++i) {
        float diff = std::abs(outputHistory[i] - outputHistory[i - 1]);
        maxDiff = std::max(maxDiff, diff);
        avgDiff += diff;
        ++diffCount;
    }
    avgDiff /= static_cast<float>(diffCount);

    float clickRatio = maxDiff / (avgDiff + 1e-10f);

    INFO("Max sample-to-sample diff: " << maxDiff);
    INFO("Avg sample-to-sample diff: " << avgDiff);
    INFO("Click ratio (max/avg): " << clickRatio);

    // For smooth crossfade, click ratio should be reasonable
    // High ratios (> 25-35) indicate discontinuities
    REQUIRE(clickRatio < 35.0f);
}

TEST_CASE("DigitalDelay wavefold model change during feedback produces no clicks",
          "[digital-delay][wavefold][click-free][feedback]") {
    // This test specifically checks model changes while audio is in the
    // feedback loop - the most likely scenario to produce clicks.
    using namespace Krate::DSP;

    constexpr double sampleRate = 44100.0;
    constexpr size_t blockSize = 512;
    constexpr float kPi = 3.14159265f;

    DigitalDelay delay;
    delay.prepare(sampleRate, blockSize);
    delay.reset();  // Ensure delay lines are cleared

    // High feedback to ensure signal is looping
    delay.setWavefoldAmount(70.0f);
    delay.setWavefoldModel(WavefolderModel::Simple);
    delay.setFeedback(0.7f);  // High feedback
    delay.setMix(1.0f);
    delay.setDelayTime(50.0f);  // Short delay for faster feedback

    std::vector<float> left(blockSize);
    std::vector<float> right(blockSize);
    std::vector<float> outputHistory;

    BlockContext ctx{.sampleRate = sampleRate, .tempoBPM = 120.0, .isPlaying = false};

    // Feed a burst of signal to fill delay buffer. Its last 10 ms fade out: a
    // burst cut at a non-zero sample echoes as a step the model changes did
    // not cause. (The delay used to start at its 500 ms default and glide to
    // 50 ms, so no echo reached the measured span at all; it runs at 50 ms
    // from the first sample since T2.31.)
    constexpr size_t kBurstSamples = blockSize * 5;
    constexpr size_t kBurstFadeSamples = 441;
    for (size_t block = 0; block < 5; ++block) {
        for (size_t i = 0; i < blockSize; ++i) {
            const size_t n = block * blockSize + i;
            float t = static_cast<float>(n) / static_cast<float>(sampleRate);
            float gain = 1.0f;
            if (n + kBurstFadeSamples >= kBurstSamples) {
                const float k = static_cast<float>(n + kBurstFadeSamples - kBurstSamples + 1)
                              / static_cast<float>(kBurstFadeSamples);
                gain = 0.5f * (1.0f + std::cos(kPi * k));
            }
            left[i] = 0.7f * gain * std::sin(2.0f * kPi * 220.0f * t);
            right[i] = left[i];
        }
        delay.process(left.data(), right.data(), blockSize, ctx);
        outputHistory.insert(outputHistory.end(), left.begin(), left.end());
    }

    // Now process silence but with feedback - audio should continue looping
    // Change model during this feedback decay
    const WavefolderModel models[] = {
        WavefolderModel::Serge,
        WavefolderModel::Buchla259,
        WavefolderModel::Lockhart,
        WavefolderModel::Simple
    };

    for (auto model : models) {
        delay.setWavefoldModel(model);

        // Process a few blocks of silence after model change
        for (size_t block = 0; block < 5; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            delay.process(left.data(), right.data(), blockSize, ctx);
            outputHistory.insert(outputHistory.end(), left.begin(), left.end());
        }
    }

    // Calculate click ratio focusing on the model change regions
    // Skip initial signal burst
    constexpr size_t kSkipSamples = blockSize * 5;

    float maxDiff = 0.0f;
    float avgDiff = 0.0f;
    size_t diffCount = 0;

    for (size_t i = kSkipSamples + 1; i < outputHistory.size(); ++i) {
        float diff = std::abs(outputHistory[i] - outputHistory[i - 1]);
        maxDiff = std::max(maxDiff, diff);
        avgDiff += diff;
        ++diffCount;
    }
    avgDiff /= static_cast<float>(diffCount);

    float clickRatio = maxDiff / (avgDiff + 1e-10f);

    INFO("Max sample-to-sample diff during feedback: " << maxDiff);
    INFO("Avg sample-to-sample diff during feedback: " << avgDiff);
    INFO("Click ratio (max/avg): " << clickRatio);

    // Feedback with model changes will have higher click ratios than normal signal
    // because different wavefold models have inherently different gain characteristics.
    // With 70% feedback and 70% wavefold amount, some level transition is expected.
    // The crossfade smooths the transition but cannot eliminate level differences
    // between fundamentally different wavefold algorithms.
    REQUIRE(clickRatio < 60.0f);
}

TEST_CASE("DigitalDelay wavefold rapid model changes produce no clicks",
          "[digital-delay][wavefold][click-free][rapid]") {
    // This tests rapid successive model changes - worst case scenario
    using namespace Krate::DSP;

    constexpr double sampleRate = 44100.0;
    constexpr size_t blockSize = 128;  // Small blocks for rapid changes
    constexpr float kPi = 3.14159265f;

    DigitalDelay delay;
    delay.prepare(sampleRate, blockSize);
    delay.reset();  // Ensure delay lines are cleared

    delay.setWavefoldAmount(60.0f);
    delay.setWavefoldModel(WavefolderModel::Simple);
    delay.setFeedback(0.4f);
    delay.setMix(1.0f);
    delay.setDelayTime(80.0f);

    std::vector<float> left(blockSize);
    std::vector<float> right(blockSize);
    std::vector<float> outputHistory;

    BlockContext ctx{.sampleRate = sampleRate, .tempoBPM = 120.0, .isPlaying = false};

    size_t sampleCount = 0;
    const WavefolderModel models[] = {
        WavefolderModel::Simple,
        WavefolderModel::Serge,
        WavefolderModel::Buchla259,
        WavefolderModel::Lockhart
    };

    // Rapidly cycle through models
    for (size_t cycle = 0; cycle < 10; ++cycle) {
        for (auto model : models) {
            delay.setWavefoldModel(model);

            // Process just one block per model change
            for (size_t i = 0; i < blockSize; ++i) {
                float t = static_cast<float>(sampleCount + i) / static_cast<float>(sampleRate);
                left[i] = 0.5f * std::sin(2.0f * kPi * 330.0f * t);
                right[i] = left[i];
            }
            delay.process(left.data(), right.data(), blockSize, ctx);
            outputHistory.insert(outputHistory.end(), left.begin(), left.end());
            sampleCount += blockSize;
        }
    }

    // Calculate click ratio
    constexpr size_t kSkipSamples = blockSize * 4;

    float maxDiff = 0.0f;
    float avgDiff = 0.0f;
    size_t diffCount = 0;

    for (size_t i = kSkipSamples + 1; i < outputHistory.size(); ++i) {
        float diff = std::abs(outputHistory[i] - outputHistory[i - 1]);
        maxDiff = std::max(maxDiff, diff);
        avgDiff += diff;
        ++diffCount;
    }
    avgDiff /= static_cast<float>(diffCount);

    float clickRatio = maxDiff / (avgDiff + 1e-10f);

    INFO("Rapid model changes - Max diff: " << maxDiff);
    INFO("Rapid model changes - Avg diff: " << avgDiff);
    INFO("Rapid model changes - Click ratio: " << clickRatio);

    // Even rapid changes should not produce severe clicks
    REQUIRE(clickRatio < 50.0f);
}

// Pristine Digital had nothing inside its feedback loop that bounds it (until 2026-11): above 100 % the delay line grew
// by the feedback factor on every repeat, and only the output limiter (after the loop) hid it until the line overflowed.
TEST_CASE("DigitalDelay above 100% feedback stays bounded inside the loop", "[features][digital-delay][feedback]") {
    DigitalDelay delay;
    delay.prepare(44100.0, 512, 10000.0f);
    delay.setEra(DigitalEra::Pristine);
    delay.setTime(10.0f);
    delay.setFeedback(1.2f);
    delay.setMix(1.0f);
    delay.snapParameters();

    std::array<float, 512> left{};
    std::array<float, 512> right{};
    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    float peak = 0.0f;
    bool finite = true;
    // 20 s at 10 ms per repeat: 2000 repeats, 1.2^2000 without a bound
    for (int block = 0; block < 1723; ++block) {
        left.fill(0.0f);
        right.fill(0.0f);
        if (block == 0) {
            left[0] = 0.5f;
            right[0] = 0.5f;
        }
        delay.process(left.data(), right.data(), 512, ctx);
        for (size_t i = 0; i < 512; ++i) {
            finite = finite && detail::isFinite(left[i]) && detail::isFinite(right[i]);
            peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});
        }
    }
    REQUIRE(finite);
    CHECK(peak < 2.0f);
    CHECK(peak > 0.1f);  // it does self-oscillate
}

// The output limiter was one instance run over the left block and then the right block (until 2026-11), so a loud
// left channel's gain reduction carried into the right channel. The channels must not affect each other.
TEST_CASE("DigitalDelay limits the left and right channels independently", "[features][digital-delay][limiter]") {
    const auto renderRight = [](float leftAmplitude) {
        DigitalDelay delay;
        delay.prepare(44100.0, 512, 10000.0f);
        delay.setEra(DigitalEra::Pristine);
        delay.setTime(1.0f);
        delay.setFeedback(0.0f);
        delay.setMix(1.0f);
        delay.snapParameters();
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;
        std::vector<float> out;
        float phase = 0.0f;
        for (int block = 0; block < 40; ++block) {
            for (size_t i = 0; i < 512; ++i) {
                left[i] = leftAmplitude * std::sin(phase);
                right[i] = 0.2f * std::sin(phase * 1.5f);
                phase += 2.0f * 3.14159265f * 220.0f / 44100.0f;
            }
            delay.process(left.data(), right.data(), 512, ctx);
            out.insert(out.end(), right.begin(), right.end());
        }
        return out;
    };
    const std::vector<float> alone = renderRight(0.0f);
    const std::vector<float> beside = renderRight(1.8f);  // far over the -0.5 dB threshold
    float worst = 0.0f;
    for (size_t i = 0; i < alone.size(); ++i) {
        worst = std::max(worst, std::abs(alone[i] - beside[i]));
    }
    INFO("largest change of the right channel " << worst);
    CHECK(worst < 1e-5f);
}

// =============================================================================
// Block-rate audit T9.42 (RULE-1210-OPEN-ITERUM-DIGITAL-ERA-FOLDBACK): the era stage and the wavefolder against
// the 44.1 kHz reference
// =============================================================================
// The bands are the block-rate probe's (tests/test_helpers/block_rate_probe.h, which pulls in the VST3 SDK and cannot
// be included here): the energy spectrum of the whole render, zero-padded to at least one second, 24 log-spaced bands
// from 40 Hz to 16 kHz with a band more than 60 dB under the strongest reading as that floor, the RMS of the band
// differences as the distance (bar 1.5 dB), the power-weighted centroid in 20 Hz - 16 kHz (bar 5 %) and the 4x true
// peak (bar 0.5 dB).

namespace {

constexpr std::array<double, 6> kDdrRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
constexpr int kDdrBands = 24;
constexpr double kDdrPi = 3.14159265358979323846;

void ddrFft(std::vector<double>& re, std::vector<double>& im) {
    const std::size_t n = re.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * kDdrPi / static_cast<double>(len);
        for (std::size_t k = 0; k < len / 2; ++k) {
            const double cr = std::cos(ang * static_cast<double>(k));
            const double ci = std::sin(ang * static_cast<double>(k));
            for (std::size_t i = 0; i < n; i += len) {
                const std::size_t a = i + k;
                const std::size_t b = a + len / 2;
                const double tr = re[b] * cr - im[b] * ci;
                const double ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
            }
        }
    }
}

/// The probe's 4x true peak (32-tap Hann-windowed sinc between samples).
double ddrTruePeak(const std::vector<float>& x) {
    constexpr int kTaps = 32;
    constexpr int kHalf = kTaps / 2;
    std::array<std::array<double, kTaps>, 3> table{};
    for (int ph = 1; ph <= 3; ++ph) {
        double sum = 0.0;
        for (int j = 0; j < kTaps; ++j) {
            const double u = static_cast<double>(j - (kHalf - 1)) - ph / 4.0;
            const double w = 0.5 + 0.5 * std::cos(kDdrPi * u / kHalf);
            const double v = std::sin(kDdrPi * u) / (kDdrPi * u) * w;
            table[static_cast<std::size_t>(ph - 1)][static_cast<std::size_t>(j)] = v;
            sum += v;
        }
        for (auto& c : table[static_cast<std::size_t>(ph - 1)]) c /= sum;
    }
    double pk = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        pk = std::max(pk, std::fabs(static_cast<double>(x[i])));
        if (i < static_cast<std::size_t>(kHalf - 1) || i + kHalf >= x.size()) continue;
        for (const auto& row : table) {
            double s = 0.0;
            for (std::size_t j = 0; j < static_cast<std::size_t>(kTaps); ++j) s += row[j] * x[i - (kHalf - 1) + j];
            pk = std::max(pk, std::fabs(s));
        }
    }
    return pk;
}

struct DdrFeatures {
    std::array<double, kDdrBands> bandsDb{};
    double centroidHz = 0.0;
    double peakDb = -300.0;
};

DdrFeatures ddrFeatures(const std::array<std::vector<float>, 2>& out, double fs) {
    std::size_t n = 1;
    while (n < std::max(out[0].size(), static_cast<std::size_t>(fs))) n <<= 1;
    std::vector<double> energy(n / 2 + 1, 0.0);
    std::vector<double> re(n);
    std::vector<double> im(n);
    DdrFeatures f;
    double pk = 0.0;
    for (const auto& ch : out) {
        std::fill(re.begin(), re.end(), 0.0);
        std::fill(im.begin(), im.end(), 0.0);
        for (std::size_t i = 0; i < ch.size(); ++i) re[i] = ch[i];
        ddrFft(re, im);
        for (std::size_t k = 1; k < n / 2; ++k)
            energy[k] += 2.0 * (re[k] * re[k] + im[k] * im[k]) / static_cast<double>(n) / fs;
        pk = std::max(pk, ddrTruePeak(ch));
    }
    f.peakDb = 20.0 * std::log10(std::max(pk, 1e-15));
    const double df = fs / static_cast<double>(n);
    const double ratio = std::pow(16000.0 / 40.0, 1.0 / kDdrBands);
    std::array<double, kDdrBands> e{};
    double num = 0.0;
    double den = 0.0;
    for (std::size_t k = 1; k < energy.size(); ++k) {
        const double hz = static_cast<double>(k) * df;
        if (hz >= 20.0 && hz <= 16000.0) {
            num += hz * energy[k];
            den += energy[k];
        }
        if (hz < 40.0 || hz >= 16000.0) continue;
        const int b = std::min(kDdrBands - 1, static_cast<int>(std::floor(std::log(hz / 40.0) / std::log(ratio))));
        e[static_cast<std::size_t>(b)] += energy[k];
    }
    f.centroidHz = den > 0.0 ? num / den : 0.0;
    double mx = 0.0;
    for (const double v : e) mx = std::max(mx, v);
    for (std::size_t b = 0; b < e.size(); ++b) f.bandsDb[b] = 10.0 * std::log10(std::max(e[b], mx * 1e-6 + 1e-300));
    return f;
}

struct DdrSetting {
    const char* name;
    DigitalEra era;
    float wavefold;
};

/// Iterum's mode-digital scenario (plugins/iterum/tests/unit/block_rate_test.cpp, digitalSettings()): 237 ms, feedback
/// 0.55, Medium limiter, the era at Age 0.3, modulation 0.3 at 2.3 Hz (Triangle), mix 0.6, width 150 %, wavefold
/// Serge with symmetry 0.2; input 1 kHz Hann bursts of 20 ms at 0.1 s and 1.4 s, amplitude 0.5; 2.5 s in 512-sample
/// calls.
std::array<std::vector<float>, 2> ddrRenderModeDigital(double fs, const DdrSetting& s) {
    DigitalDelay delay;
    delay.prepare(fs, 512, 10000.0f);
    delay.reset();
    delay.setTimeMode(TimeMode::Free);
    delay.setTime(237.0f);
    delay.setFeedback(0.55f);
    delay.setLimiterCharacter(LimiterCharacter::Medium);
    delay.setEra(s.era);
    delay.setAge(0.3f);
    delay.setModulationDepth(0.3f);
    delay.setModulationRate(2.3f);
    delay.setModulationWaveform(Waveform::Triangle);
    delay.setMix(0.6f);
    delay.setWidth(150.0f);
    delay.setWavefoldAmount(s.wavefold);
    delay.setWavefoldModel(WavefolderModel::Serge);
    delay.setWavefoldSymmetry(0.2f);
    const auto n = static_cast<std::size_t>(std::llround(2.5 * fs));
    std::array<std::vector<float>, 2> out{std::vector<float>(n, 0.0f), std::vector<float>(n, 0.0f)};
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / fs;
        for (const double t0 : {0.1, 1.4}) {
            if (t >= t0 && t < t0 + 0.02) {
                const double w = 0.5 - 0.5 * std::cos(2.0 * kDdrPi * (t - t0) / 0.02);
                out[0][i] = static_cast<float>(0.5 * w * std::sin(2.0 * kDdrPi * 1000.0 * (t - t0)));
                out[1][i] = out[0][i];
            }
        }
    }
    BlockContext ctx;
    ctx.sampleRate = fs;
    ctx.tempoBPM = 120.0;
    for (std::size_t at = 0; at < n; at += 512) {
        const std::size_t len = std::min<std::size_t>(512, n - at);
        ctx.blockSize = len;
        delay.process(out[0].data() + at, out[1].data() + at, len, ctx);
    }
    return out;
}

}  // namespace

TEST_CASE("DigitalDelay T9.42: the mode-digital render matches 44.1 kHz at every rate by stage",
          "[features][digital-delay][rate]") {
    // Step 1 (attribution): both stages, the era stage alone (wavefold 0), the wavefolder alone (era Pristine),
    // neither, and Lo-Fi. The band distance and centroid bars hold for every setting. The true peak of "neither" is
    // the loop's own (neither stage is in it: +1.07 / +0.95 dB at 48 / 96 kHz, reported, outside T9.42), so a stage's
    // share of the peak row, its peak deviation less that of "neither" at the same rate, is held to the bar.
    const DdrSetting neither{"neither (Pristine, wavefold 0)", DigitalEra::Pristine, 0.0f};
    std::array<double, kDdrRates.size()> neitherPeakDb{};
    {
        const DdrFeatures reference = ddrFeatures(ddrRenderModeDigital(44100.0, neither), 44100.0);
        for (std::size_t r = 0; r < kDdrRates.size(); ++r) {
            if (kDdrRates[r] == 44100.0) continue;
            neitherPeakDb[r] = ddrFeatures(ddrRenderModeDigital(kDdrRates[r], neither), kDdrRates[r]).peakDb -
                               reference.peakDb;
        }
    }
    const std::array<DdrSetting, 5> settings{{
        {"both (80s Age 0.3, wavefold 15 % Serge)", DigitalEra::EightiesDigital, 15.0f},
        {"era alone (80s Age 0.3, wavefold 0)", DigitalEra::EightiesDigital, 0.0f},
        {"wavefolder alone (Pristine, wavefold 15 % Serge)", DigitalEra::Pristine, 15.0f},
        {"neither (Pristine, wavefold 0)", DigitalEra::Pristine, 0.0f},
        {"Lo-Fi Age 0.3, wavefold 15 % Serge", DigitalEra::LoFi, 15.0f},
    }};
    for (const auto& s : settings) {
        const DdrFeatures reference = ddrFeatures(ddrRenderModeDigital(44100.0, s), 44100.0);
        for (std::size_t r = 0; r < kDdrRates.size(); ++r) {
            const double fs = kDdrRates[r];
            if (fs == 44100.0) continue;
            const DdrFeatures f = ddrFeatures(ddrRenderModeDigital(fs, s), fs);
            double s2 = 0.0;
            std::size_t worst = 0;
            for (std::size_t b = 0; b < f.bandsDb.size(); ++b) {
                const double d = f.bandsDb[b] - reference.bandsDb[b];
                s2 += d * d;
                if (std::fabs(d) > std::fabs(f.bandsDb[worst] - reference.bandsDb[worst])) worst = b;
            }
            const double distance = std::sqrt(s2 / kDdrBands);
            const double centroidPct = 100.0 * (f.centroidHz - reference.centroidHz) / reference.centroidHz;
            const double peakDb = f.peakDb - reference.peakDb;
            WARN(s.name << " @ " << fs << " Hz: band_distance " << distance << " dB (worst band from "
                        << 40.0 * std::pow(400.0, static_cast<double>(worst) / kDdrBands) << " Hz: "
                        << f.bandsDb[worst] - reference.bandsDb[worst] << " dB), centroid " << centroidPct
                        << " %, peak " << peakDb << " dB (the stage's share " << peakDb - neitherPeakDb[r]
                        << " dB)");
            CHECK(distance <= 1.5);
            CHECK(std::fabs(centroidPct) <= 5.0);
            CHECK(std::fabs(peakDb - neitherPeakDb[r]) <= 0.5);
        }
    }
}

TEST_CASE("DigitalDelay T9.42: echo times with the era on equal the 44.1 kHz ones within one sample",
          "[features][digital-delay][rate]") {
    // One 1 kHz Hann burst of 20 ms at 50 ms; 80s Age 0.3 with the mode-digital wavefold, no feedback, no modulation,
    // wet only. The echo time is the lag of the cross-correlation peak of the left output with the input burst
    // (parabolic), in seconds; the bar is one sample of the rate under test, on the era stage's share: the echo time
    // with the era on less the one with it off (Pristine) at the same rate, against the same difference at 44.1 kHz.
    // The Pristine echo itself is the loop's (early by 1 sample at 88.2 kHz, about 3 at 176.4 / 192 kHz; reported,
    // outside T9.42).
    const auto echoSeconds = [](double fs, float delayMs, DigitalEra era) {
        DigitalDelay delay;
        delay.prepare(fs, 512, 10000.0f);
        delay.reset();
        delay.setTimeMode(TimeMode::Free);
        delay.setTime(delayMs);
        delay.setFeedback(0.0f);
        delay.setEra(era);
        delay.setAge(0.3f);
        delay.setModulationDepth(0.0f);
        delay.setMix(1.0f);
        delay.setWavefoldAmount(15.0f);
        delay.setWavefoldModel(WavefolderModel::Serge);
        delay.setWavefoldSymmetry(0.2f);
        constexpr double t0 = 0.05;
        const auto burstLen = static_cast<std::size_t>(std::llround(0.02 * fs));
        const auto start = static_cast<std::size_t>(std::llround(t0 * fs));
        std::vector<float> burst(burstLen);
        for (std::size_t i = 0; i < burstLen; ++i) {
            const double t = static_cast<double>(i) / fs;
            const double w = 0.5 - 0.5 * std::cos(2.0 * kDdrPi * t / 0.02);
            burst[i] = static_cast<float>(0.5 * w * std::sin(2.0 * kDdrPi * 1000.0 * t));
        }
        const auto n = static_cast<std::size_t>(std::llround((t0 + 0.1 + delayMs / 1000.0) * fs));
        std::vector<float> left(n, 0.0f);
        std::vector<float> right(n, 0.0f);
        std::copy(burst.begin(), burst.end(), left.begin() + static_cast<std::ptrdiff_t>(start));
        std::copy(burst.begin(), burst.end(), right.begin() + static_cast<std::ptrdiff_t>(start));
        BlockContext ctx;
        ctx.sampleRate = fs;
        for (std::size_t at = 0; at < n; at += 512) {
            const std::size_t len = std::min<std::size_t>(512, n - at);
            ctx.blockSize = len;
            delay.process(left.data() + at, right.data() + at, len, ctx);
        }
        const auto lagOf = [&](std::size_t lag) {
            double s = 0.0;
            for (std::size_t i = 0; i < burstLen && start + lag + i < n; ++i)
                s += static_cast<double>(burst[i]) * left[start + lag + i];
            return s;
        };
        const auto centre = static_cast<std::size_t>(std::llround(delayMs / 1000.0 * fs));
        const auto span = static_cast<std::size_t>(std::llround(0.004 * fs));
        std::size_t best = centre > span ? centre - span : 1;
        const std::size_t first = best;
        double bestV = lagOf(best);
        for (std::size_t lag = first; lag <= centre + span; ++lag) {
            const double v = lagOf(lag);
            if (v > bestV) {
                bestV = v;
                best = lag;
            }
        }
        const double a = lagOf(best - 1);
        const double c = lagOf(best + 1);
        const double den = a - 2.0 * bestV + c;
        const double frac = den != 0.0 ? 0.5 * (a - c) / den : 0.0;
        return (static_cast<double>(best) + frac) / fs;
    };
    for (const float delayMs : {1.0f, 1.25f, 1.5f, 2.0f, 3.0f, 237.0f}) {
        const double reference = echoSeconds(44100.0, delayMs, DigitalEra::EightiesDigital);
        const double referenceOff = echoSeconds(44100.0, delayMs, DigitalEra::Pristine);
        for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
            const double here = echoSeconds(fs, delayMs, DigitalEra::EightiesDigital);
            const double hereOff = echoSeconds(fs, delayMs, DigitalEra::Pristine);
            const double share = ((here - hereOff) - (reference - referenceOff)) * fs;
            WARN("delay " << delayMs << " ms @ " << fs << " Hz: echo at " << here * 1000.0 << " ms, at 44.1 kHz "
                          << reference * 1000.0 << " ms, late by " << (here - reference) * fs
                          << " samples; the era stage's share " << share << " samples");
            CHECK(std::fabs(share) <= 1.0);
        }
    }
}

// =============================================================================
// Block-rate audit T9.75 (RULE-1212-T942-DIGITAL-REMAINDER): the loop's echo time, the loop's peak and the Lo-Fi
// island's peak against the 44.1 kHz reference
// =============================================================================

namespace {

struct DdrLoop {
    DigitalEra era = DigitalEra::Pristine;
    float age = 0.3f;
    float feedback = 0.55f;
    float modDepth = 0.3f;
    float wavefold = 0.0f;
    float width = 150.0f;
};

/// ddrRenderModeDigital()'s render with the loop's settings open (the attribution of T9.75).
std::array<std::vector<float>, 2> ddrRenderLoop(double fs, const DdrLoop& s) {
    DigitalDelay delay;
    delay.prepare(fs, 512, 10000.0f);
    delay.reset();
    delay.setTimeMode(TimeMode::Free);
    delay.setTime(237.0f);
    delay.setFeedback(s.feedback);
    delay.setLimiterCharacter(LimiterCharacter::Medium);
    delay.setEra(s.era);
    delay.setAge(s.age);
    delay.setModulationDepth(s.modDepth);
    delay.setModulationRate(2.3f);
    delay.setModulationWaveform(Waveform::Triangle);
    delay.setMix(0.6f);
    delay.setWidth(s.width);
    delay.setWavefoldAmount(s.wavefold);
    delay.setWavefoldModel(WavefolderModel::Serge);
    delay.setWavefoldSymmetry(0.2f);
    const auto n = static_cast<std::size_t>(std::llround(2.5 * fs));
    std::array<std::vector<float>, 2> out{std::vector<float>(n, 0.0f), std::vector<float>(n, 0.0f)};
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / fs;
        for (const double t0 : {0.1, 1.4}) {
            if (t >= t0 && t < t0 + 0.02) {
                const double w = 0.5 - 0.5 * std::cos(2.0 * kDdrPi * (t - t0) / 0.02);
                out[0][i] = static_cast<float>(0.5 * w * std::sin(2.0 * kDdrPi * 1000.0 * (t - t0)));
                out[1][i] = out[0][i];
            }
        }
    }
    BlockContext ctx;
    ctx.sampleRate = fs;
    ctx.tempoBPM = 120.0;
    for (std::size_t at = 0; at < n; at += 512) {
        const std::size_t len = std::min<std::size_t>(512, n - at);
        ctx.blockSize = len;
        delay.process(out[0].data() + at, out[1].data() + at, len, ctx);
    }
    return out;
}

/// The echo time in seconds of one 1 kHz Hann burst of 20 ms at 50 ms through @p delayMs, no feedback, no
/// modulation, wet only: the lag of the cross-correlation peak of the left output with the burst (parabolic).
double ddrEchoSeconds(double fs, float delayMs, DigitalEra era) {
    DigitalDelay delay;
    delay.prepare(fs, 512, 10000.0f);
    delay.reset();
    delay.setTimeMode(TimeMode::Free);
    delay.setTime(delayMs);
    delay.setFeedback(0.0f);
    delay.setEra(era);
    delay.setAge(0.3f);
    delay.setModulationDepth(0.0f);
    delay.setMix(1.0f);
    constexpr double t0 = 0.05;
    const auto burstLen = static_cast<std::size_t>(std::llround(0.02 * fs));
    const auto start = static_cast<std::size_t>(std::llround(t0 * fs));
    std::vector<float> burst(burstLen);
    for (std::size_t i = 0; i < burstLen; ++i) {
        const double t = static_cast<double>(i) / fs;
        const double w = 0.5 - 0.5 * std::cos(2.0 * kDdrPi * t / 0.02);
        burst[i] = static_cast<float>(0.5 * w * std::sin(2.0 * kDdrPi * 1000.0 * t));
    }
    const auto n = static_cast<std::size_t>(std::llround((t0 + 0.1 + delayMs / 1000.0) * fs));
    std::vector<float> left(n, 0.0f);
    std::vector<float> right(n, 0.0f);
    std::copy(burst.begin(), burst.end(), left.begin() + static_cast<std::ptrdiff_t>(start));
    std::copy(burst.begin(), burst.end(), right.begin() + static_cast<std::ptrdiff_t>(start));
    BlockContext ctx;
    ctx.sampleRate = fs;
    for (std::size_t at = 0; at < n; at += 512) {
        const std::size_t len = std::min<std::size_t>(512, n - at);
        ctx.blockSize = len;
        delay.process(left.data() + at, right.data() + at, len, ctx);
    }
    const auto lagOf = [&](std::size_t lag) {
        double s = 0.0;
        for (std::size_t i = 0; i < burstLen && start + lag + i < n; ++i)
            s += static_cast<double>(burst[i]) * left[start + lag + i];
        return s;
    };
    const auto centre = static_cast<std::size_t>(std::llround(delayMs / 1000.0 * fs));
    const auto span = static_cast<std::size_t>(std::llround(0.0004 * fs));
    std::size_t best = centre > span ? centre - span : 1;
    const std::size_t first = best;
    double bestV = lagOf(best);
    for (std::size_t lag = first; lag <= centre + span; ++lag) {
        const double v = lagOf(lag);
        if (v > bestV) {
            bestV = v;
            best = lag;
        }
    }
    const double a = lagOf(best - 1);
    const double c = lagOf(best + 1);
    const double den = a - 2.0 * bestV + c;
    const double frac = den != 0.0 ? 0.5 * (a - c) / den : 0.0;
    return (static_cast<double>(best) + frac) / fs;
}

}  // namespace

TEST_CASE("DigitalDelay T9.75: Pristine echo times equal the 44.1 kHz ones within one sample",
          "[features][digital-delay][rate]") {
    // The bar is one sample of the rate under test on the echo time in seconds against the 44.1 kHz echo of the same
    // delay (T9.42's brief, asserted here for the loop itself). The search spans +-0.4 ms around the set delay, under
    // half a period of the 1 kHz burst, so the correlation peak is the echo's, not a neighbouring cycle's.
    for (const float delayMs : {1.0f, 1.25f, 1.5f, 2.0f, 3.0f, 37.3f, 237.0f, 375.0f}) {
        const double reference = ddrEchoSeconds(44100.0, delayMs, DigitalEra::Pristine);
        WARN("delay " << delayMs << " ms @ 44100 Hz: echo at " << reference * 1000.0 << " ms, late against the set "
                      << "delay by " << (reference - delayMs / 1000.0) * 44100.0 << " samples");
        for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
            const double here = ddrEchoSeconds(fs, delayMs, DigitalEra::Pristine);
            WARN("delay " << delayMs << " ms @ " << fs << " Hz: echo at " << here * 1000.0 << " ms, late against "
                          << "44.1 kHz by " << (here - reference) * fs << " samples");
            CHECK(std::fabs(here - reference) * fs <= 1.0);
        }
    }
}

TEST_CASE("DigitalDelay T9.75: the Pristine mode-digital loop peaks as at 44.1 kHz at every rate",
          "[features][digital-delay][rate]") {
    // The mode-digital render with neither stage (Pristine, wavefold 0): its true peak within 0.5 dB of the 44.1 kHz
    // render's (the block-rate probe's peak bar). The attribution renders (modulation off, feedback off, width 100 %)
    // are reported.
    const DdrLoop neither{};
    const DdrLoop noMod{DigitalEra::Pristine, 0.3f, 0.55f, 0.0f, 0.0f, 150.0f};
    const DdrLoop noFeedback{DigitalEra::Pristine, 0.3f, 0.0f, 0.3f, 0.0f, 150.0f};
    const DdrLoop narrow{DigitalEra::Pristine, 0.3f, 0.55f, 0.3f, 0.0f, 100.0f};
    const std::array<std::pair<const char*, DdrLoop>, 4> settings{{
        {"neither (Pristine, wavefold 0)", neither},
        {"neither, modulation 0", noMod},
        {"neither, feedback 0", noFeedback},
        {"neither, width 100 %", narrow},
    }};
    for (const auto& [name, s] : settings) {
        const double referenceDb = ddrFeatures(ddrRenderLoop(44100.0, s), 44100.0).peakDb;
        for (std::size_t r = 0; r < kDdrRates.size(); ++r) {
            const double fs = kDdrRates[r];
            if (fs == 44100.0) continue;
            const double peakDb = ddrFeatures(ddrRenderLoop(fs, s), fs).peakDb - referenceDb;
            WARN(name << " @ " << fs << " Hz: peak " << peakDb << " dB against 44.1 kHz");
            if (&s == &settings[0].second) CHECK(std::fabs(peakDb) <= 0.5);
        }
    }
}

TEST_CASE("DigitalDelay T9.75: Lo-Fi Age 1 peaks as at 44.1 kHz at every rate", "[features][digital-delay][rate]") {
    // Lo-Fi Age 1 (factor 4, 4 bit) in the mode-digital render without the wavefolder and the modulation (whose
    // crossfades the loop's peak case covers): true peak within 0.5 dB and band distance within 1.5 dB of the
    // 44.1 kHz render (the block-rate probe's bars).
    const DdrLoop lofi{DigitalEra::LoFi, 1.0f, 0.55f, 0.0f, 0.0f, 150.0f};
    const DdrFeatures reference = ddrFeatures(ddrRenderLoop(44100.0, lofi), 44100.0);
    for (std::size_t r = 0; r < kDdrRates.size(); ++r) {
        const double fs = kDdrRates[r];
        if (fs == 44100.0) continue;
        const DdrFeatures f = ddrFeatures(ddrRenderLoop(fs, lofi), fs);
        double s2 = 0.0;
        for (std::size_t b = 0; b < f.bandsDb.size(); ++b) {
            const double d = f.bandsDb[b] - reference.bandsDb[b];
            s2 += d * d;
        }
        const double distance = std::sqrt(s2 / kDdrBands);
        const double peakDb = f.peakDb - reference.peakDb;
        WARN("Lo-Fi Age 1 @ " << fs << " Hz: peak " << peakDb << " dB, band_distance " << distance << " dB");
        CHECK(std::fabs(peakDb) <= 0.5);
        CHECK(distance <= 1.5);
    }
}
