// ==============================================================================
// Body Resonance Unit Tests (Spec 131)
// ==============================================================================
// Tests for the BodyResonance hybrid modal bank + FDN body coloring processor.
//
// Phase 2 verification notes (T005):
// CrossoverLR4 (crossover_filter.h) is LR4 = 24 dB/oct. The body resonance
// spec requires a 6 dB/oct first-order crossover for the modal/FDN band split.
// CrossoverLR4 is NOT reused for this reason; BodyResonance will implement a
// simple inline first-order crossover instead.
//
// Phase 2 verification notes (T006):
// FDNReverb (fdn_reverb.h) Hadamard butterfly pattern (3-stage FWHT for 8 ch):
//   Stage 1: stride=4, butterfly pairs (i, i+4) for i=0..3
//   Stage 2: stride=2, butterfly pairs (i, i+2) for i in {0,1,4,5}
//   Stage 3: stride=1, butterfly pairs (k, k+1) for k in {0,2,4,6}
//   Normalize: x[i] *= 1/sqrt(N)
// For 4-channel body FDN, use 2-stage butterfly with 1/sqrt(4) = 0.5 norm.
//
// Jot absorption formula (from FDNReverb):
//   gDC  = 10^(-3 * delayLen / (t60dc  * sampleRate))
//   gNyq = 10^(-3 * delayLen / (t60nyq * sampleRate))
//   One-pole coeff derived from gDC/gNyq ratio.

#include <krate/dsp/processors/body_resonance.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <test_signals.h>
#include "dsp_partition_check.h"

#include <array>
#include <chrono>
#include <cmath>
#include <numeric>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

// =============================================================================
// Helpers
// =============================================================================

namespace {

float computeRMS(const float* data, size_t n) {
    float sum = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        sum += data[i] * data[i];
    }
    return std::sqrt(sum / static_cast<float>(n));
}

bool allFinite(const float* data, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (!std::isfinite(data[i])) return false;
    }
    return true;
}

bool hasClick(const float* data, size_t n, float thresholdDb = 6.0f) {
    // Check if any sample is more than thresholdDb above both neighbours.
    // A click manifests as a single sample spike.
    const float thresholdRatio = std::pow(10.0f, thresholdDb / 20.0f);
    for (size_t i = 1; i + 1 < n; ++i) {
        const float absVal = std::abs(data[i]);
        const float absPrev = std::abs(data[i - 1]);
        const float absNext = std::abs(data[i + 1]);
        const float maxNeighbour = std::max(absPrev, absNext);
        if (absVal > maxNeighbour * thresholdRatio && absVal > 1e-6f) {
            return true;
        }
    }
    return false;
}

}  // namespace

// =============================================================================
// User Story 1 -- Instrument Body Coloring (P1)
// =============================================================================

// T007: bypass produces bit-identical output (SC-007, FR-018)
TEST_CASE("BodyResonance - bypass produces bit-identical output",
          "[body_resonance][us1]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.5f, 0.0f);

    constexpr size_t N = 1024;
    std::array<float, N> input{};
    std::array<float, N> output{};
    TestHelpers::generateWhiteNoise(input.data(), N, 42);

    br.processBlock(input.data(), output.data(), N);

    bool identical = true;
    for (size_t i = 0; i < N; ++i) {
        if (output[i] != input[i]) {
            identical = false;
            break;
        }
    }
    REQUIRE(identical);
}

// T008: audible coloring at default params
TEST_CASE("BodyResonance - audible coloring at default params",
          "[body_resonance][us1]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.5f, 1.0f);

    constexpr size_t N = 4096;
    std::array<float, N> input{};
    std::array<float, N> output{};
    TestHelpers::generateWhiteNoise(input.data(), N, 42);

    br.processBlock(input.data(), output.data(), N);

    bool differs = false;
    for (size_t i = 0; i < N; ++i) {
        if (std::abs(output[i] - input[i]) > 1e-7f) {
            differs = true;
            break;
        }
    }
    REQUIRE(differs);
}

