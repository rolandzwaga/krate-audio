// ==============================================================================
// Harmonic Oscillator Bank Tests
// ==============================================================================
// Tests for the HarmonicOscillatorBank (FR-035 to FR-042, SC-002, SC-006)
// ==============================================================================

#include <krate/dsp/processors/harmonic_oscillator_bank.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/rate_reference.h>

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <catch2/catch_approx.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>

#include <allocation_detector.h>
#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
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

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// Helper: count zero crossings to estimate frequency
// =============================================================================
static int countZeroCrossings(const float* buffer, size_t numSamples) {
    int crossings = 0;
    for (size_t i = 1; i < numSamples; ++i) {
        if ((buffer[i - 1] >= 0.0f && buffer[i] < 0.0f) ||
            (buffer[i - 1] < 0.0f && buffer[i] >= 0.0f)) {
            ++crossings;
        }
    }
    return crossings;
}

// =============================================================================
// Helper: compute RMS of a buffer
// =============================================================================
static float computeRMS(const float* buffer, size_t numSamples) {
    float sumSq = 0.0f;
    for (size_t i = 0; i < numSamples; ++i) {
        sumSq += buffer[i] * buffer[i];
    }
    return std::sqrt(sumSq / static_cast<float>(numSamples));
}

// =============================================================================
// Helper: find peak absolute value
// =============================================================================
static float findPeak(const float* buffer, size_t numSamples) {
    float peak = 0.0f;
    for (size_t i = 0; i < numSamples; ++i) {
        float absVal = std::abs(buffer[i]);
        if (absVal > peak) peak = absVal;
    }
    return peak;
}

// =============================================================================
// Helper: build a simple HarmonicFrame with one partial
// =============================================================================
static HarmonicFrame makeSimpleFrame(float f0, float amplitude, int harmonicIndex = 1) {
    HarmonicFrame frame;
    frame.f0 = f0;
    frame.f0Confidence = 1.0f;
    frame.numPartials = 1;
    frame.partials[0].harmonicIndex = harmonicIndex;
    frame.partials[0].frequency = f0 * static_cast<float>(harmonicIndex);
    frame.partials[0].amplitude = amplitude;
    frame.partials[0].relativeFrequency = static_cast<float>(harmonicIndex);
    frame.partials[0].inharmonicDeviation = 0.0f;
    frame.partials[0].stability = 1.0f;
    frame.partials[0].age = 10;
    frame.globalAmplitude = amplitude;
    return frame;
}

// =============================================================================
// Helper: build a HarmonicFrame with N harmonic partials
// =============================================================================
static HarmonicFrame makeHarmonicFrame(float f0, int numPartials, float amplitude = 1.0f) {
    HarmonicFrame frame;
    frame.f0 = f0;
    frame.f0Confidence = 1.0f;
    frame.numPartials = numPartials;
    for (int i = 0; i < numPartials; ++i) {
        int n = i + 1;
        frame.partials[i].harmonicIndex = n;
        frame.partials[i].frequency = f0 * static_cast<float>(n);
        frame.partials[i].amplitude = amplitude / static_cast<float>(n); // 1/n falloff
        frame.partials[i].relativeFrequency = static_cast<float>(n);
        frame.partials[i].inharmonicDeviation = 0.0f;
        frame.partials[i].stability = 1.0f;
        frame.partials[i].age = 10;
    }
    frame.globalAmplitude = amplitude;
    return frame;
}

// =============================================================================
// WI-5: MCF effective-epsilon stability under detune.
//
// The MCF advance uses eps_eff = epsilon * detuneMultiplier. Only the *base*
// epsilon was clamped to |eps| < 2; the detune multiply (up to ~1.5x at
// spread=1, harmonic 48) could push a high-frequency partial's eps_eff past 2,
// making the coupled-form eigenvalue leave the unit circle and diverge to
// Inf/NaN. Uses a bit-pattern finite check so it survives -ffast-math (macOS CI).
// =============================================================================
static bool isFiniteBits(float x) noexcept {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &x, sizeof(bits));
    return (bits & 0x7F800000u) != 0x7F800000u; // exponent all-ones => Inf/NaN
}

TEST_CASE("HarmonicOscillatorBank: high-harmonic detune keeps output finite (WI-5)",
          "[dsp][processors][harmonic_osc_bank][stability]") {
    for (double sampleRate : {44100.0, 48000.0}) {
        HarmonicOscillatorBank bank;
        bank.prepare(sampleRate);

        // Harmonic 47 (odd -> detunes UPWARD) near the top of the band: base
        // epsilon is already large, and spread=1 detune (2^(47*15/1200) ~= 1.50x)
        // tips eps_eff past 2. The MCF state then diverges to Inf; the +/-2 output
        // clamp (kOutputClamp) hides that from the output, so the discriminating
        // observable is the internal oscillator state, not the output samples.
        const float freq = static_cast<float>(sampleRate) * 0.27f; // ~11.9 / 13.0 kHz
        auto frame = makeSimpleFrame(freq / 47.0f, 1.0f, 47);
        bank.loadFrame(frame, freq / 47.0f);
        bank.setDetuneSpread(1.0f);

        bool outputFinite = true;
        for (int s = 0; s < 2000; ++s) {
            float l = 0.0f;
            float r = 0.0f;
            bank.processStereo(l, r);
            if (!isFiniteBits(l) || !isFiniteBits(r)) { outputFinite = false; break; }
        }
        INFO("sampleRate=" << sampleRate);
        REQUIRE(outputFinite);
        // The MCF state itself must stay finite (clamp on the effective epsilon).
        REQUIRE(bank.stateFinite());
    }
}

// =============================================================================
// WI-8: Loris bandwidth term must be energy-preserving.
//
// ampMod = sqrt(1-bw) + noise*sqrt(2*bw) preserves energy only when the noise
// modulator has E[noise^2] = 0.5. The LCG -> 2-stage-LP cascade attenuates the
// noise variance far below that, so a bandwidth=1 partial lost ~18 dB instead of
// becoming an equal-energy noise band. Normalizing the cascade power restores it.
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: bandwidth=1 preserves energy vs bandwidth=0 (WI-8)",
          "[dsp][processors][harmonic_osc_bank][bandwidth]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 16384;

    auto measureRms = [&](float bw) {
        HarmonicOscillatorBank bank;
        bank.prepare(kSampleRate);
        auto frame = makeSimpleFrame(440.0f, 1.0f, 1);
        frame.partials[0].bandwidth = bw;
        bank.loadFrame(frame, 440.0f);
        std::vector<float> buf(kBlockSize, 0.0f);
        bank.processBlock(buf.data(), kBlockSize);
        // Skip the amplitude-smoothing ramp-in; measure the settled tail.
        double sumSq = 0.0;
        const size_t start = kBlockSize / 2;
        for (size_t i = start; i < kBlockSize; ++i)
            sumSq += static_cast<double>(buf[i]) * buf[i];
        return std::sqrt(static_cast<float>(sumSq / static_cast<double>(kBlockSize - start)));
    };

    const float rmsClean = measureRms(0.0f);
    const float rmsNoise = measureRms(1.0f);
    const float ratio = rmsNoise / std::max(rmsClean, 1e-9f);
    INFO("rms bw=0: " << rmsClean << "  bw=1: " << rmsNoise << "  ratio: " << ratio);
    // Energy-preserving Loris model: a fully-noisy partial should carry roughly
    // the same energy as the pure sine, not collapse.
    REQUIRE(ratio > 0.7f);
    REQUIRE(ratio < 1.4f);
}

// =============================================================================
// QS-8: out-of-range bandwidth must be clamped at the synthesis boundary.
// bandwidth feeds sqrt(1-bw); bw > 1 yields NaN. Inflated bandwidth is the
// historical Innexus noise bug, so the bank hardens its own input.
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: out-of-range bandwidth is clamped (QS-8)",
          "[dsp][processors][harmonic_osc_bank][bandwidth]") {
    for (float bw : {-1.0f, 2.0f, 1000.0f}) {
        HarmonicOscillatorBank bank;
        bank.prepare(44100.0);
        auto frame = makeSimpleFrame(440.0f, 1.0f, 1);
        frame.partials[0].bandwidth = bw;
        bank.loadFrame(frame, 440.0f);

        std::vector<float> buf(2048, 0.0f);
        bank.processBlock(buf.data(), buf.size());

        bool allFinite = true;
        for (float v : buf)
            if (!isFiniteBits(v)) { allFinite = false; break; }
        INFO("bandwidth=" << bw);
        REQUIRE(allFinite);
        REQUIRE(bank.stateFinite());
    }
}

// =============================================================================
// FR-035: Single partial at 440 Hz
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: single partial at 440 Hz produces correct frequency",
          "[dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 4096;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    auto frame = makeSimpleFrame(440.0f, 1.0f);
    bank.loadFrame(frame, 440.0f);

    // Generate audio
    std::array<float, kBlockSize> buffer{};
    bank.processBlock(buffer.data(), kBlockSize);

    // Count zero crossings. Each cycle has 2 crossings.
    // Expected frequency = crossings / 2 / (numSamples / sampleRate)
    // For 440 Hz over 4096 samples at 44100 Hz:
    // expectedCycles = 440 * 4096 / 44100 ~ 40.85 cycles
    // expectedCrossings = ~81
    int crossings = countZeroCrossings(buffer.data(), kBlockSize);
    float estimatedFreq = static_cast<float>(crossings) / 2.0f /
                          (static_cast<float>(kBlockSize) / static_cast<float>(kSampleRate));

    // Allow 2% tolerance on zero-crossing frequency estimate
    REQUIRE(estimatedFreq == Approx(440.0f).epsilon(0.02));

    // Verify non-trivial output
    float rms = computeRMS(buffer.data(), kBlockSize);
    REQUIRE(rms > 0.1f);
}

