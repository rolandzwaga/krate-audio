// ==============================================================================
// Layer 0: Core Utility Tests - Rate Reference
// ==============================================================================
// Block-rate audit T2.1 (specs/block-rate-audit/shared-design.md section 2.10):
// the laws that bring a quantity voiced at 44.1 kHz to the running rate.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/rate_reference.h>

// SINGLE OWNER OF THE GLOBAL operator new/delete REPLACEMENTS FOR
// dsp_core_tests (T5.60: the fitter's no-allocation case); the allocation case
// checks that the counter is armed before it asserts zero.
#include <allocation_detector.h>
#include <allocation_operator_overrides.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::array<double, 6> kRates = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

/// Kellet's published poles, as PinkNoiseFilter holds them (float).
constexpr std::array<float, 6> kKelletPoles = {0.99886f, 0.99332f, 0.96900f,
                                               0.86650f, 0.55000f, -0.7616f};

/// The -63 % step-response time, in seconds, of y += a (x - y) at fs, measured
/// by running the recursion and interpolating the crossing geometrically
/// between the two samples that bracket it (exact for the recursion's
/// geometric decay of 1 - y).
double stepResponseTimeSeconds(double a, double fs) {
    const double target = 1.0 - std::exp(-1.0);
    double y = 0.0;
    double prev = 0.0;
    int n = 0;
    while (y < target && n < 10000000) {
        prev = y;
        y += a * (1.0 - y);
        ++n;
    }
    const double rPrev = 1.0 - prev;   // residual at sample n - 1
    const double rNow = 1.0 - y;       // residual at sample n
    const double rTarget = 1.0 - target;
    const double frac = std::log(rPrev / rTarget) / std::log(rPrev / rNow);
    return (static_cast<double>(n - 1) + frac) / fs;
}

/// fdn_reverb.h's Jot damping coefficient (its updateParameters lines, before
/// the 0.001 floor of filterCoeffs_), recomputed here in float as it runs there.
double fdnJotCoeff(float t60dc, float t60nyq, float loopSeconds) {
    const float sr = 44100.0f;
    const float loopSamples = loopSeconds * sr;
    const float gDC = std::pow(10.0f, -3.0f * loopSamples / (t60dc * sr));
    const float gNyq = std::pow(10.0f, -3.0f * loopSamples / (t60nyq * sr));
    float ratio = (gDC > 1e-10f) ? (gNyq / gDC) : 1.0f;
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    const float coeff = 2.0f * ratio / (1.0f + ratio);
    return static_cast<double>(coeff);
}

} // namespace

TEST_CASE("RateReference_IdentityAt44k1", "[core][rate_reference]") {
    CHECK(kVoicingReferenceRateHz == 44100.0);
    CHECK(kVoicingReferenceNyquistHz == 22050.0);
    CHECK(rateScaledPow2(1024, 44100.0) == 1024u);
    CHECK(referenceScaledSamples(512.0, 44100.0) == 512);
    for (const float p : kKelletPoles) {
        const double pd = static_cast<double>(p);
        CHECK(onePolePoleAtRate(pd, 44100.0) == pd);
    }
    for (const double a : {0.001, 0.01, 0.1, 0.3, 0.5, 0.9, 0.999}) {
        CHECK(onePoleCoeffAtRate(a, 44100.0) == a);
    }
    CHECK(whiteNoiseDensityGain(44100.0) == 1.0);
    CHECK(static_cast<float>(whiteNoiseDensityGain(44100.0)) == 1.0f);
    CHECK(whiteNoiseDensityGain(48000.0, 48000.0) == 1.0);
    CHECK(hzAtReferenceNyquist(1.0) == 22050.0);
    CHECK(hzAtReferenceNyquist(0.5) == 11025.0);
}

