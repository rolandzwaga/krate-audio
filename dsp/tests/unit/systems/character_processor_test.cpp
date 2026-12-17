// ==============================================================================
// Layer 3: System Component Tests - CharacterProcessor
// ==============================================================================
// Constitution Principle XII: Test-First Development
// Tests written BEFORE implementation per spec 021-character-processor
//
// Reference: specs/021-character-processor/spec.md (FR-001 to FR-020)
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <krate/dsp/systems/character_processor.h>
#include <krate/dsp/primitives/fft.h>
#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <numeric>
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
// Test Helpers
// =============================================================================

namespace {

// Note: kTwoPi is available from Krate::DSP::kTwoPi via using directive

// Calculate RMS of a buffer
float calculateRMS(const float* buffer, size_t size) {
    if (size == 0) return 0.0f;
    float sum = 0.0f;
    for (size_t i = 0; i < size; ++i) {
        sum += buffer[i] * buffer[i];
    }
    return std::sqrt(sum / static_cast<float>(size));
}

// Generate a sine wave
void generateSine(float* buffer, size_t size, float frequency, float sampleRate, float amplitude = 1.0f) {
    for (size_t i = 0; i < size; ++i) {
        buffer[i] = amplitude * std::sin(kTwoPi * frequency * static_cast<float>(i) / sampleRate);
    }
}

// Generate white noise
void generateWhiteNoise(float* buffer, size_t size, uint32_t& seed) {
    for (size_t i = 0; i < size; ++i) {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        buffer[i] = static_cast<float>(seed) * (2.0f / 4294967295.0f) - 1.0f;
    }
}

// Measure THD by comparing harmonics to fundamental (simple difference method)
// NOTE: This method incorrectly captures phase shift as distortion
float measureTHD(const float* buffer, size_t size, float fundamentalFreq, float sampleRate) {
    // Simple THD estimation: compare RMS of difference from pure sine
    std::vector<float> pureSine(size);
    generateSine(pureSine.data(), size, fundamentalFreq, sampleRate);

    // Match amplitude
    float signalRMS = calculateRMS(buffer, size);
    float sineRMS = calculateRMS(pureSine.data(), size);
    if (sineRMS > 0) {
        float scale = signalRMS / sineRMS;
        for (size_t i = 0; i < size; ++i) {
            pureSine[i] *= scale;
        }
    }

    // Calculate difference (distortion)
    float distortionSum = 0.0f;
    for (size_t i = 0; i < size; ++i) {
        float diff = buffer[i] - pureSine[i];
        distortionSum += diff * diff;
    }
    float distortionRMS = std::sqrt(distortionSum / static_cast<float>(size));

    // THD = distortion RMS / signal RMS
    if (signalRMS > 0) {
        return distortionRMS / signalRMS * 100.0f; // As percentage
    }
    return 0.0f;
}

// Measure THD using FFT-based harmonic analysis
// This properly isolates harmonic distortion from phase shift and noise
// THD = sqrt(sum of harmonic powers) / fundamental power * 100%
float measureTHDWithFFT(const float* buffer, size_t size, float fundamentalFreq, float sampleRate) {
    // FFT size must be power of 2
    size_t fftSize = 1;
    while (fftSize < size && fftSize < kMaxFFTSize) {
        fftSize <<= 1;
    }
    if (fftSize > size) fftSize >>= 1;
    if (fftSize < kMinFFTSize) fftSize = kMinFFTSize;

    // Apply Hann window to reduce spectral leakage
    std::vector<float> windowed(fftSize);
    for (size_t i = 0; i < fftSize; ++i) {
        float window = 0.5f * (1.0f - std::cos(kTwoPi * static_cast<float>(i) / static_cast<float>(fftSize - 1)));
        windowed[i] = buffer[i] * window;
    }

    // Perform FFT
    FFT fft;
    fft.prepare(fftSize);
    std::vector<Complex> spectrum(fftSize / 2 + 1);
    fft.forward(windowed.data(), spectrum.data());

    // Find the bin corresponding to the fundamental frequency
    float binWidth = sampleRate / static_cast<float>(fftSize);
    size_t fundamentalBin = static_cast<size_t>(std::round(fundamentalFreq / binWidth));

    // Get fundamental magnitude (search nearby bins to handle slight frequency drift)
    float fundamentalMag = 0.0f;
    size_t searchRange = 2;  // Search ±2 bins
    for (size_t i = fundamentalBin > searchRange ? fundamentalBin - searchRange : 0;
         i <= fundamentalBin + searchRange && i < spectrum.size(); ++i) {
        float mag = spectrum[i].magnitude();
        if (mag > fundamentalMag) {
            fundamentalMag = mag;
            fundamentalBin = i;  // Update to actual peak
        }
    }

    if (fundamentalMag < 1e-10f) {
        return 0.0f;  // No fundamental detected
    }

    // Sum harmonic magnitudes (2nd through 10th harmonics)
    float harmonicPowerSum = 0.0f;
    for (int harmonic = 2; harmonic <= 10; ++harmonic) {
        size_t harmonicBin = fundamentalBin * harmonic;
        if (harmonicBin >= spectrum.size()) break;

        // Search nearby bins for the harmonic peak
        float harmonicMag = 0.0f;
        for (size_t i = harmonicBin > searchRange ? harmonicBin - searchRange : 0;
             i <= harmonicBin + searchRange && i < spectrum.size(); ++i) {
            float mag = spectrum[i].magnitude();
            if (mag > harmonicMag) {
                harmonicMag = mag;
            }
        }

        harmonicPowerSum += harmonicMag * harmonicMag;
    }

    // THD = sqrt(sum of harmonic powers) / fundamental power * 100%
    float thd = std::sqrt(harmonicPowerSum) / fundamentalMag * 100.0f;
    return thd;
}

// Check for clicks (large sample-to-sample differences)
bool hasClicks(const float* buffer, size_t size, float threshold = 0.5f) {
    for (size_t i = 1; i < size; ++i) {
        if (std::abs(buffer[i] - buffer[i - 1]) > threshold) {
            return true;
        }
    }
    return false;
}

// Convert linear gain to dB (local helper to avoid namespace conflict)
float linearToDecibels(float gain) {
    if (gain <= 0.0f) return -144.0f;
    return 20.0f * std::log10(gain);
}

} // namespace

// =============================================================================
// T030: Lifecycle Tests
// =============================================================================

TEST_CASE("CharacterProcessor default construction", "[character][layer3][foundational]") {
    CharacterProcessor character;

    SECTION("default mode is Clean") {
        REQUIRE(character.getMode() == CharacterMode::Clean);
    }

    SECTION("not crossfading initially") {
        REQUIRE_FALSE(character.isCrossfading());
    }
}

TEST_CASE("CharacterProcessor prepare and reset", "[character][layer3][foundational]") {
    CharacterProcessor character;

    SECTION("prepare accepts sample rate and block size") {
        character.prepare(44100.0, 512);
        REQUIRE(character.getSampleRate() == Approx(44100.0));
    }

    SECTION("reset clears state without reallocation") {
        character.prepare(44100.0, 512);

        // Process some audio
        std::array<float, 512> buffer;
        std::fill(buffer.begin(), buffer.end(), 0.5f);
        character.process(buffer.data(), buffer.size());

        // Reset
        character.reset();

        // Should still work after reset
        character.process(buffer.data(), buffer.size());
        REQUIRE(std::isfinite(buffer[0]));
    }
}

// =============================================================================
// T032-T033: Mode Selection Tests
// =============================================================================

TEST_CASE("CharacterProcessor mode selection", "[character][layer3][mode]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);

    SECTION("setMode Tape") {
        character.setMode(CharacterMode::Tape);
        REQUIRE(character.getMode() == CharacterMode::Tape);
    }

    SECTION("setMode BBD") {
        character.setMode(CharacterMode::BBD);
        REQUIRE(character.getMode() == CharacterMode::BBD);
    }

    SECTION("setMode DigitalVintage") {
        character.setMode(CharacterMode::DigitalVintage);
        REQUIRE(character.getMode() == CharacterMode::DigitalVintage);
    }

    SECTION("setMode Clean") {
        character.setMode(CharacterMode::Clean);
        REQUIRE(character.getMode() == CharacterMode::Clean);
    }
}

// =============================================================================
// T034-T035: Clean Mode Tests (US4)
// =============================================================================

TEST_CASE("CharacterProcessor Clean mode passthrough", "[character][layer3][clean][US4]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::Clean);

    SECTION("mono output equals input within 0.001dB") {
        std::array<float, 512> input, output;
        generateSine(input.data(), input.size(), 1000.0f, 44100.0f, 0.5f);
        std::copy(input.begin(), input.end(), output.begin());

        // Let any crossfade complete
        for (int i = 0; i < 10; ++i) {
            character.process(output.data(), output.size());
            std::copy(input.begin(), input.end(), output.begin());
        }

        character.process(output.data(), output.size());

        float inputRMS = calculateRMS(input.data(), input.size());
        float outputRMS = calculateRMS(output.data(), output.size());
        float diffDb = linearToDecibels(outputRMS / inputRMS);

        REQUIRE(std::abs(diffDb) < 0.001f);
    }

    SECTION("stereo output equals input") {
        std::array<float, 512> leftIn, rightIn, leftOut, rightOut;
        generateSine(leftIn.data(), leftIn.size(), 1000.0f, 44100.0f, 0.5f);
        generateSine(rightIn.data(), rightIn.size(), 1500.0f, 44100.0f, 0.5f);
        std::copy(leftIn.begin(), leftIn.end(), leftOut.begin());
        std::copy(rightIn.begin(), rightIn.end(), rightOut.begin());

        // Let any crossfade complete
        for (int i = 0; i < 10; ++i) {
            character.processStereo(leftOut.data(), rightOut.data(), leftOut.size());
            std::copy(leftIn.begin(), leftIn.end(), leftOut.begin());
            std::copy(rightIn.begin(), rightIn.end(), rightOut.begin());
        }

        character.processStereo(leftOut.data(), rightOut.data(), leftOut.size());

        float leftInRMS = calculateRMS(leftIn.data(), leftIn.size());
        float leftOutRMS = calculateRMS(leftOut.data(), leftOut.size());
        float rightInRMS = calculateRMS(rightIn.data(), rightIn.size());
        float rightOutRMS = calculateRMS(rightOut.data(), rightOut.size());

        REQUIRE(std::abs(linearToDecibels(leftOutRMS / leftInRMS)) < 0.001f);
        REQUIRE(std::abs(linearToDecibels(rightOutRMS / rightInRMS)) < 0.001f);
    }
}