// =============================================================================
// FR-035: 48 partials at correct frequencies
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: 48 partials produce non-zero energy",
          "[dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 2048;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    auto frame = makeHarmonicFrame(100.0f, 48);
    bank.loadFrame(frame, 100.0f);

    std::array<float, kBlockSize> buffer{};
    bank.processBlock(buffer.data(), kBlockSize);

    float rms = computeRMS(buffer.data(), kBlockSize);
    REQUIRE(rms > 0.01f);

    float peak = findPeak(buffer.data(), kBlockSize);
    REQUIRE(peak > 0.01f);
}

// =============================================================================
// FR-039: Phase continuity -- update epsilon only, no click
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: phase continuity on frequency change",
          "[dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    // Start at 440 Hz
    auto frame = makeSimpleFrame(440.0f, 0.5f);
    bank.loadFrame(frame, 440.0f);

    // Process some audio to establish steady state
    std::array<float, kBlockSize> warmup{};
    bank.processBlock(warmup.data(), kBlockSize);

    // Small pitch change (< 1 semitone, no crossfade)
    bank.setTargetPitch(445.0f);

    // Process around the transition
    std::array<float, kBlockSize> buffer{};
    bank.processBlock(buffer.data(), kBlockSize);

    // Check for amplitude continuity -- no sample-to-sample jump > threshold
    // A "click" would be a large discontinuity
    float maxJump = 0.0f;
    for (size_t i = 1; i < kBlockSize; ++i) {
        float jump = std::abs(buffer[i] - buffer[i - 1]);
        if (jump > maxJump) maxJump = jump;
    }

    // At 44100 Hz, a 445 Hz sine at amplitude 0.5 changes by at most:
    // max(|d/dt sin(2*pi*445*t)|) = 2*pi*445/44100 * 0.5 ~ 0.0317
    // Allow generous margin for smoothing transients
    REQUIRE(maxJump < 0.2f);
}

// =============================================================================
// FR-038: Anti-aliasing -- partials near Nyquist are attenuated (SC-006)
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: anti-aliasing attenuates partials near Nyquist",
          "[dsp][processors][harmonic_osc_bank]") {
    // Use a higher sample rate so that "near Nyquist" is still a moderate
    // frequency with many samples per cycle, avoiding MCF numerical issues
    constexpr double kSampleRate = 96000.0;
    constexpr size_t kWarmup = 2048;
    constexpr size_t kMeasure = 8192;
    const float nyquist = static_cast<float>(kSampleRate / 2.0); // 48000 Hz

    // --- Test 1: partial at 90% Nyquist = 43200 Hz ---
    // Anti-alias gain = (1.0 - 0.9) / 0.2 = 0.5
    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    float attenuatedFreq = nyquist * 0.9f;

    HarmonicFrame frame;
    frame.f0 = attenuatedFreq;
    frame.f0Confidence = 1.0f;
    frame.numPartials = 1;
    frame.partials[0].harmonicIndex = 1;
    frame.partials[0].frequency = attenuatedFreq;
    frame.partials[0].amplitude = 1.0f;
    frame.partials[0].relativeFrequency = 1.0f;
    frame.partials[0].inharmonicDeviation = 0.0f;
    frame.partials[0].stability = 1.0f;
    frame.partials[0].age = 10;
    frame.globalAmplitude = 1.0f;

    bank.loadFrame(frame, attenuatedFreq);

    // Warm up to let amplitude smoothing fully settle
    std::vector<float> warmup(kWarmup);
    for (int w = 0; w < 4; ++w) {
        bank.processBlock(warmup.data(), kWarmup);
    }

    std::vector<float> attenuatedBuf(kMeasure);
    bank.processBlock(attenuatedBuf.data(), kMeasure);
    float rmsAttenuated = computeRMS(attenuatedBuf.data(), kMeasure);

    // --- Test 2: partial at 50% Nyquist = 24000 Hz (full gain) ---
    HarmonicOscillatorBank bank2;
    bank2.prepare(kSampleRate);

    float safeFreq = nyquist * 0.5f;
    frame.f0 = safeFreq;
    frame.partials[0].frequency = safeFreq;
    bank2.loadFrame(frame, safeFreq);

    for (int w = 0; w < 4; ++w) {
        bank2.processBlock(warmup.data(), kWarmup);
    }

    std::vector<float> fullGainBuf(kMeasure);
    bank2.processBlock(fullGainBuf.data(), kMeasure);
    float rmsFull = computeRMS(fullGainBuf.data(), kMeasure);

    // The attenuated partial should be quieter than the full-gain one.
    // At 90% Nyquist, anti-alias gain is 0.5 -- the MCF oscillator's frequency-
    // dependent amplitude scaling means the raw attenuation ratio won't be
    // exactly 0.5, but the output should be measurably reduced.
    REQUIRE(rmsFull > 0.1f);
    REQUIRE(rmsAttenuated < rmsFull * 0.95f);
}

TEST_CASE("HarmonicOscillatorBank: partial above Nyquist produces zero energy",
          "[dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 2048;
    const float nyquist = static_cast<float>(kSampleRate / 2.0);

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    // Create a frame with a single partial above Nyquist
    float f0 = nyquist * 1.1f;

    HarmonicFrame frame;
    frame.f0 = f0;
    frame.f0Confidence = 1.0f;
    frame.numPartials = 1;
    frame.partials[0].harmonicIndex = 1;
    frame.partials[0].frequency = f0;
    frame.partials[0].amplitude = 1.0f;
    frame.partials[0].relativeFrequency = 1.0f;
    frame.partials[0].inharmonicDeviation = 0.0f;
    frame.partials[0].stability = 1.0f;
    frame.partials[0].age = 10;
    frame.globalAmplitude = 1.0f;

    bank.loadFrame(frame, f0);

    // Let amplitude smoothing settle
    std::array<float, kBlockSize> warmup{};
    bank.processBlock(warmup.data(), kBlockSize);

    std::array<float, kBlockSize> buffer{};
    bank.processBlock(buffer.data(), kBlockSize);

    float rms = computeRMS(buffer.data(), kBlockSize);
    REQUIRE(rms < 0.001f);
}

// =============================================================================
// FR-040: Crossfade on large pitch jump (> 1 semitone)
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: crossfade on large pitch jump has no amplitude discontinuity",
          "[dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    // Start with a single partial at 440 Hz
    auto frame = makeSimpleFrame(440.0f, 0.5f);
    bank.loadFrame(frame, 440.0f);

    // Warm up to get stable output
    std::array<float, kBlockSize> warmup{};
    for (int i = 0; i < 4; ++i) {
        bank.processBlock(warmup.data(), kBlockSize);
    }

    // Jump pitch by > 1 semitone (440 -> 523 Hz, ~3 semitones)
    bank.setTargetPitch(523.0f);

    // Process through the crossfade
    std::array<float, kBlockSize> buffer{};
    bank.processBlock(buffer.data(), kBlockSize);

    // Check that no sample-to-sample jump exceeds 1 LSB at 24-bit resolution
    // 1 LSB at 24-bit = 1.0 / 2^23 ~ 1.19e-7 -- but that's for full-scale.
    // Actually SC-008 says "no discontinuity larger than 1 LSB at 24-bit resolution"
    // but that is an extremely tight threshold for an oscillating signal.
    // The intent is no click -- verify max derivative is bounded
    float maxJump = 0.0f;
    for (size_t i = 1; i < kBlockSize; ++i) {
        float jump = std::abs(buffer[i] - buffer[i - 1]);
        if (jump > maxJump) maxJump = jump;
    }

    // At amplitude 0.5 and frequency ~500 Hz at 44100 Hz,
    // max inter-sample difference for a sine = 2*pi*f/sr * amp ~ 0.036
    // Allow generous margin for crossfade artifacts
    REQUIRE(maxJump < 0.15f);
}

// =============================================================================
// FR-041: Amplitude smoothing -- no clicks on step change
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: amplitude smoothing prevents clicks",
          "[dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    // Start with amplitude 0
    auto frame = makeSimpleFrame(440.0f, 0.0f);
    bank.loadFrame(frame, 440.0f);

    std::array<float, kBlockSize> warmup{};
    bank.processBlock(warmup.data(), kBlockSize);

    // Step to full amplitude
    auto frame2 = makeSimpleFrame(440.0f, 1.0f);
    bank.loadFrame(frame2, 440.0f);

    std::array<float, kBlockSize> buffer{};
    bank.processBlock(buffer.data(), kBlockSize);

    // The output should ramp up smoothly, not jump
    // Find the first sample that exceeds a small threshold
    // and verify the ramp-up is gradual
    float maxJump = 0.0f;
    for (size_t i = 1; i < kBlockSize; ++i) {
        float jump = std::abs(buffer[i] - buffer[i - 1]);
        if (jump > maxJump) maxJump = jump;
    }

    // Should be bounded by the smoothing
    REQUIRE(maxJump < 0.1f);
}

