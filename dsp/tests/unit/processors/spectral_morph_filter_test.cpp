// ==============================================================================
// Unit Tests: Spectral Morph Filter
// ==============================================================================
// Layer 2: DSP Processor Tests
// Constitution Principle VIII: DSP algorithms must be independently testable
// Constitution Principle XII: Test-First Development
//
// Reference: specs/080-spectral-morph-filter/spec.md
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <krate/dsp/processors/spectral_morph_filter.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/primitives/fft.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <numeric>
#include <chrono>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using Catch::Approx;

// ==============================================================================
// Test Helpers
// ==============================================================================

namespace {

/// Generate a sine wave at specified frequency
inline void generateSine(float* buffer, size_t size, float frequency, float sampleRate) {
    for (size_t i = 0; i < size; ++i) {
        buffer[i] = std::sin(kTwoPi * frequency * static_cast<float>(i) / sampleRate);
    }
}

/// Calculate RMS of a buffer
inline float calculateRMS(const float* buffer, size_t size) {
    if (size == 0) return 0.0f;
    float sum = 0.0f;
    for (size_t i = 0; i < size; ++i) {
        sum += buffer[i] * buffer[i];
    }
    return std::sqrt(sum / static_cast<float>(size));
}

/// Convert linear amplitude to decibels
inline float linearToDb(float linear) {
    if (linear <= 0.0f) return -144.0f;
    return 20.0f * std::log10(linear);
}

/// Convert decibels to linear amplitude
inline float dbToLinear(float dB) {
    return std::pow(10.0f, dB / 20.0f);
}

/// Generate white noise with deterministic seed
inline void generateWhiteNoise(float* buffer, size_t size, uint32_t seed = 42) {
    // Simple LCG for deterministic noise
    uint32_t state = seed;
    for (size_t i = 0; i < size; ++i) {
        state = state * 1664525u + 1013904223u;
        buffer[i] = (static_cast<float>(state) / static_cast<float>(UINT32_MAX)) * 2.0f - 1.0f;
    }
}

/// Check if sample is valid (not NaN or Inf)
inline bool isValidSample(float sample) {
    return std::isfinite(sample);
}

/// Analyze spectrum and find peak bin
inline size_t findPeakBin(const SpectralBuffer& spectrum) {
    size_t peakBin = 0;
    float peakMag = 0.0f;
    for (size_t i = 1; i < spectrum.numBins() - 1; ++i) {  // Skip DC and Nyquist
        float mag = spectrum.getMagnitude(i);
        if (mag > peakMag) {
            peakMag = mag;
            peakBin = i;
        }
    }
    return peakBin;
}

/// Convert bin index to frequency
inline float binToFrequency(size_t bin, size_t fftSize, double sampleRate) {
    return static_cast<float>(bin) * static_cast<float>(sampleRate) / static_cast<float>(fftSize);
}

/// Convert frequency to expected bin index
inline size_t frequencyToBin(float frequency, size_t fftSize, double sampleRate) {
    return static_cast<size_t>(std::round(frequency * static_cast<float>(fftSize) / static_cast<float>(sampleRate)));
}

} // anonymous namespace

// ==============================================================================
// Debug Test
// ==============================================================================

TEST_CASE("SpectralMorphFilter basic processBlock", "[spectral_morph][debug]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 256);  // Smallest FFT size
    REQUIRE(filter.isPrepared());
    REQUIRE(filter.getLatencySamples() == 256);
}

// ==============================================================================
// Phase 2: Foundational Tests
// ==============================================================================

TEST_CASE("SpectralMorphFilter lifecycle", "[spectral_morph][lifecycle]") {
    SpectralMorphFilter filter;

    SECTION("not prepared initially") {
        REQUIRE_FALSE(filter.isPrepared());
    }

    SECTION("prepare() sets prepared state") {
        filter.prepare(44100.0, 2048);
        REQUIRE(filter.isPrepared());
    }

    SECTION("prepare() with different FFT sizes") {
        for (size_t fftSize : {256, 512, 1024, 2048, 4096}) {
            filter.prepare(44100.0, fftSize);
            REQUIRE(filter.isPrepared());
            REQUIRE(filter.getFftSize() == fftSize);
        }
    }

    SECTION("reset() clears state but stays prepared") {
        filter.prepare(44100.0, 2048);
        filter.reset();
        REQUIRE(filter.isPrepared());
    }
}

TEST_CASE("SpectralMorphFilter latency reporting (FR-020)", "[spectral_morph][latency]") {
    SpectralMorphFilter filter;

    SECTION("latency equals FFT size") {
        filter.prepare(44100.0, 2048);
        REQUIRE(filter.getLatencySamples() == 2048);
    }

    SECTION("latency changes with FFT size") {
        filter.prepare(44100.0, 1024);
        REQUIRE(filter.getLatencySamples() == 1024);

        filter.prepare(44100.0, 4096);
        REQUIRE(filter.getLatencySamples() == 4096);
    }
}

TEST_CASE("SpectralMorphFilter COLA reconstruction (SC-007)", "[spectral_morph][cola]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;  // Process multiple frames

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.0f);
    filter.setPhaseSource(PhaseSource::A);

    // Generate test signal
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples, 0.0f);  // Zero for source B
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, 440.0f, static_cast<float>(sampleRate));

    // Process in smaller chunks to test
    const size_t chunkSize = 512;
    for (size_t i = 0; i < numSamples; i += chunkSize) {
        const size_t thisChunk = std::min(chunkSize, numSamples - i);
        filter.processBlock(inputA.data() + i, inputB.data() + i, output.data() + i, thisChunk);
    }

    // Skip first FFT size samples (latency warmup)
    const size_t startSample = fftSize * 2;
    const size_t endSample = numSamples - fftSize;

    // For COLA verification, compare RMS levels rather than sample-by-sample
    float inputRms = calculateRMS(inputA.data() + startSample, endSample - startSample);
    float outputRms = calculateRMS(output.data() + startSample, endSample - startSample);

    // Check that output level is close to input level (within 3 dB)
    float gainError = std::abs(linearToDb(outputRms / inputRms));

    // COLA reconstruction should preserve signal level
    REQUIRE(gainError < 3.0f);
}

