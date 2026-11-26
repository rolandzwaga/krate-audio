#pragma once

// ==============================================================================
// Level calibration across sample rates (fix plan T2.13: MB-024, MB-172)
// ==============================================================================
// Membrum's level constants (the noise and click layers' standalone gains, the
// noise exciters' amplitudes) were calibrated at 48 kHz: the rate the kits are
// measured at (kit-quality probe) and the rate gain_staging_balance_test.cpp
// runs at. Each noise source makes per-sample noise of fixed variance and
// filters it at a cutoff or centre fixed in Hz, so the power it passes moves
// with the rate (white noise through a band fixed in Hz holds a fraction
// BW / (sr / 2) of its power; Violet, a per-sample differentiator, loses more).
//
// The factors here restore the 48 kHz level at any rate from the exact output
// power of the source's noise colour through its SVF, computed at 48 kHz and at
// the running rate (user ruling T2.13 (b), 2026-11-25). They are evaluated in
// prepare() into small tables that the note-on path interpolates (O(1), no
// allocation). Each factor is exactly 1.0f at the calibration rate by a branch
// (never by arithmetic that cancels: the macOS fast-math build), so every
// 48 kHz render stays bit-identical.
//
// Output power of a colour through the SVF, per unit white-input variance:
//   P = (1 / pi) * integral over w in (0, pi) of S(w) * |H(w)|^2 dw
// - S(w) is the colour's recurrence as NoiseOscillator codes it
//   (dsp/include/krate/dsp/primitives/noise_oscillator.h): White 1; Violet
//   0.5 (x[n] - x[n-1]); Brown 5 * leaky integrator (leak 0.99, input 0.01);
//   Pink Paul Kellet's filter with its published 44.1 kHz coefficients
//   (pink_noise_filter.h; NoiseOscillator::prepare() never calls
//   PinkNoiseFilter::prepare(), so the oscillator runs them at every rate and
//   every S(w) here is a function of the normalised frequency w alone). The
//   output clamps to [-1, 1] are ignored (the colours sit far below them).
// - |H(w)|^2 is the TPT SVF (svf.h): the bilinear transform of the analog
//   prototype with g = tan(pi fc / sr) and k = 1 / Q, so with
//   W = tan(w / 2) / g:  Lowpass 1 / ((1 - W^2)^2 + k^2 W^2), Bandpass (k * v1,
//   0 dB peak) k^2 W^2 / ((1 - W^2)^2 + k^2 W^2). Cutoff and Q are clamped as
//   the SVF clamps them.
// - The integral runs over a log-spaced grid in w (trapezoid rule in ln w),
//   which resolves a 40 Hz cutoff at 192 kHz (w = 1.3e-3) as finely as one
//   near Nyquist; a uniform grid in w would put a low cutoff in its first
//   few bins.
// ==============================================================================

#include <krate/dsp/primitives/noise_oscillator.h>
#include <krate/dsp/primitives/svf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace Membrum {

inline constexpr double kLevelCalibrationSampleRate = 48000.0;