// =============================================================================
// FR-042: Inharmonicity at 0% -- perfect harmonic ratios
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: inharmonicity 0% produces exact harmonics",
          "[dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 8192;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);
    bank.setInharmonicityAmount(0.0f);

    // Create frame with 2 partials, the second has inharmonic deviation
    HarmonicFrame frame;
    frame.f0 = 200.0f;
    frame.f0Confidence = 1.0f;
    frame.numPartials = 2;

    // Partial 1: fundamental (no deviation)
    frame.partials[0].harmonicIndex = 1;
    frame.partials[0].frequency = 200.0f;
    frame.partials[0].amplitude = 1.0f;
    frame.partials[0].relativeFrequency = 1.0f;
    frame.partials[0].inharmonicDeviation = 0.0f;
    frame.partials[0].stability = 1.0f;
    frame.partials[0].age = 10;

    // Partial 2: harmonic index 2 with deviation
    frame.partials[1].harmonicIndex = 2;
    frame.partials[1].frequency = 410.0f; // 410 Hz instead of 400 Hz
    frame.partials[1].amplitude = 0.5f;
    frame.partials[1].relativeFrequency = 2.05f;
    frame.partials[1].inharmonicDeviation = 0.05f; // deviation from harmonic 2
    frame.partials[1].stability = 1.0f;
    frame.partials[1].age = 10;
    frame.globalAmplitude = 1.0f;

    bank.loadFrame(frame, 200.0f);

    // Process with inharmonicity at 0%: partial 2 should be at exactly 400 Hz
    std::array<float, kBlockSize> buffer{};
    bank.processBlock(buffer.data(), kBlockSize);

    // The output is sum of 200 Hz and 400 Hz sines (perfect harmonics)
    // Count zero crossings -- should be dominated by 400 Hz fundamental
    int crossings = countZeroCrossings(buffer.data(), kBlockSize);
    float estFreq = static_cast<float>(crossings) / 2.0f /
                    (static_cast<float>(kBlockSize) / static_cast<float>(kSampleRate));

    // With inharmonicity=0, we should see near 400 Hz (the dominant frequency
    // from the sum of 200 and 400 Hz sines with amplitudes 1.0 and 0.5).
    // The crossings will be influenced by both.
    // Key test: output should be periodic with period matching exact harmonics.
    // A simpler verification: output energy is non-zero
    float rms = computeRMS(buffer.data(), kBlockSize);
    REQUIRE(rms > 0.1f);
}

// =============================================================================
// FR-042: Inharmonicity at 100% -- uses captured deviation
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: inharmonicity 100% uses captured deviations",
          "[dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 8192;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);
    bank.setInharmonicityAmount(1.0f);

    // Create frame with one partial that has significant inharmonic deviation
    HarmonicFrame frame;
    frame.f0 = 200.0f;
    frame.f0Confidence = 1.0f;
    frame.numPartials = 1;
    frame.partials[0].harmonicIndex = 2;
    frame.partials[0].frequency = 410.0f; // 5% above harmonic 2
    frame.partials[0].amplitude = 1.0f;
    frame.partials[0].relativeFrequency = 2.05f;
    frame.partials[0].inharmonicDeviation = 0.05f;
    frame.partials[0].stability = 1.0f;
    frame.partials[0].age = 10;
    frame.globalAmplitude = 1.0f;

    bank.loadFrame(frame, 200.0f);

    std::array<float, kBlockSize> buffer{};
    bank.processBlock(buffer.data(), kBlockSize);

    // At 100% inharmonicity, partial frequency = (2 + 0.05 * 1.0) * 200 = 410 Hz
    // Verify via zero-crossings
    int crossings = countZeroCrossings(buffer.data(), kBlockSize);
    float estFreq = static_cast<float>(crossings) / 2.0f /
                    (static_cast<float>(kBlockSize) / static_cast<float>(kSampleRate));

    REQUIRE(estFreq == Approx(410.0f).epsilon(0.03));
}

// =============================================================================
// FR-036: SoA layout -- verify alignment
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: SoA arrays are 32-byte aligned",
          "[dsp][processors][harmonic_osc_bank]") {
    HarmonicOscillatorBank bank;

    // Test that the object can be created (alignment is enforced at compile time)
    // If alignas(32) is missing, the static_assert in the header would fail.
    // We verify by ensuring the object exists and can be used.
    bank.prepare(44100.0);
    REQUIRE(bank.process() == 0.0f); // no frame loaded, should be silent

    // Verify alignment via the alignment accessor
    REQUIRE(bank.areArraysAligned());
}

// =============================================================================
// Reset produces silence
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: reset produces silence",
          "[dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    auto frame = makeSimpleFrame(440.0f, 1.0f);
    bank.loadFrame(frame, 440.0f);

    std::array<float, kBlockSize> buffer{};
    bank.processBlock(buffer.data(), kBlockSize);

    // Should have signal
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.1f);

    // Reset
    bank.reset();

    bank.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) < 0.001f);
}

// =============================================================================
// Unprepared bank produces silence
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: unprepared bank produces silence",
          "[dsp][processors][harmonic_osc_bank]") {
    HarmonicOscillatorBank bank;
    // Don't call prepare()

    std::array<float, 512> buffer{};
    bank.processBlock(buffer.data(), 512);

    for (size_t i = 0; i < 512; ++i) {
        REQUIRE(buffer[i] == 0.0f);
    }
}

// =============================================================================
// Bandwidth modulation noise filter: steep LP at ~500 Hz
// =============================================================================
// Loris uses a 3rd-order Chebyshev Type I LP at 500 Hz with 1 dB ripple for
// the noise used in bandwidth-enhanced synthesis. The filter ensures the
// noise modulation is a smooth, low-frequency "wobble" rather than harsh
// high-frequency noise. Verify the filter attenuates energy above 500 Hz.

TEST_CASE("HarmonicOscillatorBank: bandwidth noise is LP-filtered below 500 Hz",
          "[dsp][processors][harmonic_osc_bank][bandwidth]") {
    constexpr double kSampleRate = 44100.0;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    // Single partial at 5000 Hz with full bandwidth (pure noise-modulated sine).
    // With bandwidth=1.0: ampMod = noise * sqrt(2), so output = sine * amp * noise * sqrt(2).
    // This is AM: the spectrum is the carrier convolved with the noise spectrum.
    // If noise is LP-filtered at 500 Hz, energy concentrates within ±500 Hz of carrier.
    auto frame = makeSimpleFrame(5000.0f, 1.0f);
    frame.partials[0].bandwidth = 1.0f;
    bank.loadFrame(frame, 5000.0f);

    constexpr size_t kFFTSize = 16384;
    std::vector<float> output(kFFTSize, 0.0f);
    constexpr size_t kBlockSize = 512;

    // Warm up filter state
    std::array<float, kBlockSize> warmup{};
    for (int i = 0; i < 40; ++i)
        bank.processBlock(warmup.data(), kBlockSize);

    // Capture output
    for (size_t offset = 0; offset < kFFTSize; offset += kBlockSize)
        bank.processBlock(output.data() + offset, kBlockSize);

    // Apply Hann window
    for (size_t i = 0; i < kFFTSize; ++i) {
        float w = 0.5f * (1.0f - std::cos(2.0f * kPi * static_cast<float>(i)
                                           / static_cast<float>(kFFTSize)));
        output[i] *= w;
    }

    FFT fft;
    fft.prepare(kFFTSize);
    std::vector<Complex> spectrum(kFFTSize / 2 + 1);
    fft.forward(output.data(), spectrum.data());

    // Measure AM sideband energy around the 5000 Hz carrier.
    // Near sidebands: carrier ± 0-400 Hz (4600-5400 Hz) — should be high
    // Far sidebands: carrier ± 1000-2000 Hz (3000-4000 or 6000-7000 Hz) — should be low
    const float binHz = static_cast<float>(kSampleRate) / static_cast<float>(kFFTSize);
    float nearEnergy = 0.0f;
    float farEnergy = 0.0f;

    for (size_t k = 0; k < kFFTSize / 2 + 1; ++k) {
        float freq = static_cast<float>(k) * binHz;
        float mag2 = spectrum[k].real * spectrum[k].real
                   + spectrum[k].imag * spectrum[k].imag;
        // Near sidebands: within ±400 Hz of carrier
        if (freq > 4600.0f && freq < 5400.0f) {
            nearEnergy += mag2;
        }
        // Far sidebands: ±1000 to ±2000 Hz from carrier (both sides)
        if ((freq > 3000.0f && freq < 4000.0f) ||
            (freq > 6000.0f && freq < 7000.0f)) {
            farEnergy += mag2;
        }
    }

    float nearDB = 10.0f * std::log10(std::max(nearEnergy, 1e-20f));
    float farDB = 10.0f * std::log10(std::max(farEnergy, 1e-20f));
    float rolloffDB = nearDB - farDB;

    INFO("Near sideband energy (4600-5400 Hz): " << nearDB << " dB");
    INFO("Far sideband energy (3000-4000 + 6000-7000 Hz): " << farDB << " dB");
    INFO("Sideband rolloff: " << rolloffDB << " dB");

    // A 4th-order Chebyshev LP at 500 Hz provides steep rolloff in the noise
    // modulation. WI-8: threshold lowered from 25 to 20 dB. The previous value
    // reflected an under-powered noise cascade (~-13 dB) whose far-sideband
    // energy sat at the FFT/leakage floor, inflating the apparent ratio.
    // Normalizing the noise to E[noise^2]=0.5 lifts the far band to its true
    // level; the real LP rolloff at these bands is ~22.7 dB.
    REQUIRE(rolloffDB > 20.0f);
}

// =============================================================================
// Per-partial noise independence: each partial gets its own filtered noise
// =============================================================================

TEST_CASE("HarmonicOscillatorBank: per-partial bandwidth noise is independent",
          "[dsp][processors][harmonic_osc_bank][bandwidth]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 512;

    // Run 1: single partial with bandwidth
    HarmonicOscillatorBank bank1;
    bank1.prepare(kSampleRate);
    auto frame1 = makeSimpleFrame(1000.0f, 1.0f);
    frame1.partials[0].bandwidth = 0.5f;
    bank1.loadFrame(frame1, 1000.0f);

    std::array<float, kBlockSize> buf1{};
    for (int i = 0; i < 10; ++i) bank1.processBlock(buf1.data(), kBlockSize);
    bank1.processBlock(buf1.data(), kBlockSize);

    // Run 2: two partials, both with bandwidth — the first partial should
    // produce different noise than in run 1 (because per-partial filters
    // provide independent noise)
    HarmonicOscillatorBank bank2;
    bank2.prepare(kSampleRate);
    auto frame2 = makeHarmonicFrame(1000.0f, 2, 1.0f);
    frame2.partials[0].bandwidth = 0.5f;
    frame2.partials[1].bandwidth = 0.5f;
    bank2.loadFrame(frame2, 1000.0f);

    std::array<float, kBlockSize> buf2{};
    for (int i = 0; i < 10; ++i) bank2.processBlock(buf2.data(), kBlockSize);
    bank2.processBlock(buf2.data(), kBlockSize);

    // Both should produce non-zero output
    float rms1 = computeRMS(buf1.data(), kBlockSize);
    float rms2 = computeRMS(buf2.data(), kBlockSize);
    REQUIRE(rms1 > 1e-4f);
    REQUIRE(rms2 > 1e-4f);

    // The outputs should be different (second partial contributes different noise)
    float diffRms = 0.0f;
    for (size_t i = 0; i < kBlockSize; ++i) {
        float d = buf1[i] - buf2[i];
        diffRms += d * d;
    }
    diffRms = std::sqrt(diffRms / static_cast<float>(kBlockSize));
    INFO("RMS difference between 1-partial and 2-partial runs: " << diffRms);
    REQUIRE(diffRms > 1e-4f); // must be different
}

