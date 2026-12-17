// ==============================================================================
// Unit Tests - SubharmonicValidator
// ==============================================================================
// Tests that the subharmonic summation validator correctly detects and fixes
// YIN octave errors by comparing harmonic support at different octaves.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <krate/dsp/processors/subharmonic_validator.h>
#include <krate/dsp/primitives/spectral_buffer.h>
#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/core/window_functions.h>

#include <cmath>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using Catch::Approx;

namespace {

constexpr size_t kFFTSize = 1024;
constexpr float kSampleRate = 44100.0f;
constexpr float kBinSpacing = kSampleRate / static_cast<float>(kFFTSize);

/// Generate a time-domain signal with harmonics at f0, 2*f0, 3*f0, ...
/// and run it through FFT to produce a SpectralBuffer.
SpectralBuffer makeHarmonicSpectrum(float f0, int numHarmonics,
                                     float amplitude = 0.5f)
{
    // Generate time-domain signal
    std::vector<float> signal(kFFTSize, 0.0f);
    for (int h = 1; h <= numHarmonics; ++h) {
        float freq = f0 * static_cast<float>(h);
        if (freq >= kSampleRate * 0.5f) break;
        float amp = amplitude / static_cast<float>(h); // 1/h rolloff
        for (size_t n = 0; n < kFFTSize; ++n) {
            signal[n] += amp * std::sin(
                2.0f * 3.14159265f * freq * static_cast<float>(n) / kSampleRate);
        }
    }

    // FFT
    FFT fft;
    fft.prepare(kFFTSize);
    SpectralBuffer spectrum;
    spectrum.prepare(kFFTSize);
    fft.forward(signal.data(), spectrum.data());

    return spectrum;
}

/// Generate a spectrum with TWO harmonic series (simulating a chord)
SpectralBuffer makeChordSpectrum(float f0_a, float f0_b,
                                  int numHarmonics = 8,
                                  float amplitude = 0.5f)
{
    std::vector<float> signal(kFFTSize, 0.0f);
    for (int h = 1; h <= numHarmonics; ++h) {
        float freqA = f0_a * static_cast<float>(h);
        float freqB = f0_b * static_cast<float>(h);
        float amp = amplitude / static_cast<float>(h);
        for (size_t n = 0; n < kFFTSize; ++n) {
            float t = static_cast<float>(n) / kSampleRate;
            if (freqA < kSampleRate * 0.5f)
                signal[n] += amp * std::sin(2.0f * 3.14159265f * freqA * t);
            if (freqB < kSampleRate * 0.5f)
                signal[n] += amp * std::sin(2.0f * 3.14159265f * freqB * t);
        }
    }

    FFT fft;
    fft.prepare(kFFTSize);
    SpectralBuffer spectrum;
    spectrum.prepare(kFFTSize);
    fft.forward(signal.data(), spectrum.data());

    return spectrum;
}

} // anonymous namespace

// =============================================================================
// Correct F0 should not be changed
// =============================================================================

TEST_CASE("SubharmonicValidator: correct F0 is preserved",
          "[processors][subharmonic_validator]")
{
    SubharmonicValidator validator;
    validator.prepare(kFFTSize, kSampleRate);

    auto spectrum = makeHarmonicSpectrum(440.0f, 8);

    F0Estimate yin;
    yin.frequency = 440.0f;
    yin.confidence = 0.95f;
    yin.voiced = true;

    auto result = validator.validate(yin, spectrum);

    // Should keep the original F0
    REQUIRE(result.frequency == Approx(440.0f).margin(1.0f));
    REQUIRE(result.voiced);
}

// =============================================================================
// Octave-down error (YIN finds f0/2) should be corrected
// =============================================================================

TEST_CASE("SubharmonicValidator: corrects octave-down error",
          "[processors][subharmonic_validator]")
{
    SubharmonicValidator validator;
    validator.prepare(kFFTSize, kSampleRate);

    // Real signal is at 440 Hz
    auto spectrum = makeHarmonicSpectrum(440.0f, 8);

    // YIN incorrectly detected 220 Hz (octave down)
    F0Estimate yin;
    yin.frequency = 220.0f;
    yin.confidence = 0.9f;
    yin.voiced = true;

    auto result = validator.validate(yin, spectrum);

    // Should correct to 440 Hz (octave up from YIN's estimate)
    REQUIRE(result.frequency == Approx(440.0f).margin(1.0f));
}

// =============================================================================
// Double-octave-down error (YIN finds f0/4) should be corrected
// =============================================================================

TEST_CASE("SubharmonicValidator: corrects double-octave-down error",
          "[processors][subharmonic_validator]")
{
    SubharmonicValidator validator;
    validator.prepare(kFFTSize, kSampleRate);

    // Real signal is at 440 Hz
    auto spectrum = makeHarmonicSpectrum(440.0f, 8);

    // YIN incorrectly detected 110 Hz (two octaves down)
    F0Estimate yin;
    yin.frequency = 110.0f;
    yin.confidence = 0.85f;
    yin.voiced = true;

    auto result = validator.validate(yin, spectrum);

    // Should correct to 440 Hz (double octave up)
    REQUIRE(result.frequency == Approx(440.0f).margin(1.0f));
}

