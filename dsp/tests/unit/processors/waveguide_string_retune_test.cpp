// ==============================================================================
// Layer 2: Processor Tests - WaveguideString::retune()
//                                        (specs/seraphis-phase4-continuous-body)
// ==============================================================================
// Constitution Principle XII: Test-First Development.
//
// Reference: specs/seraphis-phase4-continuous-body/spec.md   (SC-009c, SC-014)
//            specs/seraphis-phase4-continuous-body/plan.md
//            specs/seraphis-phase4-continuous-body/tasks.md  (T002 registers this TU,
//                                                             T004 fills it in)
//
// SCOPE OF THIS TU: the new pitch-retune entry point added to the SHARED Layer 2
// waveguide_string.h. It is kept out of the existing waveguide_string_test.cpp
// so the amendment's coverage - pitch accuracy after retune, and inertness for
// every pre-existing caller - is attributable on its own.
//
// Requirements exercised here:
//   FR-080  new retune(float), same delay budget expression as noteOn()
//   FR-081  the frozen dispersion cascade is NOT reconfigured
//   FR-082  guards: no-op when !prepared_ or f0 < kMinFrequency
//   FR-083  frequencySmoother_.setTarget (glide), not snapTo
//   FR-084  inert unless called
//   SC-009c pitch within 5 cents over a +/-12 semitone retune
//   SC-014  a render that never calls retune() is unchanged
//
// This TU does NOT inject non-finite values, so it is deliberately NOT listed in
// the -fno-fast-math -fno-finite-math-only source-property block.
// ==============================================================================

#include <krate/dsp/processors/waveguide_string.h>
#include <krate/dsp/processors/impact_exciter.h>
#include <krate/dsp/primitives/fft.h>

#include "artifact_detection.h"
#include "render_fingerprint.h"
#include "reverb_metrics.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr std::size_t kBlockSize = 512;
constexpr std::size_t kFftSize = 8192;

/// Render `numSamples` from an already-excited string in kBlockSize chunks,
/// with no external excitation (the loop free-runs).
[[nodiscard]] std::vector<float> renderFree(WaveguideString& string, std::size_t numSamples)
{
    std::vector<float> out(numSamples, 0.0f);
    for (std::size_t i = 0; i < numSamples; i += kBlockSize) {
        const std::size_t n = std::min(kBlockSize, numSamples - i);
        for (std::size_t k = 0; k < n; ++k)
            out[i + k] = string.process(0.0f);
    }
    return out;
}

[[nodiscard]] double rmsOf(const std::vector<float>& buffer)
{
    if (buffer.empty()) return 0.0;
    double sum = 0.0;
    for (const float s : buffer) {
        const double d = static_cast<double>(s);
        sum += d * d;
    }
    return std::sqrt(sum / static_cast<double>(buffer.size()));
}

/// RMS of the first / last `count` samples of `buffer`.
[[nodiscard]] double rmsOfRange(const std::vector<float>& buffer, std::size_t from, std::size_t count)
{
    double sum = 0.0;
    for (std::size_t i = from; i < from + count; ++i) {
        const double d = static_cast<double>(buffer[i]);
        sum += d * d;
    }
    return std::sqrt(sum / static_cast<double>(count));
}

/// SC-003/SC-009's named estimator: highest-magnitude peak below `maxHz` in an
/// 8192-point Hann-windowed FFT, refined by 3-point parabolic interpolation on
/// the LOG magnitudes. Deliberately not autocorrelation, cepstrum or YIN.
/// @param samples pointer to kFftSize contiguous samples
[[nodiscard]] double estimateFundamentalHz(const float* samples, double sampleRate, double maxHz)
{
    FFT fft;
    fft.prepare(kFftSize);
    REQUIRE(fft.isPrepared());

    std::vector<float> windowed(kFftSize, 0.0f);
    for (std::size_t i = 0; i < kFftSize; ++i) {
        const float phase = 2.0f * std::numbers::pi_v<float>
                          * static_cast<float>(i) / static_cast<float>(kFftSize);
        const float w = 0.5f * (1.0f - std::cos(phase));
        windowed[i] = samples[i] * w;
    }

    std::vector<Complex> spectrum(kFftSize / 2 + 1);
    fft.forward(windowed.data(), spectrum.data());

    const double binHz = sampleRate / static_cast<double>(kFftSize);
    const std::size_t lastBin = kFftSize / 2 - 1;
    std::size_t maxBin = static_cast<std::size_t>(maxHz / binHz);
    maxBin = std::clamp<std::size_t>(maxBin, 2, lastBin);

    std::size_t bestBin = 1;
    float bestMag = -1.0f;
    for (std::size_t b = 1; b <= maxBin; ++b) {
        const float mag = spectrum[b].magnitude();
        if (mag > bestMag) {
            bestMag = mag;
            bestBin = b;
        }
    }

    constexpr float kMagFloor = 1.0e-20f;
    const float left = std::log(std::max(spectrum[bestBin - 1].magnitude(), kMagFloor));
    const float centre = std::log(std::max(spectrum[bestBin].magnitude(), kMagFloor));
    const float right = std::log(std::max(spectrum[bestBin + 1].magnitude(), kMagFloor));
    const float denom = left - 2.0f * centre + right;
    float delta = 0.0f;
    if (std::abs(denom) > 1.0e-12f)
        delta = 0.5f * (left - right) / denom;
    delta = std::clamp(delta, -0.5f, 0.5f);

    return (static_cast<double>(bestBin) + static_cast<double>(delta)) * binHz;
}