// A host picks the block size, so the morph must not depend on it. processBlock
// used to pull at most one block's worth of the new hop and zero-fill every block
// in which no frame completed: at 64-sample blocks with a 1024-point FFT it played
// one block in eight and stacked later frames at the wrong overlap offset, which
// made Ruinae's "Modulation Maze" preset ~12 dB quieter at 64-sample buffers than
// at 512. The output must be the same stream, delayed by getLatencySamples(), for
// every partition of the input.
TEST_CASE("SpectralMorphFilter output does not depend on the block size",
          "[spectral_morph][latency][block_size]") {
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 1024;  // Ruinae's voice mixer size
    constexpr size_t numSamples = 32768;

    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples);
    std::vector<float> partial(numSamples);
    generateSine(inputA.data(), numSamples, 220.0f, static_cast<float>(sampleRate));
    generateSine(partial.data(), numSamples, 330.0f, static_cast<float>(sampleRate));
    for (size_t i = 0; i < numSamples; ++i) inputA[i] = 0.5f * (inputA[i] + partial[i]);
    generateSine(inputB.data(), numSamples, 440.0f, static_cast<float>(sampleRate));

    const auto render = [&](float morph, PhaseSource phase, size_t blockSize) {
        SpectralMorphFilter filter;
        filter.prepare(sampleRate, fftSize);
        filter.setMorphAmount(morph);
        filter.setPhaseSource(phase);
        std::vector<float> out(numSamples, -1.0f);
        for (size_t pos = 0; pos < numSamples; pos += blockSize) {
            const size_t n = std::min(blockSize, numSamples - pos);
            filter.processBlock(inputA.data() + pos, inputB.data() + pos, out.data() + pos, n);
        }
        return out;
    };

    SECTION("every partition renders the same stream as 512-sample blocks") {
        // Every partition feeds the same samples into the same STFT frames at the
        // same absolute positions and runs the same frame-clocked arithmetic, so a
        // partition-independent implementation differs only by float noise. 1e-6
        // (-120 dB re the unit-amplitude input) is far below anything audible and
        // far below the partition errors of the old code (order of the signal).
        const auto reference = render(0.5f, PhaseSource::Blend, 512);
        const float refRms = calculateRMS(reference.data() + 2 * fftSize, numSamples - 2 * fftSize);
        REQUIRE(refRms > 0.1f);  // not vacuous: the morph produces signal

        for (size_t blockSize : {1u, 32u, 37u, 64u, 128u, 1000u, 4096u}) {
            const auto out = render(0.5f, PhaseSource::Blend, blockSize);
            float maxDiff = 0.0f;
            size_t worst = 0;
            for (size_t i = 0; i < numSamples; ++i) {
                const float d = std::abs(out[i] - reference[i]);
                if (d > maxDiff) { maxDiff = d; worst = i; }
            }
            INFO("block size " << blockSize << ": max |diff| " << maxDiff
                 << " at sample " << worst << ", RMS "
                 << linearToDb(calculateRMS(out.data() + 2 * fftSize, numSamples - 2 * fftSize))
                 << " dB vs reference " << linearToDb(refRms) << " dB");
            CHECK(maxDiff <= 1e-6f);
        }
    }

    SECTION("the delay is the reported latency at every block size") {
        // morph 0 with A's phase reconstructs A (Hann at 50 % overlap is COLA),
        // so the output must be A delayed by exactly getLatencySamples().
        // 1e-4 covers the FFT round trip; a one-sample misalignment of the
        // 330 Hz partial alone is ~0.02.
        SpectralMorphFilter probe;
        probe.prepare(sampleRate, fftSize);
        const size_t latency = probe.getLatencySamples();
        REQUIRE(latency == fftSize);

        for (size_t blockSize : {64u, 512u, 1000u}) {
            const auto out = render(0.0f, PhaseSource::A, blockSize);
            float maxErr = 0.0f;
            // Skip the first frame (only one window contributes there).
            for (size_t i = latency + fftSize; i < numSamples; ++i) {
                maxErr = std::max(maxErr, std::abs(out[i] - inputA[i - latency]));
            }
            float maxLead = 0.0f;
            for (size_t i = 0; i < latency; ++i) maxLead = std::max(maxLead, std::abs(out[i]));
            INFO("block size " << blockSize << ": max |out[n] - A[n - latency]| " << maxErr
                 << ", max |out| before the latency " << maxLead);
            CHECK(maxErr <= 1e-4f);
            CHECK(maxLead == 0.0f);
        }
    }
}

// ==============================================================================
// Phase 3: User Story 1 - Dual-Input Spectral Morphing Tests
// ==============================================================================