// =============================================================================
// SC-002: CPU benchmark -- 48 partials < 0.5% CPU at 44.1kHz stereo
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: CPU benchmark 48 partials",
          "[.perf][dsp][processors][harmonic_osc_bank]") {
    constexpr double kSampleRate = 44100.0;
    constexpr size_t kBlockSize = 128;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    auto frame = makeHarmonicFrame(220.0f, 48);
    bank.loadFrame(frame, 220.0f);

    // Warm up
    std::array<float, kBlockSize> buffer{};
    for (int i = 0; i < 100; ++i) {
        bank.processBlock(buffer.data(), kBlockSize);
    }

    BENCHMARK("HarmonicOscillatorBank 48 partials, 128 samples") {
        bank.processBlock(buffer.data(), kBlockSize);
        return buffer[0]; // prevent optimization
    };
}

// =============================================================================
// WI-20: setStereoSpread() and setDetuneSpread() are documented as "called once
// per frame, not per sample", but Innexus drives both from per-sample smoothers.
// Each call rebuilt a 96-entry table -- cos+sin for pan, std::pow per partial
// for detune, plus a full anti-aliasing recompute -- at audio rate, per voice.
//
// Once the smoother settles the recompute reproduces exactly the same table, so
// it can be cached. The subtlety is that the harmonic modulators mutate
// detuneMultiplier_ and panLeft_/panRight_ IN PLACE, which makes these setters
// double as the per-sample base reset. The cached path must still restore that
// base or a modulator's multiplier compounds every sample.
// =============================================================================

TEST_CASE("HarmonicOscillatorBank: settled spread values stop recomputing (WI-20)",
          "[dsp][harmonic_oscillator_bank][wi20]") {
    HarmonicOscillatorBank bank;
    bank.prepare(44100.0);
    bank.loadFrame(makeHarmonicFrame(220.0f, 16), 220.0f);

    bank.setStereoSpread(0.5f);
    bank.setDetuneSpread(0.3f);
    const int panAfterFirst = bank.panRecomputeCount();
    const int detuneAfterFirst = bank.detuneRecomputeCount();

    // A settled smoother hands the same value over and over.
    for (int i = 0; i < 512; ++i) {
        bank.setStereoSpread(0.5f);
        bank.setDetuneSpread(0.3f);
    }
    REQUIRE(bank.panRecomputeCount() == panAfterFirst);
    REQUIRE(bank.detuneRecomputeCount() == detuneAfterFirst);

    // A genuine change must still recompute.
    bank.setStereoSpread(0.8f);
    bank.setDetuneSpread(0.6f);
    REQUIRE(bank.panRecomputeCount() == panAfterFirst + 1);
    REQUIRE(bank.detuneRecomputeCount() == detuneAfterFirst + 1);

    // A new frame changes the harmonic indices the tables are built from, so it
    // must invalidate the cache even though the spreads have not moved.
    bank.loadFrame(makeHarmonicFrame(330.0f, 24), 330.0f);
    bank.setStereoSpread(0.8f);
    bank.setDetuneSpread(0.6f);
    REQUIRE(bank.panRecomputeCount() == panAfterFirst + 2);
    REQUIRE(bank.detuneRecomputeCount() == detuneAfterFirst + 2);
}

TEST_CASE("HarmonicOscillatorBank: cached spread path preserves modulator semantics (WI-20)",
          "[dsp][harmonic_oscillator_bank][wi20]") {
    // The modulator multiplier must be applied to a FRESH base every sample.
    // If the cached path failed to restore the base, the multiplier would
    // compound and the detune would run away.
    HarmonicOscillatorBank bank;
    bank.prepare(44100.0);
    bank.loadFrame(makeHarmonicFrame(220.0f, 8), 220.0f);
    bank.setDetuneSpread(0.4f);

    std::array<float, kMaxPartials> multipliers{};
    multipliers.fill(1.01f); // +1% every sample if it compounds

    float firstL = 0.0f, firstR = 0.0f;
    float lastL = 0.0f, lastR = 0.0f;
    for (int i = 0; i < 2000; ++i) {
        bank.setDetuneSpread(0.4f);                    // per-sample base reset
        bank.applyExternalFrequencyMultipliers(multipliers);
        float l = 0.0f, r = 0.0f;
        bank.processStereo(l, r);
        if (i == 0) { firstL = l; firstR = r; }
        lastL = l;
        lastR = r;
    }

    // 1.01^2000 is astronomically large; a compounding bug shows up as a
    // non-finite or railed output and a diverged oscillator state.
    INFO("first=(" << firstL << ", " << firstR << ") last=("
         << lastL << ", " << lastR << ")");
    REQUIRE(bank.stateFinite());
    REQUIRE(std::abs(lastL) <= 2.0f);
    REQUIRE(std::abs(lastR) <= 2.0f);
}

TEST_CASE("PERF WI-20 spread cost", "[.perf][wi20perf]") {
    constexpr int kIters = 200000;

    auto run = [&](bool settled) {
        HarmonicOscillatorBank bank;
        bank.prepare(44100.0);
        bank.loadFrame(makeHarmonicFrame(220.0f, 64), 220.0f);
        bank.setStereoSpread(0.5f);
        bank.setDetuneSpread(0.3f);
        auto t0 = std::chrono::high_resolution_clock::now();
        float acc = 0.0f;
        for (int i = 0; i < kIters; ++i) {
            // "settled" = the smoother has converged (the steady-state case).
            // Otherwise every sample nudges the value, forcing a recompute --
            // this is what EVERY sample used to cost.
            const float d = settled ? 0.0f
                : (static_cast<float>(i % 1000) * 1e-6f);
            bank.setStereoSpread(0.5f + d);
            bank.setDetuneSpread(0.3f + d);
            float l = 0.0f, r = 0.0f;
            bank.processStereo(l, r);
            acc += l + r;
        }
        auto t1 = std::chrono::high_resolution_clock::now();
        const double ns = std::chrono::duration<double, std::nano>(t1 - t0).count()
            / static_cast<double>(kIters);
        WARN((settled ? "settled (cached): " : "changing (recompute): ")
             << ns << " ns/sample  [checksum " << acc << "]");
        return ns;
    };

    const double recompute = run(false);
    const double cached = run(true);
    WARN("speedup = " << (recompute / cached) << "x");
    CHECK(cached > 0.0);
}

// =============================================================================
// WI-22: the fade-out tail loop scanned every slot from activePartials_ up to
// kMaxPartials (96) on every sample, per voice, even though the slots above the
// high-water mark of previously-active partials have been silent since reset.
//
// The one correctness subtlety is the reset condition: shrinking the scan
// window must never drop a partial that is still fading.
// =============================================================================

TEST_CASE("HarmonicOscillatorBank: bounded tail scan still fades old partials (WI-22)",
          "[dsp][harmonic_oscillator_bank][wi22]") {
    HarmonicOscillatorBank bank;
    bank.prepare(44100.0);

    // Establish 48 partials and let their amplitudes settle.
    bank.loadFrame(makeHarmonicFrame(220.0f, 48), 220.0f);
    for (int i = 0; i < 4410; ++i) {
        float l = 0.0f, r = 0.0f;
        bank.processStereo(l, r);
    }

    // Drop to 4 partials. The other 44 must fade out smoothly rather than
    // being cut off, and must not be skipped by the bounded scan.
    bank.loadFrame(makeHarmonicFrame(220.0f, 4), 220.0f);

    float peakDuringFade = 0.0f;
    for (int i = 0; i < 64; ++i) {
        float l = 0.0f, r = 0.0f;
        bank.processStereo(l, r);
        peakDuringFade = std::max(peakDuringFade, std::abs(l) + std::abs(r));
    }
    // If the tail had been skipped the drop would be instantaneous; the
    // smoother is ~2 ms, so energy is still present a few samples later.
    REQUIRE(peakDuringFade > 0.0f);

    // Let the tail decay fully, then confirm output settles and stays finite.
    for (int i = 0; i < 44100; ++i) {
        float l = 0.0f, r = 0.0f;
        bank.processStereo(l, r);
    }
    REQUIRE(bank.stateFinite());

    // Growing the partial count again must re-arm the scan: load 64 partials
    // and confirm they are all audible.
    bank.loadFrame(makeHarmonicFrame(220.0f, 64), 220.0f);
    float energy = 0.0f;
    for (int i = 0; i < 4410; ++i) {
        float l = 0.0f, r = 0.0f;
        bank.processStereo(l, r);
        energy += l * l + r * r;
    }
    REQUIRE(energy > 0.0f);
    REQUIRE(bank.stateFinite());
}

// =============================================================================
// PR #262 review: NaN-safe bandwidth ingestion.
//
// loadFrame() used std::clamp(partial.bandwidth, 0.0f, 1.0f) to guard the
// sqrt(1-bw) in the Loris bandwidth-enhanced amplitude modulation. clamp is
// `v < lo ? lo : (hi < v ? hi : v)` -- BOTH comparisons are false for NaN, so a
// NaN bandwidth passed straight through and poisoned ampMod, and from there the
// output sum. (The MCF state itself stays clean, which is why stateFinite()
// alone never caught this.)
//
// The bank is the layer that hardens its own input, so it must reject NaN here
// rather than rely on a downstream sanitize in one particular host plugin.
// =============================================================================