[[nodiscard]] double centsError(double detectedHz, double targetHz)
{
    return 1200.0 * std::log2(detectedHz / targetHz);
}

/// The one configuration shared by every case in this file, so the inert
/// fingerprint reference and the pitch case exercise the same string.
void configureTestString(WaveguideString& string)
{
    string.prepare(kSampleRate);
    string.prepareVoice(7u);
    string.setStiffness(0.15f);
    string.setPickPosition(0.22f);
    string.setDecay(8.0f);
    string.setBrightness(0.30f);
}

} // namespace

// =============================================================================
// SC-009c - pitch accuracy across a +/-12 semitone retune (FR-080, FR-081)
// =============================================================================
//
// MEASURED STATUS - READ BEFORE "FIXING". The 5.0-cent bound below is
// SC-009c's, asserted verbatim; it has never been widened, and must not be.
//
// This case initially FAILED, at +5.26 cents (110 Hz) and -8.18 cents (440 Hz),
// while retune() used FR-080's originally-mandated expression
// D = period - 1 - 0.55*dLoss - 0.96*dDisp. That was a defect in the budget,
// not in the bound: noteOn()'s empirical 0.55/0.96 factors, and its outright
// omission of the DC blocker's phase delay, are calibrated for a cascade that
// is re-designed at every onset, and FR-081 freezes the cascade. retune() now
// uses the loop's exact resonance condition,
// D = period - 1 - dLoss - dDisp - dDC (waveguide_string.h, see the long
// comment above retune() for the full derivation and cross-configuration
// measurements). Measured with the estimator below (WSL g++ 13.3 -O2, this
// exact script, naive-DFT stand-in for pffft - same window, same log-magnitude
// parabolic refinement):
//
//   target Hz | old expression | exact budget | noteOn() control (unchanged)
//   ---------------------------------------------------------------------
//      110.00 |    +5.26 cents |  -1.50 cents |   +2.86 cents
//      155.56 |    +1.89       |  -0.47       |   +0.76
//      220.00 |    -0.88       |  -0.32       |   -0.88
//      311.13 |    -4.06       |  +0.25       |   -2.19
//      440.00 |    -8.18       |  +0.17       |   -3.86
//
// Notes that matter if this ever regresses:
//   1. noteOn() is deliberately NOT changed - FR-084/SC-014 require every
//      pre-existing path to stay bit-identical. So retune(220) no longer
//      reproduces noteOn(220) exactly; it lands 0.56 cents closer to nominal.
//   2. The estimator itself is biased about -1.37 cents at 110 Hz and <= 0.5
//      cents at 155-440 Hz (measured on synthetic decaying sinusoids), which is
//      most of the -1.50 above.
//   3. The existing sub-cent cases in waveguide_string_test.cpp ("pitch
//      accuracy at A2/A3/A4") use multi-period AUTOCORRELATION, i.e. the
//      composite waveform's period. SC-009 mandates the FFT first-partial
//      estimator instead, and the two disagree by several cents on this
//      component's output. Do not cross-compare their numbers.
//
// ENERGY CLAUSE - what "within a factor of 4" is measured across, and why.
// tasks.md asks that the retune "must not re-excite and must not kill the
// loop", within a factor of 4. That factor is applied here across the retune
// BOUNDARY - the 0.1 s immediately before against the 0.1 s immediately after -
// not across the whole post-retune second. Over a second the string's own T60
// decay accounts for a ratio of 0.40 all by itself (measured on an identical
// string that is never retuned: 0.406, 0.376, 0.394, 0.399, 0.401), so a
// whole-second form leaves the retune barely 0.6 of the window to move in,
// while permitting a ~10x re-excitation before the ceiling trips. It is lax in
// the direction that matters and marginal in the direction that does not:
// shortening a ringing delay line necessarily orphans the stored waveform
// beyond the new read point, so the 311 -> 440 Hz step (D 139 -> 94, a third of
// the ring) legitimately lands under 0.25 of the previous second.
// Across the boundary the natural decay contributes only 0.99, so the factor of
// 4 tests the retune itself. Measured boundary ratios, every configuration
// probed (44.1/48/96 kHz x stiffness 0..1 x brightness 0..1 x base 110/220/440,
// WSL g++ 13.3 -O2): min 0.587, max 1.008 - i.e. >= 2.1x margin at the floor
// and >= 4x at the ceiling.
TEST_CASE("WaveguideString_RetunePitchAccuracy")
{
    // 0.1 s of natural decay is a ratio of ~0.99 here, so the factor-of-4
    // window measures the retune's own energy step and nothing else.
    const std::size_t kBoundaryWindow = static_cast<std::size_t>(kSampleRate * 0.1);

    WaveguideString string;
    configureTestString(string);
    string.noteOn(220.0f, 1.0f);

    // Let the onset settle before the first retune.
    auto previous = renderFree(string, static_cast<std::size_t>(kSampleRate * 0.5));
    REQUIRE(rmsOf(previous) > 0.0);

    // +/-12 semitones about the noteOn() pitch.
    const std::array<double, 5> targets{110.0, 155.56, 220.0, 311.13, 440.0};

    for (const double target : targets) {
        const double beforeRms = rmsOfRange(previous, previous.size() - kBoundaryWindow, kBoundaryWindow);

        string.retune(static_cast<float>(target));

        const auto segment = renderFree(string, static_cast<std::size_t>(kSampleRate));
        const double afterRms = rmsOfRange(segment, 0, kBoundaryWindow);

        // The retune must neither re-excite the loop nor kill it.
        INFO("target=" << target << " boundary rms " << beforeRms << " -> " << afterRms
             << " (ratio " << afterRms / beforeRms << "), full-second rms=" << rmsOf(segment));
        REQUIRE(rmsOf(segment) > 0.0);
        REQUIRE(afterRms <= beforeRms * 4.0);
        REQUIRE(afterRms >= beforeRms * 0.25);

        // Estimate from the tail of the post-retune second.
        const float* tail = segment.data() + (segment.size() - kFftSize);
        const double detected = estimateFundamentalHz(tail, kSampleRate, 1.5 * target);
        const double cents = centsError(detected, target);
        INFO("detected=" << detected << " Hz, error=" << cents << " cents");
        REQUIRE(std::abs(cents) <= 5.0);

        previous = segment;
    }
}