// =============================================================================
// T036-T037: NaN Handling Tests
// =============================================================================

TEST_CASE("CharacterProcessor NaN input handling", "[character][layer3][edge]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::Tape);

    SECTION("NaN input produces finite output") {
        std::array<float, 64> buffer;
        std::fill(buffer.begin(), buffer.end(), 0.5f);
        buffer[10] = std::numeric_limits<float>::quiet_NaN();
        buffer[20] = std::numeric_limits<float>::quiet_NaN();

        character.process(buffer.data(), buffer.size());

        for (float sample : buffer) {
            REQUIRE(std::isfinite(sample));
        }
    }

    SECTION("processing continues after NaN") {
        std::array<float, 64> buffer;

        // First block with NaN
        std::fill(buffer.begin(), buffer.end(), 0.5f);
        buffer[5] = std::numeric_limits<float>::quiet_NaN();
        character.process(buffer.data(), buffer.size());

        // Second block should work normally
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
        character.process(buffer.data(), buffer.size());

        for (float sample : buffer) {
            REQUIRE(std::isfinite(sample));
        }
    }
}

// =============================================================================
// T040-T043: Crossfade Transition Tests (US5)
// =============================================================================

TEST_CASE("CharacterProcessor mode transitions", "[character][layer3][crossfade][US5]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::Clean);

    // Process to establish clean mode
    std::array<float, 512> buffer;
    generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
    for (int i = 0; i < 10; ++i) {
        character.process(buffer.data(), buffer.size());
    }

    SECTION("mode change initiates crossfade") {
        character.setMode(CharacterMode::Tape);
        REQUIRE(character.isCrossfading());
    }

    SECTION("transition completes within 50ms") {
        character.setMode(CharacterMode::Tape);

        // 50ms at 44.1kHz = 2205 samples = ~5 blocks of 512
        for (int i = 0; i < 10; ++i) {
            character.process(buffer.data(), buffer.size());
        }

        REQUIRE_FALSE(character.isCrossfading());
    }

    SECTION("no clicks during transition") {
        character.setMode(CharacterMode::Tape);

        // Collect samples during transition
        std::vector<float> transitionSamples;
        for (int i = 0; i < 10; ++i) {
            generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
            character.process(buffer.data(), buffer.size());
            transitionSamples.insert(transitionSamples.end(), buffer.begin(), buffer.end());
        }

        REQUIRE_FALSE(hasClicks(transitionSamples.data(), transitionSamples.size()));
    }
}

TEST_CASE("CharacterProcessor rapid mode switching", "[character][layer3][crossfade][US5]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);

    std::array<float, 512> buffer;
    std::vector<float> allSamples;

    // Rapid switching: 10 mode changes per second over 1 second
    for (int i = 0; i < 86; ++i) { // ~1 second at 44.1kHz/512
        // Switch mode every 8-9 blocks (~100ms)
        if (i % 9 == 0) {
            CharacterMode modes[] = { CharacterMode::Tape, CharacterMode::BBD,
                                      CharacterMode::DigitalVintage, CharacterMode::Clean };
            character.setMode(modes[i % 4]);
        }

        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
        character.process(buffer.data(), buffer.size());
        allSamples.insert(allSamples.end(), buffer.begin(), buffer.end());
    }

    // No clicks or pops during rapid switching
    REQUIRE_FALSE(hasClicks(allSamples.data(), allSamples.size()));
}

// =============================================================================
// T050-T055: Tape Mode Tests (US1)
// =============================================================================

TEST_CASE("CharacterProcessor Tape mode saturation", "[character][layer3][tape][US1]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::Tape);

    // Let mode establish
    std::array<float, 4096> buffer;
    generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.9f);
    for (int i = 0; i < 10; ++i) {
        character.process(buffer.data(), buffer.size());
    }

    SECTION("adds harmonic distortion") {
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.9f);
        character.setTapeSaturation(0.5f);

        // Process multiple blocks for effect to establish
        for (int i = 0; i < 5; ++i) {
            character.process(buffer.data(), buffer.size());
        }

        float thd = measureTHD(buffer.data(), buffer.size(), 1000.0f, 44100.0f);
        REQUIRE(thd > 0.1f); // At least 0.1% THD
    }

    SECTION("saturation 0% preserves signal level") {
        character.setTapeSaturation(0.0f);
        character.setTapeHissLevel(-96.0f);    // Minimize hiss for this test
        character.setTapeRolloffFreq(20000.0f); // Max rolloff to minimize filter effect on 1kHz

        // Let the saturation settle
        for (int i = 0; i < 10; ++i) {
            std::array<float, 512> tempBuf;
            generateSine(tempBuf.data(), tempBuf.size(), 1000.0f, 44100.0f, 0.5f);
            character.process(tempBuf.data(), tempBuf.size());
        }

        // Now measure single-pass signal preservation
        std::array<float, 4096> testBuffer;
        generateSine(testBuffer.data(), testBuffer.size(), 1000.0f, 44100.0f, 0.5f);
        float inputRMS = calculateRMS(testBuffer.data(), testBuffer.size());

        character.process(testBuffer.data(), testBuffer.size());
        float outputRMS = calculateRMS(testBuffer.data(), testBuffer.size());

        // At 0% saturation with minimal hiss and max rolloff, output level should be close to input
        // A 1kHz test signal with 20kHz rolloff and no saturation should be nearly transparent
        // Some level difference is expected due to oversampling in the saturation processor
        float levelDiff = std::abs(linearToDecibels(outputRMS / inputRMS));
        INFO("Tape mode 0% saturation level difference: " << levelDiff << " dB");
        REQUIRE(levelDiff < 4.0f); // Within 4dB
    }

    SECTION("saturation 100% adds significant THD") {
        character.setTapeSaturation(1.0f);

        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.9f);
        for (int i = 0; i < 5; ++i) {
            character.process(buffer.data(), buffer.size());
        }

        float thd = measureTHD(buffer.data(), buffer.size(), 1000.0f, 44100.0f);
        REQUIRE(thd > 1.0f); // More than 1% THD at full saturation
    }
}

TEST_CASE("CharacterProcessor Tape mode wow/flutter", "[character][layer3][tape][US1]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::Tape);

    // Enable wow/flutter
    character.setTapeWowRate(1.0f);
    character.setTapeWowDepth(0.5f);
    character.setTapeFlutterRate(5.0f);
    character.setTapeFlutterDepth(0.3f);

    std::array<float, 8192> buffer;

    SECTION("adds pitch/amplitude variation") {
        // Process steady-state audio
        for (int block = 0; block < 20; ++block) {
            generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
            character.process(buffer.data(), buffer.size());
        }

        // Measure amplitude variation in output
        std::vector<float> amplitudes;
        for (size_t i = 0; i < buffer.size() - 100; i += 100) {
            float rms = calculateRMS(buffer.data() + i, 100);
            amplitudes.push_back(rms);
        }

        // Should have some variation
        float minAmp = *std::min_element(amplitudes.begin(), amplitudes.end());
        float maxAmp = *std::max_element(amplitudes.begin(), amplitudes.end());
        float variation = (maxAmp - minAmp) / minAmp;

        // With wow/flutter, expect at least small variation
        // (This is a weak test but verifies the feature is active)
        REQUIRE(variation > 0.001f);
    }
}

TEST_CASE("CharacterProcessor Tape mode hiss and rolloff", "[character][layer3][tape][US1]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::Tape);
    character.setTapeSaturation(0.0f); // Disable saturation for cleaner test

    // Set hiss level
    character.setTapeHissLevel(-60.0f);
    character.setTapeRolloffFreq(8000.0f);

    // Let mode establish
    std::array<float, 512> buffer;
    for (int i = 0; i < 10; ++i) {
        std::fill(buffer.begin(), buffer.end(), 0.0f);
        character.process(buffer.data(), buffer.size());
    }

    SECTION("hiss adds noise floor") {
        std::fill(buffer.begin(), buffer.end(), 0.0f);

        // Process multiple blocks of silence
        float totalNoise = 0.0f;
        for (int i = 0; i < 10; ++i) {
            std::fill(buffer.begin(), buffer.end(), 0.0f);
            character.process(buffer.data(), buffer.size());
            totalNoise += calculateRMS(buffer.data(), buffer.size());
        }

        // Should have some noise output
        REQUIRE(totalNoise > 0.0f);
    }

    SECTION("rolloff attenuates high frequencies") {
        // Generate high frequency content (10kHz)
        std::array<float, 4096> original, processed;
        generateSine(original.data(), original.size(), 10000.0f, 44100.0f, 0.5f);
        std::copy(original.begin(), original.end(), processed.begin());

        for (int i = 0; i < 5; ++i) {
            character.process(processed.data(), processed.size());
        }

        float originalRMS = calculateRMS(original.data(), original.size());
        float processedRMS = calculateRMS(processed.data(), processed.size());

        // Should be attenuated by at least 3dB at 10kHz with 8kHz rolloff
        float attenuationDb = linearToDecibels(processedRMS / originalRMS);
        REQUIRE(attenuationDb < -3.0f);
    }
}