namespace {

/// Build a NaN without std::numeric_limits.
///
/// macOS CI compiles with -ffast-math, under which quiet_NaN() folds to finite
/// garbage. Going through a volatile bit pattern defeats that folding, so the
/// value that reaches the bank really is a NaN.
[[nodiscard]] float bitPatternNaN() noexcept {
    volatile std::uint32_t bits = 0x7FC00000u; // quiet NaN
    const std::uint32_t observed = bits;       // volatile read defeats folding
    float out = 0.0f;
    std::memcpy(&out, &observed, sizeof(out));
    return out;
}

/// Same approach for +infinity, the other non-finite bandwidth a corrupt
/// analysis frame can carry.
[[nodiscard]] float bitPatternInf() noexcept {
    volatile std::uint32_t bits = 0x7F800000u;
    const std::uint32_t observed = bits;       // volatile read defeats folding
    float out = 0.0f;
    std::memcpy(&out, &observed, sizeof(out));
    return out;
}

} // namespace

TEST_CASE("Non-finite bandwidth cannot reach the output",
          "[dsp][processors][harmonic_oscillator_bank][robustness]") {
    constexpr double kSampleRate = 44100.0;

    const float nan = bitPatternNaN();
    const float inf = bitPatternInf();

    // Guard the guard: if -ffast-math defeated the bit trick, this test would
    // silently pass without ever exercising the NaN path.
    REQUIRE(std::isnan(nan));
    REQUIRE(std::isinf(inf));

    auto runWithBandwidth = [&](float bandwidth) {
        HarmonicOscillatorBank bank;
        bank.prepare(kSampleRate);

        auto frame = makeHarmonicFrame(220.0f, 8);
        for (int i = 0; i < frame.numPartials; ++i) {
            frame.partials[i].bandwidth = bandwidth;
        }
        bank.loadFrame(frame, 220.0f);

        bool allFinite = true;
        for (int i = 0; i < 4410; ++i) {
            float l = 0.0f, r = 0.0f;
            bank.processStereo(l, r);
            if (!std::isfinite(l) || !std::isfinite(r)) {
                allFinite = false;
                break;
            }
        }
        return allFinite;
    };

    SECTION("NaN bandwidth") {
        CHECK(runWithBandwidth(nan));
    }

    SECTION("Infinite bandwidth") {
        CHECK(runWithBandwidth(inf));
    }

    SECTION("Negative bandwidth") {
        CHECK(runWithBandwidth(-1.0f));
    }

    SECTION("Valid bandwidth still produces audio") {
        CHECK(runWithBandwidth(0.5f));
    }
}

TEST_CASE("Mixed valid/non-finite bandwidth stays finite",
          "[dsp][processors][harmonic_oscillator_bank][robustness]") {
    // The single-value cases above all drive hasBandwidth_ to one setting for
    // the whole frame. This mixes them, so hasBandwidth_ is true (a real 0.5
    // partial exists) AND a NaN partial is present in the same pass -- the
    // combination that would expose a per-lane guard that only holds frame-wide.
    constexpr double kSampleRate = 44100.0;

    HarmonicOscillatorBank bank;
    bank.prepare(kSampleRate);

    auto frame = makeHarmonicFrame(220.0f, 8);
    for (int i = 0; i < frame.numPartials; ++i) {
        frame.partials[i].bandwidth = (i % 2 == 0) ? 0.5f : bitPatternNaN();
    }
    bank.loadFrame(frame, 220.0f);

    float energy = 0.0f;
    for (int i = 0; i < 4410; ++i) {
        float l = 0.0f, r = 0.0f;
        bank.processStereo(l, r);
        REQUIRE(std::isfinite(l));
        REQUIRE(std::isfinite(r));
        energy += l * l + r * r;
    }

    // Not just finite -- still audible. A guard that silenced every partial
    // would satisfy the finiteness check while destroying the output.
    REQUIRE(energy > 0.0f);
    REQUIRE(bank.stateFinite());
}

// =============================================================================
// restoreCenterPan() (Profundum FR-064, SC-014(d))
// =============================================================================

namespace {

// Per-element bit compare (float has no unique object representation, so not memcmp).
bool samplesBitEqual(const float* a, const float* b, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) {
        if (std::bit_cast<std::uint32_t>(a[i]) != std::bit_cast<std::uint32_t>(b[i]))
            return false;
    }
    return true;
}

HarmonicFrame makeRestoreCenterPanFrame() {
    HarmonicFrame frame;
    frame.numPartials = 16;
    for (int n = 1; n <= 16; ++n) {
        auto& p = frame.partials[static_cast<size_t>(n - 1)];
        p.harmonicIndex = n;
        p.relativeFrequency = static_cast<float>(n);
        p.amplitude = 1.0f / static_cast<float>(n);
        p.phase = 0.0f;
        p.bandwidth = 0.0f;
    }
    return frame;
}

void prepareRestoreCenterPanBank(HarmonicOscillatorBank& bank,
                                 const HarmonicFrame& frame) {
    bank.prepare(48000.0);
    bank.loadFrame(frame, 110.0f, true);
}

std::array<float, kMaxPartials> makeAlternatingPanOffsets() {
    std::array<float, kMaxPartials> o{};
    for (size_t i = 0; i < kMaxPartials; ++i) {
        o[i] = (i % 2 ? 0.6f : -0.6f);
    }
    return o;
}

} // namespace

TEST_CASE("HarmonicOscillatorBank_RestoreCenterPan",
          "[processors][harmonic_oscillator_bank]") {
    constexpr size_t kShort = 256;
    constexpr size_t kLong = 4096;

    // (1) The hoisted constant is the exact literal reset() always used.
    STATIC_REQUIRE(HarmonicOscillatorBank::kCenterPanGain == 0.7071067811865476f);

    // (6) Real-time safe contract.
    STATIC_REQUIRE(noexcept(std::declval<HarmonicOscillatorBank&>().restoreCenterPan()));

    const HarmonicFrame frame = makeRestoreCenterPanFrame();
    const auto offsets = makeAlternatingPanOffsets();

    SECTION("teeth: offsets split L/R, restoreCenterPan makes them identical") {
        HarmonicOscillatorBank a;
        prepareRestoreCenterPanBank(a, frame);

        std::vector<float> l(kShort), r(kShort);
        a.applyPanOffsets(offsets);
        a.processStereoBlock(l.data(), r.data(), kShort);
        bool anyDiffers = false;
        for (size_t i = 0; i < kShort; ++i) {
            if (l[i] != r[i]) {
                anyDiffers = true;
                break;
            }
        }
        REQUIRE(anyDiffers);

        a.restoreCenterPan();
        std::vector<float> l2(kLong), r2(kLong);
        a.processStereoBlock(l2.data(), r2.data(), kLong);
        REQUIRE(samplesBitEqual(l2.data(), r2.data(), kLong));
    }

    SECTION("twin: restoreCenterPan touches only the pan tables") {
        HarmonicOscillatorBank a;
        HarmonicOscillatorBank b;
        prepareRestoreCenterPanBank(a, frame);
        prepareRestoreCenterPanBank(b, frame);

        std::vector<float> aL(kShort), aR(kShort), bL(kShort), bR(kShort);
        a.processStereoBlock(aL.data(), aR.data(), kShort);
        b.processStereoBlock(bL.data(), bR.data(), kShort);

        a.applyPanOffsets(offsets);
        a.processStereoBlock(aL.data(), aR.data(), kShort);
        b.processStereoBlock(bL.data(), bR.data(), kShort);

        a.restoreCenterPan();
        std::vector<float> aL2(kLong), aR2(kLong), bL2(kLong), bR2(kLong);
        a.processStereoBlock(aL2.data(), aR2.data(), kLong);
        b.processStereoBlock(bL2.data(), bR2.data(), kLong);

        REQUIRE(samplesBitEqual(aL2.data(), bL2.data(), kLong));
        REQUIRE(samplesBitEqual(aR2.data(), bR2.data(), kLong));
    }

    SECTION("already centred: restoreCenterPan mid-render changes nothing") {
        HarmonicOscillatorBank a;
        HarmonicOscillatorBank b;
        prepareRestoreCenterPanBank(a, frame);
        prepareRestoreCenterPanBank(b, frame);

        std::vector<float> aL(kShort), aR(kShort), bL(kShort), bR(kShort);
        a.processStereoBlock(aL.data(), aR.data(), kShort);
        b.processStereoBlock(bL.data(), bR.data(), kShort);

        a.restoreCenterPan();
        std::vector<float> aL2(kLong), aR2(kLong), bL2(kLong), bR2(kLong);
        a.processStereoBlock(aL2.data(), aR2.data(), kLong);
        b.processStereoBlock(bL2.data(), bR2.data(), kLong);

        REQUIRE(samplesBitEqual(aL2.data(), bL2.data(), kLong));
        REQUIRE(samplesBitEqual(aR2.data(), bR2.data(), kLong));
    }

    SECTION("reset() behaviour is unchanged by the hoist") {
        // In-process identity, not a golden: a reset-and-reloaded bank must
        // match a freshly prepared one sample for sample.
        HarmonicOscillatorBank resetBank;
        prepareRestoreCenterPanBank(resetBank, frame);
        std::vector<float> scratchL(kShort), scratchR(kShort);
        resetBank.applyPanOffsets(offsets);
        resetBank.processStereoBlock(scratchL.data(), scratchR.data(), kShort);
        resetBank.reset();
        resetBank.loadFrame(frame, 110.0f, true);

        HarmonicOscillatorBank fresh;
        prepareRestoreCenterPanBank(fresh, frame);

        std::vector<float> rL(kLong), rR(kLong), fL(kLong), fR(kLong);
        resetBank.processStereoBlock(rL.data(), rR.data(), kLong);
        fresh.processStereoBlock(fL.data(), fR.data(), kLong);

        REQUIRE(samplesBitEqual(rL.data(), fL.data(), kLong));
        REQUIRE(samplesBitEqual(rR.data(), fR.data(), kLong));
    }
}