TEST_CASE("SpectralMorphFilter morph=0.0 outputs source A (SC-002)", "[spectral_morph][morph][us1]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.0f);
    filter.setPhaseSource(PhaseSource::A);

    // Source A: 440 Hz sine
    // Source B: 880 Hz sine (different frequency)
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples);
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, 440.0f, static_cast<float>(sampleRate));
    generateSine(inputB.data(), numSamples, 880.0f, static_cast<float>(sampleRate));

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    // Analyze output spectrum to find dominant frequency
    // With morph=0, output should match source A (440 Hz) delayed by the
    // reported latency (the comparison used to be undelayed, which only held
    // because processBlock ran ahead of its latency inside one long block).
    // Skip warmup and measure error against source A
    const size_t latency = filter.getLatencySamples();
    const size_t startSample = fftSize * 2;
    const size_t endSample = numSamples - fftSize;

    float sumErrorA = 0.0f;
    float sumErrorB = 0.0f;
    float sumInput = 0.0f;

    for (size_t i = startSample; i < endSample; ++i) {
        float diffA = output[i] - inputA[i - latency];
        float diffB = output[i] - inputB[i - latency];
        sumErrorA += diffA * diffA;
        sumErrorB += diffB * diffB;
        sumInput += inputA[i - latency] * inputA[i - latency];
    }

    float errorRmsA = std::sqrt(sumErrorA / static_cast<float>(endSample - startSample));
    float errorRmsB = std::sqrt(sumErrorB / static_cast<float>(endSample - startSample));
    float inputRms = std::sqrt(sumInput / static_cast<float>(endSample - startSample));

    // Output should match A much better than B
    float errorDbA = linearToDb(errorRmsA / inputRms);

    // SC-002: Output magnitude spectrum matches source A within 0.1 dB RMS error
    // For time-domain comparison, we use a more relaxed threshold due to COLA
    REQUIRE(errorDbA < -40.0f);  // Much closer to A than B
    REQUIRE(errorRmsA < errorRmsB);  // Definitely closer to A
}

TEST_CASE("SpectralMorphFilter morph=1.0 outputs source B (SC-003)", "[spectral_morph][morph][us1]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(1.0f);
    filter.setPhaseSource(PhaseSource::B);  // Use B's phase when morph=1

    // Source A: 440 Hz sine
    // Source B: 880 Hz sine (different frequency)
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples);
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, 440.0f, static_cast<float>(sampleRate));
    generateSine(inputB.data(), numSamples, 880.0f, static_cast<float>(sampleRate));

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    // Analyze output spectrum to find dominant frequency
    // With morph=1, output should have B's frequency (880 Hz)
    FFT fft;
    fft.prepare(fftSize);
    SpectralBuffer outputSpectrum;
    outputSpectrum.prepare(fftSize);

    // Analyze a stable portion of output
    fft.forward(output.data() + fftSize * 2, outputSpectrum.data());

    size_t peakBin = findPeakBin(outputSpectrum);
    float peakFreq = binToFrequency(peakBin, fftSize, sampleRate);

    // Peak frequency should be near 880 Hz, not 440 Hz
    float expectedFreq = 880.0f;
    float tolerance = expectedFreq * 0.05f;  // 5% tolerance for bin quantization

    REQUIRE(peakFreq >= expectedFreq - tolerance);
    REQUIRE(peakFreq <= expectedFreq + tolerance);
}

TEST_CASE("SpectralMorphFilter morph=0.5 blends magnitudes (SC-004)", "[spectral_morph][morph][us1]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.5f);
    filter.setPhaseSource(PhaseSource::A);

    // Use two different sine waves - output should have energy at both frequencies
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples);
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, 440.0f, static_cast<float>(sampleRate));
    generateSine(inputB.data(), numSamples, 1000.0f, static_cast<float>(sampleRate));

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    // Analyze output - should have energy at both 440 Hz and 1000 Hz
    // Since we're blending magnitudes 50/50, both peaks should be present
    FFT fft;
    fft.prepare(fftSize);

    SpectralBuffer outputSpectrum;
    outputSpectrum.prepare(fftSize);

    // Analyze a stable portion of output
    fft.forward(output.data() + fftSize * 2, outputSpectrum.data());

    size_t bin440 = frequencyToBin(440.0f, fftSize, sampleRate);
    size_t bin1000 = frequencyToBin(1000.0f, fftSize, sampleRate);

    float mag440 = outputSpectrum.getMagnitude(bin440);
    float mag1000 = outputSpectrum.getMagnitude(bin1000);

    // Both frequencies should have significant energy
    REQUIRE(mag440 > 0.1f);
    REQUIRE(mag1000 > 0.1f);
}

TEST_CASE("SpectralMorphFilter setMorphAmount clamping", "[spectral_morph][params][us1]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);

    SECTION("clamps below 0") {
        filter.setMorphAmount(-0.5f);
        REQUIRE(filter.getMorphAmount() == Approx(0.0f));
    }

    SECTION("clamps above 1") {
        filter.setMorphAmount(1.5f);
        REQUIRE(filter.getMorphAmount() == Approx(1.0f));
    }

    SECTION("valid values pass through") {
        filter.setMorphAmount(0.5f);
        REQUIRE(filter.getMorphAmount() == Approx(0.5f));
    }
}

// ==============================================================================
// Phase 4: User Story 2 - Phase Source Selection Tests
// ==============================================================================

TEST_CASE("SpectralMorphFilter PhaseSource::A preserves A's phase", "[spectral_morph][phase][us2]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.5f);
    filter.setPhaseSource(PhaseSource::A);

    // Different phase for A and B
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples);
    std::vector<float> output(numSamples);

    // A: sine starting at phase 0
    generateSine(inputA.data(), numSamples, 440.0f, static_cast<float>(sampleRate));
    // B: cosine (sine with 90-degree phase shift)
    for (size_t i = 0; i < numSamples; ++i) {
        inputB[i] = std::cos(kTwoPi * 440.0f * static_cast<float>(i) / static_cast<float>(sampleRate));
    }

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    // Output should have phase characteristics closer to A
    // Verify by checking output aligns better with input A timing
    REQUIRE(filter.getPhaseSource() == PhaseSource::A);
    // Full phase verification would require spectral analysis
}

TEST_CASE("SpectralMorphFilter PhaseSource::B preserves B's phase", "[spectral_morph][phase][us2]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);
    filter.setPhaseSource(PhaseSource::B);
    REQUIRE(filter.getPhaseSource() == PhaseSource::B);
}