namespace LevelCalibration {

inline constexpr int kNumColours = 4;

/// Table index of a noise colour: Brown 0, Pink 1, White 2, Violet 3 (the
/// order of NoiseLayer's colour knob). Any other colour counts as White.
[[nodiscard]] constexpr int colourIndex(Krate::DSP::NoiseColor c) noexcept
{
    switch (c)
    {
        case Krate::DSP::NoiseColor::Brown:  return 0;
        case Krate::DSP::NoiseColor::Pink:   return 1;
        case Krate::DSP::NoiseColor::Violet: return 3;
        default:                             return 2;
    }
}

/// The quadrature grid: tan(w / 2) and each colour's S(w) times the
/// trapezoid weight (w dx / pi) at every grid point. Independent of the
/// sample rate (see the file comment), so it is built once per process.
struct SpectrumGrid
{
    static constexpr int kPoints = 512;
    std::array<double, kPoints> tanHalf{};
    std::array<std::array<double, kPoints>, kNumColours> weightedPsd{};
};

[[nodiscard]] inline SpectrumGrid makeSpectrumGrid() noexcept
{
    constexpr double kPi  = std::numbers::pi;
    constexpr double kWLo = 1.0e-6;  // below every cutoff's band (40 Hz at 192 kHz is w = 1.3e-3)
    // Kellet's pink filter, pink_noise_filter.h (published 44.1 kHz values).
    constexpr std::array<double, 6> kPinkPole = {
        0.99886, 0.99332, 0.96900, 0.86650, 0.55000, -0.7616};
    constexpr std::array<double, 6> kPinkGain = {
        0.0555179, 0.0750759, 0.1538520, 0.3104856, 0.5329522, -0.0168980};
    constexpr double kPinkDirect  = 0.5362;
    constexpr double kPinkDelayed = 0.115926;
    constexpr double kPinkScale   = 0.2;

    SpectrumGrid g;
    const double xLo = std::log(kWLo);
    // Points at x = xLo + i h, i = 0 .. kPoints - 1; the end point w = pi is
    // left out: both filter shapes are 0 there (W -> infinity).
    const double h = (std::log(kPi) - xLo) / static_cast<double>(SpectrumGrid::kPoints);
    for (int i = 0; i < SpectrumGrid::kPoints; ++i)
    {
        const auto   ui = static_cast<std::size_t>(i);
        const double w  = std::exp(xLo + h * static_cast<double>(i));
        const double weight = (i == 0 ? 0.5 * h : h) * w / kPi;
        const double c  = std::cos(w);
        const double s  = std::sin(w);

        double re = kPinkDirect + kPinkDelayed * c;
        double im = -kPinkDelayed * s;
        for (std::size_t k = 0; k < kPinkPole.size(); ++k)
        {
            const double a = kPinkPole[k];
            const double d = 1.0 - 2.0 * a * c + a * a;
            re += kPinkGain[k] * (1.0 - a * c) / d;
            im -= kPinkGain[k] * a * s / d;
        }
        const double pink   = kPinkScale * kPinkScale * (re * re + im * im);
        const double brown  = 0.05 * 0.05 / (1.0 - 1.98 * c + 0.99 * 0.99);
        const double violet = 0.5 * (1.0 - c);

        g.tanHalf[ui]        = std::tan(0.5 * w);
        g.weightedPsd[0][ui] = brown * weight;
        g.weightedPsd[1][ui] = pink * weight;
        g.weightedPsd[2][ui] = weight;
        g.weightedPsd[3][ui] = violet * weight;
    }
    return g;
}

/// The process-wide grid (built on first use, from prepare()).
[[nodiscard]] inline const SpectrumGrid& spectrumGrid() noexcept
{
    static const SpectrumGrid grid = makeSpectrumGrid();
    return grid;
}

/// Per-sample output power of every colour through the SVF (Lowpass, or
/// Bandpass; any other mode is treated as Lowpass) at `cutoffHz` / `q` and
/// `sampleRate`, per unit white-input variance, indexed by colourIndex().
[[nodiscard]] inline std::array<double, kNumColours> svfNoisePower(
    double sampleRate, double cutoffHz, double q, Krate::DSP::SVFMode mode) noexcept
{
    using Krate::DSP::SVF;
    const double fc = std::clamp(cutoffHz, static_cast<double>(SVF::kMinCutoff),
                                 sampleRate * static_cast<double>(SVF::kMaxCutoffRatio));
    const double qc = std::clamp(q, static_cast<double>(SVF::kMinQ),
                                 static_cast<double>(SVF::kMaxQ));
    const double invG = 1.0 / std::tan(std::numbers::pi * fc / sampleRate);
    const double k2   = 1.0 / (qc * qc);
    const bool   bandpass = mode == Krate::DSP::SVFMode::Bandpass;

    const SpectrumGrid& g = spectrumGrid();
    std::array<double, kNumColours> p{};
    for (int i = 0; i < SpectrumGrid::kPoints; ++i)
    {
        const auto   ui  = static_cast<std::size_t>(i);
        const double w   = g.tanHalf[ui] * invG;
        const double w2  = w * w;
        const double one = 1.0 - w2;
        const double den = one * one + k2 * w2;
        const double h2  = (bandpass ? k2 * w2 : 1.0) / den;
        p[0] += g.weightedPsd[0][ui] * h2;
        p[1] += g.weightedPsd[1][ui] * h2;
        p[2] += g.weightedPsd[2][ui] * h2;
        p[3] += g.weightedPsd[3][ui] * h2;
    }
    return p;
}

/// Natural log of the amplitude factor that holds `colour` noise through the
/// SVF at its 48 kHz level at `sampleRate`: 0.5 ln(P_48k / P_sr).
[[nodiscard]] inline double logRateGain(Krate::DSP::NoiseColor colour, double sampleRate,
                                        double cutoffHz, double q,
                                        Krate::DSP::SVFMode mode) noexcept
{
    const auto c   = static_cast<std::size_t>(colourIndex(colour));
    const double pRef = svfNoisePower(kLevelCalibrationSampleRate, cutoffHz, q, mode)[c];
    const double pNow = svfNoisePower(sampleRate, cutoffHz, q, mode)[c];
    return 0.5 * std::log(pRef / pNow);
}

/// The amplitude factor itself; exactly 1.0f at the calibration rate.
[[nodiscard]] inline float rateGain(Krate::DSP::NoiseColor colour, double sampleRate,
                                    double cutoffHz, double q,
                                    Krate::DSP::SVFMode mode) noexcept
{
    if (sampleRate == kLevelCalibrationSampleRate)
        return 1.0f;
    return static_cast<float>(std::exp(logRateGain(colour, sampleRate, cutoffHz, q, mode)));
}

/// A source's rate factor over one control u in [0, 1] (velocity or a
/// normalised knob) that moves its cutoff: N points built in prepare(),
/// interpolated linearly in log gain at note-on. Exactly 1.0f at the
/// calibration rate.
template <int N>
class RateGainCurve
{
public:
    static_assert(N >= 2);

    /// `cutoffAt(u)` returns the cutoff (Hz) the source uses at control u.
    template <typename CutoffAt>
    void build(Krate::DSP::NoiseColor colour, double sampleRate, double q,
               Krate::DSP::SVFMode mode, CutoffAt cutoffAt) noexcept
    {
        unity_ = sampleRate == kLevelCalibrationSampleRate;
        if (unity_)
            return;
        for (int i = 0; i < N; ++i)
        {
            const double u = static_cast<double>(i) / static_cast<double>(N - 1);
            logGain_[static_cast<std::size_t>(i)] = static_cast<float>(
                logRateGain(colour, sampleRate, static_cast<double>(cutoffAt(static_cast<float>(u))),
                            q, mode));
        }
    }

    [[nodiscard]] float at(float u) const noexcept
    {
        if (unity_)
            return 1.0f;
        const float x  = std::clamp(u, 0.0f, 1.0f) * static_cast<float>(N - 1);
        const int   i0 = std::min(static_cast<int>(x), N - 2);
        const float f  = x - static_cast<float>(i0);
        const float l0 = logGain_[static_cast<std::size_t>(i0)];
        const float l1 = logGain_[static_cast<std::size_t>(i0) + 1];
        return std::exp(l0 + f * (l1 - l0));
    }

private:
    std::array<float, N> logGain_{};
    bool unity_ = true;
};

} // namespace LevelCalibration
} // namespace Membrum