// =============================================================================
// FR-082 - guards
// =============================================================================
TEST_CASE("WaveguideString_RetuneGuards")
{
    SECTION("retune() before prepare() is a no-op")
    {
        WaveguideString string;
        string.retune(440.0f);
        REQUIRE_FALSE(string.isPrepared());
        REQUIRE(string.process(0.0f) == 0.0f);
    }

    SECTION("retune() below kMinFrequency leaves the pitch alone")
    {
        WaveguideString string;
        configureTestString(string);
        string.noteOn(220.0f, 1.0f);
        (void)renderFree(string, static_cast<std::size_t>(kSampleRate * 0.25));

        string.retune(5.0f); // < kMinFrequency (20 Hz) -> ignored

        const auto after = renderFree(string, static_cast<std::size_t>(kSampleRate * 0.5));
        const float* tail = after.data() + (after.size() - kFftSize);
        const double detected = estimateFundamentalHz(tail, kSampleRate, 1.5 * 220.0);
        INFO("detected=" << detected << " Hz after a sub-minimum retune");
        REQUIRE(std::abs(centsError(detected, 220.0)) <= 5.0);
    }
}

// =============================================================================
// SC-014 / FR-084 - the amendment is inert unless called
// =============================================================================
//
// OQ-B, option (a): the reference below was captured by rendering this exact
// script against the PRE-amendment header (before retune() existed) during the
// implementation session, under WSL g++ 13.3, -std=c++20 -O2. It is NOT a
// bit-exact float golden - it is a RenderFingerprint (4 aggregate metrics plus
// 32 evenly spaced checkpoints), which is precisely what
// tests/test_helpers/render_fingerprint.h exists for.
//
// TOLERANCE NOTE - a deliberate deviation from the helper's DEFAULT constants,
// backed by measurement rather than preference. kMetricTolerance (1e-5) and
// kSampleTolerance (1e-4) were measured on the phaser/flanger renders, which
// are INPUT-DRIVEN: their phase is locked to the stimulus, so cross-toolchain
// spread stays around 2.9e-5. This render is a FREE-RUNNING resonator started
// from a stochastic noise burst, so a 1-ULP difference in the excitation
// shaping perturbs the entire trajectory. Measured this session on this exact
// script, g++ -O2 vs g++ -O3 -ffast-math (the flags the macOS CI leg uses):
//
//   render length | worst metric rel err | worst checkpoint abs err
//   -------------------------------------------------------------
//   0.25 s        |              6.0e-6  |                 2.08e-4
//   0.50 s        |              8.5e-6  |                 2.08e-4
//   1.00 s        |              7.1e-6  |                 9.25e-5
//   2.00 s        |              8.8e-6  |                 9.25e-5
//
// clang++ -O2 matched g++ -O2 exactly (0.0 on every quantity). The DEFAULT
// kSampleTolerance would therefore pass at 2 s with only 8 % margin and fail
// outright at 0.25 s: it is not a portable bound for this render. The bounds
// below are ~11x the measured spread, and stay three orders of magnitude
// tighter than any real behavioural change - if retune() were ever reached on
// this path, or if an existing member's behaviour moved, the render changes by
// O(0.1), not by 1e-3.
//
// Option (b) - structural containment - is carried by the header diff (a single
// inserted method, no existing member touched) and by the unedited consumer
// suites: dsp_processors_tests, innexus_tests and membrum_tests.
namespace {
constexpr double kInertMetricTolerance = 1.0e-4;
constexpr float kInertSampleTolerance = 1.0e-3f;
} // namespace