TEST_CASE("RateReference_Pow2Table", "[core][rate_reference]") {
    constexpr std::array<std::size_t, 6> expected = {1024, 1024, 2048, 2048, 4096, 4096};
    for (std::size_t i = 0; i < kRates.size(); ++i) {
        INFO("fs = " << kRates[i]);
        CHECK(rateScaledPow2(1024, kRates[i]) == expected[i]);
    }
    // Below the reference the size shrinks by octaves, never below 1.
    CHECK(rateScaledPow2(1024, 22050.0) == 512u);
    CHECK(rateScaledPow2(1, 22050.0) == 1u);
}

TEST_CASE("RateReference_ReferenceScaledSamples", "[core][rate_reference]") {
    constexpr std::array<std::int64_t, 6> expected = {100, 109, 200, 218, 400, 435};
    for (std::size_t i = 0; i < kRates.size(); ++i) {
        INFO("fs = " << kRates[i]);
        CHECK(referenceScaledSamples(100.0, kRates[i]) == expected[i]);
    }
}

TEST_CASE("RateReference_OnePoleKeepsTimeConstant", "[core][rate_reference]") {
    for (const double a : {0.01, 0.1, 0.5}) {
        const double tRef = stepResponseTimeSeconds(a, 44100.0);
        for (const double fs : kRates) {
            const double aAtRate = onePoleCoeffAtRate(a, fs);
            const double t = stepResponseTimeSeconds(aAtRate, fs);
            INFO("a = " << a << ", fs = " << fs << ", a' = " << aAtRate << ", t = " << t
                        << " s, t(44.1k) = " << tRef << " s");
            CHECK(std::fabs(t - tRef) <= 0.01 * tRef);
        }
    }
}

TEST_CASE("RateReference_PinkPolesUnchanged", "[core][rate_reference]") {
    for (const double fs : kRates) {
        for (const float p : kKelletPoles) {
            const double aRef = static_cast<double>(p);
            // PinkNoiseFilter::prepare's expression before T2.1.
            const double mag = std::pow(std::fabs(aRef), 44100.0 / fs);
            const double expected = (aRef < 0.0) ? -mag : mag;
            INFO("fs = " << fs << ", pole = " << aRef);
            CHECK(std::fabs(onePolePoleAtRate(aRef, fs) - expected) <= 1e-12);
        }
    }
}

TEST_CASE("RateReference_OutOfDomainIsFinite", "[core][rate_reference]") {
    const std::array<double, 4> rates = {0.0, -1.0, 44100.0, 192000.0};
    for (const double fs : rates) {
        INFO("fs = " << fs);
        for (const double p : {-2.0, 2.0, -1.0, 1.0, 0.0}) {
            const double r = onePolePoleAtRate(p, fs);
            CHECK(detail::isFinite(r));
            CHECK(r >= -1.0);
            CHECK(r <= 1.0);
        }
        for (const double a : {-1.0, 2.0, 0.0, 1.0}) {
            const double r = onePoleCoeffAtRate(a, fs);
            CHECK(detail::isFinite(r));
            CHECK(r >= 0.0);
            CHECK(r <= 1.0);
        }
        const double g = whiteNoiseDensityGain(fs);
        CHECK(detail::isFinite(g));
        CHECK(g > 0.0);
        const double g2 = whiteNoiseDensityGain(48000.0, fs);
        CHECK(detail::isFinite(g2));
        CHECK(g2 > 0.0);
        CHECK(rateScaledPow2(1024, fs) >= 1u);
        CHECK(referenceScaledSamples(100.0, fs) >= 0);
        for (const double t60 : {0.0, -1.0, 1.0}) {
            for (const double loop : {0.0, -1.0, 0.05}) {
                const double j = jotDampingCoeff(t60, t60, loop, fs);
                CHECK(detail::isFinite(j));
                CHECK(j >= 0.0);
                CHECK(j <= 1.0);
                const double j2 = jotDampingCoeff(1.0, t60, loop, fs);
                CHECK(detail::isFinite(j2));
                CHECK(j2 >= 0.0);
                CHECK(j2 <= 1.0);
            }
        }
    }
}