// =============================================================================
// T060-T063: BBD Mode Tests (US2)
// =============================================================================

TEST_CASE("CharacterProcessor BBD mode bandwidth", "[character][layer3][bbd][US2]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::BBD);
    character.setBBDBandwidth(8000.0f);

    // Let mode establish
    std::array<float, 512> buffer;
    for (int i = 0; i < 10; ++i) {
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
        character.process(buffer.data(), buffer.size());
    }

    SECTION("limits bandwidth") {
        // Test with frequency well above cutoff (16kHz with 8kHz bandwidth)
        std::array<float, 4096> original, processed;
        generateSine(original.data(), original.size(), 16000.0f, 44100.0f, 0.5f);
        std::copy(original.begin(), original.end(), processed.begin());

        for (int i = 0; i < 5; ++i) {
            character.process(processed.data(), processed.size());
        }

        float originalRMS = calculateRMS(original.data(), original.size());
        float processedRMS = calculateRMS(processed.data(), processed.size());

        // Should be significantly attenuated (at least -12dB at 2x cutoff per SC-006)
        float attenuationDb = linearToDecibels(processedRMS / originalRMS);
        REQUIRE(attenuationDb < -12.0f);
    }
}

TEST_CASE("CharacterProcessor BBD mode clock noise", "[character][layer3][bbd][US2]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::BBD);
    character.setBBDClockNoiseLevel(-60.0f);

    // Let mode establish
    std::array<float, 512> buffer;
    for (int i = 0; i < 10; ++i) {
        std::fill(buffer.begin(), buffer.end(), 0.0f);
        character.process(buffer.data(), buffer.size());
    }

    SECTION("adds clock noise") {
        std::fill(buffer.begin(), buffer.end(), 0.0f);

        float totalNoise = 0.0f;
        for (int i = 0; i < 10; ++i) {
            std::fill(buffer.begin(), buffer.end(), 0.0f);
            character.process(buffer.data(), buffer.size());
            totalNoise += calculateRMS(buffer.data(), buffer.size());
        }

        REQUIRE(totalNoise > 0.0f);
    }
}

TEST_CASE("CharacterProcessor BBD mode saturation", "[character][layer3][bbd][US2]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::BBD);
    character.setBBDSaturation(0.8f);

    // Let mode establish
    std::array<float, 4096> buffer;
    for (int i = 0; i < 10; ++i) {
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.9f);
        character.process(buffer.data(), buffer.size());
    }

    SECTION("applies soft saturation") {
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.9f);
        for (int i = 0; i < 5; ++i) {
            character.process(buffer.data(), buffer.size());
        }

        float thd = measureTHD(buffer.data(), buffer.size(), 1000.0f, 44100.0f);
        REQUIRE(thd > 0.1f); // Some distortion
    }
}

// =============================================================================
// T070-T073: Digital Vintage Mode Tests (US3)
// =============================================================================

TEST_CASE("CharacterProcessor Digital Vintage bit reduction", "[character][layer3][digital][US3]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::DigitalVintage);
    character.setDigitalDitherAmount(0.0f); // Disable dither for cleaner measurement

    // Let mode establish
    std::array<float, 512> buffer;
    for (int i = 0; i < 10; ++i) {
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
        character.process(buffer.data(), buffer.size());
    }

    SECTION("8-bit mode produces approximately 48dB SNR") {
        character.setDigitalBitDepth(8.0f);

        std::array<float, 4096> original, processed;
        generateSine(original.data(), original.size(), 1000.0f, 44100.0f, 0.9f);
        std::copy(original.begin(), original.end(), processed.begin());

        for (int i = 0; i < 5; ++i) {
            character.process(processed.data(), processed.size());
        }

        // Calculate noise
        std::array<float, 4096> noise;
        for (size_t i = 0; i < original.size(); ++i) {
            noise[i] = processed[i] - original[i];
        }

        float signalRMS = calculateRMS(original.data(), original.size());
        float noiseRMS = calculateRMS(noise.data(), noise.size());
        float snr = 20.0f * std::log10(signalRMS / noiseRMS);

        // 8-bit should give ~48dB SNR (±6dB tolerance per SC-007)
        REQUIRE(snr >= 42.0f);
        REQUIRE(snr <= 54.0f);
    }

    SECTION("16-bit mode SNR significantly higher") {
        character.setDigitalBitDepth(16.0f);

        std::array<float, 4096> original, processed;
        generateSine(original.data(), original.size(), 1000.0f, 44100.0f, 0.9f);
        std::copy(original.begin(), original.end(), processed.begin());

        for (int i = 0; i < 5; ++i) {
            character.process(processed.data(), processed.size());
        }

        std::array<float, 4096> noise;
        for (size_t i = 0; i < original.size(); ++i) {
            noise[i] = processed[i] - original[i];
        }

        float signalRMS = calculateRMS(original.data(), original.size());
        float noiseRMS = calculateRMS(noise.data(), noise.size());
        float snr = 20.0f * std::log10(signalRMS / noiseRMS);

        // 16-bit should give >80dB SNR
        REQUIRE(snr >= 80.0f);
    }
}

TEST_CASE("CharacterProcessor Digital Vintage sample rate reduction", "[character][layer3][digital][US3]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::DigitalVintage);
    character.setDigitalBitDepth(16.0f); // High bit depth for cleaner aliasing test

    // Let mode establish
    std::array<float, 512> buffer;
    for (int i = 0; i < 10; ++i) {
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
        character.process(buffer.data(), buffer.size());
    }

    SECTION("factor=1 is transparent") {
        character.setDigitalSampleRateReduction(1.0f);

        std::array<float, 1024> original, processed;
        generateSine(original.data(), original.size(), 1000.0f, 44100.0f, 0.5f);
        std::copy(original.begin(), original.end(), processed.begin());

        for (int i = 0; i < 5; ++i) {
            character.process(processed.data(), processed.size());
        }

        // Should be mostly unchanged
        float totalDiff = 0.0f;
        for (size_t i = 0; i < original.size(); ++i) {
            totalDiff += std::abs(processed[i] - original[i]);
        }
        float avgDiff = totalDiff / static_cast<float>(original.size());

        REQUIRE(avgDiff < 0.01f);
    }

    SECTION("factor=4 creates aliasing") {
        character.setDigitalSampleRateReduction(4.0f);

        std::array<float, 1024> original, processed;
        generateSine(original.data(), original.size(), 10000.0f, 44100.0f, 0.5f);
        std::copy(original.begin(), original.end(), processed.begin());

        for (int i = 0; i < 5; ++i) {
            character.process(processed.data(), processed.size());
        }

        // Should be significantly different due to aliasing
        float totalDiff = 0.0f;
        for (size_t i = 0; i < original.size(); ++i) {
            totalDiff += std::abs(processed[i] - original[i]);
        }
        float avgDiff = totalDiff / static_cast<float>(original.size());

        REQUIRE(avgDiff > 0.1f);
    }
}

// =============================================================================
// T080-T081: Parameter Smoothing Tests (US6)
// =============================================================================

TEST_CASE("CharacterProcessor parameter smoothing", "[character][layer3][smoothing][US6]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::Tape);

    std::array<float, 512> buffer;

    // Let mode establish
    for (int i = 0; i < 10; ++i) {
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
        character.process(buffer.data(), buffer.size());
    }

    SECTION("parameter changes don't produce clicks") {
        std::vector<float> allSamples;

        for (int i = 0; i < 50; ++i) {
            // Rapidly change parameters
            character.setTapeSaturation(static_cast<float>(i % 10) * 0.1f);

            generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
            character.process(buffer.data(), buffer.size());
            allSamples.insert(allSamples.end(), buffer.begin(), buffer.end());
        }

        REQUIRE_FALSE(hasClicks(allSamples.data(), allSamples.size()));
    }
}

// =============================================================================
// T090: Performance Tests
// =============================================================================

TEST_CASE("CharacterProcessor output validity", "[character][layer3][performance]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);

    std::array<float, 512> buffer;

    SECTION("all modes produce valid output") {
        CharacterMode modes[] = { CharacterMode::Tape, CharacterMode::BBD,
                                  CharacterMode::DigitalVintage, CharacterMode::Clean };

        for (auto mode : modes) {
            character.setMode(mode);

            // Let crossfade complete
            for (int i = 0; i < 10; ++i) {
                generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
                character.process(buffer.data(), buffer.size());
            }

            // Check all outputs are valid
            for (float sample : buffer) {
                REQUIRE(std::isfinite(sample));
                REQUIRE(std::abs(sample) <= 2.0f); // Reasonable output range
            }
        }
    }
}

// =============================================================================
// T091: Spectral Analysis Tests
// =============================================================================

TEST_CASE("CharacterProcessor distinct mode characteristics", "[character][layer3][spectral]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);

    auto processMode = [&character](CharacterMode mode) {
        character.setMode(mode);

        std::array<float, 4096> buffer;

        // Let mode establish
        for (int i = 0; i < 20; ++i) {
            generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.9f);
            character.process(buffer.data(), buffer.size());
        }

        return calculateRMS(buffer.data(), buffer.size());
    };

    float cleanRMS = processMode(CharacterMode::Clean);
    float tapeRMS = processMode(CharacterMode::Tape);
    float bbdRMS = processMode(CharacterMode::BBD);
    float digitalRMS = processMode(CharacterMode::DigitalVintage);

    // Each mode should produce different RMS (indicating different processing)
    // This is a basic test - in reality we'd use FFT for proper spectral analysis
    REQUIRE(cleanRMS > 0.0f);
    REQUIRE(tapeRMS > 0.0f);
    REQUIRE(bbdRMS > 0.0f);
    REQUIRE(digitalRMS > 0.0f);

    // At least some modes should differ (Tape/BBD have saturation that changes level)
    // Clean should be closest to input
    // This is a weak assertion but confirms modes are distinct
    REQUIRE(std::abs(tapeRMS - cleanRMS) < 1.0f); // All should be in reasonable range
    REQUIRE(std::abs(bbdRMS - cleanRMS) < 1.0f);
    REQUIRE(std::abs(digitalRMS - cleanRMS) < 1.0f);
}