// T009: no instability at any parameter combo (SC-004, FR-016)
TEST_CASE("BodyResonance - no instability at any parameter combo",
          "[body_resonance][us1]") {
    constexpr float sizes[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
    constexpr float materials[] = {0.0f, 0.5f, 1.0f};
    constexpr size_t N = 4096;

    for (float sz : sizes) {
        for (float mat : materials) {
            BodyResonance br;
            br.prepare(44100.0);
            br.setParams(sz, mat, 1.0f);

            std::array<float, N> input{};
            std::array<float, N> output{};
            TestHelpers::generateImpulse(input);

            br.processBlock(input.data(), output.data(), N);

            REQUIRE(allFinite(output.data(), N));
        }
    }
}

// T010: energy passive (SC-005, FR-016)
TEST_CASE("BodyResonance - energy passive",
          "[body_resonance][us1]") {
    constexpr float sizes[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
    constexpr float materials[] = {0.0f, 0.5f, 1.0f};
    constexpr size_t N = 4096;

    for (float sz : sizes) {
        for (float mat : materials) {
            BodyResonance br;
            br.prepare(44100.0);
            br.setParams(sz, mat, 1.0f);

            std::array<float, N> input{};
            std::array<float, N> output{};
            TestHelpers::generateSine(input.data(), N, 440.0f, 44100.0f);

            br.processBlock(input.data(), output.data(), N);

            const float inRms = computeRMS(input.data(), N);
            const float outRms = computeRMS(output.data(), N);

            INFO("size=" << sz << " material=" << mat);
            REQUIRE(outRms <= inRms + 1e-6f);
        }
    }
}

// T011: lifecycle
TEST_CASE("BodyResonance - lifecycle",
          "[body_resonance][us1]") {
    BodyResonance br;

    REQUIRE_FALSE(br.isPrepared());

    br.prepare(44100.0);
    REQUIRE(br.isPrepared());

    br.reset();
    REQUIRE(br.isPrepared());

    br.prepare(96000.0);
    REQUIRE(br.isPrepared());
}

// T011b: silence input produces silence output
TEST_CASE("BodyResonance - silence input produces silence output",
          "[body_resonance][us1]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.5f, 1.0f);

    constexpr size_t N = 8192;
    std::array<float, N> input{};
    std::array<float, N> output{};
    input.fill(0.0f);

    br.processBlock(input.data(), output.data(), N);

    // After initial transient (first 64 samples), output should be zero
    bool allZero = true;
    for (size_t i = 64; i < N; ++i) {
        if (output[i] != 0.0f) {
            allZero = false;
            break;
        }
    }
    REQUIRE(allZero);
}

// T011c: mix transition from zero is artifact-free (FR-017, SC-008)
TEST_CASE("BodyResonance - mix transition from zero is artifact-free",
          "[body_resonance][us1]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.5f, 0.0f);

    constexpr size_t blockSize = 512;
    std::array<float, blockSize * 2> input{};
    std::array<float, blockSize * 2> output{};
    TestHelpers::generateSine(input.data(), blockSize * 2, 440.0f, 44100.0f, 0.5f);

    // Process first block at mix=0
    br.processBlock(input.data(), output.data(), blockSize);

    // Switch to mix=1
    br.setParams(0.5f, 0.5f, 1.0f);
    br.processBlock(input.data() + blockSize, output.data() + blockSize, blockSize);

    // Check for clicks at the boundary region
    REQUIRE_FALSE(hasClick(output.data(), blockSize * 2));
}

// =============================================================================
// User Story 2 -- Body Size Control (P1)
// =============================================================================

// T012: size=0 produces modes above 250 Hz (SC-002, FR-006)
TEST_CASE("BodyResonance - size=0 produces modes above 250 Hz",
          "[body_resonance][us2]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.0f, 0.5f, 1.0f);

    constexpr size_t N = 8192;
    std::array<float, N> input{};
    std::array<float, N> output{};
    TestHelpers::generateImpulse(input);

    br.processBlock(input.data(), output.data(), N);

    // Compute energy in low band (below 200 Hz) vs total
    // Use simple band-energy estimation: sum squares in frequency bins
    // Bin width = sampleRate / N = 44100 / 8192 ~ 5.38 Hz
    // 200 Hz / 5.38 ~ bin 37
    // We'll use a simple DFT for the bins of interest
    constexpr size_t binAt200Hz = 37;

    float lowEnergy = 0.0f;
    float totalEnergy = 0.0f;
    for (size_t k = 1; k < N / 2; ++k) {
        // Compute magnitude of bin k via DFT
        float re = 0.0f;
        float im = 0.0f;
        const float omega = 2.0f * 3.14159265f * static_cast<float>(k) /
                            static_cast<float>(N);
        for (size_t n = 0; n < N; ++n) {
            re += output[n] * std::cos(omega * static_cast<float>(n));
            im -= output[n] * std::sin(omega * static_cast<float>(n));
        }
        const float mag2 = re * re + im * im;
        totalEnergy += mag2;
        if (k <= binAt200Hz) {
            lowEnergy += mag2;
        }
    }

    // Energy below 200 Hz should be less than 20% of total
    if (totalEnergy > 1e-10f) {
        REQUIRE(lowEnergy / totalEnergy < 0.20f);
    }
}

// T013: size=1 produces modes below 100 Hz (SC-002, FR-006)
TEST_CASE("BodyResonance - size=1 produces modes below 100 Hz",
          "[body_resonance][us2]") {
    // Verify that at size=1 (large/cello), the body resonance has more low
    // frequency content compared to size=0 (small/violin).
    constexpr size_t N = 8192;

    // Process through large body
    // Warm up with silence blocks so smoothers converge to target values,
    // then send the impulse.
    constexpr size_t warmupBlocks = 16;
    constexpr size_t warmupBlockSize = 512;

    BodyResonance brLarge;
    brLarge.prepare(44100.0);
    brLarge.setParams(1.0f, 0.5f, 1.0f);
    {
        std::array<float, warmupBlockSize> silence{};
        std::array<float, warmupBlockSize> discard{};
        for (size_t b = 0; b < warmupBlocks; ++b) {
            brLarge.processBlock(silence.data(), discard.data(), warmupBlockSize);
        }
    }
    std::array<float, N> input{};
    std::array<float, N> outLarge{};
    TestHelpers::generateImpulse(input);
    brLarge.processBlock(input.data(), outLarge.data(), N);

    // Process through small body
    BodyResonance brSmall;
    brSmall.prepare(44100.0);
    brSmall.setParams(0.0f, 0.5f, 1.0f);
    {
        std::array<float, warmupBlockSize> silence{};
        std::array<float, warmupBlockSize> discard{};
        for (size_t b = 0; b < warmupBlocks; ++b) {
            brSmall.processBlock(silence.data(), discard.data(), warmupBlockSize);
        }
    }
    std::array<float, N> outSmall{};
    TestHelpers::generateImpulse(input);
    brSmall.processBlock(input.data(), outSmall.data(), N);

    // Compute low band energy (below 150 Hz) for both
    constexpr size_t binAt150Hz = 28;
    float largeLowEnergy = 0.0f;
    float smallLowEnergy = 0.0f;
    for (size_t k = 1; k <= binAt150Hz; ++k) {
        float omega = 2.0f * 3.14159265f * static_cast<float>(k) /
                      static_cast<float>(N);
        float reLarge = 0.0f, imLarge = 0.0f;
        float reSmall = 0.0f, imSmall = 0.0f;
        for (size_t n = 0; n < N; ++n) {
            float c = std::cos(omega * static_cast<float>(n));
            float s = std::sin(omega * static_cast<float>(n));
            reLarge += outLarge[n] * c;
            imLarge -= outLarge[n] * s;
            reSmall += outSmall[n] * c;
            imSmall -= outSmall[n] * s;
        }
        largeLowEnergy += reLarge * reLarge + imLarge * imLarge;
        smallLowEnergy += reSmall * reSmall + imSmall * imSmall;
    }

    // Large body should have more low frequency energy than small body.
    INFO("largeLowEnergy=" << largeLowEnergy
                           << " smallLowEnergy=" << smallLowEnergy);
    REQUIRE(largeLowEnergy > 0.0f);

    // SC-002: Assert spectral energy concentration below 150 Hz is greater
    // than energy above 300 Hz for the large body (size=1.0).
    // Compare energy *density* (energy/Hz) since the high band spans many more
    // Hz than the low band. This verifies actual spectral concentration.
    constexpr size_t binAt300Hz = static_cast<size_t>(300.0f * N / 44100.0f);
    float largeHighEnergy = 0.0f;
    size_t lowBinCount = binAt150Hz;       // bins 1..binAt150Hz
    size_t highBinCount = N / 2 - binAt300Hz;  // bins binAt300Hz..N/2
    for (size_t k = binAt300Hz; k < N / 2; ++k) {
        float omega = 2.0f * 3.14159265f * static_cast<float>(k) /
                      static_cast<float>(N);
        float re = 0.0f, im = 0.0f;
        for (size_t n = 0; n < N; ++n) {
            re += outLarge[n] * std::cos(omega * static_cast<float>(n));
            im -= outLarge[n] * std::sin(omega * static_cast<float>(n));
        }
        largeHighEnergy += re * re + im * im;
    }

    float lowDensity = largeLowEnergy / static_cast<float>(lowBinCount);
    float highDensity = largeHighEnergy / static_cast<float>(highBinCount);
    INFO("lowDensity=" << lowDensity << " highDensity=" << highDensity
         << " (lowE=" << largeLowEnergy << " highE=" << largeHighEnergy << ")");
    REQUIRE(lowDensity > highDensity);

    // Compare spectral centroids: large body should have a lower centroid
    float largeCentroid = 0.0f;
    float largeTotalE = 0.0f;
    float smallCentroid = 0.0f;
    float smallTotalE = 0.0f;
    for (size_t k = 1; k < N / 2; ++k) {
        float omega = 2.0f * 3.14159265f * static_cast<float>(k) /
                      static_cast<float>(N);
        float rL = 0.0f, iL = 0.0f;
        float rS = 0.0f, iS = 0.0f;
        for (size_t n = 0; n < N; ++n) {
            float c = std::cos(omega * static_cast<float>(n));
            float s = std::sin(omega * static_cast<float>(n));
            rL += outLarge[n] * c;
            iL -= outLarge[n] * s;
            rS += outSmall[n] * c;
            iS -= outSmall[n] * s;
        }
        float magL2 = rL * rL + iL * iL;
        float magS2 = rS * rS + iS * iS;
        float freq = static_cast<float>(k) * 44100.0f / static_cast<float>(N);
        largeCentroid += freq * magL2;
        largeTotalE += magL2;
        smallCentroid += freq * magS2;
        smallTotalE += magS2;
    }
    largeCentroid /= (largeTotalE + 1e-12f);
    smallCentroid /= (smallTotalE + 1e-12f);

    INFO("largeCentroid=" << largeCentroid << " smallCentroid=" << smallCentroid);
    REQUIRE(largeCentroid < smallCentroid);
}

// T014: size parameter sweep has no zipper noise (SC-008, FR-017)
TEST_CASE("BodyResonance - size parameter sweep has no zipper noise",
          "[body_resonance][us2]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.0f, 0.5f, 1.0f);

    constexpr size_t blockSize = 512;
    std::array<float, blockSize * 2> input{};
    std::array<float, blockSize * 2> output{};
    // Use 100 Hz sine -- stays firmly in the LP band (below crossover) for
    // all size values, avoiding the LP/HP transition region near ~500 Hz
    // that can produce transients during crossover frequency sweeps.
    TestHelpers::generateSine(input.data(), blockSize * 2, 100.0f, 44100.0f, 0.3f);

    // Process first block at size=0
    br.processBlock(input.data(), output.data(), blockSize);

    // Switch to size=1
    br.setParams(1.0f, 0.5f, 1.0f);
    br.processBlock(input.data() + blockSize, output.data() + blockSize, blockSize);

    REQUIRE_FALSE(hasClick(output.data(), blockSize * 2));
}

// =============================================================================
// User Story 3 -- Material Character Control (P1)
// =============================================================================

// T015: wood has strong HF damping (SC-003, FR-012)
TEST_CASE("BodyResonance - wood has strong HF damping",
          "[body_resonance][us3]") {
    // SC-003: At material=0 (wood), HF T60 must be at least 3x shorter than
    // LF T60. We estimate T60 by measuring the time for bandpass-filtered
    // impulse response energy to decay by 60 dB.
    constexpr double sr = 44100.0;
    constexpr size_t N = 32768;  // ~743 ms, enough for decay measurement

    BodyResonance br;
    br.prepare(sr);
    br.setParams(0.5f, 0.0f, 1.0f);  // wood

    // Warm up to let smoothers converge
    {
        constexpr size_t warmupBlockSize = 512;
        std::array<float, warmupBlockSize> silence{};
        std::array<float, warmupBlockSize> discard{};
        for (size_t b = 0; b < 16; ++b) {
            br.processBlock(silence.data(), discard.data(), warmupBlockSize);
        }
    }

    std::array<float, N> input{};
    std::array<float, N> output{};
    TestHelpers::generateImpulse(input);
    br.processBlock(input.data(), output.data(), N);

    // Bandpass filter the impulse response around 200 Hz and 4 kHz using
    // biquad bandpass filters. Use Q=0.7 for a wide band to capture modal
    // energy near the target frequency.
    Biquad bp200;
    bp200.configure(FilterType::Bandpass, 200.0f, 0.7f, 0.0f, static_cast<float>(sr));
    Biquad bp4k;
    bp4k.configure(FilterType::Bandpass, 4000.0f, 0.7f, 0.0f, static_cast<float>(sr));

    std::array<float, N> band200{};
    std::array<float, N> band4k{};
    for (size_t i = 0; i < N; ++i) {
        band200[i] = bp200.process(output[i]);
        band4k[i] = bp4k.process(output[i]);
    }

    // Estimate T60 from each band's decay envelope.
    // Use a windowed RMS approach: find peak energy, then find the time
    // when energy drops 60 dB below peak.
    auto estimateT60 = [&](const float* band, size_t len) -> float {
        constexpr size_t windowSize = 256;
        // Find peak windowed energy
        float peakEnergy = 0.0f;
        for (size_t i = 0; i + windowSize <= len; i += windowSize / 2) {
            float energy = 0.0f;
            for (size_t j = 0; j < windowSize; ++j) {
                energy += band[i + j] * band[i + j];
            }
            peakEnergy = std::max(peakEnergy, energy);
        }

        if (peakEnergy < 1e-20f) return 0.0f;

        // Threshold at -60 dB below peak
        const float threshold = peakEnergy * 1e-6f;

        // Find last window that exceeds threshold
        size_t lastAbove = 0;
        for (size_t i = 0; i + windowSize <= len; i += windowSize / 2) {
            float energy = 0.0f;
            for (size_t j = 0; j < windowSize; ++j) {
                energy += band[i + j] * band[i + j];
            }
            if (energy > threshold) {
                lastAbove = i;
            }
        }

        return static_cast<float>(lastAbove) / static_cast<float>(sr);
    };

    float t60_200hz = estimateT60(band200.data(), N);
    float t60_4k = estimateT60(band4k.data(), N);

    INFO("t60_200hz=" << t60_200hz << " t60_4k=" << t60_4k);
    // SC-003: HF T60 at least 3x shorter than LF T60
    // Guard: LF must have measurable decay for the test to be meaningful
    REQUIRE(t60_200hz > 0.001f);
    REQUIRE(t60_4k < t60_200hz / 3.0f);
}

// T016: metal has similar HF and LF decay (SC-003, FR-012)
TEST_CASE("BodyResonance - metal has similar HF and LF decay",
          "[body_resonance][us3]") {
    // SC-003: At material=1 (metal), HF T60 must be at least half of LF T60.
    // Same T60 estimation approach as T015.
    constexpr double sr = 44100.0;
    constexpr size_t N = 32768;

    BodyResonance br;
    br.prepare(sr);
    br.setParams(0.5f, 1.0f, 1.0f);  // metal

    // Warm up to let smoothers converge
    {
        constexpr size_t warmupBlockSize = 512;
        std::array<float, warmupBlockSize> silence{};
        std::array<float, warmupBlockSize> discard{};
        for (size_t b = 0; b < 16; ++b) {
            br.processBlock(silence.data(), discard.data(), warmupBlockSize);
        }
    }

    std::array<float, N> input{};
    std::array<float, N> output{};
    TestHelpers::generateImpulse(input);
    br.processBlock(input.data(), output.data(), N);

    // Bandpass filter around 200 Hz and 4 kHz (wide Q=0.7 to capture
    // modal energy near the target frequency)
    Biquad bp200;
    bp200.configure(FilterType::Bandpass, 200.0f, 0.7f, 0.0f, static_cast<float>(sr));
    Biquad bp4k;
    bp4k.configure(FilterType::Bandpass, 4000.0f, 0.7f, 0.0f, static_cast<float>(sr));

    std::array<float, N> band200{};
    std::array<float, N> band4k{};
    for (size_t i = 0; i < N; ++i) {
        band200[i] = bp200.process(output[i]);
        band4k[i] = bp4k.process(output[i]);
    }

    // Estimate T60 using windowed RMS decay
    auto estimateT60 = [&](const float* band, size_t len) -> float {
        constexpr size_t windowSize = 256;
        float peakEnergy = 0.0f;
        for (size_t i = 0; i + windowSize <= len; i += windowSize / 2) {
            float energy = 0.0f;
            for (size_t j = 0; j < windowSize; ++j) {
                energy += band[i + j] * band[i + j];
            }
            peakEnergy = std::max(peakEnergy, energy);
        }

        if (peakEnergy < 1e-20f) return 0.0f;

        const float threshold = peakEnergy * 1e-6f;  // -60 dB

        size_t lastAbove = 0;
        for (size_t i = 0; i + windowSize <= len; i += windowSize / 2) {
            float energy = 0.0f;
            for (size_t j = 0; j < windowSize; ++j) {
                energy += band[i + j] * band[i + j];
            }
            if (energy > threshold) {
                lastAbove = i;
            }
        }

        return static_cast<float>(lastAbove) / static_cast<float>(sr);
    };

    float t60_200hz = estimateT60(band200.data(), N);
    float t60_4k = estimateT60(band4k.data(), N);

    INFO("t60_200hz=" << t60_200hz << " t60_4k=" << t60_4k);
    // SC-003: For metal, HF T60 must be at least half of LF T60
    REQUIRE(t60_200hz > 0.001f);
    REQUIRE(t60_4k >= t60_200hz / 2.0f);
}

// T017: material sweep is artifact-free (SC-008, FR-017)
TEST_CASE("BodyResonance - material sweep is artifact-free",
          "[body_resonance][us3]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.0f, 1.0f);

    constexpr size_t blockSize = 512;
    std::array<float, blockSize * 2> input{};
    std::array<float, blockSize * 2> output{};
    TestHelpers::generateSine(input.data(), blockSize * 2, 440.0f, 44100.0f, 0.3f);

    br.processBlock(input.data(), output.data(), blockSize);

    br.setParams(0.5f, 1.0f, 1.0f);
    br.processBlock(input.data() + blockSize, output.data() + blockSize, blockSize);

    REQUIRE_FALSE(hasClick(output.data(), blockSize * 2));
}

// T018: body is passive at all material values (FR-016)
TEST_CASE("BodyResonance - body is passive at all material values",
          "[body_resonance][us3]") {
    constexpr float materials[] = {0.0f, 0.5f, 1.0f};
    constexpr size_t N = 4096;

    for (float mat : materials) {
        BodyResonance br;
        br.prepare(44100.0);
        br.setParams(0.5f, mat, 1.0f);

        std::array<float, N> input{};
        std::array<float, N> output{};
        TestHelpers::generateWhiteNoise(input.data(), N, 42);

        br.processBlock(input.data(), output.data(), N);

        const float inRms = computeRMS(input.data(), N);
        const float outRms = computeRMS(output.data(), N);

        INFO("material=" << mat << " inRms=" << inRms << " outRms=" << outRms);
        REQUIRE(outRms <= inRms + 1e-6f);
    }
}

// =============================================================================
// User Story 4 -- Radiation HPF on Small Bodies (P2)
// =============================================================================

// T019: radiation HPF attenuates sub-bass on small body (SC-010, FR-015)
TEST_CASE("BodyResonance - radiation HPF attenuates sub-bass on small body",
          "[body_resonance][us4]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.0f, 0.5f, 1.0f);

    // Warm up to let smoothers converge
    {
        constexpr size_t wbs = 512;
        std::array<float, wbs> silence{};
        std::array<float, wbs> discard{};
        for (size_t b = 0; b < 16; ++b)
            br.processBlock(silence.data(), discard.data(), wbs);
    }

    constexpr size_t N = 8192;
    std::array<float, N> input{};
    std::array<float, N> output{};
    TestHelpers::generateSine(input.data(), N, 50.0f, 44100.0f);

    br.processBlock(input.data(), output.data(), N);

    const float inRms = computeRMS(input.data(), N);
    const float outRms = computeRMS(output.data(), N);

    // Output RMS should be less than 30% of input RMS (at least 10 dB attenuation)
    INFO("inRms=" << inRms << " outRms=" << outRms);
    REQUIRE(outRms < inRms * 0.30f);
}

// T020: radiation HPF cutoff scales with size (FR-015)
TEST_CASE("BodyResonance - radiation HPF cutoff scales with size",
          "[body_resonance][us4]") {
    // Test that the radiation HPF cutoff is higher for small bodies than
    // large bodies. We measure the attenuation ratio at a low frequency
    // (50 Hz) versus a reference frequency (500 Hz). The small body HPF
    // cutoff (~192 Hz) should attenuate 50 Hz relative to 500 Hz MORE
    // than the large body HPF cutoff (~42 Hz).
    constexpr size_t N = 8192;

    auto measureAttenuation = [](float size, float testFreq,
                                 float refFreq) -> float {
        // Process a sine at testFreq and refFreq, return the ratio.
        auto processRMS = [&](float freq) -> float {
            BodyResonance br;
            br.prepare(44100.0);
            br.setParams(size, 0.5f, 1.0f);
            // Warm up
            constexpr size_t wbs = 512;
            std::array<float, wbs> silence{};
            std::array<float, wbs> discard{};
            for (size_t i = 0; i < 16; ++i)
                br.processBlock(silence.data(), discard.data(), wbs);
            // Process
            std::array<float, 8192> inp{};
            std::array<float, 8192> out{};
            TestHelpers::generateSine(inp.data(), 8192, freq, 44100.0f);
            br.processBlock(inp.data(), out.data(), 8192);
            return computeRMS(out.data(), 8192);
        };

        const float rmsTest = processRMS(testFreq);
        const float rmsRef = processRMS(refFreq);
        // Return ratio of low-freq to ref-freq response (lower = more HPF)
        return (rmsRef > 1e-10f) ? (rmsTest / rmsRef) : 0.0f;
    };

    const float ratioSmall = measureAttenuation(0.0f, 50.0f, 500.0f);
    const float ratioLarge = measureAttenuation(1.0f, 50.0f, 500.0f);

    // Small body should attenuate 50 Hz more relative to 500 Hz
    // (lower ratio = more HPF attenuation at low frequency)
    INFO("ratioSmall=" << ratioSmall << " ratioLarge=" << ratioLarge);
    REQUIRE(ratioSmall < ratioLarge);
}

// =============================================================================
// User Story 5 -- No FDN Metallic Ringing in Wood Mode (P2)
// =============================================================================

// T021: no FDN ringing in wood mode below crossover (SC-009, FR-011, FR-013)
TEST_CASE("BodyResonance - no FDN ringing in wood mode below crossover",
          "[body_resonance][us5]") {
    // In wood mode, the FDN decays quickly (T60_DC=0.15s). After ~300ms
    // (wood cap), the FDN should be completely dead. We verify that the
    // tail after 300ms has negligible energy, proving no FDN ringing persists.
    // This approach is more robust than spectral peak detection, which can
    // be confused by short-lived modal resonance peaks.
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.0f, 1.0f);

    // Process beyond the wood RT60 cap (300 ms = 13230 samples)
    constexpr size_t N = 16384;
    std::array<float, N> input{};
    std::array<float, N> output{};
    TestHelpers::generateImpulse(input);

    br.processBlock(input.data(), output.data(), N);

    // Find peak in early response
    float peak = 0.0f;
    for (size_t i = 0; i < 2048; ++i) {
        peak = std::max(peak, std::abs(output[i]));
    }

    // Measure RMS of tail after 300 ms (sample 13230)
    constexpr size_t tailStart = 13230;
    float tailRms = 0.0f;
    size_t tailCount = 0;
    for (size_t i = tailStart; i < N; ++i) {
        tailRms += output[i] * output[i];
        ++tailCount;
    }
    tailRms = std::sqrt(tailRms / static_cast<float>(tailCount));

    // Tail should be below -50 dB of peak (well below audibility)
    INFO("peak=" << peak << " tailRms=" << tailRms);
    if (peak > 1e-8f) {
        REQUIRE(tailRms < peak * 0.003f);  // ~-50 dB
    }
}

// =============================================================================
// Sample Rate Scaling (FR-022)
// =============================================================================

// T022: sample rate scaling
TEST_CASE("BodyResonance - sample rate scaling",
          "[body_resonance]") {
    constexpr double sampleRates[] = {44100.0, 48000.0, 96000.0, 192000.0};
    constexpr size_t N = 2048;

    for (double sr : sampleRates) {
        BodyResonance br;
        br.prepare(sr);

        REQUIRE(br.isPrepared());

        br.setParams(0.5f, 0.5f, 1.0f);

        std::array<float, N> input{};
        std::array<float, N> output{};
        TestHelpers::generateImpulse(input);

        br.processBlock(input.data(), output.data(), N);

        INFO("sampleRate=" << sr);
        REQUIRE(allFinite(output.data(), N));
    }
}

// =============================================================================
// FDN RT60 Cap (SC-001, FR-013)
// =============================================================================

// T023: FDN RT60 cap wood
TEST_CASE("BodyResonance - FDN RT60 cap wood",
          "[body_resonance]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.0f, 1.0f);

    // 300 ms at 44100 Hz = 13230 samples
    constexpr size_t N = 13274;
    std::array<float, N> input{};
    std::array<float, N> output{};
    TestHelpers::generateImpulse(input);

    br.processBlock(input.data(), output.data(), N);

    // Find peak value
    float peak = 0.0f;
    for (size_t i = 0; i < N; ++i) {
        peak = std::max(peak, std::abs(output[i]));
    }

    // Tail after 300 ms should be below -60 dB relative to peak
    constexpr size_t tailStart = static_cast<size_t>(44100 * 0.3);
    float tailRms = 0.0f;
    size_t tailCount = 0;
    for (size_t i = tailStart; i < N; ++i) {
        tailRms += output[i] * output[i];
        ++tailCount;
    }
    tailRms = std::sqrt(tailRms / static_cast<float>(tailCount));

    // -60 dB = 0.001 of peak
    INFO("peak=" << peak << " tailRms=" << tailRms);
    if (peak > 1e-8f) {
        REQUIRE(tailRms < peak * 0.001f);
    }
}

// T024: FDN RT60 cap metal
TEST_CASE("BodyResonance - FDN RT60 cap metal",
          "[body_resonance]") {
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 1.0f, 1.0f);

    // 2 seconds at 44100 Hz = 88200 samples
    constexpr size_t N = 88242;
    std::array<float, N> input{};
    std::array<float, N> output{};
    TestHelpers::generateImpulse(input);

    br.processBlock(input.data(), output.data(), N);

    // Find peak value
    float peak = 0.0f;
    for (size_t i = 0; i < N; ++i) {
        peak = std::max(peak, std::abs(output[i]));
    }

    // Tail after 2 s should be below -60 dB relative to peak
    constexpr size_t tailStart = static_cast<size_t>(44100 * 2.0);
    float tailRms = 0.0f;
    size_t tailCount = 0;
    for (size_t i = tailStart; i < N; ++i) {
        tailRms += output[i] * output[i];
        ++tailCount;
    }
    tailRms = std::sqrt(tailRms / static_cast<float>(tailCount));

    INFO("peak=" << peak << " tailRms=" << tailRms);
    if (peak > 1e-8f) {
        REQUIRE(tailRms < peak * 0.001f);
    }
}

