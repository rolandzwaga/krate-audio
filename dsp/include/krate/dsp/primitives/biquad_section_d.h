// ==============================================================================
// Layer 1: DSP Primitives - BiquadSectionD
// ==============================================================================
// One second-order section in double precision: coefficients AND TDF2 state, with the RBJ low-pass,
// high-pass and all-pass designs in double (block-rate audit, shared-design 2.13; moved out of
// crossover_filter.h, which keeps its detail:: spelling through using-declarations).
//
// Why double: a float32 TDF2 state at fc/fs ~6e-4 (112 Hz at 192 kHz) rounds by up to ~1 % of the DC
// gain (1 + a1 + a2 ~ 1e-5 amplifies each state rounding); measured +-0.15 dB at 112 Hz and +-1 dB at
// 20 Hz / 192 kHz even with exact float coefficients. Float coefficients are worse still: at a 20 Hz
// corner and 705.6 kHz, cos(omega) rounds to 1.0f and a pole lands on the zeros at z = 1 (BR-241).
//
// Users: the crossovers (crossover_filter.h), LowpassBiquadD, MassDynamics' detector high-pass.
//
// Real-time safe: no allocation, noexcept, no I/O.
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Krate::DSP {

/// One second-order section in double precision: coefficients and TDF2 state.
struct BiquadSectionD {
    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;
    double z1 = 0.0;
    double z2 = 0.0;

    /// Takes the coefficients of `c`; the state is kept.
    void setCoefficients(const BiquadSectionD& c) noexcept {
        b0 = c.b0;
        b1 = c.b1;
        b2 = c.b2;
        a1 = c.a1;
        a2 = c.a2;
    }

    [[nodiscard]] double process(double x) noexcept {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        // Flush tiny states (the float stages' denormal rule)
        if (z1 > -kStateFlush && z1 < kStateFlush) z1 = 0.0;
        if (z2 > -kStateFlush && z2 < kStateFlush) z2 = 0.0;
        return y;
    }

    void reset() noexcept {
        z1 = 0.0;
        z2 = 0.0;
    }

    static constexpr double kStateFlush = static_cast<double>(kDenormalThreshold);
};

/// RBJ 2nd-order allpass coefficients in double. The numerator mirrors the
/// denominator, so |H| = 1 holds for any rounding of the coefficients.
[[nodiscard]] inline BiquadSectionD allpassSectionD(double hz, double q, double sampleRate) noexcept {
    const double omega = 2.0 * std::numbers::pi * hz / sampleRate;
    const double alpha = std::sin(omega) / (2.0 * q);
    const double invA0 = 1.0 / (1.0 + alpha);
    const double a1 = -2.0 * std::cos(omega) * invA0;
    const double a2 = (1.0 - alpha) * invA0;
    return BiquadSectionD{.b0 = a2, .b1 = a1, .b2 = 1.0, .a1 = a1, .a2 = a2};
}

namespace detail {

/// The RBJ low-pass (lowPass = true) or high-pass in double. hz is clamped to (0, 0.49 fs], q to >= 1e-3;
/// a non-positive sample rate gives the identity section.
[[nodiscard]] inline BiquadSectionD rbjPassSectionD(double hz, double q, double sampleRate, bool lowPass) noexcept {
    if (!(sampleRate > 0.0))
        return BiquadSectionD{};
    const double fc = std::clamp(hz, 1.0e-3, 0.49 * sampleRate);
    const double qq = std::max(q, 1.0e-3);
    const double omega = 2.0 * std::numbers::pi * fc / sampleRate;
    const double cosOmega = std::cos(omega);
    const double alpha = std::sin(omega) / (2.0 * qq);
    const double a0 = 1.0 + alpha;
    const double b1 = (lowPass ? (1.0 - cosOmega) : -(1.0 + cosOmega)) / a0;
    const double b0 = 0.5 * (lowPass ? b1 : -b1);
    return BiquadSectionD{.b0 = b0, .b1 = b1, .b2 = b0, .a1 = (-2.0 * cosOmega) / a0, .a2 = (1.0 - alpha) / a0};
}

} // namespace detail

/// RBJ low-pass in double (Biquad's FilterType::Lowpass formulas): hz clamped to (0, 0.49 fs], q to >= 1e-3;
/// a non-positive sample rate gives the identity section.
[[nodiscard]] inline BiquadSectionD lowpassSectionD(double hz, double q, double sampleRate) noexcept {
    return detail::rbjPassSectionD(hz, q, sampleRate, true);
}

/// RBJ high-pass in double (Biquad's FilterType::Highpass formulas), with lowpassSectionD's clamps.
[[nodiscard]] inline BiquadSectionD highpassSectionD(double hz, double q, double sampleRate) noexcept {
    return detail::rbjPassSectionD(hz, q, sampleRate, false);
}

} // namespace Krate::DSP
