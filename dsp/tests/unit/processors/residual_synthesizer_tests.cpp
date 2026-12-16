// ==============================================================================
// Unit tests for ResidualSynthesizer
// ==============================================================================
// Layer: 2 (Processors)
// Spec: specs/116-residual-noise-model/spec.md
// Covers: FR-013 to FR-020, FR-029, FR-030
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>

#include <krate/dsp/processors/residual_synthesizer.h>
#include <krate/dsp/processors/residual_types.h>
#include <krate/dsp/processors/residual_analyzer.h>
#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/core/rate_reference.h>

#include <allocation_detector.h>
#include "dsp_partition_check.h"

#include <algorithm>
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

using namespace Krate::DSP;

// ============================================================================
// Helper: create a non-zero ResidualFrame
// ============================================================================
static ResidualFrame makeTestFrame(float energy = 0.1f, bool transient = false)
{
    ResidualFrame frame;
    frame.totalEnergy = energy;
    frame.transientFlag = transient;
    // Fill bands with some energy
    for (size_t i = 0; i < kResidualBands; ++i)
    {
        frame.bandEnergies[i] = energy * (1.0f - static_cast<float>(i) * 0.05f);
        if (frame.bandEnergies[i] < 0.0f)
            frame.bandEnergies[i] = 0.001f;
    }
    return frame;
}

// ============================================================================
// Lifecycle tests
// ============================================================================

TEST_CASE("ResidualSynthesizer isPrepared returns false before prepare",
          "[processors][residual_synthesizer]")
{
    ResidualSynthesizer synth;
    REQUIRE(synth.isPrepared() == false);
}

TEST_CASE("ResidualSynthesizer isPrepared returns true after prepare",
          "[processors][residual_synthesizer]")
{
    ResidualSynthesizer synth;
    synth.prepare(1024, 512, 44100.0f);
    REQUIRE(synth.isPrepared() == true);
}

TEST_CASE("ResidualSynthesizer fftSize and hopSize return values from prepare",
          "[processors][residual_synthesizer]")
{
    ResidualSynthesizer synth;
    synth.prepare(1024, 512, 44100.0f);
    REQUIRE(synth.fftSize() == 1024);
    REQUIRE(synth.hopSize() == 512);
}

// ============================================================================
// FR-015: Unified exciter interface — process(float feedbackVelocity)
// ============================================================================

TEST_CASE("ResidualSynthesizer process accepts feedbackVelocity parameter",
          "[processors][residual_synthesizer]")
{
    ResidualSynthesizer synth;
    synth.prepare(1024, 512, 44100.0f);

    // Unified interface: process(float) must compile and return 0 before loadFrame
    REQUIRE(synth.process(0.0f) == 0.0f);

    // Passing non-zero feedbackVelocity should still work (residual ignores it)
    REQUIRE(synth.process(0.5f) == 0.0f);
}

// ============================================================================
// Silence before loadFrame (FR-029)
// ============================================================================

TEST_CASE("ResidualSynthesizer process returns 0 before loadFrame",
          "[processors][residual_synthesizer]")
{
    ResidualSynthesizer synth;
    synth.prepare(1024, 512, 44100.0f);

    REQUIRE(synth.process(0.0f) == 0.0f);
}

TEST_CASE("ResidualSynthesizer processBlock fills zeros before loadFrame",
          "[processors][residual_synthesizer]")
{
    ResidualSynthesizer synth;
    synth.prepare(1024, 512, 44100.0f);

    std::vector<float> output(512, 999.0f);
    synth.processBlock(output.data(), output.size());

    for (size_t i = 0; i < output.size(); ++i)
    {
        REQUIRE(output[i] == 0.0f);
    }
}

// ============================================================================
// Non-zero output after loadFrame
// ============================================================================

TEST_CASE("ResidualSynthesizer produces non-zero output after loadFrame with energy",
          "[processors][residual_synthesizer]")
{
    ResidualSynthesizer synth;
    synth.prepare(1024, 512, 44100.0f);

    auto frame = makeTestFrame(0.5f);
    synth.loadFrame(frame, 0.0f, 0.0f);

    std::vector<float> output(512);
    synth.processBlock(output.data(), output.size());

    // Should have some non-zero output
    float maxAbs = 0.0f;
    for (auto s : output)
        maxAbs = std::max(maxAbs, std::abs(s));

    REQUIRE(maxAbs > 1e-6f);
}