// =============================================================================
// SC-006: Performance Benchmark (T077b)
// =============================================================================

TEST_CASE("BodyResonance - performance benchmark", "[body_resonance][.perf]") {
    // Measure CPU cost of processBlock() over 1,000,000 samples.
    // Budget: 0.5% single-core at 44.1 kHz = 22.676 us/sample.
    BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.5f, 1.0f);

    constexpr size_t kTotalSamples = 1'000'000;
    constexpr size_t kBlockSize = 512;
    constexpr size_t kNumBlocks = kTotalSamples / kBlockSize;

    // Generate input signal (440 Hz sine)
    std::array<float, kBlockSize> input{};
    std::array<float, kBlockSize> output{};
    for (size_t i = 0; i < kBlockSize; ++i) {
        input[i] = std::sin(2.0f * 3.14159265f * 440.0f *
                            static_cast<float>(i) / 44100.0f);
    }

    // Warm up
    for (size_t i = 0; i < 10; ++i) {
        br.processBlock(input.data(), output.data(), kBlockSize);
    }

    // Timed run
    auto start = std::chrono::high_resolution_clock::now();
    for (size_t i = 0; i < kNumBlocks; ++i) {
        br.processBlock(input.data(), output.data(), kBlockSize);
    }
    auto end = std::chrono::high_resolution_clock::now();

    double totalUs = std::chrono::duration<double, std::micro>(end - start).count();
    double usPerSample = totalUs / static_cast<double>(kTotalSamples);

    // 0.5% CPU at 44.1 kHz = 1e6 / 44100 * 0.005 = 22.676 us/sample
    constexpr double kBudgetUsPerSample = 22.676;

    CAPTURE(usPerSample);
    CAPTURE(kBudgetUsPerSample);
    INFO("BodyResonance: " << usPerSample << " microseconds/sample (budget: "
         << kBudgetUsPerSample << " us/sample)");
    REQUIRE(usPerSample < kBudgetUsPerSample);
}