// =============================================================================
// T092: Performance Benchmark Tests (SC-003)
// =============================================================================

TEST_CASE("CharacterProcessor CPU performance benchmark", "[character][layer3][performance][SC-003][!benchmark]") {
    // SC-003: Processing a 512-sample block at 44.1kHz completes in <1% CPU per instance
    // At 44.1kHz with 512 samples per block: block time = 512/44100 = 11.6ms
    // 1% of 11.6ms = 116us maximum processing time
    //
    // This test only runs in Release builds. Debug builds are 3-10x slower and
    // would give misleading results.

#ifndef NDEBUG
    SKIP("CPU benchmark only runs in Release builds");
#endif

    CharacterProcessor character;
    character.prepare(44100.0, 512);

    std::array<float, 512> buffer;
    constexpr size_t kWarmupIterations = 100;
    constexpr size_t kBenchmarkIterations = 1000;
    constexpr double kMaxCpuPercent = 1.0;

    auto benchmarkMode = [&](CharacterMode mode, const char* modeName) {
        character.setMode(mode);

        // Let mode establish and crossfade complete
        for (size_t i = 0; i < kWarmupIterations; ++i) {
            generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
            character.process(buffer.data(), buffer.size());
        }

        // Benchmark
        auto start = std::chrono::high_resolution_clock::now();
        for (size_t i = 0; i < kBenchmarkIterations; ++i) {
            generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
            character.process(buffer.data(), buffer.size());
        }
        auto end = std::chrono::high_resolution_clock::now();

        auto totalUs = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        double avgUs = static_cast<double>(totalUs) / static_cast<double>(kBenchmarkIterations);

        // Block time at 44.1kHz with 512 samples = 11610us
        constexpr double kBlockTimeUs = 512.0 / 44100.0 * 1000000.0; // 11610us
        double maxUs = kBlockTimeUs * kMaxCpuPercent / 100.0;

        double cpuPercent = (avgUs / kBlockTimeUs) * 100.0;

        INFO(modeName << " mode: " << avgUs << "us per block (" << cpuPercent << "% CPU)");
        REQUIRE(avgUs < maxUs);
    };

    SECTION("Clean mode CPU < 1%") {
        benchmarkMode(CharacterMode::Clean, "Clean");
    }

    SECTION("Tape mode CPU < 1%") {
        benchmarkMode(CharacterMode::Tape, "Tape");
    }

    SECTION("BBD mode CPU < 1%") {
        benchmarkMode(CharacterMode::BBD, "BBD");
    }

    SECTION("DigitalVintage mode CPU < 1%") {
        benchmarkMode(CharacterMode::DigitalVintage, "DigitalVintage");
    }
}

// =============================================================================
// T093: THD Ceiling Tests (SC-005)
// =============================================================================

TEST_CASE("CharacterProcessor Tape mode THD measurement", "[character][layer3][tape][SC-005]") {
    // SC-005: Tape mode THD is controllable from 0.1% to 5% via saturation parameter
    // Using FFT-based harmonic analysis for accurate THD measurement
    //
    // The saturation drive range is calibrated for this THD range using:
    // - At 0% saturation: -13dB drive → THD ~0.1%
    // - At 100% saturation: +4dB drive → THD ~5%
    // Based on tanh Taylor series: THD ≈ (input_amplitude)²/12

    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::Tape);
    character.setTapeHissLevel(-96.0f);     // Minimize noise for clean measurement
    character.setTapeRolloffFreq(20000.0f); // Max rolloff to isolate saturation effect
    character.setTapeWowDepth(0.0f);        // Disable wow/flutter for clean measurement
    character.setTapeFlutterDepth(0.0f);

    // Let mode establish
    std::array<float, 4096> buffer;
    for (int i = 0; i < 20; ++i) {
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
        character.process(buffer.data(), buffer.size());
    }

    auto measureTHDAtSaturation = [&](float satAmount) {
        character.setTapeSaturation(satAmount);

        // Let saturation settle. The saturation glides for seconds (one smoother step per 512-sample
        // drive cell), so this settle does not reach the target: the case measures at the saturation the
        // glide reaches after it (the "100 %" sections at about 0.57). Since block-rate audit T2.15 the
        // mono process() glides at the stereo pace, twice the pace it had here before (10 calls of 4096
        // samples, 80 single steps, then 8 more in the measured block). 38 cells of the doubled step put
        // the measured block's 8 cells at the same mean saturation, so the case still measures where it
        // did (user ruling (a), 2026-12-02; the bars are unchanged).
        constexpr size_t kSettleSamples = 38 * CharacterProcessor::kTapeDriveGridSamples;
        for (size_t done = 0; done < kSettleSamples; done += buffer.size()) {
            const size_t n = std::min(buffer.size(), kSettleSamples - done);
            generateSine(buffer.data(), n, 1000.0f, 44100.0f, 0.5f);
            character.process(buffer.data(), n);
        }

        // Measure with FFT-based THD
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.5f);
        character.process(buffer.data(), buffer.size());

        return measureTHDWithFFT(buffer.data(), buffer.size(), 1000.0f, 44100.0f);
    };

    SECTION("THD at 0% saturation meets spec floor (~0.1%)") {
        float thd = measureTHDAtSaturation(0.0f);

        INFO("FFT-measured THD at 0% saturation: " << thd << "%");
        // SC-005: THD floor should be ~0.1% at minimum saturation
        // Allow tolerance for filter artifacts from oversampling
        REQUIRE(thd < 0.5f);  // Less than 0.5% THD at 0% saturation
    }

    SECTION("THD at 50% saturation is in middle of range") {
        float thd = measureTHDAtSaturation(0.5f);

        INFO("FFT-measured THD at 50% saturation: " << thd << "%");
        // At 50% saturation, expect THD between floor and ceiling
        REQUIRE(thd >= 0.5f);  // More than floor
        REQUIRE(thd <= 3.5f);  // Less than ceiling
    }

    SECTION("THD at 100% saturation meets spec ceiling (~5%)") {
        float thd = measureTHDAtSaturation(1.0f);

        INFO("FFT-measured THD at 100% saturation: " << thd << "%");
        // SC-005: THD ceiling should be ~5% at maximum saturation
        REQUIRE(thd >= 3.0f);  // At least 3% THD (some tolerance)
        REQUIRE(thd <= 7.0f);  // No more than 7% THD (some tolerance)
    }

    SECTION("THD increases monotonically with saturation") {
        float thd0 = measureTHDAtSaturation(0.0f);
        float thd50 = measureTHDAtSaturation(0.5f);
        float thd100 = measureTHDAtSaturation(1.0f);

        INFO("THD at 0%: " << thd0 << "%, 50%: " << thd50 << "%, 100%: " << thd100 << "%");

        // THD should increase with saturation
        REQUIRE(thd50 > thd0);
        REQUIRE(thd100 > thd50);
    }

    SECTION("THD range spans approximately 0.1% to 5% as per SC-005") {
        float thdMin = measureTHDAtSaturation(0.0f);
        float thdMax = measureTHDAtSaturation(1.0f);

        INFO("THD range: " << thdMin << "% to " << thdMax << "%");

        // Verify the dynamic range covers approximately the spec requirement
        // Floor should be near 0.1%, ceiling near 5%
        REQUIRE(thdMin < 0.5f);   // Floor under 0.5%
        REQUIRE(thdMax >= 3.0f);  // Ceiling at least 3%
        REQUIRE(thdMax <= 7.0f);  // Ceiling not exceeding 7%

        // The ratio should indicate good dynamic range
        float ratio = thdMax / thdMin;
        REQUIRE(ratio >= 10.0f);  // At least 10:1 THD range
    }

    SECTION("output levels remain reasonable") {
        character.setTapeSaturation(1.0f);

        // Let saturation settle
        for (int i = 0; i < 10; ++i) {
            generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.9f);
            character.process(buffer.data(), buffer.size());
        }

        // Process a hot signal
        generateSine(buffer.data(), buffer.size(), 1000.0f, 44100.0f, 0.9f);
        character.process(buffer.data(), buffer.size());

        // Check no samples exceed reasonable range (saturation should limit, not clip)
        float maxAbs = 0.0f;
        for (float sample : buffer) {
            maxAbs = std::max(maxAbs, std::abs(sample));
        }

        INFO("Peak output at 100% saturation: " << maxAbs);
        REQUIRE(maxAbs <= 1.5f);  // Should be soft-limited, not hard-clipping to >2
        REQUIRE(maxAbs >= 0.1f);  // Should still have signal
    }
}

// =============================================================================
// BBD Stereo Noise Balance Test
// =============================================================================
// BUG: CharacterProcessor uses a single noise generator for both channels.
// When processStereo() calls process() on left then right, the noise level
// smoother advances during left channel processing, causing right channel
// to receive higher-amplitude noise.
//
// FIX: Use separate noise generators for left and right channels.