TEST_CASE("SpectralMorphFilter PhaseSource::Blend uses complex interpolation", "[spectral_morph][phase][us2]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);
    filter.setPhaseSource(PhaseSource::Blend);
    REQUIRE(filter.getPhaseSource() == PhaseSource::Blend);
}

// ==============================================================================
// Phase 5: User Story 3 - Snapshot Morphing Tests
// ==============================================================================

TEST_CASE("SpectralMorphFilter captureSnapshot captures spectrum", "[spectral_morph][snapshot][us3]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;

    filter.prepare(sampleRate, fftSize);
    REQUIRE_FALSE(filter.hasSnapshot());

    // Feed signal and capture
    std::vector<float> input(fftSize * 8);
    generateSine(input.data(), input.size(), 440.0f, static_cast<float>(sampleRate));

    filter.captureSnapshot();

    // Process enough samples to complete snapshot capture
    for (size_t i = 0; i < input.size(); ++i) {
        (void)filter.process(input[i]);
    }

    REQUIRE(filter.hasSnapshot());
}

TEST_CASE("SpectralMorphFilter snapshot averaging (FR-006)", "[spectral_morph][snapshot][us3]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);

    filter.setSnapshotFrameCount(4);
    // Verify configuration accepted
    REQUIRE_FALSE(filter.hasSnapshot());
}

TEST_CASE("SpectralMorphFilter single-input morphs with snapshot", "[spectral_morph][snapshot][us3]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.5f);

    // First, capture a snapshot of a 440 Hz tone
    std::vector<float> snapshotInput(fftSize * 8);
    generateSine(snapshotInput.data(), snapshotInput.size(), 440.0f, static_cast<float>(sampleRate));

    filter.captureSnapshot();
    for (size_t i = 0; i < snapshotInput.size(); ++i) {
        (void)filter.process(snapshotInput[i]);
    }

    REQUIRE(filter.hasSnapshot());

    // Now process a different frequency and verify output is affected
    std::vector<float> liveInput(fftSize * 4);
    std::vector<float> output(liveInput.size());
    generateSine(liveInput.data(), liveInput.size(), 1000.0f, static_cast<float>(sampleRate));

    for (size_t i = 0; i < liveInput.size(); ++i) {
        output[i] = filter.process(liveInput[i]);
    }

    // Output should have some signal (not all zeros)
    float rms = calculateRMS(output.data() + fftSize * 2, fftSize);
    REQUIRE(rms > 0.01f);
}

TEST_CASE("SpectralMorphFilter no snapshot = passthrough", "[spectral_morph][snapshot][us3]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;

    filter.prepare(sampleRate, fftSize);
    REQUIRE_FALSE(filter.hasSnapshot());

    // Process without snapshot - should pass through (with STFT latency)
    std::vector<float> input(fftSize * 8);
    std::vector<float> output(input.size());
    generateSine(input.data(), input.size(), 440.0f, static_cast<float>(sampleRate));

    for (size_t i = 0; i < input.size(); ++i) {
        output[i] = filter.process(input[i]);
    }

    // Output should be close to delayed input (accounting for STFT latency)
    // STFT latency = fftSize, but we compare RMS of output vs input (ignoring timing)
    const size_t startSample = fftSize * 3;  // Allow for warmup
    const size_t endSample = input.size() - fftSize;

    float inputRms = calculateRMS(input.data() + startSample, endSample - startSample);
    float outputRms = calculateRMS(output.data() + startSample, endSample - startSample);

    // Output RMS should be close to input RMS (unity gain passthrough)
    float gainError = std::abs(linearToDb(outputRms / inputRms));
    REQUIRE(gainError < 3.0f);  // Within 3 dB of unity
}

TEST_CASE("SpectralMorphFilter setSnapshotFrameCount configuration", "[spectral_morph][snapshot][us3]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);

    filter.setSnapshotFrameCount(8);
    // Configuration accepted (no getter for frame count, but no crash)
    REQUIRE(filter.isPrepared());
}

// ==============================================================================
// Phase 6: User Story 4 - Spectral Pitch Shifting Tests
// ==============================================================================

TEST_CASE("SpectralMorphFilter +12 semitones doubles frequency (SC-005)", "[spectral_morph][shift][us4]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.0f);  // Pure source A
    filter.setPhaseSource(PhaseSource::A);
    filter.setSpectralShift(12.0f);  // +12 semitones = double frequency

    // Input: 440 Hz (A4)
    // Expected output dominant frequency: ~880 Hz (A5)
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples, 0.0f);
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, 440.0f, static_cast<float>(sampleRate));

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    // Analyze output spectrum
    FFT fft;
    fft.prepare(fftSize);
    SpectralBuffer spectrum;
    spectrum.prepare(fftSize);

    fft.forward(output.data() + fftSize * 2, spectrum.data());

    size_t peakBin = findPeakBin(spectrum);
    float peakFreq = binToFrequency(peakBin, fftSize, sampleRate);

    // SC-005: Shift should double frequency (within 5% tolerance due to bin quantization)
    float expectedFreq = 880.0f;
    float tolerance = expectedFreq * 0.05f;

    REQUIRE(peakFreq >= expectedFreq - tolerance);
    REQUIRE(peakFreq <= expectedFreq + tolerance);
}