// =============================================================================
// Block-rate audit T5.72 (shared-design 2.13, "Recursive per-sample state is
// double"): the per-block pole-radius smoother reaches its target. In float the
// step (1 - c) * (target - R) dropped under half an ulp of R ~ 1 before R arrived,
// leaving R up to 5.7 % of (1 - R) short at 192 kHz (0.55 % at 44.1 kHz): the
// mode's decay rate, read as level at the -60 dB point of its decay, 3.4 dB off.
// Bar: 60 dB * |R - target| / (1 - target) < 0.05 dB for every mode.
// =============================================================================
TEST_CASE("BodyResonance_ModeRadiusReachesTargetAt192k",
          "[body_resonance][sample_rate]") {
    for (const double fs : {44100.0, 192000.0}) {
        BodyResonance br;
        br.prepare(fs);
        br.setParams(0.5f, 0.5f, 1.0f);
        std::array<float, 64> in{};
        std::array<float, 64> out{};
        in[0] = 1.0f;
        const auto blocks = [&](double seconds) {
            const auto n = static_cast<int>(seconds * fs / 64.0);
            for (int b = 0; b < n; ++b) {
                br.processBlock(in.data(), out.data(), in.size());
                in[0] = 0.0f;
            }
        };
        blocks(0.1);
        br.setParams(0.9f, 0.2f, 1.0f);
        blocks(3.0);

        double worstDb = 0.0;
        for (size_t i = 0; i < kBodyModeCount; ++i) {
            const double target = br.modeTargetRadiusForTest(i);
            const double r = br.modeRadiusForTest(i);
            worstDb = std::max(worstDb, 60.0 * std::abs(r - target) / (1.0 - target));
        }
        CAPTURE(fs, worstDb);
        REQUIRE(worstDb < 0.05);
    }
}