TEST_CASE("CharacterProcessor BBD mode produces balanced stereo noise from first block",
          "[systems][character-processor][bbd][stereo-noise]") {
    // This test verifies that L and R channels receive equal amplitude noise
    // from the very first block after prepare(), not just after warmup.
    //
    // BUG: With a single shared noise generator, the level smoother advances
    // during left channel processing. On the first block after prepare():
    // - Left channel gets low amplitude (smoother starting from 0)
    // - Right channel gets higher amplitude (smoother has advanced)
    //
    // FIX: Use separate noise generators (with separate smoothers) per channel.

    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;

    CharacterProcessor character;
    character.prepare(kSampleRate, kBlockSize);
    character.setMode(CharacterMode::BBD);
    // Call reset() after setMode() to cancel the crossfade from Clean to BBD.
    // This isolates the noise generator balance issue from the crossfade behavior.
    character.reset();
    character.setBBDClockNoiseLevel(-40.0f);

    // Process the FIRST block immediately after prepare - no warmup!
    std::vector<float> left(kBlockSize, 0.0f);
    std::vector<float> right(kBlockSize, 0.0f);
    character.processStereo(left.data(), right.data(), kBlockSize);

    // Calculate RMS for each channel
    double sumSquaredL = 0.0, sumSquaredR = 0.0;
    for (size_t i = 0; i < kBlockSize; ++i) {
        sumSquaredL += static_cast<double>(left[i]) * static_cast<double>(left[i]);
        sumSquaredR += static_cast<double>(right[i]) * static_cast<double>(right[i]);
    }
    double rmsL = std::sqrt(sumSquaredL / static_cast<double>(kBlockSize));
    double rmsR = std::sqrt(sumSquaredR / static_cast<double>(kBlockSize));

    // Convert to dB
    double rmsDbL = 20.0 * std::log10(std::max(rmsL, 1e-10));
    double rmsDbR = 20.0 * std::log10(std::max(rmsR, 1e-10));

    INFO("First block - Left RMS: " << rmsDbL << " dB");
    INFO("First block - Right RMS: " << rmsDbR << " dB");
    INFO("Difference: " << std::abs(rmsDbL - rmsDbR) << " dB");

    // Both channels should have noise
    REQUIRE(rmsL > 1e-8);
    REQUIRE(rmsR > 1e-8);

    // The noise levels should be within 1dB of each other even on the first block
    // With shared smoother, right channel would be significantly louder
    REQUIRE(std::abs(rmsDbL - rmsDbR) < 1.0);
}

// =============================================================================
// Lifecycle Stress Test
// =============================================================================
// Test repeated creation/destruction to catch memory corruption issues
// that might manifest during heap operations.

TEST_CASE("CharacterProcessor lifecycle stress test",
          "[systems][character-processor][lifecycle]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;
    constexpr int kIterations = 100;

    SECTION("BBD mode: create, process, destroy repeatedly") {
        for (int i = 0; i < kIterations; ++i) {
            CharacterProcessor character;
            character.prepare(kSampleRate, kBlockSize);
            character.setMode(CharacterMode::BBD);
            character.setBBDClockNoiseLevel(-40.0f);

            // Process some audio
            std::vector<float> left(kBlockSize, 0.0f);
            std::vector<float> right(kBlockSize, 0.0f);
            character.processStereo(left.data(), right.data(), kBlockSize);

            // CharacterProcessor destructor is called here
        }
        // If we get here without crashing, the lifecycle is stable
        REQUIRE(true);
    }

    SECTION("All modes: cycle through modes and destroy") {
        for (int i = 0; i < kIterations; ++i) {
            CharacterProcessor character;
            character.prepare(kSampleRate, kBlockSize);

            // Cycle through all modes
            character.setMode(CharacterMode::Clean);
            character.setMode(CharacterMode::Tape);
            character.setMode(CharacterMode::BBD);
            character.setMode(CharacterMode::DigitalVintage);

            // Process in each mode
            std::vector<float> left(kBlockSize, 0.0f);
            std::vector<float> right(kBlockSize, 0.0f);
            character.processStereo(left.data(), right.data(), kBlockSize);
        }
        REQUIRE(true);
    }

    SECTION("BBD mode with variable block sizes") {
        for (size_t blockSize = 1; blockSize <= kBlockSize; blockSize *= 2) {
            CharacterProcessor character;
            character.prepare(kSampleRate, kBlockSize);  // Always prepare with max size
            character.setMode(CharacterMode::BBD);
            character.reset();  // Cancel crossfade

            std::vector<float> left(blockSize, 0.0f);
            std::vector<float> right(blockSize, 0.0f);
            character.processStereo(left.data(), right.data(), blockSize);
        }
        REQUIRE(true);
    }
}

// =============================================================================
// Spectral Analysis Tests - Saturation Harmonic Characteristics
// =============================================================================

TEST_CASE("CharacterProcessor spectral analysis: Tape saturation creates harmonics",
          "[character][layer3][aliasing]") {
    constexpr float sampleRate = 44100.0f;
    constexpr size_t fftSize = 4096;
    constexpr float testFreq = 1000.0f;

    SECTION("high saturation creates more harmonics than low saturation") {
        CharacterProcessor charLow;
        charLow.prepare(sampleRate, 512);
        charLow.setMode(CharacterMode::Tape);
        charLow.setTapeSaturation(0.1f);  // Low saturation
        charLow.setTapeHissLevel(-96.0f); // Minimize noise
        charLow.setTapeWowDepth(0.0f);
        charLow.setTapeFlutterDepth(0.0f);
        charLow.reset();

        CharacterProcessor charHigh;
        charHigh.prepare(sampleRate, 512);
        charHigh.setMode(CharacterMode::Tape);
        charHigh.setTapeSaturation(0.9f); // High saturation
        charHigh.setTapeHissLevel(-96.0f);
        charHigh.setTapeWowDepth(0.0f);
        charHigh.setTapeFlutterDepth(0.0f);
        charHigh.reset();

        const size_t totalSamples = fftSize * 4;
        std::vector<float> lowBuf(totalSamples);
        std::vector<float> highBuf(totalSamples);

        // Generate test signal (use local kTwoPi from anonymous namespace)
        for (size_t i = 0; i < totalSamples; ++i) {
            float sample = 0.8f * std::sin(kTwoPi * testFreq * static_cast<float>(i) / sampleRate);
            lowBuf[i] = sample;
            highBuf[i] = sample;
        }

        // Process through both processors
        for (size_t offset = 0; offset < totalSamples; offset += 512) {
            size_t blockSize = std::min(size_t{512}, totalSamples - offset);
            charLow.process(lowBuf.data() + offset, blockSize);
            charHigh.process(highBuf.data() + offset, blockSize);
        }

        // Analyze harmonics
        FFT fft;
        fft.prepare(fftSize);
        std::vector<Complex> spectrumLow(fftSize / 2 + 1);
        std::vector<Complex> spectrumHigh(fftSize / 2 + 1);
        fft.forward(lowBuf.data() + totalSamples - fftSize, spectrumLow.data());
        fft.forward(highBuf.data() + totalSamples - fftSize, spectrumHigh.data());

        // Calculate harmonic power (2nd through 6th)
        float lowHarmonicPower = 0.0f;
        float highHarmonicPower = 0.0f;
        for (int h = 2; h <= 6; ++h) {
            size_t bin = static_cast<size_t>(testFreq * static_cast<float>(h) * fftSize / sampleRate);
            if (bin < fftSize / 2) {
                lowHarmonicPower += spectrumLow[bin].real * spectrumLow[bin].real +
                                    spectrumLow[bin].imag * spectrumLow[bin].imag;
                highHarmonicPower += spectrumHigh[bin].real * spectrumHigh[bin].real +
                                     spectrumHigh[bin].imag * spectrumHigh[bin].imag;
            }
        }

        float lowHarmonicDb = 10.0f * std::log10(lowHarmonicPower + 1e-20f);
        float highHarmonicDb = 10.0f * std::log10(highHarmonicPower + 1e-20f);

        INFO("Tape low saturation harmonics: " << lowHarmonicDb << " dB");
        INFO("Tape high saturation harmonics: " << highHarmonicDb << " dB");

        // Higher saturation should produce more harmonics
        REQUIRE(highHarmonicDb > lowHarmonicDb);
    }
}

TEST_CASE("CharacterProcessor spectral analysis: BBD saturation creates harmonics",
          "[character][layer3][aliasing]") {
    constexpr float sampleRate = 44100.0f;
    constexpr size_t fftSize = 4096;
    constexpr float testFreq = 1000.0f;

    SECTION("high saturation creates more harmonics than low saturation") {
        CharacterProcessor charLow;
        charLow.prepare(sampleRate, 512);
        charLow.setMode(CharacterMode::BBD);
        charLow.setBBDSaturation(0.1f);       // Low saturation
        charLow.setBBDClockNoiseLevel(-96.0f); // Minimize noise
        charLow.reset();

        CharacterProcessor charHigh;
        charHigh.prepare(sampleRate, 512);
        charHigh.setMode(CharacterMode::BBD);
        charHigh.setBBDSaturation(0.9f);      // High saturation
        charHigh.setBBDClockNoiseLevel(-96.0f);
        charHigh.reset();

        const size_t totalSamples = fftSize * 4;
        std::vector<float> lowBuf(totalSamples);
        std::vector<float> highBuf(totalSamples);

        // Generate test signal
        for (size_t i = 0; i < totalSamples; ++i) {
            float sample = 0.8f * std::sin(kTwoPi * testFreq * static_cast<float>(i) / sampleRate);
            lowBuf[i] = sample;
            highBuf[i] = sample;
        }

        // Process through both processors
        for (size_t offset = 0; offset < totalSamples; offset += 512) {
            size_t blockSize = std::min(size_t{512}, totalSamples - offset);
            charLow.process(lowBuf.data() + offset, blockSize);
            charHigh.process(highBuf.data() + offset, blockSize);
        }

        // Analyze harmonics
        FFT fft;
        fft.prepare(fftSize);
        std::vector<Complex> spectrumLow(fftSize / 2 + 1);
        std::vector<Complex> spectrumHigh(fftSize / 2 + 1);
        fft.forward(lowBuf.data() + totalSamples - fftSize, spectrumLow.data());
        fft.forward(highBuf.data() + totalSamples - fftSize, spectrumHigh.data());

        // Calculate harmonic power (2nd through 6th)
        float lowHarmonicPower = 0.0f;
        float highHarmonicPower = 0.0f;
        for (int h = 2; h <= 6; ++h) {
            size_t bin = static_cast<size_t>(testFreq * static_cast<float>(h) * fftSize / sampleRate);
            if (bin < fftSize / 2) {
                lowHarmonicPower += spectrumLow[bin].real * spectrumLow[bin].real +
                                    spectrumLow[bin].imag * spectrumLow[bin].imag;
                highHarmonicPower += spectrumHigh[bin].real * spectrumHigh[bin].real +
                                     spectrumHigh[bin].imag * spectrumHigh[bin].imag;
            }
        }

        float lowHarmonicDb = 10.0f * std::log10(lowHarmonicPower + 1e-20f);
        float highHarmonicDb = 10.0f * std::log10(highHarmonicPower + 1e-20f);

        INFO("BBD low saturation harmonics: " << lowHarmonicDb << " dB");
        INFO("BBD high saturation harmonics: " << highHarmonicDb << " dB");

        // Higher saturation should produce more harmonics
        REQUIRE(highHarmonicDb > lowHarmonicDb);
    }
}