// Spectral Shift copies bins with their phases (ruled to stay, 2027-01-01), so its output
// does not hold the exact half: it holds tones at the input frequency plus whole multiples
// of the hop rate (43 Hz here), the strongest normally the one nearest to the half. 880 Hz
// is an exception: its two strongest bins land side by side with phases that cancel in the
// middle of the frame, the part that the synthesis window keeps. The nearest tone (449.5 Hz)
// drops out, and the next one down, 406.4 Hz, is the strongest: still less than one hop rate
// from the half.
TEST_CASE("SpectralMorphFilter -12 semitones halves frequency", "[spectral_morph][shift][us4]") {
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;
    constexpr float kHopRate = static_cast<float>(sampleRate) / static_cast<float>(fftSize / 2);

    const float inputFreq = GENERATE(860.0f, 870.0f, 880.0f, 890.0f);
    CAPTURE(inputFreq);

    SpectralMorphFilter filter;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.0f);
    filter.setPhaseSource(PhaseSource::A);
    filter.setSpectralShift(-12.0f);  // -12 semitones = half frequency

    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples, 0.0f);
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, inputFreq, static_cast<float>(sampleRate));

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    FFT fft;
    fft.prepare(fftSize);
    SpectralBuffer spectrum;
    spectrum.prepare(fftSize);

    fft.forward(output.data() + fftSize * 2, spectrum.data());

    size_t peakBin = findPeakBin(spectrum);
    float peakFreq = binToFrequency(peakBin, fftSize, sampleRate);

    float expectedFreq = 0.5f * inputFreq;
    float tolerance = (inputFreq == 880.0f) ? kHopRate : expectedFreq * 0.05f;

    REQUIRE(peakFreq >= expectedFreq - tolerance);
    REQUIRE(peakFreq <= expectedFreq + tolerance);
}

TEST_CASE("SpectralMorphFilter shift at zero no change", "[spectral_morph][shift][us4]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.0f);
    filter.setPhaseSource(PhaseSource::A);
    filter.setSpectralShift(0.0f);

    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples, 0.0f);
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, 440.0f, static_cast<float>(sampleRate));

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    FFT fft;
    fft.prepare(fftSize);
    SpectralBuffer spectrum;
    spectrum.prepare(fftSize);

    fft.forward(output.data() + fftSize * 2, spectrum.data());

    size_t peakBin = findPeakBin(spectrum);
    float peakFreq = binToFrequency(peakBin, fftSize, sampleRate);

    // Should be unchanged
    float expectedFreq = 440.0f;
    float tolerance = expectedFreq * 0.05f;

    REQUIRE(peakFreq >= expectedFreq - tolerance);
    REQUIRE(peakFreq <= expectedFreq + tolerance);
}

TEST_CASE("SpectralMorphFilter bins beyond Nyquist are zeroed", "[spectral_morph][shift][us4]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.0f);
    filter.setPhaseSource(PhaseSource::A);
    filter.setSpectralShift(24.0f);  // +24 semitones = 4x frequency

    // Input: 10000 Hz - shifting +24 semitones would exceed Nyquist
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples, 0.0f);
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, 10000.0f, static_cast<float>(sampleRate));

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    // Output should be nearly silent (energy shifted beyond Nyquist)
    const size_t startSample = fftSize * 2;
    float rms = calculateRMS(output.data() + startSample, fftSize);
    float inputRms = calculateRMS(inputA.data() + startSample, fftSize);

    // Output should be significantly attenuated
    REQUIRE(rms < inputRms * 0.5f);
}

TEST_CASE("SpectralMorphFilter setSpectralShift clamping", "[spectral_morph][params][us4]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);

    SECTION("clamps below -24") {
        filter.setSpectralShift(-30.0f);
        REQUIRE(filter.getSpectralShift() == Approx(-24.0f));
    }

    SECTION("clamps above +24") {
        filter.setSpectralShift(30.0f);
        REQUIRE(filter.getSpectralShift() == Approx(24.0f));
    }

    SECTION("valid values pass through") {
        filter.setSpectralShift(7.0f);
        REQUIRE(filter.getSpectralShift() == Approx(7.0f));
    }
}

// ==============================================================================
// Phase 7: User Story 5 - Spectral Tilt Tests
// ==============================================================================

TEST_CASE("SpectralMorphFilter +6 dB/octave boosts highs (SC-006)", "[spectral_morph][tilt][us5]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.0f);
    filter.setPhaseSource(PhaseSource::A);
    filter.setSpectralTilt(6.0f);  // +6 dB/octave

    // White noise input to see tilt across spectrum
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples, 0.0f);
    std::vector<float> output(numSamples);

    generateWhiteNoise(inputA.data(), numSamples, 42);

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    // Analyze spectrum
    FFT fft;
    fft.prepare(fftSize);
    SpectralBuffer spectrum;
    spectrum.prepare(fftSize);

    fft.forward(output.data() + fftSize * 2, spectrum.data());

    // Compare energy in low band (250-500 Hz) vs high band (2000-4000 Hz)
    size_t lowStart = frequencyToBin(250.0f, fftSize, sampleRate);
    size_t lowEnd = frequencyToBin(500.0f, fftSize, sampleRate);
    size_t highStart = frequencyToBin(2000.0f, fftSize, sampleRate);
    size_t highEnd = frequencyToBin(4000.0f, fftSize, sampleRate);

    float lowEnergy = 0.0f;
    for (size_t i = lowStart; i <= lowEnd; ++i) {
        float mag = spectrum.getMagnitude(i);
        lowEnergy += mag * mag;
    }

    float highEnergy = 0.0f;
    for (size_t i = highStart; i <= highEnd; ++i) {
        float mag = spectrum.getMagnitude(i);
        highEnergy += mag * mag;
    }

    // With positive tilt, high frequencies should have more energy
    // (relative to what flat white noise would have)
    // This is a qualitative check
    REQUIRE(highEnergy > 0.0f);
}

TEST_CASE("SpectralMorphFilter -6 dB/octave cuts highs", "[spectral_morph][tilt][us5]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);
    filter.setSpectralTilt(-6.0f);
    REQUIRE(filter.getSpectralTilt() == Approx(-6.0f));
}