// =============================================================================
// Block-rate audit T6.17 (BR-059, design 2.19 and 2.20): process() advances the
// size and material smoothers and re-interpolates the modes on a ControlClock
// tick, so Body Size and Body Material reach the resonator through the
// per-sample path Innexus uses; process() and processBlock() agree and the
// output does not depend on how the input is cut into calls.
// =============================================================================

namespace {

constexpr double kT617Fs = 44100.0;

/// Energy of x after two cascaded 2nd-order low-passes at 150 Hz (24 dB/oct).
double energyBelow150Hz(const std::vector<float>& x, double fs) {
    Biquad lp1;
    Biquad lp2;
    lp1.configure(FilterType::Lowpass, 150.0f, kButterworthQ, 0.0f, static_cast<float>(fs));
    lp2.configure(FilterType::Lowpass, 150.0f, kButterworthQ, 0.0f, static_cast<float>(fs));
    double e = 0.0;
    for (float v : x) {
        const double y = lp2.process(lp1.process(v));
        e += y * y;
    }
    return e;
}

/// Renders `input` through a fresh body prepared at fs with setParams(size, material, 1), sample by sample.
std::vector<float> renderPerSample(const std::vector<float>& input, double fs, float size, float material) {
    BodyResonance br;
    br.prepare(fs);
    br.setParams(size, material, 1.0f);
    std::vector<float> out(input.size());
    for (size_t i = 0; i < input.size(); ++i) out[i] = br.process(input[i]);
    return out;
}

/// The time from the peak windowed energy of a band to its last window above -60 dB (T015's estimate).
float bandT60(const std::vector<float>& x, float centreHz, double fs) {
    Biquad bp;
    bp.configure(FilterType::Bandpass, centreHz, 0.7f, 0.0f, static_cast<float>(fs));
    std::vector<float> band(x.size());
    for (size_t i = 0; i < x.size(); ++i) band[i] = bp.process(x[i]);
    constexpr size_t kWindow = 256;
    float peakEnergy = 0.0f;
    for (size_t i = 0; i + kWindow <= band.size(); i += kWindow / 2) {
        float e = 0.0f;
        for (size_t j = 0; j < kWindow; ++j) e += band[i + j] * band[i + j];
        peakEnergy = std::max(peakEnergy, e);
    }
    if (peakEnergy < 1e-20f) return 0.0f;
    size_t lastAbove = 0;
    for (size_t i = 0; i + kWindow <= band.size(); i += kWindow / 2) {
        float e = 0.0f;
        for (size_t j = 0; j < kWindow; ++j) e += band[i + j] * band[i + j];
        if (e > peakEnergy * 1e-6f) lastAbove = i;
    }
    return static_cast<float>(lastAbove) / static_cast<float>(fs);
}

std::vector<float> t617Noise(size_t n, uint32_t seed) {
    std::vector<float> x(n);
    TestHelpers::generateWhiteNoise(x.data(), n, seed);
    return x;
}

}  // namespace