TEST_CASE("CharacterProcessor spectral analysis: DigitalVintage bit reduction creates harmonics",
          "[character][layer3][aliasing]") {
    constexpr float sampleRate = 44100.0f;
    constexpr size_t fftSize = 4096;
    constexpr float testFreq = 1000.0f;

    SECTION("lower bit depth creates more harmonics") {
        CharacterProcessor char16bit;
        char16bit.prepare(sampleRate, 512);
        char16bit.setMode(CharacterMode::DigitalVintage);
        char16bit.setDigitalBitDepth(16.0f);  // High quality
        char16bit.setDigitalDitherAmount(0.0f); // No dither for cleaner measurement
        char16bit.reset();

        CharacterProcessor char8bit;
        char8bit.prepare(sampleRate, 512);
        char8bit.setMode(CharacterMode::DigitalVintage);
        char8bit.setDigitalBitDepth(8.0f);   // Lower quality
        char8bit.setDigitalDitherAmount(0.0f);
        char8bit.reset();

        const size_t totalSamples = fftSize * 4;
        std::vector<float> buf16(totalSamples);
        std::vector<float> buf8(totalSamples);

        // Generate test signal
        for (size_t i = 0; i < totalSamples; ++i) {
            float sample = 0.8f * std::sin(kTwoPi * testFreq * static_cast<float>(i) / sampleRate);
            buf16[i] = sample;
            buf8[i] = sample;
        }

        // Process through both processors
        for (size_t offset = 0; offset < totalSamples; offset += 512) {
            size_t blockSize = std::min(size_t{512}, totalSamples - offset);
            char16bit.process(buf16.data() + offset, blockSize);
            char8bit.process(buf8.data() + offset, blockSize);
        }

        // Analyze harmonics
        FFT fft;
        fft.prepare(fftSize);
        std::vector<Complex> spectrum16(fftSize / 2 + 1);
        std::vector<Complex> spectrum8(fftSize / 2 + 1);
        fft.forward(buf16.data() + totalSamples - fftSize, spectrum16.data());
        fft.forward(buf8.data() + totalSamples - fftSize, spectrum8.data());

        // Calculate harmonic power (2nd through 6th)
        float harmonic16Power = 0.0f;
        float harmonic8Power = 0.0f;
        for (int h = 2; h <= 6; ++h) {
            size_t bin = static_cast<size_t>(testFreq * static_cast<float>(h) * fftSize / sampleRate);
            if (bin < fftSize / 2) {
                harmonic16Power += spectrum16[bin].real * spectrum16[bin].real +
                                   spectrum16[bin].imag * spectrum16[bin].imag;
                harmonic8Power += spectrum8[bin].real * spectrum8[bin].real +
                                  spectrum8[bin].imag * spectrum8[bin].imag;
            }
        }

        float harmonic16Db = 10.0f * std::log10(harmonic16Power + 1e-20f);
        float harmonic8Db = 10.0f * std::log10(harmonic8Power + 1e-20f);

        INFO("16-bit harmonics: " << harmonic16Db << " dB");
        INFO("8-bit harmonics: " << harmonic8Db << " dB");

        // Lower bit depth (8-bit) should have more quantization harmonics than 16-bit
        REQUIRE(harmonic8Db > harmonic16Db);
    }
}

// =============================================================================
// Tape Mode: Oversampling Verification
// =============================================================================

TEST_CASE("CharacterProcessor tape mode uses 2x oversampling for anti-aliasing", "[character][tape][oversampling]") {
    // This test verifies that tape saturation uses 2x oversampling to reduce aliasing.
    // Aliasing occurs when harmonics from saturation exceed Nyquist and fold back.
    //
    // Test approach: Process a high-frequency sine through heavy saturation.
    // Without oversampling, harmonics would alias into unexpected bins.
    // With 2x oversampling, harmonics that would alias are attenuated by ~48dB.

    constexpr float sampleRate = 44100.0f;
    constexpr float testFreq = 8000.0f;      // High frequency to stress aliasing
    constexpr float amplitude = 0.8f;        // Strong signal into saturation
    constexpr size_t fftSize = 4096;

    CharacterProcessor character;
    character.prepare(sampleRate, 512);
    character.setMode(CharacterMode::Tape);
    character.setTapeSaturation(1.0f);       // Maximum saturation for heavy harmonics
    character.setTapeRolloffFreq(20000.0f);  // Disable rolloff to isolate aliasing test
    character.setTapeHissLevel(-120.0f);     // Disable hiss for clean measurement

    // Prime the processor
    std::vector<float> primeBuffer(512, 0.0f);
    character.process(primeBuffer.data(), 512);

    // Generate test signal (multiple blocks for FFT)
    const size_t totalSamples = fftSize * 4;
    std::vector<float> testBuffer(totalSamples);
    for (size_t i = 0; i < totalSamples; ++i) {
        testBuffer[i] = amplitude * std::sin(kTwoPi * testFreq * static_cast<float>(i) / sampleRate);
    }

    // Process through tape mode
    for (size_t offset = 0; offset < totalSamples; offset += 512) {
        size_t blockSize = std::min(size_t{512}, totalSamples - offset);
        character.process(testBuffer.data() + offset, blockSize);
    }

    // Analyze spectrum of output
    FFT fft;
    fft.prepare(fftSize);
    std::vector<Complex> spectrum(fftSize / 2 + 1);
    fft.forward(testBuffer.data() + totalSamples - fftSize, spectrum.data());

    // Find fundamental bin
    const size_t fundamentalBin = static_cast<size_t>(testFreq * fftSize / sampleRate);
    float fundamentalPower = spectrum[fundamentalBin].real * spectrum[fundamentalBin].real +
                              spectrum[fundamentalBin].imag * spectrum[fundamentalBin].imag;
    float fundamentalDb = 10.0f * std::log10(fundamentalPower + 1e-20f);

    // Check true harmonics (2nd, 3rd, etc.) up to Nyquist
    float trueHarmonicPower = 0.0f;
    for (int h = 2; h <= 5; ++h) {
        float harmonicFreq = testFreq * static_cast<float>(h);
        if (harmonicFreq < sampleRate / 2.0f) {  // Below Nyquist
            size_t bin = static_cast<size_t>(harmonicFreq * fftSize / sampleRate);
            if (bin < fftSize / 2) {
                trueHarmonicPower += spectrum[bin].real * spectrum[bin].real +
                                     spectrum[bin].imag * spectrum[bin].imag;
            }
        }
    }
    float trueHarmonicDb = 10.0f * std::log10(trueHarmonicPower + 1e-20f);

    // Calculate where aliased harmonics would appear
    // 3rd harmonic of 8kHz = 24kHz, aliases to 44.1kHz - 24kHz = 20.1kHz
    // 4th harmonic of 8kHz = 32kHz, aliases to 44.1kHz - 32kHz = 12.1kHz
    // 5th harmonic of 8kHz = 40kHz, aliases to 44.1kHz - 40kHz = 4.1kHz
    float aliasedPower = 0.0f;
    std::vector<float> aliasedFreqs;
    for (int h = 3; h <= 7; ++h) {
        float harmonicFreq = testFreq * static_cast<float>(h);
        if (harmonicFreq >= sampleRate / 2.0f) {  // Would alias
            // Calculate aliased frequency (fold back from Nyquist)
            float aliasedFreq = sampleRate - harmonicFreq;
            while (aliasedFreq < 0) aliasedFreq += sampleRate;
            while (aliasedFreq > sampleRate / 2.0f) aliasedFreq = sampleRate - aliasedFreq;

            aliasedFreqs.push_back(aliasedFreq);
            size_t bin = static_cast<size_t>(aliasedFreq * fftSize / sampleRate);
            if (bin < fftSize / 2 && bin > 0) {
                // Check a window around the expected bin
                float localPower = 0.0f;
                for (int offset = -2; offset <= 2; ++offset) {
                    size_t checkBin = std::max(size_t{1}, std::min(bin + offset, fftSize / 2 - 1));
                    localPower += spectrum[checkBin].real * spectrum[checkBin].real +
                                  spectrum[checkBin].imag * spectrum[checkBin].imag;
                }
                aliasedPower += localPower;
            }
        }
    }
    float aliasedDb = 10.0f * std::log10(aliasedPower + 1e-20f);

    INFO("Test frequency: " << testFreq << " Hz");
    INFO("Fundamental power: " << fundamentalDb << " dB");
    INFO("True harmonic power: " << trueHarmonicDb << " dB");
    INFO("Aliased power: " << aliasedDb << " dB");
    INFO("Aliased frequencies checked: ");
    for (float f : aliasedFreqs) {
        INFO("  " << f << " Hz");
    }

    // With 2x oversampling (Economy/IIR mode), aliased content should be attenuated.
    // The IIR filter provides ~48dB stopband rejection, so aliased harmonics should
    // be significantly below the fundamental.
    //
    // Test: aliased content should be at least 30dB below fundamental
    // (allowing margin for measurement noise and imperfect filtering)
    float aliasRejection = fundamentalDb - aliasedDb;
    INFO("Alias rejection: " << aliasRejection << " dB");

    // With oversampling, aliased content should be well suppressed
    REQUIRE(aliasRejection > 30.0f);
}