TEST_CASE("WaveguideString_RetuneIsInert")
{
    // Re-captured 2026-12-09 (block-rate audit T5.59, user ruling 2026-12-08):
    // at this 48 kHz rate the default Linear read is now the allpass tap plus
    // the section matched to the 44.1 kHz read, so the render moved (worst
    // metric rel err 0.080, checkpoint[0] 0.126778 -> 0.200870). Captured from
    // the MSVC Release build; the purpose (retune() inert unless called) and
    // the tolerances are unchanged. Previous reference: rms 0.1436508833, peak
    // 0.9972609282, meanAbs 0.09595044019, totalVariation 1191.300687.
    // Re-captured 2026-12-09 (block-rate audit T5.67): above 44.1 kHz noteOn's
    // noise burst is now the 44.1 kHz burst resampled linearly onto the loop,
    // so this 48 kHz render moved again (worst metric rel err 0.120,
    // checkpoint[1] -0.001179 -> 0.874918). Captured from the MSVC Release
    // build; purpose and tolerances unchanged. Previous reference: rms
    // 0.1418473466, peak 0.9949074984, meanAbs 0.09531708182, totalVariation
    // 1286.976343.
    // Re-captured 2026-12-10 (block-rate audit T6.19, user ruling 2026-12-10):
    // noteOn()'s loop budget and the dispersion design are now evaluated in
    // double, so the fast-math build reads the budget the IEEE build reads;
    // MSVC's own render moved (worst metric rel err 1.63e-4, totalVariation
    // 1441.458813 -> 1441.223581). Captured from the MSVC Release build;
    // purpose and tolerances unchanged. Previous reference: rms 0.1552411833,
    // peak 0.9994250536, meanAbs 0.1025008298, totalVariation 1441.458813.
    // Re-captured 2026-12-11 (block-rate audit T9.60, user ruling run24-T9.60-r1):
    // above 44.1 kHz noteOn's noise burst is now the 44.1 kHz burst resampled
    // band-limited (windowed sinc) onto the loop, so this 48 kHz render moved
    // (worst metric rel err 0.0267, checkpoint[1] 0.874904 -> 0.839796).
    // Captured from the MSVC Release build; purpose and tolerances unchanged.
    // Previous reference: rms 0.1552385758, peak 0.9995148182, meanAbs
    // 0.1024983174, totalVariation 1441.223581.
    TestUtils::RenderFingerprint reference;
    reference.rms = 0.1522296062;
    reference.peak = 0.9979626536;
    reference.meanAbs = 0.09976643816;
    reference.totalVariation = 1459.69025;
    reference.checkpoints = {
        -0.0649946555f,  0.839796484f,    -0.181128904f,  0.416767865f,
        -0.240487218f,   0.0161372516f,   -0.344056576f,  -0.153824151f,
        0.337671489f,    -0.166891962f,   0.0899614096f,  -0.159763634f,
        0.131435037f,    0.0405178815f,   -0.108515672f,  -0.00591796311f,
        0.00692141009f,  -0.00399949076f, -0.106469773f,  0.070861727f,
        0.0145087522f,   0.0622041821f,   -0.0654596612f, 0.0116228219f,
        0.0210952181f,   -0.0409121923f,  -0.0223541223f, -0.00667120563f,
        0.0796964541f,   -0.0543874986f,  0.015785981f,   -0.0161937345f};

    WaveguideString string;
    configureTestString(string);
    string.noteOn(220.0f, 1.0f);

    // 2 s, never calling retune().
    const auto render = renderFree(string, static_cast<std::size_t>(kSampleRate * 2.0));
    const auto actual = TestUtils::fingerprintRender(render);
    const auto comparison = TestUtils::compareFingerprints(actual, reference);

    INFO("worst metric rel err = " << comparison.worstMetricRelativeError
         << ", worst checkpoint abs err = " << comparison.worstSampleError
         << " (" << comparison.detail << ")");
    REQUIRE(comparison.worstMetricRelativeError <= kInertMetricTolerance);
    REQUIRE(comparison.worstSampleError <= kInertSampleTolerance);
}