TEST_CASE("BodyResonance - process() follows size and material", "[body_resonance][processors]") {
    const auto noise = t617Noise(static_cast<size_t>(kT617Fs), 1234);

    SECTION("size 0 and size 1 differ below 150 Hz") {
        const double small = energyBelow150Hz(renderPerSample(noise, kT617Fs, 0.0f, 0.5f), kT617Fs);
        const double large = energyBelow150Hz(renderPerSample(noise, kT617Fs, 1.0f, 0.5f), kT617Fs);
        const double diffDb = 10.0 * std::log10((large + 1e-30) / (small + 1e-30));
        CAPTURE(small, large, diffDb);
        REQUIRE(std::abs(diffDb) > 6.0);
    }

    SECTION("material 0 and material 1 differ in the high band's decay") {
        std::vector<float> impulse(static_cast<size_t>(kT617Fs), 0.0f);
        impulse[0] = 1.0f;
        const float woodT60 = bandT60(renderPerSample(impulse, kT617Fs, 0.5f, 0.0f), 4000.0f, kT617Fs);
        const float metalT60 = bandT60(renderPerSample(impulse, kT617Fs, 0.5f, 1.0f), 4000.0f, kT617Fs);
        CAPTURE(woodT60, metalT60);
        REQUIRE(metalT60 > 2.0f * woodT60);
    }
}