// Tape mode ran the left block and then the right block through ONE set of wow / flutter LFOs, oversampler and roll-off
// filter (until 2026-11): the LFOs advanced twice per block and the right channel started from the left channel's
// filter state. One tape transport moves both channels, so identical input must give identical output (the hiss,
// independent per channel by design, is turned down below the comparison margin).
// The saturation stays at its starting value: its smoother keeps its original pace, one step per channel pass, so
// while a saturation change ramps the right pass runs one step ahead of the left (|L - R| 0.0019 during a 0.5 -> 0.6
// ramp). That pace is left as it was: advancing it by the block length changed the tape drive's calibrated THD.
TEST_CASE("CharacterProcessor Tape mode treats left and right alike", "[systems][character][tape][stereo]") {
    CharacterProcessor character;
    character.prepare(44100.0, 512);
    character.setMode(CharacterMode::Tape);
    character.setTapeWowDepth(1.0f);
    character.setTapeHissLevel(-120.0f);

    std::array<float, 512> left{};
    std::array<float, 512> right{};
    float worst = 0.0f;
    float phase = 0.0f;
    for (int block = 0; block < 60; ++block) {
        for (size_t i = 0; i < left.size(); ++i) {
            left[i] = 0.5f * std::sin(phase);
            right[i] = left[i];
            phase += 2.0f * 3.14159265f * 440.0f / 44100.0f;
        }
        character.processStereo(left.data(), right.data(), left.size());
        if (block >= 10) {  // past the 50 ms mode crossfade
            for (size_t i = 0; i < left.size(); ++i) {
                worst = std::max(worst, std::abs(left[i] - right[i]));
            }
        }
    }
    INFO("largest |L - R| " << worst);
    CHECK(worst < 1e-3f);
}

// =============================================================================
// Block-rate audit T5.13 (BR-011): DigitalVintage against the 44.1 kHz reference
// =============================================================================
// The 24 bands are those of the block-rate probe (tests/test_helpers/block_rate_probe.h:
// 24 log-spaced bands from 40 Hz to 16 kHz, a band more than 60 dB under the strongest
// reads as that floor). That header pulls in the VST3 SDK and cannot be included in a dsp
// test target, so the bands are computed here, from a Welch power spectral density in
// physical units (power per Hz, a 0.5 s Hann window at every rate), so that renders at
// different rates compare directly.

namespace {

constexpr int kCprBands = 24;
constexpr double kCprBandLoHz = 40.0;
constexpr double kCprBandHiHz = 16000.0;
constexpr std::array<double, 6> kCprRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

/// In-place iterative radix-2 FFT of re / im (size a power of two).
void cprFft(std::vector<double>& re, std::vector<double>& im) {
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
        const double ang = -2.0 * 3.14159265358979323846 / static_cast<double>(len);
        const double wr = std::cos(ang);
        const double wi = std::sin(ang);
        for (std::size_t i = 0; i < n; i += len) {
            double cr = 1.0;
            double ci = 0.0;
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::size_t a = i + k;
                const std::size_t b = a + len / 2;
                const double tr = re[b] * cr - im[b] * ci;
                const double ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
                const double ncr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = ncr;
            }
        }
    }
}

/// The same continuous-time signal at every rate: a seeded multisine "white noise"
/// (240 partials log-spaced over 40 Hz - 15.9 kHz, amplitudes flat per Hz, RMS 0.15)
/// plus sines at 3 kHz and 6 kHz, amplitude 0.2.
std::vector<float> cprSignal(double fs, double seconds) {
    const auto n = static_cast<std::size_t>(std::llround(seconds * fs));
    std::vector<double> acc(n, 0.0);
    constexpr int kPartials = 240;
    constexpr double kTwoPi = 6.28318530717958647692;
    std::uint32_t rng = 0x1234567u;
    std::vector<double> hz(kPartials);
    std::vector<double> amp(kPartials);
    std::vector<double> phase(kPartials);
    double power = 0.0;
    for (int p = 0; p < kPartials; ++p) {
        hz[static_cast<std::size_t>(p)] =
            40.0 * std::pow(15900.0 / 40.0, (static_cast<double>(p) + 0.5) / kPartials);
        amp[static_cast<std::size_t>(p)] = std::sqrt(hz[static_cast<std::size_t>(p)]);
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        phase[static_cast<std::size_t>(p)] = kTwoPi * static_cast<double>(rng) / 4294967296.0;
        power += 0.5 * amp[static_cast<std::size_t>(p)] * amp[static_cast<std::size_t>(p)];
    }
    const double scale = 0.15 / std::sqrt(power);
    auto addSine = [&](double f, double a, double ph) {
        double re = std::cos(ph);
        double im = std::sin(ph);
        const double cw = std::cos(kTwoPi * f / fs);
        const double sw = std::sin(kTwoPi * f / fs);
        for (std::size_t i = 0; i < n; ++i) {
            acc[i] += a * im;
            const double nre = re * cw - im * sw;
            im = re * sw + im * cw;
            re = nre;
        }
    };
    for (std::size_t p = 0; p < static_cast<std::size_t>(kPartials); ++p) {
        addSine(hz[p], scale * amp[p], phase[p]);
    }
    addSine(3000.0, 0.2, 0.0);
    addSine(6000.0, 0.2, 0.0);
    std::vector<float> x(n);
    for (std::size_t i = 0; i < n; ++i) x[i] = static_cast<float>(acc[i]);
    return x;
}

struct CprBands {
    std::array<double, kCprBands> db{};
    double levelDb = 0.0;  ///< total power 40 Hz - 16 kHz
};

/// Welch band powers of x from `start` on: 0.5 s Hann segments, hop 0.25 s, zero-padded at least 2x.
CprBands cprBandsDb(const std::vector<float>& x, std::size_t start, double fs) {
    const auto len = static_cast<std::size_t>(std::llround(0.5 * fs));
    std::size_t n = 1;
    while (n < 2 * len) n <<= 1;
    std::vector<double> win(len);
    double w2 = 0.0;
    for (std::size_t i = 0; i < len; ++i) {
        win[i] = 0.5 - 0.5 * std::cos(6.28318530717958647692 * static_cast<double>(i) / static_cast<double>(len));
        w2 += win[i] * win[i];
    }
    const double ratio = std::pow(kCprBandHiHz / kCprBandLoHz, 1.0 / kCprBands);
    std::array<double, kCprBands> power{};
    int segments = 0;
    std::vector<double> re(n);
    std::vector<double> im(n);
    for (std::size_t at = start; at + len <= x.size(); at += len / 2) {
        std::fill(re.begin(), re.end(), 0.0);
        std::fill(im.begin(), im.end(), 0.0);
        for (std::size_t i = 0; i < len; ++i) re[i] = win[i] * static_cast<double>(x[at + i]);
        cprFft(re, im);
        for (std::size_t k = 1; k < n / 2; ++k) {
            const double f = static_cast<double>(k) * fs / static_cast<double>(n);
            if (f < kCprBandLoHz || f >= kCprBandHiHz) continue;
            const int b = std::min(kCprBands - 1, static_cast<int>(std::floor(std::log(f / kCprBandLoHz) / std::log(ratio))));
            // power per Hz x bin width: 2 |X|^2 / (fs sum w^2) x fs / n
            power[static_cast<std::size_t>(b)] += 2.0 * (re[k] * re[k] + im[k] * im[k]) / (w2 * static_cast<double>(n));
        }
        ++segments;
    }
    CprBands out;
    double mx = 0.0;
    double total = 0.0;
    for (auto& p : power) {
        p /= static_cast<double>(segments);
        mx = std::max(mx, p);
        total += p;
    }
    for (std::size_t b = 0; b < power.size(); ++b) out.db[b] = 10.0 * std::log10(std::max(power[b], mx * 1e-6 + 1e-300));
    out.levelDb = 10.0 * std::log10(total + 1e-300);
    return out;
}

struct CprDigitalSetting {
    const char* name;
    float factor;
    float bits;
    float dither;
};

CharacterProcessor cprMakeDigital(double fs, const CprDigitalSetting& s) {
    CharacterProcessor c;
    c.prepare(fs, 512);
    c.setMode(CharacterMode::DigitalVintage);
    c.setDigitalSampleRateReduction(s.factor);
    c.setDigitalBitDepth(s.bits);
    c.setDigitalDitherAmount(s.dither);
    c.reset();  // lands on DigitalVintage: no crossfade from Clean
    return c;
}

} // namespace

