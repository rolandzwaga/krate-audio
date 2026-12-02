// ==============================================================================
// Layer 0: Core Utility - Rate Reference
// ==============================================================================
// The laws that bring a quantity voiced at the 44.1 kHz reference to the running
// sample rate, so that every rate does the same thing in physical units and the
// 44.1 kHz sound stays (block-rate audit bars B2 / B3,
// specs/block-rate-audit/shared-design.md section 2.10).
//
// Contract:
// - Every function returns its 44.1 kHz value at fs == 44100 through a BRANCH,
//   never through arithmetic that happens to cancel (the macOS fast-math rule).
// - Every argument of pow / sqrt / log2 is clamped to its domain first; a
//   negative base is never fed to pow (a one-pole's sign is carried separately).
// - No state, no allocation, no infinity or NaN constant.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations)
// - Principle III: Modern C++ (constexpr, [[nodiscard]], C++20)
// - Principle IX: Layer 0 (stdlib only)
// ==============================================================================

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Krate::DSP {

/// The voicing reference: the rate at which every plugin's sound was voiced.
inline constexpr double kVoicingReferenceRateHz = 44100.0;
/// Nyquist of the voicing reference.
inline constexpr double kVoicingReferenceNyquistHz = 22050.0;

namespace detail {
/// fs floored at 1 Hz: every law below divides by it or takes its log.
[[nodiscard]] inline double flooredRateHz(double fs) noexcept {
    return fs > 1.0 ? fs : 1.0;
}
} // namespace detail

/// @brief A power-of-two size (FFT, table) scaled to the rate's octave:
/// sizeAt44k1 x 2^round(log2(fs / 44100)). 1x at 44.1 / 48 kHz, 2x at
/// 88.2 / 96 kHz, 4x at 176.4 / 192 kHz; never below 1.
[[nodiscard]] inline std::size_t rateScaledPow2(std::size_t sizeAt44k1, double fs) noexcept {
    fs = detail::flooredRateHz(fs);
    if (fs == kVoicingReferenceRateHz)
        return sizeAt44k1;
    constexpr long kMaxShift = 63;
    const long k = std::clamp(std::lround(std::log2(fs / kVoicingReferenceRateHz)),
                              -kMaxShift, kMaxShift);
    if (k >= 0)
        return sizeAt44k1 << static_cast<unsigned>(k);
    const std::size_t shifted = sizeAt44k1 >> static_cast<unsigned>(-k);
    return shifted > 0 ? shifted : std::size_t{1};
}

/// @brief A duration given in samples at 44.1 kHz, in samples at fs:
/// llround(n x fs / 44100) (the musical-time rule: never a truncating cast).
[[nodiscard]] inline std::int64_t referenceScaledSamples(double samplesAt44k1, double fs) noexcept {
    fs = detail::flooredRateHz(fs);
    if (fs == kVoicingReferenceRateHz)
        return static_cast<std::int64_t>(std::llround(samplesAt44k1));
    return static_cast<std::int64_t>(std::llround(samplesAt44k1 * fs / kVoicingReferenceRateHz));
}

/// @brief A one-pole's pole (y = p y + ...) voiced at 44.1 kHz, mapped to fs with
/// the same time constant in seconds: sign(p) x |p|^(44100 / fs). The pole is
/// clamped to [-1, 1]; its sign is restored after pow, never fed to it.
[[nodiscard]] inline double onePolePoleAtRate(double poleAt44k1, double fs) noexcept {
    const double p = std::clamp(poleAt44k1, -1.0, 1.0);
    fs = detail::flooredRateHz(fs);
    if (fs == kVoicingReferenceRateHz)
        return p;
    const double mag = std::pow(std::clamp(std::fabs(p), 0.0, 1.0), kVoicingReferenceRateHz / fs);
    return (p < 0.0) ? -mag : mag;
}

/// @brief A one-pole's coefficient a (the form y += a (x - y)) voiced at
/// 44.1 kHz, mapped to fs with the same time constant: 1 - onePolePoleAtRate(1 - a).
/// a <= 0 returns 0, a >= 1 returns 1.
[[nodiscard]] inline double onePoleCoeffAtRate(double coeffAt44k1, double fs) noexcept {
    if (coeffAt44k1 <= 0.0)
        return 0.0;
    if (coeffAt44k1 >= 1.0)
        return 1.0;
    if (detail::flooredRateHz(fs) == kVoicingReferenceRateHz)
        return coeffAt44k1;
    return 1.0 - onePolePoleAtRate(1.0 - coeffAt44k1, fs);
}

/// @brief The gain that keeps white noise at the same level per Hz:
/// sqrt(fs / refFs). It raises the full-band peak by the same factor, so a
/// consumer with a ceiling re-checks its cap.
[[nodiscard]] inline double whiteNoiseDensityGain(double fs,
                                                  double refFs = kVoicingReferenceRateHz) noexcept {
    fs = detail::flooredRateHz(fs);
    refFs = detail::flooredRateHz(refFs);
    if (fs == refFs)
        return 1.0;
    return std::sqrt(fs / refFs);
}

/// @brief A frequency given as a fraction of Nyquist, anchored at the
/// reference Nyquist: fraction x 22050 Hz.
[[nodiscard]] inline double hzAtReferenceNyquist(double fractionOfNyquist) noexcept {
    return fractionOfNyquist * kVoicingReferenceNyquistHz;
}

/// @brief Jot's per-loop damping coefficient a (the form y += a (x - y)) of
/// effects/fdn_reverb.h, computed at the reference and mapped to fs with the
/// same corner in Hz:
///   L = loop x 44100, gDC = 10^(-3 L / (t60Dc x 44100)),
///   gNyq = 10^(-3 L / (t60Nyq x 44100)), ratio = clamp(gNyq / gDC, 0, 1)
///   (1 when gDC <= 1e-10), a44 = 2 ratio / (1 + ratio);
///   a = a44 at 44.1 kHz, onePoleCoeffAtRate(a44, fs) elsewhere.
/// Both decay times and the loop time are floored above 0. The result is
/// clamped to [0, 1]: damping 0 gives ratio 1 and a = 1, a legal value in
/// fdn_reverb.h's formula (design 2.10 wrote [0, 1)).
[[nodiscard]] inline double jotDampingCoeff(double t60Dc, double t60AtRefNyquist, double loopSeconds,
                                            double fs) noexcept {
    constexpr double kMinSeconds = 1e-9;
    t60Dc = std::max(t60Dc, kMinSeconds);
    t60AtRefNyquist = std::max(t60AtRefNyquist, kMinSeconds);
    loopSeconds = std::max(loopSeconds, kMinSeconds);
    const double loopSamples = loopSeconds * kVoicingReferenceRateHz;
    const double gDC = std::pow(10.0, -3.0 * loopSamples / (t60Dc * kVoicingReferenceRateHz));
    const double gNyq = std::pow(10.0, -3.0 * loopSamples / (t60AtRefNyquist * kVoicingReferenceRateHz));
    const double ratio = std::clamp((gDC > 1e-10) ? (gNyq / gDC) : 1.0, 0.0, 1.0);
    const double a44 = std::clamp(2.0 * ratio / (1.0 + ratio), 0.0, 1.0);
    if (detail::flooredRateHz(fs) == kVoicingReferenceRateHz)
        return a44;
    return std::clamp(onePoleCoeffAtRate(a44, fs), 0.0, 1.0);
}

} // namespace Krate::DSP