TEST_CASE("BodyResonance - process and processBlock agree", "[body_resonance][processors]") {
    constexpr size_t kN = 88200;
    constexpr size_t kStep = 20000;  // absolute sample of the size / material step (inside a 512 call)
    const auto input = t617Noise(kN, 77);

    BodyResonance perSample;
    perSample.prepare(kT617Fs);
    perSample.setParams(0.5f, 0.5f, 1.0f);
    std::vector<float> a(kN);
    for (size_t i = 0; i < kN; ++i) {
        if (i == kStep) perSample.setParams(0.1f, 0.9f, 1.0f);
        a[i] = perSample.process(input[i]);
    }

    BodyResonance block;
    block.prepare(kT617Fs);
    block.setParams(0.5f, 0.5f, 1.0f);
    std::vector<float> b(kN);
    size_t pos = 0;
    while (pos < kN) {
        if (pos == kStep) block.setParams(0.1f, 0.9f, 1.0f);
        size_t end = std::min(kN, pos + 512);
        if (pos < kStep && kStep < end) end = kStep;
        block.processBlock(input.data() + pos, b.data() + pos, end - pos);
        pos = end;
    }

    float worst = 0.0f;
    size_t worstAt = 0;
    for (size_t i = 0; i < kN; ++i) {
        const float d = std::abs(a[i] - b[i]);
        if (d > worst) {
            worst = d;
            worstAt = i;
        }
    }
    CAPTURE(worst, worstAt);
    REQUIRE(worst <= 1e-6f);
}

