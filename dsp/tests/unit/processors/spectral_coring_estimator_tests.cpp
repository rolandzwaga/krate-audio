// ==============================================================================
// SpectralCoringEstimator Unit Tests
// ==============================================================================
// Layer 2: Processors
// Spec: specs/117-live-sidechain-mode/spec.md
// Covers: FR-007 (spectral coring residual estimation), SC-007
//
// Phase 4 (User Story 1): Full test suite for SpectralCoringEstimator.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <krate/dsp/processors/spectral_coring_estimator.h>
#include <krate/dsp/primitives/spectral_buffer.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/residual_types.h>
#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/core/rate_reference.h>

#include <algorithm>
#include <cmath>
#include <array>
#include <cstdint>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;

static constexpr size_t kTestFftSize = 1024;
static constexpr float kTestSampleRate = 44100.0f;
static constexpr size_t kTestNumBins = kTestFftSize / 2 + 1;

// =============================================================================
// T035: prepare() sets isPrepared
// =============================================================================

TEST_CASE("SpectralCoringEstimator: prepare sets isPrepared",
          "[spectral-coring]")
{
    Krate::DSP::SpectralCoringEstimator estimator;
    REQUIRE_FALSE(estimator.isPrepared());

    estimator.prepare(kTestFftSize, kTestSampleRate);
    REQUIRE(estimator.isPrepared());
    REQUIRE(estimator.fftSize() == kTestFftSize);
}

// =============================================================================
// T036: harmonic-only spectrum produces near-zero residual
// =============================================================================

TEST_CASE("SpectralCoringEstimator: harmonic-only spectrum produces near-zero residual",
          "[spectral-coring]")
{
    Krate::DSP::SpectralCoringEstimator estimator;
    estimator.prepare(kTestFftSize, kTestSampleRate);

    // Build a spectrum with energy only at harmonic bins
    Krate::DSP::SpectralBuffer spectrum;
    spectrum.prepare(kTestFftSize);

    // Create a harmonic frame with a 440 Hz fundamental
    Krate::DSP::HarmonicFrame frame;
    frame.f0 = 440.0f;
    frame.f0Confidence = 0.95f;
    frame.numPartials = 5;

    const float binSpacing = kTestSampleRate / static_cast<float>(kTestFftSize);

    // Place energy ONLY at harmonic frequencies
    for (int h = 0; h < 5; ++h)
    {
        float freq = 440.0f * static_cast<float>(h + 1);
        frame.partials[h].frequency = freq;
        frame.partials[h].amplitude = 0.5f;
        frame.partials[h].harmonicIndex = h + 1;

        // Put energy in the bin closest to this harmonic
        auto bin = static_cast<size_t>(freq / binSpacing + 0.5f);
        if (bin < kTestNumBins)
        {
            spectrum.setCartesian(bin, 0.5f, 0.0f);
        }
    }

    auto residual = estimator.estimateResidual(spectrum, frame);

    // All energy was at harmonic bins, so residual should be near zero
    REQUIRE(residual.totalEnergy < 0.01f);
}

// =============================================================================
// T037: noise spectrum produces residual above -60 dBFS (SC-007)
// =============================================================================

TEST_CASE("SpectralCoringEstimator: noise spectrum produces non-trivial residual (SC-007)",
          "[spectral-coring]")
{
    Krate::DSP::SpectralCoringEstimator estimator;
    estimator.prepare(kTestFftSize, kTestSampleRate);

    // Build a flat (noise-like) spectrum with uniform energy in all bins
    Krate::DSP::SpectralBuffer spectrum;
    spectrum.prepare(kTestFftSize);

    for (size_t b = 0; b < kTestNumBins; ++b)
    {
        spectrum.setCartesian(b, 0.1f, 0.0f);
    }

    // Create a harmonic frame with a 440 Hz fundamental and 5 harmonics
    Krate::DSP::HarmonicFrame frame;
    frame.f0 = 440.0f;
    frame.f0Confidence = 0.95f;
    frame.numPartials = 5;

    for (int h = 0; h < 5; ++h)
    {
        float freq = 440.0f * static_cast<float>(h + 1);
        frame.partials[h].frequency = freq;
        frame.partials[h].amplitude = 0.5f;
        frame.partials[h].harmonicIndex = h + 1;
    }

    auto residual = estimator.estimateResidual(spectrum, frame);

    // Most bins are NOT harmonic, so residual should have significant energy
    // SC-007: at least -60 dBFS
    // -60 dBFS => 10^(-60/20) = 0.001 linear
    REQUIRE(residual.totalEnergy > 0.001f);

    // Verify at least some band energies are non-zero
    bool anyNonZeroBand = false;
    for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
    {
        if (residual.bandEnergies[b] > 0.0f)
        {
            anyNonZeroBand = true;
            break;
        }
    }
    REQUIRE(anyNonZeroBand);
}

