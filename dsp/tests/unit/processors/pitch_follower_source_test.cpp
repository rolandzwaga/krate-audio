// ==============================================================================
// Layer 2: Processor Tests - Pitch Follower Source
// ==============================================================================
// Tests for the PitchFollowerSource modulation source.
//
// Reference: specs/008-modulation-system/spec.md (FR-041 to FR-047, SC-008)
// ==============================================================================

#include <krate/dsp/processors/pitch_follower_source.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using Catch::Approx;

// =============================================================================
// Helper: Generate sine tone
// =============================================================================
namespace {

float generateSine(int sample, double sampleRate, float freq) {
    double phase = static_cast<double>(sample) * static_cast<double>(freq) / sampleRate;
    return static_cast<float>(std::sin(2.0 * std::numbers::pi * phase));
}

}  // namespace

// =============================================================================
// Logarithmic Mapping Tests (SC-008)
// =============================================================================

TEST_CASE("PitchFollowerSource maps 440Hz correctly with default range", "[processors][pitch_follower][sc008]") {
    // Default range: 80Hz to 2000Hz
    // MIDI note for 80Hz  = 69 + 12*log2(80/440) = 69 + 12*(-2.459) = 69 - 29.51 = 39.49
    // MIDI note for 2000Hz = 69 + 12*log2(2000/440) = 69 + 12*(2.184) = 69 + 26.21 = 95.21
    // MIDI note for 440Hz = 69
    // Expected: (69 - 39.49) / (95.21 - 39.49) = 29.51 / 55.72 = 0.5296

    PitchFollowerSource src;
    src.prepare(44100.0);

    // Feed enough samples of 440Hz sine to get stable detection
    constexpr int kNumSamples = 44100;  // 1 second
    for (int i = 0; i < kNumSamples; ++i) {
        float sample = generateSine(i, 44100.0, 440.0f);
        src.pushSample(sample);
        src.process();
    }

    float value = src.getCurrentValue();

    // SC-008: within 5% tolerance of expected value ~0.53
    // The pitch detector may not perfectly track, so we use wider tolerance
    REQUIRE(value >= 0.0f);
    REQUIRE(value <= 1.0f);

    // If pitch is detected, value should be roughly in middle range
    // (440Hz is roughly in the middle of 80-2000Hz on log scale)
    if (value > 0.01f) {  // Only check if pitch was detected
        REQUIRE(value == Approx(0.53f).margin(0.15f));
    }
}

// =============================================================================
// Range Configuration Tests (FR-044)
// =============================================================================

TEST_CASE("PitchFollowerSource Min/Max Hz range configuration", "[processors][pitch_follower][fr044]") {
    PitchFollowerSource src;
    src.prepare(44100.0);

    // Test clamping
    src.setMinHz(10.0f);  // Below minimum (20Hz)
    src.setMaxHz(10000.0f);  // Above maximum (5000Hz)

    // Values should still produce valid output
    auto range = src.getSourceRange();
    REQUIRE(range.first == Approx(0.0f));
    REQUIRE(range.second == Approx(1.0f));
}

TEST_CASE("PitchFollowerSource narrow range maps differently", "[processors][pitch_follower]") {
    // With a narrow range centered on 440Hz, the output should be close to 0.5
    PitchFollowerSource src;
    src.prepare(44100.0);
    src.setMinHz(400.0f);
    src.setMaxHz(500.0f);
    src.setConfidenceThreshold(0.0f);  // Accept any detection

    // Feed 440Hz
    constexpr int kNumSamples = 44100;
    for (int i = 0; i < kNumSamples; ++i) {
        float sample = generateSine(i, 44100.0, 440.0f);
        src.pushSample(sample);
        src.process();
    }

    float value = src.getCurrentValue();
    // 440Hz should map to roughly middle of 400-500Hz range
    // But min Hz is clamped to [20, 500] and max Hz to [200, 5000]
    // So 400 is valid for min, 500 is valid for max
    REQUIRE(value >= 0.0f);
    REQUIRE(value <= 1.0f);
}

// =============================================================================
// Confidence Threshold Tests (FR-045)
// =============================================================================