TEST_CASE("BodyResonance - partition invariant", "[body_resonance][processors]") {
    const auto input = t617Noise(60000, 4242);
    auto factory = [] {
        BodyResonance br;
        br.prepare(kT617Fs);
        br.setParams(0.5f, 0.5f, 1.0f);
        return br;
    };
    auto render = [](BodyResonance& br, std::span<const float> in, std::span<float> out, size_t offset, size_t n) {
        constexpr size_t kFirst = 9001;
        constexpr size_t kSecond = 30011;
        size_t pos = offset;
        const size_t end = offset + n;
        while (pos < end) {
            if (pos == kFirst) br.setParams(0.2f, 0.8f, 1.0f);
            if (pos == kSecond) br.setParams(0.9f, 0.1f, 1.0f);
            size_t next = end;
            if (pos < kFirst && kFirst < next) next = kFirst;
            if (pos < kSecond && kSecond < next) next = kSecond;
            br.processBlock(in.data() + pos, out.data() + pos, next - pos);
            pos = next;
        }
    };
    Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input));
}

TEST_CASE("BodyResonance - size glide time is the same in ms at every rate", "[body_resonance][processors]") {
    // The lowest mode's frequency (its pole angle times fs / 2 pi, read through the test accessor) is read every
    // sample while the size steps from 0 to 1 after the first setParams snapped it to 0. Its 10-90 % glide time,
    // interpolated between the control ticks at which it moves, must be the same in milliseconds at every rate.
    const auto glideMs = [](double fs) -> double {
        BodyResonance br;
        br.prepare(fs);
        br.setParams(0.0f, 0.5f, 1.0f);
        const auto lead = static_cast<size_t>(0.01 * fs);
        for (size_t i = 0; i < lead; ++i) static_cast<void>(br.process(0.0f));
        const auto freqHz = [&] { return br.modeThetaForTest(0) * fs / (2.0 * 3.14159265358979323846); };
        const double r0 = freqHz();
        br.setParams(1.0f, 0.5f, 1.0f);
        const auto n = static_cast<size_t>(0.5 * fs);
        std::vector<double> t;
        std::vector<double> r;
        t.push_back(0.0);
        r.push_back(r0);
        for (size_t i = 0; i < n; ++i) {
            static_cast<void>(br.process(0.0f));
            const double ri = freqHz();
            if (ri != r.back()) {
                t.push_back(static_cast<double>(i + 1) / fs);
                r.push_back(ri);
            }
        }
        const double r1 = r.back();  // 0.5 s is about 15 time constants: the glide has settled
        if (std::abs(r1 - r0) < 1.0) return -1.0;
        const auto crossing = [&](double fraction) -> double {
            for (size_t k = 1; k < r.size(); ++k) {
                const double p0 = (r[k - 1] - r0) / (r1 - r0);
                const double p1 = (r[k] - r0) / (r1 - r0);
                if (p0 < fraction && p1 >= fraction)
                    return t[k - 1] + (fraction - p0) / (p1 - p0) * (t[k] - t[k - 1]);
            }
            return -1.0;
        };
        const double t10 = crossing(0.1);
        const double t90 = crossing(0.9);
        if (t10 < 0.0 || t90 < 0.0) return -1.0;
        return 1000.0 * (t90 - t10);
    };

    const double ref = glideMs(44100.0);
    CAPTURE(ref);
    REQUIRE(ref > 0.0);
    for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        const double ms = glideMs(fs);
        CAPTURE(fs, ms);
        REQUIRE(ms > 0.0);
        REQUIRE(std::abs(ms - ref) <= 0.02 * ref);
    }
}

TEST_CASE("BodyResonance - reset equals fresh", "[body_resonance][processors]") {
    const auto input = t617Noise(20000, 99);
    auto factory = [] {
        BodyResonance br;
        br.prepare(kT617Fs);
        return br;
    };
    auto useThenReset = [](BodyResonance& br) {
        br.setParams(0.9f, 0.1f, 1.0f);
        const auto scratch = t617Noise(5000, 5);
        std::vector<float> out(scratch.size());
        br.processBlock(scratch.data(), out.data(), scratch.size());
        br.reset();
    };
    auto render = [](BodyResonance& br, std::span<const float> in, std::span<float> out, size_t offset, size_t n) {
        if (offset == 0) br.setParams(0.3f, 0.7f, 1.0f);
        br.processBlock(in.data() + offset, out.data() + offset, n);
    };
    Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, render, std::span<const float>(input));
}

}} // namespace KRATE_UNITY_ID