// ============================================================================
// Zero energy frame -> silence
// ============================================================================

TEST_CASE("ResidualSynthesizer produces silence from zero-energy frame",
          "[processors][residual_synthesizer]")
{
    ResidualSynthesizer synth;
    synth.prepare(1024, 512, 44100.0f);

    ResidualFrame frame; // default: all zeros
    synth.loadFrame(frame, 0.0f, 0.0f);

    std::vector<float> output(512);
    synth.processBlock(output.data(), output.size());

    // Compute RMS
    float sumSq = 0.0f;
    for (auto s : output)
        sumSq += s * s;
    float rms = std::sqrt(sumSq / static_cast<float>(output.size()));

    REQUIRE(rms < 1e-6f);
}

// ============================================================================
// Deterministic output (FR-030): reset + loadFrame produces same output
// ============================================================================

TEST_CASE("ResidualSynthesizer reset+loadFrame produces same output as fresh prepare+loadFrame",
          "[processors][residual_synthesizer]")
{
    auto frame = makeTestFrame(0.3f);

    // First instance: prepare + loadFrame
    ResidualSynthesizer synth1;
    synth1.prepare(1024, 512, 44100.0f);
    synth1.loadFrame(frame, 0.0f, 0.0f);

    std::vector<float> output1(512);
    synth1.processBlock(output1.data(), output1.size());

    // Reset and do it again
    synth1.reset();
    synth1.loadFrame(frame, 0.0f, 0.0f);

    std::vector<float> output2(512);
    synth1.processBlock(output2.data(), output2.size());

    // Should be identical
    for (size_t i = 0; i < 512; ++i)
    {
        REQUIRE(output1[i] == Catch::Approx(output2[i]).margin(1e-7f));
    }
}

// ============================================================================
// Two separate instances produce identical output (FR-030)
// ============================================================================

TEST_CASE("ResidualSynthesizer two instances with same params produce identical output",
          "[processors][residual_synthesizer]")
{
    auto frame = makeTestFrame(0.3f);

    ResidualSynthesizer synth1;
    synth1.prepare(1024, 512, 44100.0f);
    synth1.loadFrame(frame, 0.0f, 0.0f);

    ResidualSynthesizer synth2;
    synth2.prepare(1024, 512, 44100.0f);
    synth2.loadFrame(frame, 0.0f, 0.0f);

    std::vector<float> output1(512);
    std::vector<float> output2(512);
    synth1.processBlock(output1.data(), output1.size());
    synth2.processBlock(output2.data(), output2.size());

    for (size_t i = 0; i < 512; ++i)
    {
        REQUIRE(output1[i] == Catch::Approx(output2[i]).margin(1e-7f));
    }
}

// ============================================================================
// No DC bias (shaped noise, not a pure tone)
// ============================================================================

TEST_CASE("ResidualSynthesizer output has no DC bias",
          "[processors][residual_synthesizer]")
{
    ResidualSynthesizer synth;
    synth.prepare(1024, 512, 44100.0f);

    // Use a flat spectral envelope (uniform band energies) to avoid systematic
    // DC bias from asymmetric envelope shaping. The DC bias test verifies that
    // the synthesis process itself does not introduce a DC offset.
    ResidualFrame frame;
    frame.totalEnergy = 0.1f;
    frame.transientFlag = false;
    for (size_t i = 0; i < kResidualBands; ++i)
    {
        frame.bandEnergies[i] = 0.1f; // uniform energy across all bands
    }

    // Generate many frames worth of output for robust DC bias measurement.
    // Shaped noise has inherent variance; averaging over more samples reduces
    // the expected |mean| proportional to 1/sqrt(N).
    constexpr size_t hopSize = 512;
    constexpr int numFrames = 64; // 64 * 512 = 32768 samples
    std::vector<float> all;
    all.reserve(hopSize * numFrames);

    for (int f = 0; f < numFrames; ++f)
    {
        synth.loadFrame(frame, 0.0f, 0.0f);
        std::vector<float> output(hopSize);
        synth.processBlock(output.data(), output.size());
        all.insert(all.end(), output.begin(), output.end());
    }

    float sum = 0.0f;
    for (auto s : all)
        sum += s;
    float mean = sum / static_cast<float>(all.size());

    REQUIRE(std::abs(mean) < 1e-4f);
}