TEST_CASE("RateReference_JotMatchesFdnAt44k1", "[core][rate_reference]") {
    for (const float t60dc : {0.5f, 3.0f, 10.0f}) {
        for (const float damping : {0.0f, 0.5f, 1.0f}) {
            const float t60nyq = t60dc * std::pow(0.05f, damping);
            for (const float loop : {0.01f, 0.05f}) {
                INFO("t60Dc = " << t60dc << ", damping = " << damping << ", loop = " << loop);
                const double a44 = jotDampingCoeff(t60dc, t60nyq, loop, 44100.0);
                CHECK(std::fabs(a44 - fdnJotCoeff(t60dc, t60nyq, loop)) <= 1e-6);
            }
        }
    }
}

// BR-044 ruling (2026-12-09): away from 44.1 kHz the Jot coefficient keeps the
// 44.1 kHz filter's |H| at 11.025 kHz (half the reference Nyquist), not its
// corner in Hz; a44 = 0 and no damping are branches, never NaN.
TEST_CASE("RateReference_JotMagnitudeMatchAt11k025", "[core][rate_reference]") {
    constexpr double kPiD = 3.141592653589793;
    // |H|^2 = a^2 / (1 - 2 b cos w + b^2) = a^2 / (a^2 + 4 b sin^2(w / 2)),
    // the second form free of cancellation when a is small.
    const auto magDb = [&](double a, double fs) {
        const double b = 1.0 - a;
        const double sh = std::sin(kPiD * 11025.0 / fs);
        return 10.0 * std::log10(a * a / (a * a + 4.0 * b * sh * sh));
    };
    for (const float t60dc : {0.5f, 3.0f, 10.0f}) {
        for (const float damping : {0.1f, 0.5f, 1.0f}) {
            const float t60nyq = t60dc * std::pow(0.05f, damping);
            for (const float loop : {0.01f, 0.05f}) {
                const double a44 = jotDampingCoeff(t60dc, t60nyq, loop, 44100.0);
                for (const double fs : {48000.0, 96000.0, 192000.0}) {
                    INFO("t60Dc = " << t60dc << ", damping = " << damping << ", loop = " << loop
                                    << ", fs = " << fs);
                    const double a = jotDampingCoeff(t60dc, t60nyq, loop, fs);
                    REQUIRE(detail::isFinite(a));
                    CHECK(a > 0.0);
                    CHECK(a <= 1.0);
                    CHECK(std::fabs(magDb(a, fs) - magDb(a44, 44100.0)) <= 1e-6);
                }
            }
        }
    }

    // Edges: a44 = 0 (ratio 0), a44 = 1 (damping 0) and a44 just below 1.
    for (const double fs : {0.0, 1.0, 11025.0, 22050.0, 48000.0, 96000.0, 192000.0, 1e9}) {
        INFO("fs = " << fs);
        const double zero = jotDampingCoeff(10.0, 1e-9, 0.05, fs);
        CHECK(zero == 0.0);
        const double one = jotDampingCoeff(3.0, 3.0, 0.05, fs);
        CHECK(one == 1.0);
        // q below the branch's epsilon, and just above it.
        for (const double eps : {1e-12, 1e-9}) {
            const double nearOne = jotDampingCoeff(3.0, 3.0 * (1.0 - eps), 0.05, fs);
            REQUIRE(detail::isFinite(nearOne));
            CHECK(nearOne >= 0.0);
            CHECK(nearOne <= 1.0);
            // Outside the supported rates only finiteness is asked: at 11.025 kHz
            // the match frequency aliases to DC, where every one-pole has |H| = 1,
            // and at 1 GHz it sits so near DC that the match needs a real low-pass.
            if (fs >= 44100.0 && fs <= 192000.0)
                CHECK(nearOne >= 1.0 - 1e-6);
        }
    }
}

// =============================================================================
// fitSectionToReference (block-rate audit T5.60, shared-design 2.24)
// =============================================================================

