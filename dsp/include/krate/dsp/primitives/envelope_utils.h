// ==============================================================================
// Layer 1: DSP Primitive - Shared Envelope Utilities
// ==============================================================================
// Shared constants, enumerations, and coefficient calculation for envelope
// generators (ADSREnvelope, MultiStageEnvelope).
//
// Extracted from adsr_envelope.h to eliminate code duplication (DRY).
// Uses the EarLevel Engineering one-pole iterative method for coefficient
// calculation.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, zero allocations)
// - Principle III: Modern C++ (constexpr, value semantics, C++20)
// - Principle IX: Layer 1 (depends only on Layer 0 / standard library)
// - Principle XIV: ODR Prevention (shared header, no duplication)
//
// Reference: specs/033-multi-stage-envelope/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/env_curve.h>  // EnvCurve lives in Layer 0 (shared with curve_table.h)

#include <algorithm>
#include <cmath>
#include <cstdint>


namespace Krate::DSP {

// =============================================================================
// Compiler Compatibility Macros
// =============================================================================

#ifndef ITERUM_NOINLINE
#ifdef _MSC_VER
#define ITERUM_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#define ITERUM_NOINLINE __attribute__((noinline))
#else
#define ITERUM_NOINLINE
#endif
#endif

// =============================================================================
// Constants
// =============================================================================

inline constexpr float kEnvelopeIdleThreshold = 1e-4f;
inline constexpr float kMinEnvelopeTimeMs = 0.1f;
inline constexpr float kMaxEnvelopeTimeMs = 10000.0f;
inline constexpr float kSustainSmoothTimeMs = 5.0f;
inline constexpr float kDefaultTargetRatioA = 0.3f;
inline constexpr float kDefaultTargetRatioDR = 0.0001f;
inline constexpr float kLinearTargetRatio = 100.0f;

// =============================================================================
// Enumerations
// =============================================================================

// EnvCurve is defined in <krate/dsp/core/env_curve.h> (Layer 0), included above.

enum class RetriggerMode : uint8_t {
    Hard = 0,
    Legato
};

// =============================================================================
// Coefficient Calculation
// =============================================================================

/// Coefficients for one-pole envelope stage transitions.
/// Double (BR-119): 1 - coef is about log((1+r)/r) / (t x fs), a few float ulps
/// below 1.0 for a 120 s stage at 192 kHz, so a float coefficient quantised it
/// by up to 50 % and the stage ran at a rate-dependent speed.
struct StageCoefficients {
    double coef = 0.0;
    double base = 0.0;
};

/// Calculate one-pole coefficients for envelope stage transitions.
/// Uses the EarLevel Engineering method:
///   rate = timeMs * 0.001 * sampleRate
///   coef = exp(-log((1 + targetRatio) / targetRatio) / rate)
///   base = (target +/- targetRatio) * (1 - coef)
///
/// @param timeMs      Stage duration in milliseconds
/// @param sampleRate  Sample rate in Hz
/// @param targetLevel Target level for the transition
/// @param targetRatio Controls curve shape (small = steep exponential, large = linear)
/// @param rising      true for attack-like (rising), false for decay-like (falling)
/// @return StageCoefficients with coef and base values
[[nodiscard]] inline StageCoefficients calcEnvCoefficients(
    float timeMs, float sampleRate,
    float targetLevel, float targetRatio, bool rising) noexcept
{
    StageCoefficients result;
    const double ratio = static_cast<double>(targetRatio);
    double rate = static_cast<double>(timeMs) * 0.001 * static_cast<double>(sampleRate);
    rate = std::max(rate, 1.0);

    result.coef = std::exp(-std::log((1.0 + ratio) / ratio) / rate);

    if (rising) {
        result.base = (static_cast<double>(targetLevel) + ratio) * (1.0 - result.coef);
    } else {
        result.base = (static_cast<double>(targetLevel) - ratio) * (1.0 - result.coef);
    }

    return result;
}

/// Get the target ratio for attack-like (rising) curves.
/// @param curve The curve shape
/// @return Target ratio value
[[nodiscard]] inline float getAttackTargetRatio(EnvCurve curve) noexcept {
    switch (curve) {
        case EnvCurve::Exponential:  return kDefaultTargetRatioA;
        case EnvCurve::Linear:       return kLinearTargetRatio;
        case EnvCurve::Logarithmic:  return kDefaultTargetRatioA; // Not used for log
    }
    return kDefaultTargetRatioA;
}

/// Get the target ratio for decay-like (falling) curves.
/// @param curve The curve shape
/// @return Target ratio value
[[nodiscard]] inline float getDecayTargetRatio(EnvCurve curve) noexcept {
    switch (curve) {
        case EnvCurve::Exponential:  return kDefaultTargetRatioDR;
        case EnvCurve::Linear:       return kLinearTargetRatio;
        case EnvCurve::Logarithmic:  return kDefaultTargetRatioDR; // Not used for log
    }
    return kDefaultTargetRatioDR;
}

} // namespace Krate::DSP