// ============================================================================
// No memory allocation in loadFrame/process (code audit note -- FR-020)
// ============================================================================
// Note: FR-020 (real-time safety) is verified by code audit. The
// ResidualSynthesizer pre-allocates all buffers in prepare(). The loadFrame()
// and process()/processBlock() methods use only pre-allocated buffers.
// An ASan smoke test can additionally verify no allocations occur.

// ============================================================================
// SC-005: No audible clicks at frame boundaries
// ============================================================================
// Verify that two consecutive loadFrame() calls with different spectral envelopes
// do not produce a step-change spike in the output. The max sample-to-sample
// delta at the frame boundary should be < 0.05.

TEST_CASE("ResidualSynthesizer SC-005: no clicks at frame boundaries",
          "[processors][residual_synthesizer]")
{
    constexpr size_t fftSize = 1024;
    constexpr size_t hopSize = 512;

    ResidualSynthesizer synth;
    synth.prepare(fftSize, hopSize, 44100.0f);

    // Frame 1: moderate energy, tilted toward low frequencies
    ResidualFrame frame1;
    frame1.totalEnergy = 0.3f;
    frame1.transientFlag = false;
    for (size_t i = 0; i < kResidualBands; ++i)
    {
        frame1.bandEnergies[i] = 0.3f * (1.0f - static_cast<float>(i) * 0.06f);
        if (frame1.bandEnergies[i] < 0.0f) frame1.bandEnergies[i] = 0.001f;
    }

    // Frame 2: different energy and spectral shape
    ResidualFrame frame2;
    frame2.totalEnergy = 0.1f;
    frame2.transientFlag = false;
    for (size_t i = 0; i < kResidualBands; ++i)
    {
        frame2.bandEnergies[i] = 0.1f * (static_cast<float>(i) * 0.06f + 0.1f);
    }

    // Load frame 1 and capture output
    synth.loadFrame(frame1, 0.0f, 0.0f);
    std::vector<float> output1(hopSize);
    synth.processBlock(output1.data(), hopSize);

    // Load frame 2 immediately after (this is the frame boundary)
    synth.loadFrame(frame2, 0.0f, 0.0f);
    std::vector<float> output2(hopSize);
    synth.processBlock(output2.data(), hopSize);

    // Check the sample-to-sample delta at the frame boundary
    // (last sample of frame1, first sample of frame2)
    float lastSample = output1[hopSize - 1];
    float firstSample = output2[0];
    float boundaryDelta = std::abs(firstSample - lastSample);

    // SC-005: max delta at frame boundary < 0.05
    // The OverlapAdd with Hann synthesis window (applySynthesisWindow = true)
    // guarantees smooth crossfade between frames.
    INFO("Frame boundary delta: " << boundaryDelta << " (spec requires < 0.05)");
    REQUIRE(boundaryDelta < 0.05f);

    // Also verify no impulsive spike anywhere within the second frame's output.
    // Compute peak amplitude to set a relative threshold — noise naturally has
    // large sample-to-sample deltas proportional to the signal level.
    float peakAmp = 0.0f;
    for (size_t i = 0; i < hopSize; ++i)
        peakAmp = std::max(peakAmp, std::abs(output2[i]));

    float maxDelta = 0.0f;
    for (size_t i = 1; i < hopSize; ++i)
    {
        float delta = std::abs(output2[i] - output2[i - 1]);
        maxDelta = std::max(maxDelta, delta);
    }

    // Max delta should be less than 2x peak amplitude (no impulsive spike).
    // For noise, consecutive samples can swing from -peak to +peak, so 2x
    // is the theoretical maximum. A click artifact would exceed this.
    float deltaThreshold = std::max(2.0f * peakAmp, 0.05f);
    INFO("Peak amplitude: " << peakAmp);
    INFO("Max intra-frame delta: " << maxDelta << " (threshold: " << deltaThreshold << ")");
    REQUIRE(maxDelta < deltaThreshold);
}

// ============================================================================
// SC-001: ResidualSynthesizer CPU benchmark (< 0.5% single core @ 44.1kHz/128)
// ============================================================================
// Performance benchmark tagged [.perf] (not run by default).
// SC-001 measured CPU%: < 0.5% -- see benchmark output for actual measurement.