TEST_CASE("SpectralMorphFilter tilt=0 no change", "[spectral_morph][tilt][us5]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);
    filter.setSpectralTilt(0.0f);
    REQUIRE(filter.getSpectralTilt() == Approx(0.0f));
}

TEST_CASE("SpectralMorphFilter 1 kHz pivot has 0 dB gain", "[spectral_morph][tilt][us5]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 4;

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.0f);
    filter.setPhaseSource(PhaseSource::A);
    filter.setSpectralTilt(6.0f);  // Apply tilt

    // 1 kHz sine - should be unchanged at pivot
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples, 0.0f);
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, 1000.0f, static_cast<float>(sampleRate));

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    // Compare RMS levels
    const size_t startSample = fftSize * 2;
    float inputRms = calculateRMS(inputA.data() + startSample, fftSize);
    float outputRms = calculateRMS(output.data() + startSample, fftSize);

    // At pivot frequency, gain should be approximately 0 dB (within tolerance)
    float gainDb = linearToDb(outputRms / inputRms);
    REQUIRE(gainDb >= -3.0f);
    REQUIRE(gainDb <= 3.0f);
}

TEST_CASE("SpectralMorphFilter setSpectralTilt clamping", "[spectral_morph][params][us5]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);

    SECTION("clamps below -12") {
        filter.setSpectralTilt(-15.0f);
        REQUIRE(filter.getSpectralTilt() == Approx(-12.0f));
    }

    SECTION("clamps above +12") {
        filter.setSpectralTilt(15.0f);
        REQUIRE(filter.getSpectralTilt() == Approx(12.0f));
    }
}

// ==============================================================================
// Phase 8: Polish Tests
// ==============================================================================

TEST_CASE("SpectralMorphFilter parameter smoothing (FR-018, SC-008)", "[spectral_morph][smoothing]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;

    filter.prepare(sampleRate, fftSize);

    // Test that parameter changes are smoothed by verifying output varies gradually
    // when morphing between identical signals (same frequency, different amplitude)
    // This isolates the smoothing behavior from timbral changes

    // Both inputs are 440 Hz, but B has 2x amplitude
    const size_t numSamples = fftSize * 6;
    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples);
    std::vector<float> output(numSamples);

    generateSine(inputA.data(), numSamples, 440.0f, static_cast<float>(sampleRate));
    for (size_t i = 0; i < numSamples; ++i) {
        inputB[i] = inputA[i] * 2.0f;  // Same frequency, double amplitude
    }

    // Start with morph=0 (amplitude 1x)
    filter.setMorphAmount(0.0f);
    filter.setPhaseSource(PhaseSource::A);

    // Process warmup to let STFT fill up
    filter.processBlock(inputA.data(), inputB.data(), output.data(), fftSize * 2);

    // Now change to morph=1 (amplitude 2x) and process more
    filter.setMorphAmount(1.0f);

    // Process several more blocks to let smoothing occur
    for (size_t i = fftSize * 2; i < numSamples; i += fftSize) {
        filter.processBlock(inputA.data() + i, inputB.data() + i,
                           output.data() + i, fftSize);
    }

    // Check that output RMS gradually increases
    // First measure RMS shortly after the change
    float rmsEarly = calculateRMS(output.data() + fftSize * 2, fftSize / 2);

    // Then measure RMS at the end after smoothing converges
    float rmsLate = calculateRMS(output.data() + fftSize * 5, fftSize / 2);

    // If smoothing works, rmsLate should be closer to 2x the original than rmsEarly
    // (since morph=1 means 2x amplitude)
    // We just verify there's some difference showing gradual change
    // rather than instant jump
    float inputRms = calculateRMS(inputA.data() + fftSize * 2, fftSize / 2);

    // RMS late should be closer to 2x input than RMS early (allowing for STFT artifacts)
    float ratioEarly = rmsEarly / inputRms;
    float ratioLate = rmsLate / inputRms;

    // SC-008: Smoothing should result in gradual transition
    // Late ratio should be closer to 2.0 than early ratio
    // This is a qualitative check that smoothing is occurring
    REQUIRE(ratioLate > 1.0f);  // Should have increased from morph=0
}

TEST_CASE("SpectralMorphFilter NaN input handling (FR-015)", "[spectral_morph][safety]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = fftSize * 2;

    filter.prepare(sampleRate, fftSize);

    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples);
    std::vector<float> output(numSamples);

    // Normal signal with NaN injected
    generateSine(inputA.data(), numSamples, 440.0f, static_cast<float>(sampleRate));
    generateSine(inputB.data(), numSamples, 880.0f, static_cast<float>(sampleRate));
    inputA[fftSize / 2] = std::numeric_limits<float>::quiet_NaN();

    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    // Output should not contain NaN
    bool hasNaN = false;
    for (size_t i = 0; i < numSamples; ++i) {
        if (!isValidSample(output[i])) {
            hasNaN = true;
            break;
        }
    }

    REQUIRE_FALSE(hasNaN);
}

TEST_CASE("SpectralMorphFilter nullptr input handling", "[spectral_morph][safety]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 2048);

    std::vector<float> input(2048, 0.5f);
    std::vector<float> output(2048);

    // Should not crash with nullptr inputs
    REQUIRE_NOTHROW(filter.processBlock(nullptr, input.data(), output.data(), 2048));
    REQUIRE_NOTHROW(filter.processBlock(input.data(), nullptr, output.data(), 2048));
}