// =============================================================================
// Opt-in allpass loop read (Membrum audit T4.2: MB-208, MB-211)
// =============================================================================
//
// setLoopInterpolation(Allpass) reads the loop through a first-order allpass
// (unity gain at every frequency) and sets the loop length from the exact
// resonance budget. The default (Linear) path is pinned by
// WaveguideString_RetuneIsInert above and stays bit-identical.
namespace {

/// Configure a string the way every allpass-loop case does.
void configureAllpassString(WaveguideString& string, double sampleRate, float brightness)
{
    string.prepare(sampleRate);
    string.prepareVoice(7u);
    string.setLoopInterpolation(WaveguideString::LoopInterpolation::Allpass);
    string.setStiffness(0.0f);
    string.setPickPosition(0.3f);
    string.setDecay(4.0f);
    string.setBrightness(brightness);
}

/// Schroeder T60 of one octave band of `x`, from energies per 10 ms hop.
[[nodiscard]] double octaveBandT60(const std::vector<float>& x, double sampleRate, double centreHz)
{
    auto band = TestUtils::makeOctaveBand(sampleRate, centreHz);
    const auto hop = static_cast<std::size_t>(std::lround(sampleRate * 0.01));
    std::vector<double> energy;
    energy.reserve(x.size() / hop + 1);
    double acc = 0.0;
    std::size_t inHop = 0;
    for (const float s : x) {
        const double y = static_cast<double>(band.process(s));
        acc += y * y;
        if (++inHop == hop) {
            energy.push_back(acc);
            acc = 0.0;
            inHop = 0;
        }
    }
    return TestUtils::schroederT60(energy, static_cast<double>(hop) / sampleRate);
}

/// The estimator's own error, in cents, on an exact sinusoid at `targetHz`
/// decaying with `t60` seconds, over the same kFftSize window. Note 2 above
/// measured this bias at -1.37 cents at 110 Hz / 48 kHz; it grows with the
/// bin width (11.7 Hz at 96 kHz), so it is subtracted before comparing the
/// string with a 2-cent bar.
[[nodiscard]] double estimatorBiasCents(double targetHz, double sampleRate, double t60)
{
    std::vector<float> tone(kFftSize, 0.0f);
    const double k = std::log(1000.0) / t60;
    for (std::size_t i = 0; i < kFftSize; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        tone[i] = static_cast<float>(std::exp(-k * t)
                                     * std::sin(2.0 * std::numbers::pi * targetHz * t));
    }
    return centsError(estimateFundamentalHz(tone.data(), sampleRate, 1.5 * targetHz), targetHz);
}

} // namespace