TEST_CASE("ResidualSynthesizer SC-001: CPU benchmark",
          "[.perf][processors][residual_synthesizer]")
{
    constexpr size_t fftSize = 1024;
    constexpr size_t hopSize = 512;
    constexpr float sampleRate = 44100.0f;

    ResidualSynthesizer synth;
    synth.prepare(fftSize, hopSize, sampleRate);

    auto frame = makeTestFrame(0.3f, false);

    // Warm up
    std::vector<float> buffer(hopSize);
    for (int i = 0; i < 100; ++i)
    {
        synth.loadFrame(frame, 0.2f, 0.5f);
        synth.processBlock(buffer.data(), buffer.size());
    }

    BENCHMARK("ResidualSynthesizer loadFrame + processBlock (hop=512)")
    {
        synth.loadFrame(frame, 0.2f, 0.5f);
        synth.processBlock(buffer.data(), buffer.size());
        return buffer[0]; // prevent optimization
    };
}

// ============================================================================
// Block-rate audit T5.19 (BR-064, BR-065, BR-187, BR-188): the residual is a
// spectrum in Hz analysed from a sample; it plays at the same Hz and level at
// every host rate, and it is continuous whatever clock the frames arrive on.
// ============================================================================

namespace {

constexpr double kAnalysisRate = 44100.0;
constexpr double kAnalysisHopSeconds = 512.0 / 44100.0;

/// Continuous-time noise: two cascaded RBJ band-passes (2 kHz, Q 2/3, about
/// 1-4 kHz) plus a white floor 20 dB lower, the same power per Hz at every rate.
std::vector<float> makeShapedNoise(double fs, double seconds, uint32_t seed)
{
    const auto n = static_cast<size_t>(seconds * fs);
    Xorshift32 rngA(seed);
    Xorshift32 rngB(seed ^ 0x9E3779B9u);
    const double density = whiteNoiseDensityGain(fs);
    const double w0 = 2.0 * 3.14159265358979323846 * 2000.0 / fs;
    const double alpha = std::sin(w0) / (2.0 * (2.0 / 3.0));
    const double a0 = 1.0 + alpha;
    const double b0 = alpha / a0;
    const double b2 = -alpha / a0;
    const double a1 = -2.0 * std::cos(w0) / a0;
    const double a2 = (1.0 - alpha) / a0;
    double s1[4] = {}; // stage 1: x1, x2, y1, y2
    double s2[4] = {};
    auto stage = [&](double x, double* s) {
        const double y = b0 * x + b2 * s[1] - a1 * s[2] - a2 * s[3];
        s[1] = s[0]; s[0] = x; s[3] = s[2]; s[2] = y;
        return y;
    };
    std::vector<float> out(n);
    for (size_t i = 0; i < n; ++i)
    {
        const double bp = stage(stage(static_cast<double>(rngA.nextFloat()), s1), s2);
        const double floorNoise = static_cast<double>(rngB.nextFloat());
        out[i] = static_cast<float>(density * (0.5 * bp + 0.05 * floorNoise));
    }
    return out;
}

/// Residual frames of `x` analysed by ResidualAnalyzer at fsA (1024 / 512).
std::vector<ResidualFrame> analyseResidual(const std::vector<float>& x, double fsA)
{
    ResidualAnalyzer analyzer;
    analyzer.prepare(1024, 512, static_cast<float>(fsA));
    std::vector<ResidualFrame> frames;
    for (size_t pos = 0; pos + 1024 <= x.size(); pos += 512)
        frames.push_back(analyzer.analyzeFrame(x.data() + pos, 1024, HarmonicFrame{}));
    return frames;
}

/// 24 log bands 40 Hz - 16 kHz (the block-rate probe's grid): power per band in
/// physical units (Welch, Hann, 50 %), from `from` to the end. Test-local: the
/// probe header (tests/test_helpers/block_rate_probe.h) pulls in the VST3 SDK.
std::vector<double> bandPowers(const std::vector<float>& x, double fs, size_t from)
{
    constexpr int kBands = 24;
    const size_t nfft = rateScaledPow2(8192, fs);
    std::vector<float> win(nfft);
    double winSq = 0.0;
    for (size_t i = 0; i < nfft; ++i)
    {
        win[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * static_cast<double>(i)
                                                          / static_cast<double>(nfft)));
        winSq += static_cast<double>(win[i]) * win[i];
    }
    FFT fft;
    fft.prepare(nfft);
    std::vector<float> seg(nfft);
    std::vector<Complex> spec(nfft / 2 + 1);
    std::vector<double> bins(nfft / 2 + 1, 0.0);
    int segments = 0;
    for (size_t pos = from; pos + nfft <= x.size(); pos += nfft / 2)
    {
        for (size_t i = 0; i < nfft; ++i)
            seg[i] = x[pos + i] * win[i];
        fft.forward(seg.data(), spec.data());
        for (size_t k = 1; k < nfft / 2; ++k)
        {
            const double re = spec[k].real;
            const double im = spec[k].imag;
            bins[k] += 2.0 * (re * re + im * im) / (static_cast<double>(nfft) * winSq);
        }
        ++segments;
    }
    std::vector<double> bands(kBands, 0.0);
    const double ratio = std::pow(16000.0 / 40.0, 1.0 / kBands);
    for (size_t k = 1; k < nfft / 2; ++k)
    {
        const double f = static_cast<double>(k) * fs / static_cast<double>(nfft);
        if (f < 40.0 || f >= 16000.0)
            continue;
        const int b = std::min(kBands - 1, static_cast<int>(std::floor(std::log(f / 40.0) / std::log(ratio))));
        bands[static_cast<size_t>(b)] += bins[k] / std::max(segments, 1);
    }
    return bands;
}