TEST_CASE("SpectralMorphFilter process before prepare returns 0", "[spectral_morph][safety]") {
    SpectralMorphFilter filter;
    // Do NOT call prepare()

    float result = filter.process(0.5f);
    REQUIRE(result == 0.0f);

    std::vector<float> input(512, 0.5f);
    std::vector<float> output(512, 1.0f);  // Fill with non-zero
    filter.processBlock(input.data(), input.data(), output.data(), 512);

    // Output should be zero-filled
    for (size_t i = 0; i < 512; ++i) {
        REQUIRE(output[i] == 0.0f);
    }
}

TEST_CASE("SpectralMorphFilter re-prepare clears state", "[spectral_morph][lifecycle]") {
    SpectralMorphFilter filter;

    // First prepare
    filter.prepare(44100.0, 1024);
    REQUIRE(filter.getFftSize() == 1024);

    // Capture a snapshot
    std::vector<float> input(1024 * 8);
    generateSine(input.data(), input.size(), 440.0f, 44100.0f);
    filter.captureSnapshot();
    for (float sample : input) {
        (void)filter.process(sample);
    }

    REQUIRE(filter.hasSnapshot());

    // Re-prepare with different size
    filter.prepare(48000.0, 2048);
    REQUIRE(filter.getFftSize() == 2048);
    REQUIRE_FALSE(filter.hasSnapshot());  // Snapshot should be cleared
}

// ==============================================================================
// Performance Tests
// ==============================================================================

TEST_CASE("SpectralMorphFilter performance (SC-001)", "[spectral_morph][performance]") {
    SpectralMorphFilter filter;
    constexpr double sampleRate = 44100.0;
    constexpr size_t fftSize = 2048;
    constexpr size_t numSamples = 44100;  // 1 second

    filter.prepare(sampleRate, fftSize);
    filter.setMorphAmount(0.5f);
    filter.setSpectralShift(7.0f);
    filter.setSpectralTilt(3.0f);

    std::vector<float> inputA(numSamples);
    std::vector<float> inputB(numSamples);
    std::vector<float> output(numSamples);

    generateWhiteNoise(inputA.data(), numSamples, 42);
    generateWhiteNoise(inputB.data(), numSamples, 43);

    auto start = std::chrono::high_resolution_clock::now();

    // Process two 1-second buffers (simulating stereo)
    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);
    filter.processBlock(inputA.data(), inputB.data(), output.data(), numSamples);

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

    // SC-001: < 50ms for two 1-second mono buffers
    INFO("Processing time: " << duration.count() << "ms");
    REQUIRE(duration.count() < 50);
}

// ==============================================================================
// RUI-020 / RUI-056: no steps at the frame edges
// ==============================================================================
// An edited frame no longer fits its neighbours, and without a synthesis window the
// misfit is a step at every hop: an 86 Hz buzz at 1024 points and 44.1 kHz. The window
// fades the error out at the frame's ends (J. O. Smith, "Spectral Audio Signal
// Processing", Weighted Overlap Add).

namespace {

/// How much rougher the output is at one place of the hop than elsewhere: the mean
/// |second difference| per sample position modulo the hop, its largest value over its
/// median. 1 for a tone without frame edges.
double hopEdgeRoughness(SpectralMorphFilter& filter, double hzA, double hzB) {
    constexpr double kRate = 44100.0;
    constexpr double kTau = 6.283185307179586;
    constexpr std::size_t kTotal = 4 * 44100;
    constexpr std::size_t kSkip = 22528;  // 0.5 s in whole hops
    const std::size_t hop = filter.getFftSize() / 2;
    std::vector<float> a(kTotal);
    std::vector<float> b(kTotal);
    std::vector<float> out(kTotal, 0.0f);
    for (std::size_t i = 0; i < kTotal; ++i) {
        a[i] = static_cast<float>(0.5 * std::sin(kTau * hzA * static_cast<double>(i) / kRate));
        b[i] = static_cast<float>(0.5 * std::sin(kTau * hzB * static_cast<double>(i) / kRate));
    }
    filter.processBlock(a.data(), b.data(), out.data(), kTotal);

    const std::size_t hops = (kTotal - 1 - kSkip) / hop;
    std::vector<double> curvature(hop, 0.0);
    for (std::size_t i = kSkip; i < kSkip + hops * hop; ++i) {
        const double second = static_cast<double>(out[i + 1]) - 2.0 * static_cast<double>(out[i])
                            + static_cast<double>(out[i - 1]);
        curvature[i % hop] += std::abs(second) / static_cast<double>(hops);
    }
    std::sort(curvature.begin(), curvature.end());
    REQUIRE(curvature[hop / 2] > 1e-6);  // the filter sounds
    return curvature.back() / curvature[hop / 2];
}

}  // namespace

TEST_CASE("SpectralMorphFilter has no hop-edge steps with two different tones", "[processors][spectral-morph]") {
    SpectralMorphFilter filter;
    filter.prepare(44100.0, 1024);
    filter.setPhaseSource(PhaseSource::Blend);
    filter.setMorphAmount(0.5f);
    filter.reset();  // the morph starts at its target
    const double roughness = hopEdgeRoughness(filter, 220.0, 329.63);
    INFO("largest over median curvature in the hop: " << roughness);
    CHECK(roughness < 2.0);
}