TEST_CASE("WaveguideString_AllpassLoop_FlatLoopGainAtEveryFraction",
          "[waveguide_string][allpass_loop]")
{
    // MB-208: with the linear read the 10th harmonic of an f0 near 800 Hz rang
    // 0.108-0.161 s at every non-integer loop length (4.475 s at f0 800, an
    // integer loop), and the fundamental 2.54-3.49 s, against 4 s set.
    constexpr double kFs = 48000.0;
    const std::array<float, 8> f0s{790.0f, 795.0f, 800.0f, 805.0f,
                                   810.0f, 815.0f, 820.0f, 826.0f};
    for (const float f0 : f0s) {
        WaveguideString string;
        configureAllpassString(string, kFs, 0.0f);
        string.noteOn(f0, 1.0f);
        const auto render = renderFree(string, static_cast<std::size_t>(kFs * 6.0));

        const double t60High = octaveBandT60(render, kFs, 8000.0);
        const double t60Fund = octaveBandT60(render, kFs, static_cast<double>(f0));
        INFO("f0 = " << f0 << " Hz: 8 kHz band T60 = " << t60High
             << " s, fundamental band T60 = " << t60Fund << " s (set 4 s)");
        CHECK(t60High >= 4.0 * 0.85);
        CHECK(t60High <= 4.0 * 1.15);
        CHECK(t60Fund >= 4.0 * 0.90);
        CHECK(t60Fund <= 4.0 * 1.10);
    }
}

TEST_CASE("WaveguideString_AllpassLoop_TuningWithin2Cents",
          "[waveguide_string][allpass_loop]")
{
    // MB-211: noteOn's empirical budget left the fundamental up to +11.9
    // cents sharp of f0 (80 Hz, the uncorrected DC-blocker lead).
    const std::array<double, 3> rates{44100.0, 48000.0, 96000.0};
    const std::array<float, 3> brightnesses{1.0f, 0.5f, 0.0f};
    const std::array<double, 5> sizes{0.0, 0.3, 0.5, 0.7, 1.0};
    for (const double fs : rates) {
        for (const float brightness : brightnesses) {
            for (const double size : sizes) {
                const double target = 800.0 * std::pow(0.1, size);
                WaveguideString string;
                configureAllpassString(string, fs, brightness);
                // 0.25: Membrum's loop headroom, so the junction stays below
                // the in-loop soft clip and the loop is linear.
                string.noteOn(static_cast<float>(target), 0.25f);
                const auto render = renderFree(string, static_cast<std::size_t>(fs * 0.6));
                const float* tail = render.data() + (render.size() - kFftSize);
                const double detected = estimateFundamentalHz(tail, fs, 1.5 * target);
                const double raw = centsError(detected, target);
                const double bias = estimatorBiasCents(target, fs, 4.0);
                const double cents = raw - bias;
                INFO("fs = " << fs << ", brightness = " << brightness << ", size = " << size
                     << ": target " << target << " Hz, detected " << detected
                     << " Hz, raw " << raw << " cents, estimator bias " << bias
                     << " cents, error " << cents << " cents");
                CHECK(std::abs(cents) <= 2.0);
            }
        }
    }
}