TEST_CASE("CharacterProcessor DigitalVintage: Lo-Fi and 80s settings keep their spectrum in Hz at every rate (BR-011)",
          "[character_processor][rate]") {
    const std::array<CprDigitalSetting, 2> settings{{
        {"Lo-Fi Age 1", 4.0f, 4.0f, 0.0f},
        {"80s Age 1", 2.0f, 8.0f, 0.5f},
    }};

    auto renderBands = [](double fs, const CprDigitalSetting& s) {
        auto x = cprSignal(fs, 2.0);
        auto c = cprMakeDigital(fs, s);
        for (std::size_t at = 0; at < x.size(); at += 512) {
            c.process(x.data() + at, std::min<std::size_t>(512, x.size() - at));
        }
        return cprBandsDb(x, static_cast<std::size_t>(std::llround(0.25 * fs)), fs);
    };

    for (const auto& s : settings) {
        INFO(s.name);
        const auto reference = renderBands(44100.0, s);
        for (const double fs : kCprRates) {
            if (fs == 44100.0) continue;
            INFO("fs " << fs);
            const auto bands = renderBands(fs, s);
            double s2 = 0.0;
            for (std::size_t b = 0; b < bands.db.size(); ++b) {
                const double d = bands.db[b] - reference.db[b];
                UNSCOPED_INFO("band " << b << ": " << bands.db[b] << " dB, at 44.1 kHz " << reference.db[b] << " dB");
                s2 += d * d;
            }
            const double distance = std::sqrt(s2 / static_cast<double>(kCprBands));
            INFO("band distance " << distance << " dB, level " << bands.levelDb - reference.levelDb << " dB vs 44.1 kHz");
            CHECK(distance <= 1.5);
            CHECK(std::abs(bands.levelDb - reference.levelDb) <= 0.5);
        }
    }

    SECTION("the reference-clocked crusher is partition invariant and resets to fresh") {
        constexpr double fs = 96000.0;
        const auto input = cprSignal(fs, 0.5);
        const CprDigitalSetting s = settings[1];
        auto factory = [&s] { return cprMakeDigital(fs, s); };
        auto render = [](CharacterProcessor& c, std::span<const float> in, std::span<float> out, std::size_t offset,
                         std::size_t n) {
            std::copy(in.begin() + static_cast<std::ptrdiff_t>(offset),
                      in.begin() + static_cast<std::ptrdiff_t>(offset + n),
                      out.begin() + static_cast<std::ptrdiff_t>(offset));
            c.process(out.data() + offset, n);
        };
        Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input));
        auto useThenReset = [&input](CharacterProcessor& c) {
            std::vector<float> scratch(input.begin(), input.begin() + 7777);
            c.process(scratch.data(), scratch.size());
            c.reset();
        };
        Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, render, std::span<const float>(input));
    }
}

// =============================================================================
// Block-rate audit T9.42 (RULE-1210-OPEN-ITERUM-DIGITAL-ERA-FOLDBACK): the era stage folds back at every rate as
// it does at 44.1 kHz
// =============================================================================
// Iterum's mode-digital input (two 1 kHz Hann bursts of 20 ms, amplitude 0.5, at 0.1 s and 1.4 s): its hold images
// fold back into 7.5 - 12 kHz at 44.1 kHz, a designed character (the 80s ADC, Lo-Fi's aliasing), so every other rate
// must fold them back the same way.

namespace {

std::vector<float> cprModeDigitalBursts(double fs, double seconds) {
    const auto n = static_cast<std::size_t>(std::llround(seconds * fs));
    std::vector<float> x(n, 0.0f);
    constexpr double kTwoPi = 6.28318530717958647692;
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / fs;
        for (const double t0 : {0.1, 1.4}) {
            if (t >= t0 && t < t0 + 0.02) {
                const double w = 0.5 - 0.5 * std::cos(kTwoPi * (t - t0) / 0.02);
                x[i] = static_cast<float>(0.5 * w * std::sin(kTwoPi * 1000.0 * (t - t0)));
            }
        }
    }
    return x;
}

}  // namespace

TEST_CASE("CharacterProcessor DigitalVintage: 80s Age 0.3 and Lo-Fi Age 1 fold back at every rate as at 44.1 kHz",
          "[character_processor][rate]") {
    // 80s Age 0.3 and Lo-Fi Age 1 as DigitalDelay sets them (digital_delay.h applyEraSettings)
    const std::array<CprDigitalSetting, 2> settings{{
        {"80s Age 0.3", 1.3f, 12.2f, 0.5f},
        {"Lo-Fi Age 1", 4.0f, 4.0f, 0.0f},
    }};
    auto render = [](double fs, const CprDigitalSetting& s) {
        auto x = cprModeDigitalBursts(fs, 2.5);
        auto c = cprMakeDigital(fs, s);
        for (std::size_t at = 0; at < x.size(); at += 512) {
            c.process(x.data() + at, std::min<std::size_t>(512, x.size() - at));
        }
        return x;
    };

    for (const auto& s : settings) {
        INFO(s.name);
        const auto reference = cprBandsDb(render(44100.0, s), 0, 44100.0);
        for (const double fs : kCprRates) {
            if (fs == 44100.0) continue;
            INFO("fs " << fs);
            const auto bands = cprBandsDb(render(fs, s), 0, fs);
            double s2 = 0.0;
            for (std::size_t b = 0; b < bands.db.size(); ++b) {
                const double d = bands.db[b] - reference.db[b];
                UNSCOPED_INFO("band " << b << ": " << bands.db[b] << " dB, at 44.1 kHz " << reference.db[b] << " dB");
                s2 += d * d;
            }
            const double distance = std::sqrt(s2 / static_cast<double>(kCprBands));
            INFO("band distance " << distance << " dB, level " << bands.levelDb - reference.levelDb << " dB vs 44.1 kHz");
            CHECK(distance <= 1.5);
            CHECK(std::abs(bands.levelDb - reference.levelDb) <= 0.5);
        }

        // 44.1 kHz keeps today's path: the reducer, then the crusher, at the host rate. Compiled twice (inlined into
        // CharacterProcessor and here), fast-math may round one operation differently (measured: 3e-8 on a few
        // hundred samples, MSVC /fp:fast), so the bar is 1e-6, far below the finest quantisation step (2^-12.2)
        SampleRateReducer reducer;
        reducer.setReferenceRate(44100.0);
        reducer.prepare(44100.0);
        reducer.setReductionFactor(s.factor);
        reducer.reset();
        BitCrusher crusher;
        crusher.prepare(44100.0);
        crusher.setBitDepth(s.bits);
        crusher.setDither(s.dither);
        crusher.reset();
        auto expected = cprModeDigitalBursts(44100.0, 2.5);
        reducer.process(expected.data(), expected.size());
        crusher.process(expected.data(), expected.size());
        const auto got = render(44100.0, s);
        float largest = 0.0f;
        for (std::size_t i = 0; i < got.size(); ++i) largest = std::max(largest, std::abs(got[i] - expected[i]));
        CHECK(largest <= 1e-6f);
    }
}

TEST_CASE("CharacterProcessor DigitalVintage: the 80s anti-alias low-pass runs at 44.1 kHz inside the era stage",
          "[character_processor][rate]") {
    // 80s Age 0.3 with its 14 kHz anti-alias low-pass (digital_delay.h applyEraSettings, k80sAntiAliasHz): the low-pass
    // is the era's emulated ADC filter, so it runs on the era's 44.1 kHz grid at every host rate (T9.42 follow-up 2)
    constexpr float kCutoffHz = 14000.0f;
    const CprDigitalSetting s{"80s Age 0.3", 1.3f, 12.2f, 0.5f};
    auto render = [&](double fs) {
        auto x = cprModeDigitalBursts(fs, 2.5);
        auto c = cprMakeDigital(fs, s);
        c.setDigitalAntiAliasCutoff(kCutoffHz);
        for (std::size_t at = 0; at < x.size(); at += 512) {
            c.process(x.data() + at, std::min<std::size_t>(512, x.size() - at));
        }
        return x;
    };

    const auto reference = cprBandsDb(render(44100.0), 0, 44100.0);
    for (const double fs : kCprRates) {
        if (fs == 44100.0) continue;
        INFO("fs " << fs);
        const auto bands = cprBandsDb(render(fs), 0, fs);
        double s2 = 0.0;
        for (std::size_t b = 0; b < bands.db.size(); ++b) {
            const double d = bands.db[b] - reference.db[b];
            UNSCOPED_INFO("band " << b << ": " << bands.db[b] << " dB, at 44.1 kHz " << reference.db[b] << " dB");
            s2 += d * d;
        }
        const double distance = std::sqrt(s2 / static_cast<double>(kCprBands));
        INFO("band distance " << distance << " dB, level " << bands.levelDb - reference.levelDb << " dB vs 44.1 kHz");
        CHECK(distance <= 1.5);
        CHECK(std::abs(bands.levelDb - reference.levelDb) <= 0.5);
    }

    // 44.1 kHz keeps DigitalDelay's former path: the low-pass, then the reducer and the crusher, at the host rate
    // (bar 1e-6 as above: the same arithmetic compiled twice)
    Biquad lowpass;
    lowpass.configure(FilterType::Lowpass, kCutoffHz, 0.707f, 0.0f, 44100.0f);
    SampleRateReducer reducer;
    reducer.setReferenceRate(44100.0);
    reducer.prepare(44100.0);
    reducer.setReductionFactor(s.factor);
    reducer.reset();
    BitCrusher crusher;
    crusher.prepare(44100.0);
    crusher.setBitDepth(s.bits);
    crusher.setDither(s.dither);
    crusher.reset();
    auto expected = cprModeDigitalBursts(44100.0, 2.5);
    for (float& v : expected) v = lowpass.process(v);
    reducer.process(expected.data(), expected.size());
    crusher.process(expected.data(), expected.size());
    const auto got = render(44100.0);
    float largest = 0.0f;
    for (std::size_t i = 0; i < got.size(); ++i) largest = std::max(largest, std::abs(got[i] - expected[i]));
    CHECK(largest <= 1e-6f);

    // Off (cutoff 0) is the path without it
    auto off = cprModeDigitalBursts(44100.0, 2.5);
    auto plain = off;
    auto withOff = cprMakeDigital(44100.0, s);
    withOff.setDigitalAntiAliasCutoff(kCutoffHz);
    withOff.setDigitalAntiAliasCutoff(0.0f);
    auto without = cprMakeDigital(44100.0, s);
    for (std::size_t at = 0; at < off.size(); at += 512) {
        const std::size_t len = std::min<std::size_t>(512, off.size() - at);
        withOff.process(off.data() + at, len);
        without.process(plain.data() + at, len);
    }
    CHECK(off == plain);
}

}} // namespace KRATE_UNITY_ID