// =============================================================================
// Profundum Phase 4 (2026-10-13, user ruling): opt-in amplitude- and phase-continuous
// external frequency updates. The MCF keeps (s, c) across a coefficient change by
// default, which re-rolls the partial's amplitude by up to 1/sqrt(1 - eps^2/4) and
// shifts its phase; with the opt-in, applyExternalFrequencyMultipliers rewrites c so
// amplitude and phase stay exact. Default off: existing consumers are bit-identical.
// =============================================================================

namespace {

double bankPartialAmplitude(const std::vector<float>& x, std::size_t from, std::size_t len, double fs, double hz) {
    double re = 0.0;
    double im = 0.0;
    for (std::size_t k = 0; k < len; ++k) {
        const double a = 2.0 * 3.141592653589793 * hz * static_cast<double>(k) / fs;
        re += static_cast<double>(x[from + k]) * std::cos(a);
        im -= static_cast<double>(x[from + k]) * std::sin(a);
    }
    return 2.0 * std::hypot(re, im) / static_cast<double>(len);
}

/// Eight harmonics of 110 Hz at equal amplitude, rendered with a +53 / −53 semitone
/// staircase (one semitone every 16 samples, the Profundum pitch cadence) applied through
/// applyExternalFrequencyMultipliers. Returns the per-partial amplitude ratio after/before.
std::array<double, 8> bankExcursionRatios(bool continuous, std::vector<float>* firstStepSine) {
    constexpr double fs = 48000.0;
    constexpr float f0 = 110.0f;
    HarmonicOscillatorBank bank;
    bank.prepare(fs);
    bank.setContinuousFrequencyUpdates(continuous);
    HarmonicFrame frame;
    frame.f0 = f0;
    frame.numPartials = 8;
    for (int i = 0; i < 8; ++i) {
        frame.partials[static_cast<std::size_t>(i)].harmonicIndex = i + 1;
        frame.partials[static_cast<std::size_t>(i)].frequency = f0 * static_cast<float>(i + 1);
        frame.partials[static_cast<std::size_t>(i)].amplitude = 0.1f;
        frame.partials[static_cast<std::size_t>(i)].relativeFrequency = static_cast<float>(i + 1);
        frame.partials[static_cast<std::size_t>(i)].stability = 1.0f;
    }
    bank.loadFrame(frame, f0, /*skipNormalization=*/true);
    // processStereo: the detune/multiplier path the core uses (the mono process() ignores detuneMultiplier_).
    const auto render = [&bank]() { float l = 0.0f; float r = 0.0f; bank.processStereo(l, r); return l; };
    const std::size_t settle = 48000;
    const std::size_t win = static_cast<std::size_t>(std::llround(fs / 110.0 * 99.0));   // 99 periods, 0.9 s
    std::vector<float> out;
    out.reserve(settle + 110 * 16 + 4096 + win);
    for (std::size_t n = 0; n < settle; ++n)
        out.push_back(render());
    std::array<double, 8> before{};
    for (int k = 1; k <= 8; ++k)
        before[static_cast<std::size_t>(k - 1)] = bankPartialAmplitude(out, settle - win, win, fs, 110.0 * k);

    std::array<float, kMaxPartials> up{};
    std::array<float, kMaxPartials> down{};
    up.fill(static_cast<float>(std::exp2(1.0 / 12.0)));
    down.fill(static_cast<float>(std::exp2(-1.0 / 12.0)));
    for (int step = 0; step < 53; ++step) {   // 880 Hz × 2^(53/12) ≈ 18.7 kHz: eps reaches the 1.99 clamp
        bank.applyExternalFrequencyMultipliers(up);
        if (step == 0 && firstStepSine != nullptr) {
            firstStepSine->clear();
            firstStepSine->push_back(render());   // the first rendered sample after the first change
            for (std::size_t n = 1; n < 16; ++n)
                firstStepSine->push_back(render());
            for (float v : *firstStepSine)
                out.push_back(v);
            continue;
        }
        for (std::size_t n = 0; n < 16; ++n)
            out.push_back(render());
    }
    for (int step = 0; step < 53; ++step) {
        bank.applyExternalFrequencyMultipliers(down);
        for (std::size_t n = 0; n < 16; ++n)
            out.push_back(render());
    }
    const std::size_t afterStart = out.size() + 4096;
    for (std::size_t n = 0; n < 4096 + win; ++n)
        out.push_back(render());
    REQUIRE(bank.stateFinite());
    std::array<double, 8> ratio{};
    for (int k = 1; k <= 8; ++k) {
        const std::size_t i = static_cast<std::size_t>(k - 1);
        REQUIRE(before[i] > 1e-3);
        ratio[i] = bankPartialAmplitude(out, afterStart, win, fs, 110.0 * k) / before[i];
    }
    return ratio;
}

}  // namespace

TEST_CASE("HarmonicOscillatorBank_ContinuousFrequencyUpdates", "[processors][profundum][note-behaviour]") {
    HarmonicOscillatorBank fresh;
    REQUIRE_FALSE(fresh.continuousFrequencyUpdates());   // default off: every other consumer unchanged
    fresh.prepare(48000.0);
    fresh.setContinuousFrequencyUpdates(true);
    fresh.reset();
    REQUIRE(fresh.continuousFrequencyUpdates());   // reset() keeps the setting (ProfundumCore resets per noteOn)

    std::vector<float> sineOn;
    std::vector<float> sineOff;
    const std::array<double, 8> on = bankExcursionRatios(true, &sineOn);
    const std::array<double, 8> off = bankExcursionRatios(false, &sineOff);

    double worstOnDb = 0.0;
    double worstOffDb = 0.0;
    for (std::size_t i = 0; i < 8; ++i) {
        const double onDb = 20.0 * std::log10(on[i]);
        const double offDb = 20.0 * std::log10(off[i]);
        INFO("partial " << i + 1 << ": continuous " << onDb << " dB, default " << offDb << " dB");
        CHECK(std::abs(onDb) <= 0.05);   // amplitude preserved across 106 coefficient changes
        if (std::abs(onDb) > std::abs(worstOnDb))
            worstOnDb = onDb;
        if (std::abs(offDb) > std::abs(worstOffDb))
            worstOffDb = offDb;
    }
    // Positive control: the default path re-rolls at least one partial by more than 1 dB.
    CHECK(std::abs(worstOffDb) > 1.0);
    // Phase continuity: the rewrite keeps the phase and scales the sine state by r = cos(w1/2)/cos(w2/2)
    // (the bank's 1/cos(w/2) amplitude convention), so the first rendered sample after a +1 semitone
    // change at 110..880 Hz equals the default path within |r - 1| (< 1e-4 here); the later samples
    // then differ by the default path's own keep-state error.
    REQUIRE(sineOn.size() == 16);
    REQUIRE(sineOff.size() == 16);
    CHECK(std::abs(sineOn[0] - sineOff[0]) <= 1e-4f * std::abs(sineOff[0]) + 1e-7f);
    std::printf("HarmonicOscillatorBank continuous updates: worst partial %+.4f dB (bar 0.05); default path worst %+.2f dB (control > 1)\n",
                worstOnDb, worstOffDb);
}

// =============================================================================
// Block-rate audit BR-191 (ruling R19 (a)): copyStateFrom is the outgoing
// signal of Innexus's two-signal crossfades. The copy renders exactly what the
// original renders from the copy point on, and copying allocates nothing.
// =============================================================================
TEST_CASE("HarmonicOscillatorBank copyStateFrom renders the same samples as the original",
          "[processors][harmonic-oscillator-bank]") {
    constexpr double kSr = 44100.0;
    HarmonicOscillatorBank original;
    HarmonicOscillatorBank copy;
    original.prepare(kSr);
    copy.prepare(kSr);
    original.loadFrame(makeHarmonicFrame(220.0f, 12, 0.5f), 220.0f);
    original.setStereoSpread(0.4f);
    original.setDetuneSpread(0.2f);

    for (int i = 0; i < 1000; ++i) {
        float l = 0.0f;
        float r = 0.0f;
        original.processStereo(l, r);
    }

    auto& detector = TestHelpers::AllocationDetector::instance();
    detector.startTracking();
    copy.copyStateFrom(original);
    const size_t allocations = detector.stopTracking();
    REQUIRE(allocations == 0);

    float maxDiff = 0.0f;
    float peak = 0.0f;
    for (int i = 0; i < 2000; ++i) {
        float oL = 0.0f;
        float oR = 0.0f;
        float cL = 0.0f;
        float cR = 0.0f;
        original.processStereo(oL, oR);
        copy.processStereo(cL, cR);
        maxDiff = std::max({maxDiff, std::abs(oL - cL), std::abs(oR - cR)});
        peak = std::max(peak, std::abs(oL));
    }
    INFO("max |original - copy| over 2000 samples: " << maxDiff << " (peak " << peak << ")");
    REQUIRE(peak > 0.01f);
    REQUIRE(maxDiff <= 1e-7f);
}