TEST_CASE("WaveguideString_AllpassLoop_RetuneGlideIsClickFree",
          "[waveguide_string][allpass_loop]")
{
    // A retune steps the allpass coefficient; makeAllpassTap keeps |a| <= 1/3,
    // so the transient dies within a few samples (T4.3 relies on this).
    constexpr std::size_t kStep = 64;
    const std::size_t glideSamples = static_cast<std::size_t>(kSampleRate * 0.12); // 5760
    const std::size_t steps = glideSamples / kStep;                                 // 90

    WaveguideString string;
    configureAllpassString(string, kSampleRate, 0.5f);
    string.noteOn(800.0f, 0.25f);

    std::vector<float> out;
    const auto pre = renderFree(string, static_cast<std::size_t>(kSampleRate * 0.1));
    out.insert(out.end(), pre.begin(), pre.end());
    for (std::size_t k = 1; k <= steps; ++k) {
        const double f = 800.0 * std::pow(100.0 / 800.0, static_cast<double>(k)
                                                             / static_cast<double>(steps));
        string.retune(static_cast<float>(f));
        for (std::size_t i = 0; i < kStep; ++i)
            out.push_back(string.process(0.0f));
    }
    const auto hold = renderFree(string, static_cast<std::size_t>(kSampleRate * 0.4));
    out.insert(out.end(), hold.begin(), hold.end());

    TestUtils::ClickDetectorConfig clickConfig{
        .sampleRate = static_cast<float>(kSampleRate),
        .frameSize = 512,
        .hopSize = 256,
        .detectionThreshold = 5.0f,
        .energyThresholdDb = -60.0f,
        .mergeGap = 5};
    TestUtils::ClickDetector detector(clickConfig);
    detector.prepare();
    // Skip the first 50 ms: the noise burst's onset is not the glide.
    const auto skip = static_cast<std::size_t>(kSampleRate * 0.05);
    const auto clicks = detector.detect(out.data() + skip, out.size() - skip);
    INFO("clicks detected during the 800 -> 100 Hz glide: " << clicks.size());
    CHECK(clicks.empty());

    // The hold after the glide reads 100 Hz (the estimator needs kFftSize
    // samples, about 171 ms, all of them after the glide ended).
    const float* tail = out.data() + (out.size() - kFftSize);
    const double detected = estimateFundamentalHz(tail, kSampleRate, 150.0);
    const double cents = centsError(detected, 100.0);
    INFO("detected " << detected << " Hz after the glide, error " << cents << " cents");
    CHECK(std::abs(cents) <= 5.0);
}

TEST_CASE("WaveguideString_AllpassLoop_GlideOfALosslessBrightStringIsClickFree",
          "[waveguide_string][allpass_loop]")
{
    // Membrum audit T4.3 (MB-210): Membrum's pitch envelope glides a String of
    // Material 1 (brightness 0: the loop keeps every partial up to Nyquist)
    // while its Impulse exciter, whose pinking filter peaks at Nyquist, is
    // still striking. A first-order allpass read is exact only well below
    // Nyquist: its phase delay at Nyquist is a whole sample for every
    // coefficient, so while the read moves the content near Nyquist jumps a
    // sample at every crossing of the tap's fraction, and the lossless loop
    // recirculates each jump. The glide above (brightness 0.5) loses that
    // content within a few periods; this one keeps it.
    constexpr std::size_t kGrid = 32;  // Membrum's control grid
    const auto glideSamples = static_cast<std::size_t>(kSampleRate * 0.12);  // 5760
    const std::size_t total = static_cast<std::size_t>(kSampleRate * 0.4);

    WaveguideString string;
    configureAllpassString(string, kSampleRate, 0.0f);
    string.setDecay(2.0f);
    string.noteOn(800.0f, 0.0f);  // no noise burst: the exciter strikes the loop

    // Membrum's Impulse exciter at velocity 1 (impulse_exciter.h), scaled by
    // Membrum's loop headroom (0.25).
    ImpactExciter exciter;
    exciter.prepare(kSampleRate, 1u);
    exciter.trigger(1.0f, 0.8f, 0.3f, 0.4f, 0.0f, 0.0f);

    std::vector<float> out;
    out.reserve(total);
    for (std::size_t n = 0; n < total; ++n) {
        if (n > 0 && n % kGrid == 0 && n <= glideSamples) {
            const double f = 800.0 * std::pow(100.0 / 800.0, static_cast<double>(n)
                                                                 / static_cast<double>(glideSamples));
            string.retune(static_cast<float>(f));
            string.snapSmoothers();
        }
        out.push_back(string.process(0.25f * exciter.process(0.0f)));
    }

    TestUtils::ClickDetectorConfig clickConfig{
        .sampleRate = static_cast<float>(kSampleRate),
        .frameSize = 512,
        .hopSize = 256,
        .detectionThreshold = 5.0f,
        .energyThresholdDb = -60.0f,
        .mergeGap = 5};
    TestUtils::ClickDetector detector(clickConfig);
    detector.prepare();
    const auto clicks = detector.detect(out.data(), out.size());
    INFO("clicks detected in the 400 ms from the strike: " << clicks.size()
         << (clicks.empty() ? "" : ", first at sample ")
         << (clicks.empty() ? std::size_t{0} : clicks.front().sampleIndex));
    CHECK(clicks.empty());
}

}} // namespace KRATE_UNITY_ID