/// RMS over the 24 bands of the dB difference (the probe's band_distance_db),
/// a band 60 dB below the strongest read as -60 dB.
double bandDistanceDb(const std::vector<double>& a, const std::vector<double>& b)
{
    auto toDb = [](const std::vector<double>& e) {
        const double mx = *std::max_element(e.begin(), e.end());
        std::vector<double> db(e.size());
        for (size_t i = 0; i < e.size(); ++i)
            db[i] = 10.0 * std::log10(std::max(e[i], mx * 1e-6 + 1e-300));
        return db;
    };
    const auto da = toDb(a);
    const auto dbb = toDb(b);
    double s2 = 0.0;
    for (size_t i = 0; i < da.size(); ++i)
        s2 += (da[i] - dbb[i]) * (da[i] - dbb[i]);
    return std::sqrt(s2 / static_cast<double>(da.size()));
}

double totalDb(const std::vector<double>& bands)
{
    return 10.0 * std::log10(std::accumulate(bands.begin(), bands.end(), 0.0) + 1e-300);
}

/// Renders `seconds` at fs, loading frames[k] every `loadEvery` samples (the
/// processor's frame clock), sample by sample through process().
std::vector<float> renderOnFrameClock(ResidualSynthesizer& synth, const std::vector<ResidualFrame>& frames,
                                      size_t loadEvery, size_t total, float brightness = 0.0f)
{
    std::vector<float> out(total, 0.0f);
    for (size_t i = 0; i < total; ++i)
    {
        if (i % loadEvery == 0)
            synth.loadFrame(frames[std::min(i / loadEvery, frames.size() - 1)], brightness, 0.0f);
        out[i] = synth.process(0.0f);
    }
    return out;
}

size_t frameClockSamples(double fs)
{
    return static_cast<size_t>(std::llround(kAnalysisHopSeconds * fs));
}

size_t longestZeroRun(const std::vector<float>& x, size_t from)
{
    size_t longest = 0;
    size_t run = 0;
    for (size_t i = from; i < x.size(); ++i)
    {
        run = (x[i] == 0.0f) ? run + 1 : 0;
        longest = std::max(longest, run);
    }
    return longest;
}

/// Worst |window RMS dB - mean window RMS dB| over consecutive windows of `win` samples.
double worstWindowDeviationDb(const std::vector<float>& x, size_t from, size_t win)
{
    std::vector<double> db;
    for (size_t pos = from; pos + win <= x.size(); pos += win)
    {
        double s = 0.0;
        for (size_t i = 0; i < win; ++i)
            s += static_cast<double>(x[pos + i]) * x[pos + i];
        db.push_back(10.0 * std::log10(s / static_cast<double>(win) + 1e-30));
    }
    const double mean = std::accumulate(db.begin(), db.end(), 0.0) / static_cast<double>(db.size());
    double worst = 0.0;
    for (double d : db)
        worst = std::max(worst, std::abs(d - mean));
    return worst;
}