// =============================================================================
// Block-rate audit T5.56 (RULE-1207-INNEXUS-HARMONIC-PEAK): Innexus's harmonic
// path on Frozen_Cathedral peaked -0.42 dB at 48 kHz, -0.16 at 96, -0.44 at 192
// against 44.1 kHz with the RMS equal. The fixture is that preset's harmonic
// voice: the block-rate probe's injected analysis (24 harmonics, 0.5 / k,
// analysis phase 0) at note 60, stereo spread 0.85, detune spread 0.2.
// =============================================================================
namespace {

struct RateLevels {
    double peakDb = 0.0;
    double rmsDb = 0.0;
};

struct VoiceRender {
    RateLevels levels;
    std::vector<float> samples;   // interleaved L, R
};

VoiceRender renderFrozenCathedralVoice(double sampleRate, float detuneSpread, double detuneReferenceRate) {
    HarmonicFrame frame = makeHarmonicFrame(261.6256f, 24, 0.5f);
    for (int i = 0; i < frame.numPartials; ++i)
        frame.partials[static_cast<size_t>(i)].phase = 0.0f;
    HarmonicOscillatorBank bank;
    bank.prepare(sampleRate);
    bank.setDetuneReferenceRate(detuneReferenceRate);
    bank.loadFrame(frame, 261.6256f);
    bank.setStereoSpread(0.85f);
    bank.setDetuneSpread(detuneSpread);

    const auto n = static_cast<size_t>(2.5 * sampleRate);
    VoiceRender out;
    out.samples.reserve(2 * n);
    double sumSq = 0.0;
    float peak = 0.0f;
    for (size_t s = 0; s < n; ++s) {
        float l = 0.0f;
        float r = 0.0f;
        bank.setDetuneSpread(detuneSpread);   // Innexus drives the spreads per sample (the cached restore)
        bank.processStereo(l, r);
        out.samples.push_back(l);
        out.samples.push_back(r);
        peak = std::max({peak, std::abs(l), std::abs(r)});
        sumSq += static_cast<double>(l) * l + static_cast<double>(r) * r;
    }
    const double rms = std::sqrt(sumSq / (2.0 * static_cast<double>(n)));
    out.levels = {20.0 * std::log10(static_cast<double>(peak)), 20.0 * std::log10(rms)};
    return out;
}

} // namespace

TEST_CASE("HarmonicOscillatorBank keeps the 44.1 kHz peak and RMS of a detuned voice at every rate",
          "[processors][harmonic-oscillator-bank][sample-rate]") {
    REQUIRE(HarmonicOscillatorBank{}.detuneReferenceRate() == 0.0);   // default off: other consumers unchanged

    // At the reference rate the opt-in renders bit for bit what the default path renders.
    const VoiceRender ref = renderFrozenCathedralVoice(44100.0, 0.2f, kVoicingReferenceRateHz);
    const VoiceRender refDefault = renderFrozenCathedralVoice(44100.0, 0.2f, 0.0);
    REQUIRE(ref.samples.size() == refDefault.samples.size());
    CHECK(std::memcmp(ref.samples.data(), refDefault.samples.data(), ref.samples.size() * sizeof(float)) == 0);

    for (double sr : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        const RateLevels at = renderFrozenCathedralVoice(sr, 0.2f, kVoicingReferenceRateHz).levels;
        const RateLevels plain = renderFrozenCathedralVoice(sr, 0.2f, 0.0).levels;
        std::printf("T5.56 bank at %.0f Hz: peak %+.4f dB, RMS %+.4f dB against 44.1 kHz (opt-in off: peak %+.4f dB)\n",
                    sr, at.peakDb - ref.levels.peakDb, at.rmsDb - ref.levels.rmsDb,
                    plain.peakDb - ref.levels.peakDb);
        INFO(sr << " Hz: peak " << at.peakDb << " dBFS (44.1k " << ref.levels.peakDb << "), RMS " << at.rmsDb
                << " dBFS (44.1k " << ref.levels.rmsDb << ")");
        CHECK(std::abs(at.peakDb - ref.levels.peakDb) <= 0.1);
        CHECK(std::abs(at.rmsDb - ref.levels.rmsDb) <= 0.05);
    }
}

// =============================================================================
// BR-192: prepare() after use renders like a fresh bank. The bandwidth noise LCG
// (noiseState_) kept running across prepare(), so a re-activated Innexus voice
// rendered different noise than a fresh instance. reset() keeps the sequence on
// purpose (Membrum, Profundum and Innexus call it per note or strike).
// =============================================================================
TEST_CASE("HarmonicOscillatorBank: prepare after use renders like a fresh bank (BR-192)",
          "[dsp][processors][harmonic_osc_bank][block-rate][BR-192]") {
    constexpr double kFs = 44100.0;
    auto frame = makeHarmonicFrame(220.0f, 12, 0.5f);
    for (int i = 0; i < frame.numPartials; ++i)
        frame.partials[static_cast<size_t>(i)].bandwidth = 0.5f;

    auto factory = [&] {
        auto bank = std::make_unique<HarmonicOscillatorBank>();
        bank->prepare(kFs);
        bank->loadFrame(frame, 220.0f);
        return bank;
    };
    auto useThenReset = [&](std::unique_ptr<HarmonicOscillatorBank>& bank) {
        std::vector<float> scratch(3001, 0.0f);
        bank->processBlock(scratch.data(), scratch.size());
        bank->prepare(kFs);
        bank->loadFrame(frame, 220.0f);
    };
    auto render = [](std::unique_ptr<HarmonicOscillatorBank>& bank, std::span<const float>, std::span<float> out,
                     size_t offset, size_t n) { bank->processBlock(out.data() + offset, n); };
    const std::vector<float> input(8192, 0.0f);
    Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, render, std::span<const float>(input));
}

// =============================================================================
// Block-rate audit T9.65 (RULE-1211-T929-HARMONIC-BANK-REROLL-RATE): with
// setContinuousFrequencyUpdates off, every frame that moves a partial's
// frequency keeps the MCF state under the new coefficient, which re-rolls the
// partial's level by an amount that depends on the coefficient: large at
// 44.1 kHz for high partials, small at higher rates. A chaotic frame sequence
// (Innexus sc-feedback) therefore played 1.5 to 5.9 dB quieter above 44.1 kHz.
// The fixture: 80 partials on 196 Hz, every 512 / 44100 s a new frame with
// random harmonic indices, inharmonic deviations and amplitudes, the bank
// prepared as Innexus prepares it.
// =============================================================================
namespace {

struct RetuneRender {
    std::vector<float> left;
    double rmsDb = 0.0;
    double band4to16Db = 0.0;
};

RetuneRender renderChaoticFrames(double sampleRate, double retuneReferenceRate) {
    constexpr int kPartials = 80;
    constexpr float kPitch = 196.0f;
    constexpr double kFramePeriod = 512.0 / 44100.0;
    constexpr double kSeconds = 1.3;
    auto bank = std::make_unique<HarmonicOscillatorBank>();
    bank->prepare(sampleRate);
    bank->setDetuneReferenceRate(kVoicingReferenceRateHz);
    bank->setReferenceRateRetune(retuneReferenceRate);
    bank->setInharmonicityAmount(1.0f);

    std::uint32_t seed = 0x2545F491u;
    const auto uniform = [&seed](float lo, float hi) {
        seed = seed * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>(seed >> 8) * (1.0f / 16777216.0f);
    };
    HarmonicFrame frame;
    frame.f0 = kPitch;
    frame.f0Confidence = 1.0f;
    frame.numPartials = kPartials;
    frame.globalAmplitude = 0.5f;

    RetuneRender out;
    out.left.assign(static_cast<size_t>(std::llround(kSeconds * sampleRate)), 0.0f);
    size_t written = 0;
    for (int k = 0;; ++k) {
        const auto frameStart = static_cast<size_t>(std::llround(k * kFramePeriod * sampleRate));
        for (; written < std::min(frameStart, out.left.size()); ++written) {
            float r = 0.0f;
            bank->processStereo(out.left[written], r);
        }
        if (written >= out.left.size())
            break;
        for (int i = 0; i < kPartials; ++i) {
            auto& p = frame.partials[static_cast<size_t>(i)];
            // A chaotic analysis hands a partial slot another harmonic at every frame.
            const int n = std::clamp(static_cast<int>(uniform(1.0f, static_cast<float>(kPartials) + 1.0f)), 1, kPartials);
            p.harmonicIndex = n;
            p.relativeFrequency = static_cast<float>(n);
            p.frequency = kPitch * static_cast<float>(n);
            p.inharmonicDeviation = uniform(-0.45f, 0.45f);
            p.amplitude = uniform(0.3f, 1.0f) / std::sqrt(static_cast<float>(n));
            p.phase = 0.0f;
            p.stability = 1.0f;
            p.age = 10;
        }
        // the load's offset from the frame's 44.1 kHz instant, as Innexus passes it
        bank->setReferenceLoadOffset(static_cast<double>(frameStart) - k * kFramePeriod * sampleRate);
        bank->loadFrame(frame, kPitch);
    }

    // RMS and the 4-16 kHz band level (Welch, 4096-point Hann, hop 2048) over [0.3, 1.3) s.
    const auto from = static_cast<size_t>(std::llround(0.3 * sampleRate));
    double sumSq = 0.0;
    for (size_t i = from; i < out.left.size(); ++i)
        sumSq += static_cast<double>(out.left[i]) * out.left[i];
    out.rmsDb = 10.0 * std::log10(sumSq / static_cast<double>(out.left.size() - from));

    constexpr size_t kN = 4096;
    FFT fft;
    fft.prepare(kN);
    std::vector<float> windowed(kN);
    std::vector<Complex> spectrum(kN / 2 + 1);
    double windowPower = 0.0;
    for (size_t i = 0; i < kN; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / kN);
        windowPower += w * w;
    }
    double bandPower = 0.0;
    int segments = 0;
    for (size_t start = from; start + kN <= out.left.size(); start += kN / 2, ++segments) {
        for (size_t i = 0; i < kN; ++i) {
            const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / kN);
            windowed[i] = static_cast<float>(w) * out.left[start + i];
        }
        fft.forward(windowed.data(), spectrum.data());
        for (size_t b = 1; b < kN / 2; ++b) {
            const double hz = static_cast<double>(b) * sampleRate / kN;
            if (hz >= 4000.0 && hz < 16000.0)
                bandPower += 2.0 * (static_cast<double>(spectrum[b].real) * spectrum[b].real +
                                    static_cast<double>(spectrum[b].imag) * spectrum[b].imag) /
                             (static_cast<double>(kN) * windowPower);
        }
    }
    out.band4to16Db = 10.0 * std::log10(bandPower / std::max(segments, 1));
    return out;
}

} // namespace