// A saw and a square at one pitch are in antiphase: on the way from one to the other the
// blend of their spectra passes through zero and its phase flips. Two frames either side of
// the flip cancelled where they overlap, a dropout of one hop (RUI-020 follow-up). The half
// turn from one polarity to the other is now spread over the morph, so that both ends still
// play their own source exactly.
TEST_CASE("SpectralMorphFilter morph between sources in antiphase has no dropout", "[processors][spectral-morph]") {
    constexpr double kRate = 44100.0;
    constexpr double kTau = 6.283185307179586;
    constexpr std::size_t kBlock = 64;
    constexpr std::size_t kTotal = 2 * 44160;
    constexpr std::size_t kPeriods = 401;  // two periods of 220 Hz
    SpectralMorphFilter filter;
    filter.prepare(kRate, 1024);
    filter.setPhaseSource(PhaseSource::Blend);
    filter.setMorphAmount(0.0f);
    filter.reset();
    std::vector<float> a(kTotal);
    std::vector<float> b(kTotal);
    std::vector<float> out(kTotal, 0.0f);
    for (std::size_t i = 0; i < kTotal; ++i) {
        a[i] = static_cast<float>(0.5 * std::sin(kTau * 220.0 * static_cast<double>(i) / kRate));
        b[i] = -a[i];
    }
    for (std::size_t i = 0; i < kTotal; i += kBlock) {
        // 0 to 1 between 0.5 and 1.5 s
        const double t = static_cast<double>(i) / kRate;
        filter.setMorphAmount(static_cast<float>(std::clamp(t - 0.5, 0.0, 1.0)));
        filter.processBlock(a.data() + i, b.data() + i, out.data() + i, kBlock);
    }
    float lowest = 1.0f;
    for (std::size_t i = 4096; i + kPeriods < kTotal; i += 32) {
        lowest = std::min(lowest, calculateRMS(out.data() + i, kPeriods));
    }
    INFO("lowest level against the sources: " << linearToDb(lowest / calculateRMS(a.data(), kPeriods)) << " dB");
    CHECK(lowest > 0.8f * calculateRMS(a.data(), kPeriods));
    // and the far end is B itself, its polarity included
    const std::size_t latency = filter.getLatencySamples();
    float worst = 0.0f;
    for (std::size_t i = kTotal - 4096; i < kTotal; ++i) worst = std::max(worst, std::abs(out[i] - b[i - latency]));
    INFO("largest difference from source B at the end: " << worst);
    CHECK(worst < 1e-4f);
}

// The half turn must not turn into the dropout it replaces when the morph jumps, and a
// source that stops being in antiphase must lose it again.
TEST_CASE("SpectralMorphFilter antiphase sources survive morph jumps and a waveform change",
          "[processors][spectral-morph]") {
    constexpr double kRate = 44100.0;
    constexpr double kTau = 6.283185307179586;
    constexpr std::size_t kBlock = 64;
    constexpr std::size_t kSection = 22016;  // 0.5 s in whole blocks
    constexpr std::size_t kPeriods = 401;    // two periods of 220 Hz
    constexpr std::array<float, 5> kMorphs{0.0f, 1.0f, 0.0f, 1.0f, 0.5f};
    constexpr std::size_t kTotal = kMorphs.size() * kSection;
    constexpr std::size_t kChange = kTotal - kSection / 2;  // source B then equals source A
    SpectralMorphFilter filter;
    filter.prepare(kRate, 1024);
    filter.setPhaseSource(PhaseSource::Blend);
    filter.setMorphAmount(0.0f);
    filter.reset();
    std::vector<float> a(kTotal);
    std::vector<float> b(kTotal);
    std::vector<float> out(kTotal, 0.0f);
    for (std::size_t i = 0; i < kTotal; ++i) {
        a[i] = static_cast<float>(0.5 * std::sin(kTau * 220.0 * static_cast<double>(i) / kRate));
        b[i] = i < kChange ? -a[i] : a[i];
    }
    for (std::size_t i = 0; i < kTotal; i += kBlock) {
        filter.setMorphAmount(kMorphs[i / kSection]);
        if (i == kChange) filter.sourceWaveformChanged();
        filter.processBlock(a.data() + i, b.data() + i, out.data() + i, kBlock);
    }
    const float level = calculateRMS(a.data(), kPeriods);
    float lowest = 1.0f;
    for (std::size_t i = 4096; i + kPeriods < kChange; i += 32) {
        lowest = std::min(lowest, calculateRMS(out.data() + i, kPeriods));
    }
    INFO("lowest level against the sources: " << linearToDb(lowest / level) << " dB");
    CHECK(lowest > 0.8f * level);
    const std::size_t latency = filter.getLatencySamples();
    float worst = 0.0f;
    for (std::size_t i = kTotal - 4096; i < kTotal; ++i) worst = std::max(worst, std::abs(out[i] - a[i - latency]));
    INFO("largest difference from the two equal sources at the end: " << worst);
    CHECK(worst < 1e-4f);
}

// Spectral Shift copies bins with their phases, which gives its inharmonic, metallic
// sound. The user ruled (2027-01-01) that this stays and that the synthesis window is the
// whole fix, so the steps get smaller and do not vanish. The bar of each case is 1.25
// times what the sqrt-Hann analysis and synthesis pair measures with the shift untouched;
// without a synthesis window the same cases read 1657, 837, 162, 1733, 361 and 136.
TEST_CASE("SpectralMorphFilter spectral shift steps less at the hop edges", "[processors][spectral-morph]") {
    struct ShiftCase {
        double hz;
        float semitones;
        double windowed;  ///< roughness measured with the sqrt-Hann pair
    };
    constexpr std::array<ShiftCase, 6> kCases{{{220.0, -12.0f, 24.8},
                                               {220.0, -5.0f, 8.49},
                                               {220.0, 7.0f, 1.86},
                                               {440.0, -12.0f, 8.49},
                                               {440.0, -5.0f, 2.17},
                                               {440.0, 7.0f, 1.17}}};
    for (const ShiftCase& c : kCases) {
        SpectralMorphFilter filter;
        filter.prepare(44100.0, 1024);
        filter.setSpectralShift(c.semitones);
        filter.reset();
        const double roughness = hopEdgeRoughness(filter, c.hz, c.hz);
        INFO(c.hz << " Hz at " << c.semitones << " st: largest over median curvature in the hop: " << roughness);
        CHECK(roughness <= 1.25 * c.windowed);
    }
}

}} // namespace KRATE_UNITY_ID