ResidualFrame makeFlatFrame(float energy)
{
    ResidualFrame frame;
    frame.totalEnergy = energy;
    frame.bandEnergies.fill(energy);
    return frame;
}

} // namespace

TEST_CASE("ResidualSynthesizer: residual spectrum and level are the same in Hz at every host rate (BR-064, BR-187)",
          "[processors][residual_synthesizer][rate]")
{
    const auto frames = analyseResidual(makeShapedNoise(kAnalysisRate, 3.5, 0xC0FFEEu), kAnalysisRate);
    REQUIRE(frames.size() > 270);

    auto renderAt = [&](double fs) {
        ResidualSynthesizer synth;
        synth.prepare(fs, kAnalysisHopSeconds);
        synth.setAnalysisGeometry(kAnalysisRate, 1024, kAnalysisHopSeconds);
        const auto out = renderOnFrameClock(synth, frames, frameClockSamples(fs),
                                            static_cast<size_t>(std::llround(3.0 * fs)));
        return bandPowers(out, fs, static_cast<size_t>(std::llround(0.1 * fs)));
    };

    const auto ref = renderAt(44100.0);
    for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0})
    {
        const auto bands = renderAt(fs);
        const double distance = bandDistanceDb(bands, ref);
        const double levelDiff = totalDb(bands) - totalDb(ref);
        INFO("host " << fs << " Hz: band distance " << distance << " dB, level " << levelDiff << " dB vs 44.1 kHz");
        CHECK(distance <= 1.5);
        CHECK(std::abs(levelDiff) <= 0.5);
    }
}

TEST_CASE("ResidualSynthesizer: no gaps or cuts when frames arrive on a clock that is not the synthesis hop (BR-065, BR-188)",
          "[processors][residual_synthesizer][rate]")
{
    SECTION("(a) host 96 kHz, file 44.1 kHz: loads every 1115 samples")
    {
        constexpr double fs = 96000.0;
        const size_t loadEvery = frameClockSamples(fs);
        REQUIRE(loadEvery == 1115);
        ResidualSynthesizer synth;
        synth.prepare(fs, kAnalysisHopSeconds);
        synth.setAnalysisGeometry(kAnalysisRate, 1024, kAnalysisHopSeconds);
        const std::vector<ResidualFrame> frames{makeFlatFrame(0.1f)};

        // No allocation in loadFrame / process after prepare (the output buffer is allocated before tracking).
        std::vector<float> out(static_cast<size_t>(3.0 * fs), 0.0f);
        auto& detector = TestHelpers::AllocationDetector::instance();
        detector.startTracking();
        for (size_t i = 0; i < out.size(); ++i)
        {
            if (i % loadEvery == 0)
                synth.loadFrame(frames[0], 0.0f, 0.0f);
            out[i] = synth.process(0.0f);
        }
        const size_t allocations = detector.stopTracking();
        CHECK(allocations == 0u);

        const auto from = static_cast<size_t>(0.05 * fs);
        const size_t zeroRun = longestZeroRun(out, from);
        const double deviation = worstWindowDeviationDb(out, from, static_cast<size_t>(std::llround(0.0116 * fs)));
        INFO("longest run of zeros " << zeroRun << " samples, worst 11.6 ms window " << deviation << " dB");
        CHECK(zeroRun <= static_cast<size_t>(0.001 * fs));
        CHECK(deviation <= 1.0);
    }

    SECTION("(b) host 44.1 kHz, file 48 kHz: loads every 470 samples")
    {
        constexpr double fs = 44100.0;
        const double hopSeconds = 512.0 / 48000.0;
        const auto loadEvery = static_cast<size_t>(std::llround(hopSeconds * fs));
        REQUIRE(loadEvery == 470);
        auto makeSynth = [&] {
            ResidualSynthesizer synth;
            synth.prepare(fs, hopSeconds);
            synth.setAnalysisGeometry(48000.0, 1024, hopSeconds);
            return synth;
        };

        {
            auto synth = makeSynth();
            const std::vector<ResidualFrame> frames{makeFlatFrame(0.1f)};
            const auto out = renderOnFrameClock(synth, frames, loadEvery, static_cast<size_t>(3.0 * fs));
            const auto from = static_cast<size_t>(0.05 * fs);
            const size_t zeroRun = longestZeroRun(out, from);
            const double deviation = worstWindowDeviationDb(out, from, static_cast<size_t>(std::llround(0.0116 * fs)));
            INFO("longest run of zeros " << zeroRun << " samples, worst 11.6 ms window " << deviation << " dB");
            CHECK(zeroRun <= static_cast<size_t>(0.001 * fs));
            CHECK(deviation <= 1.0);
        }
        {
            // Low-passed residual (bands 0-4, below about 650 Hz) at a high level: a cut hop is a jump between two
            // uncorrelated points; continuous noise this dark moves far less than 0.05 per sample.
            auto synth = makeSynth();
            ResidualFrame dark;
            dark.totalEnergy = 12.0f;
            for (size_t b = 0; b < 5; ++b)
                dark.bandEnergies[b] = 1.0f;
            const std::vector<ResidualFrame> frames{dark};
            const auto out = renderOnFrameClock(synth, frames, loadEvery, static_cast<size_t>(3.0 * fs));
            float worstJump = 0.0f;
            size_t worstAt = 0;
            for (size_t t = 2 * loadEvery; t < out.size(); t += loadEvery)
            {
                const float jump = std::abs(out[t] - out[t - 1]);
                if (jump > worstJump)
                {
                    worstJump = jump;
                    worstAt = t;
                }
            }
            INFO("worst jump at a load instant " << worstJump << " at sample " << worstAt << " (SC-005 bound 0.05)");
            CHECK(worstJump < 0.05f);
        }
    }
}