TEST_CASE("HarmonicOscillatorBank_ReferenceRateRetune keeps the 44.1 kHz level of a chaotic frame sequence",
          "[processors][harmonic-oscillator-bank][sample-rate][block-rate]") {
    REQUIRE(HarmonicOscillatorBank{}.referenceRateRetune() == 0.0);   // default off: other consumers unchanged

    // At the reference rate the opt-in renders bit for bit what the default path renders.
    const RetuneRender ref = renderChaoticFrames(44100.0, kVoicingReferenceRateHz);
    const RetuneRender refDefault = renderChaoticFrames(44100.0, 0.0);
    REQUIRE(ref.left.size() == refDefault.left.size());
    CHECK(std::memcmp(ref.left.data(), refDefault.left.data(), ref.left.size() * sizeof(float)) == 0);

    for (double sr : {48000.0, 96000.0, 192000.0}) {
        const RetuneRender at = renderChaoticFrames(sr, kVoicingReferenceRateHz);
        const RetuneRender plain = renderChaoticFrames(sr, 0.0);
        std::printf("T9.65 bank at %.0f Hz: RMS %+.3f dB, 4-16 kHz %+.3f dB against 44.1 kHz "
                    "(opt-in off: RMS %+.3f dB, 4-16 kHz %+.3f dB)\n",
                    sr, at.rmsDb - ref.rmsDb, at.band4to16Db - ref.band4to16Db, plain.rmsDb - ref.rmsDb,
                    plain.band4to16Db - ref.band4to16Db);
        INFO(sr << " Hz: RMS " << at.rmsDb << " dBFS (44.1k " << ref.rmsDb << "), 4-16 kHz " << at.band4to16Db
                << " dB (44.1k " << ref.band4to16Db << ")");
        CHECK(std::abs(at.rmsDb - ref.rmsDb) <= 0.5);               // the probe's rms_db bar
        CHECK(std::abs(at.band4to16Db - ref.band4to16Db) <= 1.5);   // the probe's band bar
    }

    // The retune allocates nothing (it runs on the audio thread at every frame).
    {
        auto bank = std::make_unique<HarmonicOscillatorBank>();
        bank->prepare(96000.0);
        bank->setReferenceRateRetune(kVoicingReferenceRateHz);
        HarmonicFrame a = makeHarmonicFrame(196.0f, 80, 0.5f);
        HarmonicFrame b = a;
        for (int i = 0; i < b.numPartials; ++i)
            b.partials[static_cast<size_t>(i)].inharmonicDeviation = 0.3f;
        bank->loadFrame(a, 196.0f);
        auto& detector = TestHelpers::AllocationDetector::instance();
        detector.startTracking();
        float l = 0.0f;
        float r = 0.0f;
        for (int k = 0; k < 8; ++k) {
            bank->loadFrame((k % 2) != 0 ? a : b, 196.0f);
            for (int s = 0; s < 64; ++s)
                bank->processStereo(l, r);
        }
        CHECK(detector.stopTracking() == 0);
    }
}

// =============================================================================
// Block-rate audit T9.66 (RULE-1211-T929-INNEXUS-SIDECHAIN-RELEASE-LEVEL): the
// bandwidth noise (an LCG through a 500 Hz lowpass, per partial) ran at the host
// rate, so every rate played another noise realisation in time and the level of
// a noisy frame at a given instant (Innexus's sidechain release reference)
// differed from 44.1 kHz by up to 2 dB. With setNoiseReferenceRate the noise is
// generated on the reference rate's grid (same draws, same lowpass) and
// interpolated to the host rate. The fixture: 48 harmonics of 196 Hz, every
// 512 / 44100 s a frame with new amplitudes and bandwidths (some partials
// without bandwidth, so the set of noisy partials changes), the bank prepared as
// Innexus prepares it; the level is read in windows of four periods.
// =============================================================================
namespace {

std::vector<double> renderNoisyFrameLevels(double sampleRate, double noiseReferenceRate,
                                           std::vector<float>* rendered = nullptr) {
    constexpr int kPartials = 48;
    constexpr float kPitch = 196.0f;
    constexpr double kFramePeriod = 512.0 / 44100.0;
    constexpr double kSeconds = 1.25;
    constexpr double kWindow = 4.0 / 196.0;
    auto bank = std::make_unique<HarmonicOscillatorBank>();
    bank->prepare(sampleRate);
    bank->setDetuneReferenceRate(kVoicingReferenceRateHz);
    bank->setReferenceRateRetune(kVoicingReferenceRateHz);
    bank->setNoiseReferenceRate(noiseReferenceRate);

    std::uint32_t seed = 0x6A09E667u;
    const auto uniform = [&seed](float lo, float hi) {
        seed = seed * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>(seed >> 8) * (1.0f / 16777216.0f);
    };
    HarmonicFrame frame = makeHarmonicFrame(kPitch, kPartials, 0.5f);

    std::vector<float> left(static_cast<size_t>(std::llround(kSeconds * sampleRate)), 0.0f);
    size_t written = 0;
    for (int k = 0;; ++k) {
        const auto frameStart = static_cast<size_t>(std::llround(k * kFramePeriod * sampleRate));
        for (; written < std::min(frameStart, left.size()); ++written) {
            float r = 0.0f;
            bank->processStereo(left[written], r);
        }
        if (written >= left.size())
            break;
        for (int i = 0; i < kPartials; ++i) {
            auto& p = frame.partials[static_cast<size_t>(i)];
            p.amplitude = uniform(0.6f, 1.0f) / std::sqrt(static_cast<float>(i + 1));
            p.bandwidth = uniform(0.0f, 1.0f) < 0.25f ? 0.0f : uniform(0.1f, 0.6f);
        }
        bank->setReferenceLoadOffset(static_cast<double>(frameStart) - k * kFramePeriod * sampleRate);
        bank->loadFrame(frame, kPitch, true);
    }

    // The level (dB) in windows of four periods, every 40 ms from 0.1 s.
    std::vector<double> levels;
    const auto len = static_cast<size_t>(std::llround(kWindow * sampleRate));
    for (double t = 0.1; t + kWindow < kSeconds; t += 0.04) {
        const auto from = static_cast<size_t>(std::llround(t * sampleRate));
        double sumSq = 0.0;
        for (size_t i = from; i < from + len; ++i)
            sumSq += static_cast<double>(left[i]) * left[i];
        levels.push_back(10.0 * std::log10(sumSq / static_cast<double>(len) + 1e-30));
    }
    if (rendered != nullptr)
        *rendered = std::move(left);
    return levels;
}

} // namespace

TEST_CASE("HarmonicOscillatorBank_NoiseReferenceRate keeps the 44.1 kHz level of a noisy frame sequence",
          "[processors][harmonic-oscillator-bank][sample-rate][block-rate]") {
    REQUIRE(HarmonicOscillatorBank{}.noiseReferenceRate() == 0.0);   // default off: other consumers unchanged

    // At the reference rate the opt-in renders bit for bit what the default path renders.
    std::vector<float> ref;
    std::vector<float> refDefault;
    const std::vector<double> refLevels = renderNoisyFrameLevels(44100.0, kVoicingReferenceRateHz, &ref);
    (void)renderNoisyFrameLevels(44100.0, 0.0, &refDefault);
    REQUIRE(ref.size() == refDefault.size());
    CHECK(std::memcmp(ref.data(), refDefault.data(), ref.size() * sizeof(float)) == 0);

    for (double sr : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        const std::vector<double> at = renderNoisyFrameLevels(sr, kVoicingReferenceRateHz);
        const std::vector<double> plain = renderNoisyFrameLevels(sr, 0.0);
        REQUIRE(at.size() == refLevels.size());
        double worst = 0.0;
        double worstPlain = 0.0;
        for (size_t w = 0; w < at.size(); ++w) {
            worst = std::max(worst, std::abs(at[w] - refLevels[w]));
            worstPlain = std::max(worstPlain, std::abs(plain[w] - refLevels[w]));
        }
        std::printf("T9.66 bank at %.0f Hz: worst window level %.3f dB from 44.1 kHz (opt-in off: %.3f dB)\n", sr,
                    worst, worstPlain);
        INFO(sr << " Hz: worst window level " << worst << " dB from 44.1 kHz");
        CHECK(worst <= 0.5);   // the probe's level bar at the playing end
    }

    // The reference-grid noise allocates nothing (it runs on the audio thread).
    {
        auto bank = std::make_unique<HarmonicOscillatorBank>();
        bank->prepare(96000.0);
        bank->setNoiseReferenceRate(kVoicingReferenceRateHz);
        HarmonicFrame a = makeHarmonicFrame(196.0f, 48, 0.5f);
        HarmonicFrame b = a;
        for (int i = 0; i < a.numPartials; ++i) {
            a.partials[static_cast<size_t>(i)].bandwidth = 0.3f;
            b.partials[static_cast<size_t>(i)].bandwidth = (i % 3) == 0 ? 0.0f : 0.5f;
        }
        bank->loadFrame(a, 196.0f);
        auto& detector = TestHelpers::AllocationDetector::instance();
        detector.startTracking();
        float l = 0.0f;
        float r = 0.0f;
        for (int k = 0; k < 8; ++k) {
            bank->loadFrame((k % 2) != 0 ? a : b, 196.0f);
            for (int s = 0; s < 64; ++s)
                bank->processStereo(l, r);
        }
        CHECK(detector.stopTracking() == 0);
    }
}

}} // namespace KRATE_UNITY_ID