// =============================================================================
// T038: output is compatible with ResidualSynthesizer::loadFrame()
// =============================================================================

TEST_CASE("SpectralCoringEstimator: output ResidualFrame has valid fields",
          "[spectral-coring]")
{
    Krate::DSP::SpectralCoringEstimator estimator;
    estimator.prepare(kTestFftSize, kTestSampleRate);

    Krate::DSP::SpectralBuffer spectrum;
    spectrum.prepare(kTestFftSize);

    // Put some energy in a few bins
    for (size_t b = 10; b < 50; ++b)
    {
        spectrum.setCartesian(b, 0.05f, 0.02f);
    }

    Krate::DSP::HarmonicFrame frame;
    frame.f0 = 200.0f;
    frame.f0Confidence = 0.9f;
    frame.numPartials = 3;
    for (int h = 0; h < 3; ++h)
    {
        frame.partials[h].frequency = 200.0f * static_cast<float>(h + 1);
        frame.partials[h].amplitude = 0.3f;
        frame.partials[h].harmonicIndex = h + 1;
    }

    auto residual = estimator.estimateResidual(spectrum, frame);

    // Verify all band energies are non-negative
    for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
    {
        REQUIRE(residual.bandEnergies[b] >= 0.0f);
    }

    // Verify totalEnergy is non-negative
    REQUIRE(residual.totalEnergy >= 0.0f);

    // transientFlag should be false (no transient detection in coring)
    REQUIRE_FALSE(residual.transientFlag);
}

// =============================================================================
// T039: calling estimateResidual before prepare does not crash
// =============================================================================

TEST_CASE("SpectralCoringEstimator: estimateResidual before prepare returns empty frame",
          "[spectral-coring]")
{
    Krate::DSP::SpectralCoringEstimator estimator;
    REQUIRE_FALSE(estimator.isPrepared());

    Krate::DSP::SpectralBuffer spectrum;
    spectrum.prepare(kTestFftSize);

    Krate::DSP::HarmonicFrame frame;
    frame.f0 = 440.0f;
    frame.numPartials = 1;
    frame.partials[0].frequency = 440.0f;

    // Should not crash -- returns empty/zero frame
    auto residual = estimator.estimateResidual(spectrum, frame);
    REQUIRE(residual.totalEnergy == 0.0f);
}

// =============================================================================
// Additional: reset clears state
// =============================================================================

TEST_CASE("SpectralCoringEstimator: reset clears prepared state",
          "[spectral-coring]")
{
    Krate::DSP::SpectralCoringEstimator estimator;
    estimator.prepare(kTestFftSize, kTestSampleRate);
    REQUIRE(estimator.isPrepared());

    estimator.reset();
    REQUIRE_FALSE(estimator.isPrepared());
}

// =============================================================================
// Block-rate audit T5.19 (BR-064): the live estimator's bands are in Hz at every host rate
// =============================================================================