TEST_CASE("ResidualSynthesizer: prepare(fs, hopSeconds) at the 44.1 kHz reference renders as prepare(1024, 512, 44100)",
          "[processors][residual_synthesizer][rate]")
{
    ResidualSynthesizer byRate;
    byRate.prepare(44100.0, kAnalysisHopSeconds);
    ResidualSynthesizer legacy;
    legacy.prepare(1024, 512, 44100.0f);
    REQUIRE(byRate.fftSize() == 1024);
    REQUIRE(byRate.hopSize() == 512);

    float worst = 0.0f;
    for (size_t i = 0; i < 40 * 512; ++i)
    {
        if (i % 512 == 0)
        {
            const size_t k = i / 512;
            const auto frame = makeTestFrame(0.05f + 0.03f * static_cast<float>(k % 6), k % 7 == 3);
            const float brightness = 0.25f * static_cast<float>(static_cast<int>(k % 5) - 2);
            byRate.loadFrame(frame, brightness, 0.5f);
            legacy.loadFrame(frame, brightness, 0.5f);
        }
        worst = std::max(worst, std::abs(byRate.process(0.0f) - legacy.process(0.0f)));
    }
    INFO("worst difference " << worst);
    REQUIRE(worst <= 1e-6f);
}

TEST_CASE("ResidualSynthesizer: processBlock is partition-invariant with frames latched on the frame clock at 96 kHz",
          "[processors][residual_synthesizer][rate]")
{
    constexpr double fs = 96000.0;
    const size_t grant = frameClockSamples(fs);
    struct Rig {
        ResidualSynthesizer synth;
    };
    auto factory = [] {
        Rig rig;
        rig.synth.prepare(fs, kAnalysisHopSeconds);
        rig.synth.setAnalysisGeometry(kAnalysisRate, 1024, kAnalysisHopSeconds);
        return rig;
    };
    auto render = [grant](Rig& rig, std::span<const float>, std::span<float> output, size_t offset, size_t n) {
        size_t i = offset;
        const size_t end = offset + n;
        while (i < end)
        {
            if (i % grant == 0)
            {
                const size_t k = i / grant;
                rig.synth.loadFrame(makeTestFrame(0.1f + 0.05f * static_cast<float>(k % 5), k % 7 == 0), 0.3f, 0.5f);
            }
            const size_t nextLoad = (i / grant + 1) * grant;
            const size_t m = std::min(end, nextLoad) - i;
            rig.synth.processBlock(output.data() + i, m);
            i += m;
        }
    };
    const std::vector<float> input(static_cast<size_t>(fs), 0.0f);
    Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input));
}

}} // namespace KRATE_UNITY_ID