// =============================================================================
// Chord: YIN finds a subharmonic, validator should find a real chord tone
// =============================================================================

TEST_CASE("SubharmonicValidator: corrects subharmonic on non-harmonic chord",
          "[processors][subharmonic_validator]")
{
    SubharmonicValidator validator;
    validator.prepare(kFFTSize, kSampleRate);

    // Signal is at 415 Hz (Ab4) — single note
    auto spectrum = makeHarmonicSpectrum(415.0f, 8);

    // YIN incorrectly detected 52 Hz (≈415/8, a severe subharmonic error
    // typical when YIN finds a deep dip at a high lag)
    F0Estimate yin;
    yin.frequency = 52.0f;
    yin.confidence = 0.8f;
    yin.voiced = true;

    auto result = validator.validate(yin, spectrum);

    // Should correct upward.  52*4=208, 52*8=416≈415.
    // The double-octave-up (208 Hz) or further should score better.
    REQUIRE(result.frequency > 200.0f);
}

// =============================================================================
// Unvoiced estimate should pass through unchanged
// =============================================================================

TEST_CASE("SubharmonicValidator: unvoiced passes through",
          "[processors][subharmonic_validator]")
{
    SubharmonicValidator validator;
    validator.prepare(kFFTSize, kSampleRate);

    auto spectrum = makeHarmonicSpectrum(440.0f, 8);

    F0Estimate yin;
    yin.frequency = 220.0f;
    yin.confidence = 0.3f;
    yin.voiced = false;

    auto result = validator.validate(yin, spectrum);

    // Unvoiced should not be corrected
    REQUIRE(result.frequency == 220.0f);
    REQUIRE_FALSE(result.voiced);
}

// =============================================================================
// Low F0 (bass) should not be falsely corrected upward
// =============================================================================

TEST_CASE("SubharmonicValidator: low F0 preserved when correct",
          "[processors][subharmonic_validator]")
{
    SubharmonicValidator validator;
    validator.prepare(kFFTSize, kSampleRate);

    // Real signal is at 82.4 Hz (E2, low guitar string)
    auto spectrum = makeHarmonicSpectrum(82.4f, 10);

    F0Estimate yin;
    yin.frequency = 82.4f;
    yin.confidence = 0.9f;
    yin.voiced = true;

    auto result = validator.validate(yin, spectrum);

    // Should keep 82.4 Hz — it's the real fundamental, not a subharmonic
    REQUIRE(result.frequency == Approx(82.4f).margin(2.0f));
}

// =============================================================================
// Block-rate T5.50 (RULE-1207-PITCH-OCTAVE): a bin that is not a spectral peak scores its own magnitude
// =============================================================================
// The live analysis validates against a Blackman-Harris 1024-point spectrum, whose main lobe (+-4 bins) smears the
// harmonics of a 100 Hz tone into one another. The parabolic peak estimate extrapolated without bound on a bin that
// was not a local maximum (a flat shoulder), so the f0 / 2 candidate scored up to 9x the true F0 and the analysis
// read 100 Hz as 50 Hz at 48 kHz in every frame (isolated frames at 44.1 kHz).
TEST_CASE("SubharmonicValidator: keeps a 100 Hz tone in a windowed short spectrum at 44.1 and 48 kHz",
          "[processors][subharmonic_validator]")
{
    for (const double fs : {44100.0, 48000.0}) {
        SubharmonicValidator validator;
        validator.prepare(kFFTSize, fs);
        std::vector<float> window(kFFTSize);
        Window::generateBlackmanHarris(window.data(), kFFTSize);
        FFT fft;
        fft.prepare(kFFTSize);
        SpectralBuffer spectrum;
        spectrum.prepare(kFFTSize);
        std::vector<float> frame(kFFTSize);

        int octaveErrors = 0;
        constexpr int kFrames = 64;
        for (int k = 0; k < kFrames; ++k) {
            const double start = 512.0 * k; // the live analysis's hop
            for (size_t n = 0; n < kFFTSize; ++n) {
                const double t = (start + static_cast<double>(n)) / fs;
                double v = 0.0;
                for (int h = 1; h <= 10; ++h)
                    v += std::sin(2.0 * 3.14159265358979323846 * 100.0 * h * t) / h;
                frame[n] = static_cast<float>(0.3 * v) * window[n];
            }
            fft.forward(frame.data(), spectrum.data());

            F0Estimate yin;
            yin.frequency = 100.0f;
            yin.confidence = 1.0f;
            yin.voiced = true;
            const auto result = validator.validate(yin, spectrum);
            if (std::abs(result.frequency - 100.0f) > 0.01f)
                ++octaveErrors;
        }
        INFO(fs << " Hz: " << octaveErrors << " of " << kFrames << " frames moved off 100 Hz");
        CHECK(octaveErrors == 0);
    }
}

}} // namespace KRATE_UNITY_ID