namespace {

/// Continuous-time noise: two cascaded RBJ band-passes (2 kHz, Q 2/3) plus a
/// white floor 20 dB lower, the same power per Hz at every rate.
std::vector<float> coringShapedNoise(double fs, double seconds, uint32_t seed)
{
    const auto n = static_cast<size_t>(seconds * fs);
    uint32_t stateA = seed;
    uint32_t stateB = seed ^ 0x9E3779B9u;
    auto next = [](uint32_t& s) {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<double>(s) / 2147483648.0 - 1.0;
    };
    const double density = std::sqrt(fs / 44100.0);
    const double w0 = 2.0 * 3.14159265358979323846 * 2000.0 / fs;
    const double alpha = std::sin(w0) / (2.0 * (2.0 / 3.0));
    const double a0 = 1.0 + alpha;
    const double b0 = alpha / a0;
    const double b2 = -alpha / a0;
    const double a1 = -2.0 * std::cos(w0) / a0;
    const double a2 = (1.0 - alpha) / a0;
    double s1[4] = {};
    double s2[4] = {};
    auto stage = [&](double x, double* s) {
        const double y = b0 * x + b2 * s[1] - a1 * s[2] - a2 * s[3];
        s[1] = s[0]; s[0] = x; s[3] = s[2]; s[2] = y;
        return y;
    };
    std::vector<float> out(n);
    for (size_t i = 0; i < n; ++i)
    {
        const double bp = stage(stage(next(stateA), s1), s2);
        out[i] = static_cast<float>(density * (0.5 * bp + 0.05 * next(stateB)));
    }
    return out;
}

/// Per band, the power per bin re the power per bin of the whole 0-22.05 kHz
/// layout, in dB, over every frame. The estimator SUMS bins, so a band edge that
/// falls between two bins changes a narrow band's sum by a whole bin at another
/// bin width; the test divides each sum by the number of bins whose frequency in Hz
/// lies in the band (counted from the layout in Hz, never the estimator's mapping).
/// The FFT keeps its bin width in Hz (1024 points at 44.1 kHz, rateScaledPow2
/// above): with a fixed 1024 points the lowest bands at 192 kHz would hold no bin
/// (the live pipeline's window length is BR-063, another task).
std::array<double, Krate::DSP::kResidualBands> coringBandShapeDb(double fs)
{
    const size_t fftSize = Krate::DSP::rateScaledPow2(1024, fs);
    const auto x = coringShapedNoise(fs, 3.0, 0x5EEDu);
    Krate::DSP::SpectralCoringEstimator estimator;
    estimator.prepare(fftSize, static_cast<float>(fs));
    Krate::DSP::FFT fft;
    fft.prepare(fftSize);
    Krate::DSP::SpectralBuffer spectrum;
    spectrum.prepare(fftSize);
    std::vector<float> windowed(fftSize);
    std::array<double, Krate::DSP::kResidualBands> bandSq{};
    double totalSq = 0.0;
    for (size_t pos = 0; pos + fftSize <= x.size(); pos += fftSize / 2)
    {
        for (size_t i = 0; i < fftSize; ++i)
            windowed[i] = x[pos + i] * static_cast<float>(0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846
                                                                                  * static_cast<double>(i)
                                                                                  / static_cast<double>(fftSize)));
        fft.forward(windowed.data(), spectrum.data());
        const auto r = estimator.estimateResidual(spectrum, Krate::DSP::HarmonicFrame{});
        for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
            bandSq[b] += static_cast<double>(r.bandEnergies[b]) * r.bandEnergies[b];
        totalSq += static_cast<double>(r.totalEnergy) * r.totalEnergy;
    }
    const auto& edges = Krate::DSP::getResidualBandEdges();
    const double df = fs / static_cast<double>(fftSize);
    std::array<double, Krate::DSP::kResidualBands> binsInBand{};
    double binsInLayout = 0.0;
    for (size_t k = 1; k <= fftSize / 2; ++k)
    {
        const double hz = static_cast<double>(k) * df;
        if (hz > 22050.0)
            break;
        binsInLayout += 1.0;
        for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
        {
            if (hz >= static_cast<double>(edges[b]) * 22050.0 && hz < static_cast<double>(edges[b + 1]) * 22050.0)
            {
                binsInBand[b] += 1.0;
                break;
            }
        }
    }
    std::array<double, Krate::DSP::kResidualBands> db{};
    for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
        db[b] = 10.0 * std::log10((bandSq[b] / std::max(binsInBand[b], 1.0) + 1e-30)
                                  / (totalSq / binsInLayout + 1e-30));
    return db;
}

} // namespace

TEST_CASE("SpectralCoringEstimator: bands are in Hz at every host rate (BR-064)",
          "[processors][spectral_coring][rate]")
{
    const auto& edges = Krate::DSP::getResidualBandEdges();
    const auto ref = coringBandShapeDb(44100.0);
    for (const double fs : {96000.0, 192000.0})
    {
        const auto shape = coringBandShapeDb(fs);
        for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
        {
            if (static_cast<double>(edges[b + 1]) * 22050.0 > 16000.0)
                continue; // bands below 16 kHz only
            INFO("host " << fs << " Hz, band " << b << ": " << shape[b] << " dB re total vs " << ref[b]
                         << " at 44.1 kHz");
            CHECK(std::abs(shape[b] - ref[b]) <= 1.0);
        }
    }
}

}} // namespace KRATE_UNITY_ID