namespace {

constexpr double kPiD = 3.141592653589793;
constexpr std::array<double, 5> kFitRates = {48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
/// The brief's bar: within 0.05 dB of the target from fLow to the corner.
constexpr double kFitBarDb = 0.05;

/// |H| of the impulse-invariant one-pole y = (1 - p) x + p y[n-1],
/// p = exp(-2 pi fc / rate), at f.
double onePoleLowpassMag(double fc, double rate, double f) {
    const double p = std::exp(-2.0 * kPiD * fc / rate);
    const double w = 2.0 * kPiD * f / rate;
    return (1.0 - p) / std::sqrt(1.0 + p * p - 2.0 * p * std::cos(w));
}

/// |H| of biquad.h's RBJ notch (FilterType::Notch) at f.
double rbjNotchMag(double f0, double q, double rate, double f) {
    const double w0 = 2.0 * kPiD * f0 / rate;
    const double alpha = std::sin(w0) / (2.0 * q);
    const double c = std::cos(w0);
    const double w = 2.0 * kPiD * f / rate;
    const double numRe = 1.0 - 2.0 * c * std::cos(w) + std::cos(2.0 * w);
    const double numIm = 2.0 * c * std::sin(w) - std::sin(2.0 * w);
    const double denRe = (1.0 + alpha) - 2.0 * c * std::cos(w) + (1.0 - alpha) * std::cos(2.0 * w);
    const double denIm = 2.0 * c * std::sin(w) - (1.0 - alpha) * std::sin(2.0 * w);
    return std::sqrt((numRe * numRe + numIm * numIm) / (denRe * denRe + denIm * denIm));
}

/// Profundum's residual notch set (OversampledResidualPath::kNotchRatios / kNotchQs:
/// 0.50 / 0.52 / 0.55 x fs, Q 1.5 / 2 / 1.5) running at 2 fs, at f.
double residualNotchSetMag(double fs, double f) {
    return rbjNotchMag(0.50 * fs, 1.5, 2.0 * fs, f) * rbjNotchMag(0.52 * fs, 2.0, 2.0 * fs, f) *
           rbjNotchMag(0.55 * fs, 1.5, 2.0 * fs, f);
}

/// A linear fractional read's damping at 44.1 kHz: |(1 - d) + d e^-jw|.
double linearReadMag(double d, double f) {
    const double w = 2.0 * kPiD * f / 44100.0;
    const double re = (1.0 - d) + d * std::cos(w);
    const double im = -d * std::sin(w);
    return std::sqrt(re * re + im * im);
}

/// |H_fit| at f for a section running at fs.
double sectionMag(const ReferenceSectionFit& s, double fs, double f) {
    const double w = 2.0 * kPiD * f / fs;
    const double nRe = s.b0 + s.b1 * std::cos(w) + s.b2 * std::cos(2.0 * w);
    const double nIm = -(s.b1 * std::sin(w) + s.b2 * std::sin(2.0 * w));
    const double dRe = 1.0 + s.a1 * std::cos(w) + s.a2 * std::cos(2.0 * w);
    const double dIm = -(s.a1 * std::sin(w) + s.a2 * std::sin(2.0 * w));
    return std::sqrt((nRe * nRe + nIm * nIm) / (dRe * dRe + dIm * dIm));
}

/// The largest pole magnitude of 1 + a1 z^-1 + a2 z^-2.
double poleRadius(const ReferenceSectionFit& s) {
    const double disc = s.a1 * s.a1 - 4.0 * s.a2;
    if (disc >= 0.0) {
        const double sq = std::sqrt(disc);
        return 0.5 * std::max(std::fabs(-s.a1 + sq), std::fabs(-s.a1 - sq));
    }
    return std::sqrt(std::max(s.a2, 0.0));
}

struct FitMeasure {
    double maxErrorDb = 0.0;   ///< max |20 log10(|H_fs H_fit| / target)| on [fLow, fHigh], 2000 log points
    double maxOverDb = 0.0;    ///< max of the total response above fHigh re the band's largest target
};

template <class Target, class Current>
FitMeasure measureFit(const ReferenceSectionFit& s, Target target, Current current, double fs, double fLow,
                      double fHigh) {
    FitMeasure m;
    double maxTargetDb = -1000.0;
    constexpr int kN = 2000;
    for (int i = 0; i < kN; ++i) {
        const double f = fLow * std::pow(fHigh / fLow, static_cast<double>(i) / (kN - 1));
        const double t = target(f);
        maxTargetDb = std::max(maxTargetDb, 20.0 * std::log10(t));
        const double e = 20.0 * std::log10(sectionMag(s, fs, f) * current(f) / t);
        m.maxErrorDb = std::max(m.maxErrorDb, std::fabs(e));
    }
    m.maxOverDb = -1000.0;
    for (int i = 1; i <= kN; ++i) {
        const double f = fHigh + (0.4995 * fs - fHigh) * static_cast<double>(i) / kN;
        const double total = 20.0 * std::log10(sectionMag(s, fs, f) * std::max(current(f), 1e-9));
        m.maxOverDb = std::max(m.maxOverDb, total - maxTargetDb);
    }
    return m;
}

double nanFromBits() {
    volatile std::uint64_t bits = 0x7FF8000000000000ull;
    return std::bit_cast<double>(static_cast<std::uint64_t>(bits));
}

bool fitIsFinite(const ReferenceSectionFit& s) {
    return detail::isFinite(s.b0) && detail::isFinite(s.b1) && detail::isFinite(s.b2) &&
           detail::isFinite(s.a1) && detail::isFinite(s.a2) && detail::isFinite(s.maxErrorDb);
}

} // namespace

TEST_CASE("RateReference_FitOnePoleLowpassTo44k1", "[core][rate_reference][section_fit]") {
    // T5.51's case: the 44.1 kHz impulse-invariant one-pole, refitted at fs up
    // to its 22.05 kHz corner. A second-order section (see the report: a first
    // order one cannot meet 0.05 dB above 48 kHz at this corner).
    for (const double fc : {2000.0, 8000.0, 16000.0}) {
        auto target = [fc](double f) { return onePoleLowpassMag(fc, 44100.0, f); };
        auto current = [](double) { return 1.0; };
        for (const double fs : kFitRates) {
            const ReferenceSectionFit s = fitSectionToReference(target, current, fs, 20.0, 22050.0, 2);
            const FitMeasure m = measureFit(s, target, current, fs, 20.0, 22050.0);
            INFO("fc = " << fc << " Hz, fs = " << fs << ": error " << m.maxErrorDb << " dB (reported "
                         << s.maxErrorDb << "), over " << m.maxOverDb << " dB, pole radius " << poleRadius(s));
            CHECK(m.maxErrorDb <= kFitBarDb);
            CHECK(s.maxErrorDb <= kFitBarDb);
            CHECK(m.maxOverDb <= kFitBarDb);
            CHECK(poleRadius(s) < 1.0);
        }
    }
}

TEST_CASE("RateReference_FitResidualNotchSetTo44k1", "[core][rate_reference][section_fit]") {
    // T5.23's case: a fourth section at 2 fs makes the residual notch set at
    // ratio x fs match the 44.1 kHz set below 16 kHz (its run-3 offline fit: 0.03 dB).
    auto target = [](double f) { return residualNotchSetMag(44100.0, f); };
    for (const double fs : kFitRates) {
        auto current = [fs](double f) { return residualNotchSetMag(fs, f); };
        const ReferenceSectionFit s = fitSectionToReference(target, current, 2.0 * fs, 20.0, 16000.0, 2);
        const FitMeasure m = measureFit(s, target, current, 2.0 * fs, 20.0, 16000.0);
        INFO("fs = " << fs << ": error " << m.maxErrorDb << " dB (reported " << s.maxErrorDb << "), over "
                     << m.maxOverDb << " dB, pole radius " << poleRadius(s));
        CHECK(m.maxErrorDb <= kFitBarDb);
        CHECK(m.maxErrorDb <= 0.03);
        CHECK(m.maxOverDb <= kFitBarDb);
        CHECK(poleRadius(s) < 1.0);
    }
}

TEST_CASE("RateReference_FitLinearReadDamping", "[core][rate_reference][section_fit]") {
    // T5.59's case: the 44.1 kHz damping of a linear fractional read, matched
    // at fs up to the design's default 16 kHz corner (second order, see above).
    for (const double d : {0.0, 0.33, 0.67}) {
        auto target = [d](double f) { return linearReadMag(d, f); };
        auto current = [](double) { return 1.0; };
        for (const double fs : kFitRates) {
            const ReferenceSectionFit s = fitSectionToReference(target, current, fs, 20.0, 16000.0, 2);
            const FitMeasure m = measureFit(s, target, current, fs, 20.0, 16000.0);
            INFO("d = " << d << ", fs = " << fs << ": error " << m.maxErrorDb << " dB (reported " << s.maxErrorDb
                        << "), over " << m.maxOverDb << " dB, pole radius " << poleRadius(s));
            CHECK(m.maxErrorDb <= kFitBarDb);
            CHECK(m.maxOverDb <= kFitBarDb);
            CHECK(poleRadius(s) < 1.0);
        }
    }
}

TEST_CASE("RateReference_FitFirstOrderSection", "[core][rate_reference][section_fit]") {
    // order = 1 returns a one-pole / one-zero section; at 48 kHz it meets the bar
    // for the one-pole (16 kHz cutoff, 22.05 kHz corner) and the linear read.
    auto current = [](double) { return 1.0; };
    {
        auto target = [](double f) { return onePoleLowpassMag(16000.0, 44100.0, f); };
        const ReferenceSectionFit s = fitSectionToReference(target, current, 48000.0, 20.0, 22050.0, 1);
        const FitMeasure m = measureFit(s, target, current, 48000.0, 20.0, 22050.0);
        INFO("one-pole: error " << m.maxErrorDb << " dB, over " << m.maxOverDb << " dB");
        CHECK(s.b2 == 0.0);
        CHECK(s.a2 == 0.0);
        CHECK(m.maxErrorDb <= kFitBarDb);
        CHECK(m.maxOverDb <= kFitBarDb);
        CHECK(std::fabs(s.a1) < 1.0);
    }
    {
        auto target = [](double f) { return linearReadMag(0.33, f); };
        const ReferenceSectionFit s = fitSectionToReference(target, current, 48000.0, 20.0, 16000.0, 1);
        const FitMeasure m = measureFit(s, target, current, 48000.0, 20.0, 16000.0);
        INFO("linear read: error " << m.maxErrorDb << " dB, over " << m.maxOverDb << " dB");
        CHECK(s.b2 == 0.0);
        CHECK(s.a2 == 0.0);
        CHECK(m.maxErrorDb <= kFitBarDb);
        CHECK(m.maxOverDb <= kFitBarDb);
        CHECK(std::fabs(s.a1) < 1.0);
    }
}

TEST_CASE("RateReference_FitIdentityAndDeterminism", "[core][rate_reference][section_fit]") {
    auto target = [](double f) { return onePoleLowpassMag(8000.0, 44100.0, f); };
    auto one = [](double) { return 1.0; };
    for (const int order : {1, 2}) {
        // 44.1 kHz: the identity, by a branch.
        const ReferenceSectionFit at44 = fitSectionToReference(target, one, 44100.0, 20.0, 22050.0, order);
        CHECK(at44.b0 == 1.0);
        CHECK(at44.b1 == 0.0);
        CHECK(at44.b2 == 0.0);
        CHECK(at44.a1 == 0.0);
        CHECK(at44.a2 == 0.0);
        CHECK(at44.maxErrorDb == 0.0);
        // Target and current agree on the band: the identity.
        auto notch96 = [](double f) { return residualNotchSetMag(96000.0, f); };
        const ReferenceSectionFit same = fitSectionToReference(notch96, notch96, 192000.0, 20.0, 16000.0, order);
        CHECK(same.b0 == 1.0);
        CHECK(same.b1 == 0.0);
        CHECK(same.b2 == 0.0);
        CHECK(same.a1 == 0.0);
        CHECK(same.a2 == 0.0);
    }
    // Same inputs, same coefficients.
    auto target23 = [](double f) { return residualNotchSetMag(44100.0, f); };
    auto current23 = [](double f) { return residualNotchSetMag(96000.0, f); };
    const ReferenceSectionFit first = fitSectionToReference(target23, current23, 192000.0, 20.0, 16000.0, 2);
    const ReferenceSectionFit second = fitSectionToReference(target23, current23, 192000.0, 20.0, 16000.0, 2);
    CHECK(first.b0 == second.b0);
    CHECK(first.b1 == second.b1);
    CHECK(first.b2 == second.b2);
    CHECK(first.a1 == second.a1);
    CHECK(first.a2 == second.a2);
    CHECK(first.maxErrorDb == second.maxErrorDb);
}

TEST_CASE("RateReference_FitOutOfRangeIsFinite", "[core][rate_reference][section_fit]") {
    const double nan = nanFromBits();
    const std::array<double, 4> rates = {0.0, -1.0, nan, 192000.0};
    const std::array<std::array<double, 2>, 5> bands = {{{20.0, 16000.0}, {16000.0, 20.0}, {-5.0, 1e9},
                                                         {nan, nan}, {0.0, 0.0}}};
    auto targetNaN = [nan](double) { return nan; };
    auto targetZero = [](double) { return 0.0; };
    auto targetNegative = [](double) { return -1.0; };
    auto targetHuge = [](double) { return 1e300; };
    auto targetGood = [](double f) { return onePoleLowpassMag(2000.0, 44100.0, f); };
    auto currentNaN = [nan](double) { return nan; };
    auto currentOne = [](double) { return 1.0; };
    for (const double fs : rates) {
        for (const auto& band : bands) {
            for (const int order : {-3, 0, 2, 7}) {
                INFO("fs = " << fs << ", band = [" << band[0] << ", " << band[1] << "], order = " << order);
                const std::array<ReferenceSectionFit, 6> fits = {
                    fitSectionToReference(targetNaN, currentOne, fs, band[0], band[1], order),
                    fitSectionToReference(targetZero, currentOne, fs, band[0], band[1], order),
                    fitSectionToReference(targetNegative, currentOne, fs, band[0], band[1], order),
                    fitSectionToReference(targetHuge, currentOne, fs, band[0], band[1], order),
                    fitSectionToReference(targetGood, currentNaN, fs, band[0], band[1], order),
                    fitSectionToReference(targetGood, currentOne, fs, band[0], band[1], order)};
                for (const auto& s : fits) {
                    CHECK(fitIsFinite(s));
                    CHECK(poleRadius(s) < 1.0);
                }
            }
        }
    }
}

TEST_CASE("RateReference_FitAllocatesNothing", "[core][rate_reference][section_fit]") {
    auto target = [](double f) { return residualNotchSetMag(44100.0, f); };
    auto current = [](double f) { return residualNotchSetMag(192000.0, f); };

    TestHelpers::ThreadScopedAllocationScope scope;
    TestHelpers::allocateObservably();
    INFO("the detector must count in this image");
    REQUIRE(scope.getAllocationCount() > 0u);

    TestHelpers::ThreadScopedAllocationScope inner;   // restarts the counter at 0
    const ReferenceSectionFit s = fitSectionToReference(target, current, 384000.0, 20.0, 16000.0, 2);
    const ReferenceSectionFit s1 = fitSectionToReference(target, current, 384000.0, 20.0, 16000.0, 1);
    CHECK(inner.getAllocationCount() == 0u);
    CHECK(fitIsFinite(s));
    CHECK(fitIsFinite(s1));
}

}} // namespace KRATE_UNITY_ID