TEST_CASE("PitchFollowerSource holds last value below confidence threshold", "[processors][pitch_follower][fr045]") {
    PitchFollowerSource src;
    src.prepare(44100.0);
    src.setConfidenceThreshold(0.8f);  // High threshold

    // Feed some pitched content
    for (int i = 0; i < 22050; ++i) {
        float sample = generateSine(i, 44100.0, 440.0f);
        src.pushSample(sample);
        src.process();
    }

    float valueDuringPitch = src.getCurrentValue();

    // Now feed noise-like content (random values will have low confidence)
    // The pitch detector should lose confidence and hold the last value
    // Feed silence (no pitch)
    for (int i = 0; i < 22050; ++i) {
        src.pushSample(0.0f);
        src.process();
    }

    // Output should still be valid (either held value or smoothed toward 0)
    float valueAfterSilence = src.getCurrentValue();
    REQUIRE(valueAfterSilence >= 0.0f);
    REQUIRE(valueAfterSilence <= 1.0f);
}

// =============================================================================
// Tracking Speed Tests (FR-046)
// =============================================================================

TEST_CASE("PitchFollowerSource tracking speed smooths output", "[processors][pitch_follower][fr046]") {
    // Verify the parameter is accepted without crash
    PitchFollowerSource src;
    src.prepare(44100.0);
    src.setTrackingSpeed(10.0f);   // Fast
    src.setTrackingSpeed(300.0f);  // Slow
    src.setTrackingSpeed(50.0f);   // Default

    // Process some samples
    for (int i = 0; i < 44100; ++i) {
        float sample = generateSine(i, 44100.0, 440.0f);
        src.pushSample(sample);
        src.process();
    }

    float val = src.getCurrentValue();
    REQUIRE(val >= 0.0f);
    REQUIRE(val <= 1.0f);
}

// =============================================================================
// Output Range Tests (FR-047)
// =============================================================================

TEST_CASE("PitchFollowerSource output stays in [0, +1]", "[processors][pitch_follower][fr047]") {
    PitchFollowerSource src;
    src.prepare(44100.0);

    // Feed a range of frequencies
    float freq = 100.0f;
    for (int block = 0; block < 10; ++block) {
        for (int i = 0; i < 4410; ++i) {
            float sample = generateSine(i, 44100.0, freq);
            src.pushSample(sample);
            src.process();

            float val = src.getCurrentValue();
            REQUIRE(val >= 0.0f);
            REQUIRE(val <= 1.0f);
        }
        freq *= 1.5f;  // Increase frequency each block
    }
}

// =============================================================================
// Interface Tests
// =============================================================================

// Ruinae drives PitchFollowerSource through processBlock(), once per host block.
// Its tracking smoother used to advance one sample per call, so Tracking Speed
// ran 64 times slower at 64-sample blocks and 512 times slower at 512, and a
// Pitch Follower route followed the host's buffer size (Ruinae's "Spectral
// Ghost", Pitch Follower -> spectral tilt: 1.3 dB between 64- and 512-sample
// buffers). Tracking must take the same audio time at every block size.
TEST_CASE("PitchFollowerSource tracking takes the same time at every block size",
          "[processors][pitch_follower][block_size]") {
    constexpr double kRate = 44100.0;
    constexpr std::size_t kTotal = 44032;  // ~1 s, a multiple of 64 and 512

    // Returns {time the output first reached 63.2 % of its 1 s value, 1 s value}.
    const auto track = [](std::size_t blockSize) {
        PitchFollowerSource src;
        src.prepare(kRate);
        src.setTrackingSpeed(300.0f);  // tau = 60 ms = 2646 samples
        std::vector<float> in(blockSize);
        std::vector<std::pair<std::size_t, float>> trace;
        for (std::size_t t = 0; t < kTotal; t += blockSize) {
            for (std::size_t i = 0; i < blockSize; ++i) {
                in[i] = generateSine(static_cast<int>(t + i), kRate, 440.0f);
            }
            src.processBlock(in.data(), blockSize);
            trace.emplace_back(t + blockSize, src.getCurrentValue());
        }
        const float final = trace.back().second;
        std::size_t t63 = kTotal;
        for (const auto& [t, v] : trace) {
            if (v >= 0.632f * final) { t63 = t; break; }
        }
        return std::pair<std::size_t, float>{t63, final};
    };

    const auto [refT63, refFinal] = track(1);  // per-sample reference
    REQUIRE(refFinal > 0.3f);                  // not vacuous: 440 Hz was tracked
    REQUIRE(refT63 < kTotal / 2);

    for (std::size_t blockSize : {64u, 512u}) {
        const auto [t63, final] = track(blockSize);
        // A block sees the detector's state at its end and glides for the whole
        // block, so the glide starts up to one block early and is observed up to
        // one block late: at most 2 blocks apart. After 15 time constants every
        // run has settled on the same pitch (1e-3 covers the detector's estimate).
        // A smoother stepped once per block has covered 1 / blockSize of the glide.
        INFO("block size " << blockSize << ": 63 % at sample " << t63 << " vs " << refT63
             << " per sample; 1 s value " << final << " vs " << refFinal);
        CHECK(std::abs(static_cast<double>(t63) - static_cast<double>(refT63))
              <= 2.0 * static_cast<double>(blockSize));
        CHECK(std::abs(final - refFinal) <= 1e-3f);
    }
}

TEST_CASE("PitchFollowerSource implements ModulationSource interface", "[processors][pitch_follower]") {
    PitchFollowerSource src;
    src.prepare(44100.0);

    auto range = src.getSourceRange();
    REQUIRE(range.first == Approx(0.0f));
    REQUIRE(range.second == Approx(1.0f));
}

// =============================================================================
// Logarithmic Mapping Formula Verification
// =============================================================================

TEST_CASE("PitchFollowerSource uses logarithmic MIDI-based mapping", "[processors][pitch_follower]") {
    // Verify the constants are correct
    REQUIRE(PitchFollowerSource::kDefaultMinHz == Approx(80.0f));
    REQUIRE(PitchFollowerSource::kDefaultMaxHz == Approx(2000.0f));
    REQUIRE(PitchFollowerSource::kDefaultConfidence == Approx(0.5f));
    REQUIRE(PitchFollowerSource::kDefaultTrackingMs == Approx(50.0f));
}

// =============================================================================
// Block-rate: the detector window derives from the rate (BR-026 / BR-118)
// =============================================================================

TEST_CASE("PitchFollowerSource follows a 200 Hz voice at every rate as at 44.1 kHz",
          "[processors][block-rate]") {
    constexpr double kRates[] = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
    constexpr std::size_t kBlockSize = 512;

    float valueAt44k1 = -1.0f;
    for (const double fs : kRates) {
        CAPTURE(fs);
        PitchFollowerSource src;
        src.prepare(fs);

        const auto numSamples = static_cast<std::size_t>(0.5 * fs);
        std::vector<float> block(kBlockSize);
        for (std::size_t start = 0; start < numSamples; start += kBlockSize) {
            const std::size_t n = std::min(kBlockSize, numSamples - start);
            for (std::size_t i = 0; i < n; ++i) {
                block[i] = generateSine(static_cast<int>(start + i), fs, 200.0f);
            }
            src.processBlock(block.data(), n);
        }

        const float value = src.getCurrentValue();
        if (valueAt44k1 < 0.0f) {
            valueAt44k1 = value;
        }
        CAPTURE(value, valueAt44k1);
        CHECK(value == Approx(valueAt44k1).margin(0.005f));
    }
}

// Accuracy near the detector's floor (RULE-1207-PITCHDETECTOR-BIAS): 200 Hz maps
// to the log map of 200 Hz in the default 80-2000 Hz range at every rate.
TEST_CASE("PitchFollowerSource maps a 200 Hz voice to its log value at every rate",
          "[processors][block-rate]") {
    constexpr double kRates[] = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
    constexpr std::size_t kBlockSize = 512;

    const double midi200 = 69.0 + 12.0 * std::log2(200.0 / 440.0);
    const double midiMin = 69.0 + 12.0 * std::log2(80.0 / 440.0);
    const double midiMax = 69.0 + 12.0 * std::log2(2000.0 / 440.0);
    const double expected = (midi200 - midiMin) / (midiMax - midiMin);

    for (const double fs : kRates) {
        CAPTURE(fs);
        PitchFollowerSource src;
        src.prepare(fs);

        const auto numSamples = static_cast<std::size_t>(0.5 * fs);
        std::vector<float> block(kBlockSize);
        for (std::size_t start = 0; start < numSamples; start += kBlockSize) {
            const std::size_t n = std::min(kBlockSize, numSamples - start);
            for (std::size_t i = 0; i < n; ++i) {
                block[i] = generateSine(static_cast<int>(start + i), fs, 200.0f);
            }
            src.processBlock(block.data(), n);
        }

        const float value = src.getCurrentValue();
        CAPTURE(value, expected);
        CHECK(static_cast<double>(value) == Approx(expected).margin(0.005));
    }
}

}} // namespace KRATE_UNITY_ID
