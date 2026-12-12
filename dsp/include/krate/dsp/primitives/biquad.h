// ==============================================================================
// Layer 1: DSP Primitive - Biquad Filter
// ==============================================================================
// Transposed Direct Form II biquad filter for audio signal processing.
// Supports LP, HP, BP, Notch, Allpass, LowShelf, HighShelf, Peak filter types.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (RAII, constexpr, value semantics, C++20)
// - Principle IX: Layer 1 (depends only on Layer 0 / standard library)
// - Principle X: DSP Constraints (TDF2 topology for floating-point stability)
// - Principle XII: Test-First Development
//
// Reference: specs/004-biquad-filter/spec.md
// Formulas: Robert Bristow-Johnson's Audio EQ Cookbook
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/primitives/biquad_section_d.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

// BiquadCascade<4>::processBlock runs its four stages in the four lanes of one SSE2
// vector on x86; elsewhere it uses the scalar sample-major loop (same arithmetic).
// Not where the compiler may fuse a*b + c into an FMA (__FMA__: -mfma, -march=x86-64-v3):
// the scalar stageStep is contracted and the intrinsic lanes are not, so which path a
// sample took (the pipeline's fill / drain, or a block under 4 samples) would show in
// its bits and the output would depend on the host's block partition (Profundum FR-049:
// MassDynamics_PartitionInvariant went red in tools/macos-fastmath-repro.sh, the limiter's
// output differing on 480 samples by up to 1.8e-7 in 0.5 s of its chain). No shipped build
// defines __FMA__ (MSVC never does; the default macOS x86_64 target has no FMA); arm64 has
// no SSE2 and always took the scalar loop.
#if (defined(__SSE2__) || defined(_M_X64) || defined(__x86_64__) \
     || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)) \
    && !defined(__FMA__)
#define KRATE_BIQUAD_CASCADE_SSE2 1
#include <emmintrin.h>
#else
#define KRATE_BIQUAD_CASCADE_SSE2 0
#endif


namespace Krate::DSP {

// =============================================================================
// Forward Declarations
// =============================================================================

struct BiquadCoefficients;
class Biquad;
class SmoothedBiquad;
template<size_t NumStages> class BiquadCascade;

// =============================================================================
// Constants
// =============================================================================

/// Minimum filter frequency in Hz
inline constexpr float kMinFilterFrequency = 1.0f;

/// Minimum Q value (very wide bandwidth)
inline constexpr float kMinQ = 0.1f;

/// Maximum Q value (near self-oscillation)
inline constexpr float kMaxQ = 30.0f;

/// Butterworth Q (critically damped, maximally flat passband)
inline constexpr float kButterworthQ = 0.7071067811865476f;

// Note: kDenormalThreshold is defined in dsp/core/db_utils.h (Layer 0)

/// Default smoothing time in milliseconds
inline constexpr float kDefaultSmoothingMs = 10.0f;

// =============================================================================
// Filter Type Enumeration
// =============================================================================

/// @brief Supported filter response types.
enum class FilterType : uint8_t {
    Lowpass,      ///< 12 dB/oct lowpass, -3dB at cutoff
    Highpass,     ///< 12 dB/oct highpass, -3dB at cutoff
    Bandpass,     ///< Constant 0 dB peak gain
    Notch,        ///< Band-reject filter
    Allpass,      ///< Flat magnitude, phase shift
    LowShelf,     ///< Boost/cut below cutoff (uses gainDb)
    HighShelf,    ///< Boost/cut above cutoff (uses gainDb)
    Peak          ///< Parametric EQ bell curve (uses gainDb)
};

// =============================================================================
// Math Helpers (Internal)
// =============================================================================

namespace detail {

// Note: kPi and kTwoPi are now defined in math_constants.h (Layer 0)

/// Maximum filter frequency as ratio of sample rate
inline constexpr float kMaxFrequencyRatio = 0.495f;

/// Constexpr sine using Taylor series (for MSVC compatibility)
/// Accurate within ~1e-5 for typical audio frequency ranges
constexpr float constexprSin(float x) noexcept {
    // Normalize to [-pi, pi]
    while (x > kPi) x -= kTwoPi;
    while (x < -kPi) x += kTwoPi;

    // Taylor series: sin(x) = x - x^3/3! + x^5/5! - x^7/7! + x^9/9!
    const float x2 = x * x;
    const float x3 = x2 * x;
    const float x5 = x3 * x2;
    const float x7 = x5 * x2;
    const float x9 = x7 * x2;
    const float x11 = x9 * x2;

    return x - x3 / 6.0f + x5 / 120.0f - x7 / 5040.0f +
           x9 / 362880.0f - x11 / 39916800.0f;
}

/// Constexpr cosine using Taylor series
constexpr float constexprCos(float x) noexcept {
    // Normalize to [-pi, pi]
    while (x > kPi) x -= kTwoPi;
    while (x < -kPi) x += kTwoPi;

    // Taylor series: cos(x) = 1 - x^2/2! + x^4/4! - x^6/6! + x^8/8!
    const float x2 = x * x;
    const float x4 = x2 * x2;
    const float x6 = x4 * x2;
    const float x8 = x6 * x2;
    const float x10 = x8 * x2;

    return 1.0f - x2 / 2.0f + x4 / 24.0f - x6 / 720.0f +
           x8 / 40320.0f - x10 / 3628800.0f;
}

// Note: constexprPow10 is defined in dsp/core/db_utils.h (Layer 0)

/// Constexpr square root using Newton-Raphson iteration
constexpr float constexprSqrt(float x) noexcept {
    if (x <= 0.0f) return 0.0f;

    float guess = x * 0.5f;
    for (int i = 0; i < 10; ++i) {
        guess = 0.5f * (guess + x / guess);
    }
    return guess;
}

/// Check if a float is finite using bit-level check
/// Works with -ffast-math enabled: delegates to the barrier-hardened core
/// check — a plain bit-mask here is foldable under newer fast-math compilers
/// (Apple Clang / Xcode 26.6) via finite-math value propagation.
inline bool isFiniteBits(float x) noexcept {
    return detail::isFinite(x);
}

/// Check if a float is NaN using bit-level check (fast-math-immune, see above)
inline bool isNaNBits(float x) noexcept {
    return detail::isNaN(x);
}

// Note: flushDenormal is defined in dsp/core/db_utils.h (Layer 0)

/// Clamp frequency to valid range
constexpr float clampFrequency(float freq, float sampleRate) noexcept {
    // Handle invalid sample rate (would cause maxFreq < minFreq)
    if (sampleRate <= 0.0f) {
        return kMinFilterFrequency;  // Return safe default
    }
    const float maxFreq = sampleRate * kMaxFrequencyRatio;
    // Ensure valid bounds for clamp (minFreq must be <= maxFreq)
    if (maxFreq < kMinFilterFrequency) {
        return maxFreq;  // At very low sample rates, use max available
    }
    return std::clamp(freq, kMinFilterFrequency, maxFreq);
}

/// Clamp Q to valid range
constexpr float clampQ(float q) noexcept {
    return std::clamp(q, kMinQ, kMaxQ);
}

} // namespace detail

// =============================================================================
// Utility Functions
// =============================================================================

/// Calculate maximum filter frequency for given sample rate
[[nodiscard]] constexpr float maxFilterFrequency(float sampleRate) noexcept {
    return sampleRate * detail::kMaxFrequencyRatio;
}

/// Get minimum allowed filter frequency
[[nodiscard]] constexpr float minFilterFrequency() noexcept {
    return kMinFilterFrequency;
}

/// Get minimum allowed Q value
[[nodiscard]] constexpr float minQ() noexcept {
    return kMinQ;
}

/// Get maximum allowed Q value
[[nodiscard]] constexpr float maxQ() noexcept {
    return kMaxQ;
}

/// Get Butterworth Q value
[[nodiscard]] constexpr float butterworthQ() noexcept {
    return kButterworthQ;
}

/// Calculate Butterworth Q value for cascaded stages
/// @param stageIndex 0-based index of current stage
/// @param totalStages Total number of stages in cascade
/// @return Q value for maximally flat passband
[[nodiscard]] constexpr float butterworthQ(size_t stageIndex, size_t totalStages) noexcept {
    if (totalStages == 0) return kButterworthQ;
    if (totalStages == 1) return kButterworthQ;

    // Q[k] = 1 / (2 * cos(pi * (2*k + 1) / (4*N))) for N stages
    const float n = static_cast<float>(totalStages);
    const float k = static_cast<float>(stageIndex);
    const float angle = kPi * (2.0f * k + 1.0f) / (4.0f * n);
    const float cosVal = detail::constexprCos(angle);

    return 1.0f / (2.0f * cosVal);
}

/// Calculate Linkwitz-Riley Q value for cascaded stages
/// @param stageIndex 0-based index of current stage
/// @param totalStages Total number of stages in cascade
/// @return Q value for flat sum at crossover
[[nodiscard]] constexpr float linkwitzRileyQ(size_t stageIndex, size_t totalStages) noexcept {
    // Linkwitz-Riley is a squared Butterworth response:
    // - LR2 (1 stage): Q = 0.5 (critically damped)
    // - LR4 (2 stages): Two cascaded Butterworth (Q = 0.7071 each)
    // - LR8 (4 stages): Four cascaded Butterworth with appropriate Q values
    if (totalStages == 1) {
        (void)stageIndex;
        return 0.5f;  // LR2: critically damped
    }
    // For LR4 and higher, use Butterworth Q values
    return butterworthQ(stageIndex, totalStages);
}

// =============================================================================
// Biquad Coefficients
// =============================================================================

/// @brief Normalized biquad filter coefficients (a0 = 1 implied).
struct BiquadCoefficients {
    float b0 = 1.0f;  ///< Feedforward coefficient 0
    float b1 = 0.0f;  ///< Feedforward coefficient 1
    float b2 = 0.0f;  ///< Feedforward coefficient 2
    float a1 = 0.0f;  ///< Feedback coefficient 1 (a0 = 1 implied)
    float a2 = 0.0f;  ///< Feedback coefficient 2

    /// Calculate coefficients for given parameters
    /// @param type Filter response type
    /// @param frequency Cutoff/center frequency in Hz
    /// @param Q Quality factor (0.1 to 30)
    /// @param gainDb Gain in dB for shelf/peak types (ignored for others)
    /// @param sampleRate Sample rate in Hz
    [[nodiscard]] static BiquadCoefficients calculate(
        FilterType type,
        float frequency,
        float Q,
        float gainDb,
        float sampleRate
    ) noexcept;

    /// Constexpr version for compile-time coefficient calculation
    [[nodiscard]] static constexpr BiquadCoefficients calculateConstexpr(
        FilterType type,
        float frequency,
        float Q,
        float gainDb,
        float sampleRate
    ) noexcept;

    /// Check if coefficients represent a stable filter
    /// @return true if filter is stable (|a2| < 1)
    [[nodiscard]] bool isStable() const noexcept {
        // Jury stability criterion for second-order IIR filter:
        // 1. |a2| < 1
        // 2. |a1| < 1 + a2
        // Use small epsilon for floating-point tolerance at stability boundary
        constexpr float epsilon = 1e-6f;
        return std::abs(a2) < 1.0f + epsilon &&
               std::abs(a1) < 1.0f + a2 + epsilon;
    }

    /// Check if this is effectively bypass (unity gain, no filtering)
    [[nodiscard]] bool isBypass() const noexcept {
        constexpr float epsilon = 1e-6f;
        return std::abs(b0 - 1.0f) < epsilon &&
               std::abs(b1) < epsilon &&
               std::abs(b2) < epsilon &&
               std::abs(a1) < epsilon &&
               std::abs(a2) < epsilon;
    }
};

// =============================================================================
// Double-precision path for low corners (block-rate audit T5.61, shared-design 2.13)
// =============================================================================

namespace detail {

/// True when a float RBJ section at this corner drifts from its response by more than
/// 0.05 dB: fc/fs below 1.5e-3, scaled up by Q above 5 (a narrow band resolves its poles
/// worse). Measured against a double reference at 44.1 to 192 kHz, Q 0.1 to 30
/// (specs/block-rate-audit/float-state/T5.61.md): at and above the threshold the float
/// section stays within 0.025 dB; below it a 20 Hz low-pass at 192 kHz is +0.82 dB off.
[[nodiscard]] inline bool biquadNeedsDouble(float frequency, float Q, float sampleRate) noexcept {
    if (!(sampleRate > 0.0f)) {
        return false;
    }
    const double ratio = static_cast<double>(frequency) / static_cast<double>(sampleRate);
    return ratio < 1.5e-3 * std::max(1.0, static_cast<double>(Q) / 5.0);
}

/// BiquadCoefficients::calculate's design in double: the same clamps, the same formulas.
[[nodiscard]] inline BiquadSectionD biquadSectionD(FilterType type, float frequency, float Q, float gainDb,
                                                   float sampleRate) noexcept {
    if (sampleRate <= 0.0f) {
        return BiquadSectionD{};
    }
    const double fc = static_cast<double>(clampFrequency(frequency, sampleRate));
    const double q = static_cast<double>(clampQ(Q));
    const double omega = 2.0 * std::numbers::pi * fc / static_cast<double>(sampleRate);
    const double sinOmega = std::sin(omega);
    const double cosOmega = std::cos(omega);
    const double alpha = sinOmega / (2.0 * q);
    const double gainA = std::sqrt(std::pow(10.0, static_cast<double>(gainDb) / 20.0));
    const double beta = std::sqrt(gainA) / q;

    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a0 = 1.0, a1 = 0.0, a2 = 0.0;
    switch (type) {
        case FilterType::Lowpass:
            b0 = (1.0 - cosOmega) / 2.0; b1 = 1.0 - cosOmega; b2 = b0;
            a0 = 1.0 + alpha; a1 = -2.0 * cosOmega; a2 = 1.0 - alpha;
            break;
        case FilterType::Highpass:
            b0 = (1.0 + cosOmega) / 2.0; b1 = -(1.0 + cosOmega); b2 = b0;
            a0 = 1.0 + alpha; a1 = -2.0 * cosOmega; a2 = 1.0 - alpha;
            break;
        case FilterType::Bandpass:
            b0 = alpha; b1 = 0.0; b2 = -alpha;
            a0 = 1.0 + alpha; a1 = -2.0 * cosOmega; a2 = 1.0 - alpha;
            break;
        case FilterType::Notch:
            b0 = 1.0; b1 = -2.0 * cosOmega; b2 = 1.0;
            a0 = 1.0 + alpha; a1 = -2.0 * cosOmega; a2 = 1.0 - alpha;
            break;
        case FilterType::Allpass:
            b0 = 1.0 - alpha; b1 = -2.0 * cosOmega; b2 = 1.0 + alpha;
            a0 = 1.0 + alpha; a1 = -2.0 * cosOmega; a2 = 1.0 - alpha;
            break;
        case FilterType::LowShelf:
            b0 = gainA * ((gainA + 1.0) - (gainA - 1.0) * cosOmega + beta * sinOmega);
            b1 = 2.0 * gainA * ((gainA - 1.0) - (gainA + 1.0) * cosOmega);
            b2 = gainA * ((gainA + 1.0) - (gainA - 1.0) * cosOmega - beta * sinOmega);
            a0 = (gainA + 1.0) + (gainA - 1.0) * cosOmega + beta * sinOmega;
            a1 = -2.0 * ((gainA - 1.0) + (gainA + 1.0) * cosOmega);
            a2 = (gainA + 1.0) + (gainA - 1.0) * cosOmega - beta * sinOmega;
            break;
        case FilterType::HighShelf:
            b0 = gainA * ((gainA + 1.0) + (gainA - 1.0) * cosOmega + beta * sinOmega);
            b1 = -2.0 * gainA * ((gainA - 1.0) + (gainA + 1.0) * cosOmega);
            b2 = gainA * ((gainA + 1.0) + (gainA - 1.0) * cosOmega - beta * sinOmega);
            a0 = (gainA + 1.0) - (gainA - 1.0) * cosOmega + beta * sinOmega;
            a1 = 2.0 * ((gainA - 1.0) - (gainA + 1.0) * cosOmega);
            a2 = (gainA + 1.0) - (gainA - 1.0) * cosOmega - beta * sinOmega;
            break;
        case FilterType::Peak:
            b0 = 1.0 + alpha * gainA; b1 = -2.0 * cosOmega; b2 = 1.0 - alpha * gainA;
            a0 = 1.0 + alpha / gainA; a1 = -2.0 * cosOmega; a2 = 1.0 - alpha / gainA;
            break;
    }
    const double invA0 = 1.0 / a0;
    return BiquadSectionD{.b0 = b0 * invA0, .b1 = b1 * invA0, .b2 = b2 * invA0, .a1 = a1 * invA0, .a2 = a2 * invA0};
}

} // namespace detail

// =============================================================================
// Biquad Filter Class
// =============================================================================

/// @brief Transposed Direct Form II biquad filter.
///
/// Processes audio using the TDF2 difference equations:
/// @code
/// y[n] = b0*x[n] + z1[n-1]
/// z1[n] = b1*x[n] - a1*y[n] + z2[n-1]
/// z2[n] = b2*x[n] - a2*y[n]
/// @endcode
class Biquad {
public:
    // =========================================================================
    // Lifecycle
    // =========================================================================

    Biquad() noexcept = default;

    /// Construct with initial coefficients
    explicit Biquad(const BiquadCoefficients& coeffs) noexcept
        : coeffs_(coeffs) {}

    // =========================================================================
    // Configuration
    // =========================================================================

    /// Set coefficients directly (the float path; the state carries over)
    void setCoefficients(const BiquadCoefficients& coeffs) noexcept {
        coeffs_ = coeffs;
        if (precise_) {
            leavePrecise();
        }
    }

    /// Configure for specific filter type (calculates coefficients).
    /// A corner where a float section drifts (detail::biquadNeedsDouble) runs in double:
    /// coefficients and state (block-rate audit T5.61); every other corner keeps the
    /// float path bit for bit. The state carries over when the path changes.
    void configure(
        FilterType type,
        float frequency,
        float Q,
        float gainDb,
        float sampleRate
    ) noexcept {
        coeffs_ = BiquadCoefficients::calculate(type, frequency, Q, gainDb, sampleRate);
        if (detail::biquadNeedsDouble(detail::clampFrequency(frequency, sampleRate), detail::clampQ(Q), sampleRate)) {
            if (!precise_) {
                section_.z1 = static_cast<double>(z1_);
                section_.z2 = static_cast<double>(z2_);
                precise_ = true;
            }
            section_.setCoefficients(detail::biquadSectionD(type, frequency, Q, gainDb, sampleRate));
            coeffs_ = BiquadCoefficients{.b0 = static_cast<float>(section_.b0),
                                         .b1 = static_cast<float>(section_.b1),
                                         .b2 = static_cast<float>(section_.b2),
                                         .a1 = static_cast<float>(section_.a1),
                                         .a2 = static_cast<float>(section_.a2)};
        } else if (precise_) {
            leavePrecise();
        }
    }

    /// Get current coefficients
    [[nodiscard]] const BiquadCoefficients& coefficients() const noexcept {
        return coeffs_;
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// Process single sample using TDF2
    /// @param input Input sample
    /// @return Filtered output sample
    [[nodiscard]] float process(float input) noexcept {
        // Check for invalid input (NaN/Inf)
        if (!detail::isFiniteBits(input)) {
            reset();
            return 0.0f;
        }

        if (precise_) {
            return static_cast<float>(section_.process(static_cast<double>(input)));
        }

        // TDF2 difference equations
        const float output = coeffs_.b0 * input + z1_;
        // configure() sends every corner where detail::biquadNeedsDouble holds to the double path (T5.61).
        // float-state-ok: within 0.025 dB outside biquadNeedsDouble; setCoefficients() brings float coefficients.
        z1_ = coeffs_.b1 * input - coeffs_.a1 * output + z2_;
        z2_ = coeffs_.b2 * input - coeffs_.a2 * output;

        // Flush denormals to prevent CPU spikes
        z1_ = detail::flushDenormal(z1_);
        z2_ = detail::flushDenormal(z2_);

        return output;
    }

    /// Process buffer of samples in-place
    /// @param buffer Sample buffer (modified in place)
    /// @param numSamples Number of samples to process
    void processBlock(float* buffer, size_t numSamples) noexcept {
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] = process(buffer[i]);
        }
    }

    // =========================================================================
    // State Management
    // =========================================================================

    /// Clear filter state (call when restarting to prevent clicks)
    void reset() noexcept {
        z1_ = 0.0f;
        z2_ = 0.0f;
        section_.reset();
    }

    /// Get first state variable (for debugging/analysis)
    [[nodiscard]] float getZ1() const noexcept { return precise_ ? static_cast<float>(section_.z1) : z1_; }

    /// Get second state variable (for debugging/analysis)
    [[nodiscard]] float getZ2() const noexcept { return precise_ ? static_cast<float>(section_.z2) : z2_; }

private:
    // The cascade's block loop keeps every stage's state in locals (BiquadCascade::processBlock)
    template<size_t> friend class BiquadCascade;

    /// Back to the float path; the double state carries over.
    void leavePrecise() noexcept {
        z1_ = static_cast<float>(section_.z1);
        z2_ = static_cast<float>(section_.z2);
        section_.reset();
        precise_ = false;
    }

    BiquadSectionD section_;  ///< The double path's coefficients and state (precise_ only)
    bool precise_ = false;    ///< configure() picked the double path
    BiquadCoefficients coeffs_;
    float z1_ = 0.0f;
    float z2_ = 0.0f;
};

// =============================================================================
// Biquad Cascade (for steeper slopes)
// =============================================================================

/// @brief Cascade of biquad stages for steeper filter slopes.
///
/// Each stage adds 12 dB/octave to the slope:
/// - 1 stage = 12 dB/oct (2-pole)
/// - 2 stages = 24 dB/oct (4-pole)
/// - 3 stages = 36 dB/oct (6-pole)
/// - 4 stages = 48 dB/oct (8-pole)
template<size_t NumStages>
class BiquadCascade {
public:
    static_assert(NumStages >= 1 && NumStages <= 8,
        "BiquadCascade supports 1-8 stages (12-96 dB/oct)");

    // =========================================================================
    // Configuration
    // =========================================================================

    /// Set all stages for Butterworth response (maximally flat passband)
    /// @param type Lowpass or Highpass only
    /// @param frequency Cutoff frequency in Hz
    /// @param sampleRate Sample rate in Hz
    void setButterworth(
        FilterType type,
        float frequency,
        float sampleRate
    ) noexcept {
        for (size_t i = 0; i < NumStages; ++i) {
            const float q = butterworthQ(i, NumStages);
            stages_[i].configure(type, frequency, q, 0.0f, sampleRate);
        }
    }

    /// Set all stages for Linkwitz-Riley response (flat sum at crossover)
    void setLinkwitzRiley(
        FilterType type,
        float frequency,
        float sampleRate
    ) noexcept {
        for (size_t i = 0; i < NumStages; ++i) {
            const float q = linkwitzRileyQ(i, NumStages);
            stages_[i].configure(type, frequency, q, 0.0f, sampleRate);
        }
    }

    /// Set individual stage coefficients
    void setStage(size_t index, const BiquadCoefficients& coeffs) noexcept {
        if (index < NumStages) {
            stages_[index].setCoefficients(coeffs);
        }
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// Process single sample through all stages
    [[nodiscard]] float process(float input) noexcept {
        float x = input;
        for (auto& stage : stages_) {
            x = stage.process(x);
        }
        return x;
    }

    /// Process buffer through all stages.
    /// Sample-major: each sample runs through every stage before the next one, with the
    /// coefficients and state in locals, so the stages' recursions overlap instead of
    /// each stage making its own serial pass over the buffer. Per stage the arithmetic is
    /// Biquad::process's, in the same order, so the output is the stage-by-stage output.
    ///
    /// With four stages on x86 the stages run skewed in the four lanes of one SSE2 vector
    /// (lane s holds stage s at sample t - s), the same per-stage arithmetic lane-wise.
    void processBlock(float* buffer, size_t numSamples) noexcept {
        if (anyStageDouble()) {
            // A low corner runs its stage in double (Biquad::configure): per sample, as process().
            for (size_t i = 0; i < numSamples; ++i) {
                buffer[i] = process(buffer[i]);
            }
            return;
        }
#if KRATE_BIQUAD_CASCADE_SSE2
        if constexpr (NumStages == 4) {
            if (numSamples >= NumStages) {
                Skewed4 p(*this);
                p.fill(buffer);
                for (size_t t = 3; t < numSamples; ++t) {
                    buffer[t - 3] = p.step(buffer[t]);
                }
                p.drain(buffer, numSamples, *this);
                return;
            }
        }
#endif
        std::array<BiquadCoefficients, NumStages> c;
        std::array<float, NumStages> z1{};
        std::array<float, NumStages> z2{};
        for (size_t s = 0; s < NumStages; ++s) {
            c[s] = stages_[s].coeffs_;
            z1[s] = stages_[s].z1_;
            z2[s] = stages_[s].z2_;
        }
        for (size_t i = 0; i < numSamples; ++i) {
            float x = buffer[i];
            for (size_t s = 0; s < NumStages; ++s) {
                x = stageStep(c[s], z1[s], z2[s], x);
            }
            buffer[i] = x;
        }
        storeState(z1, z2);
    }

    /// Process two independent buffers through two cascades (e.g. the left and right
    /// channel of one filter). The output is a.processBlock(bufferA, n) and
    /// b.processBlock(bufferB, n); with four stages on x86 both skewed pipelines run in
    /// one loop, so their recursions overlap.
    static void processBlockPair(BiquadCascade& a, float* bufferA, BiquadCascade& b, float* bufferB,
                                 size_t numSamples) noexcept {
#if KRATE_BIQUAD_CASCADE_SSE2
        if constexpr (NumStages == 4) {
            if (numSamples >= NumStages && !a.anyStageDouble() && !b.anyStageDouble()) {
                Skewed4 pa(a);
                Skewed4 pb(b);
                pa.fill(bufferA);
                pb.fill(bufferB);
                for (size_t t = 3; t < numSamples; ++t) {
                    const float outA = pa.step(bufferA[t]);
                    const float outB = pb.step(bufferB[t]);
                    bufferA[t - 3] = outA;
                    bufferB[t - 3] = outB;
                }
                pa.drain(bufferA, numSamples, a);
                pb.drain(bufferB, numSamples, b);
                return;
            }
        }
#endif
        a.processBlock(bufferA, numSamples);
        b.processBlock(bufferB, numSamples);
    }

    // =========================================================================
    // State Management
    // =========================================================================

    /// Clear all stages
    void reset() noexcept {
        for (auto& stage : stages_) {
            stage.reset();
        }
    }

    /// Access individual stage
    [[nodiscard]] Biquad& stage(size_t index) noexcept {
        return stages_[std::min(index, NumStages - 1)];
    }

    /// Access individual stage (const)
    [[nodiscard]] const Biquad& stage(size_t index) const noexcept {
        return stages_[std::min(index, NumStages - 1)];
    }

    /// Number of stages in cascade
    [[nodiscard]] static constexpr size_t numStages() noexcept { return NumStages; }

    /// Total filter order (2 * NumStages poles)
    [[nodiscard]] static constexpr size_t order() noexcept { return 2 * NumStages; }

    /// Slope in dB/octave
    [[nodiscard]] static constexpr float slopeDbPerOctave() noexcept {
        return 6.0f * static_cast<float>(order());
    }

private:
    /// True when a stage runs its double path (configure() at a low corner)
    [[nodiscard]] bool anyStageDouble() const noexcept {
        for (const auto& stage : stages_) {
            if (stage.precise_) {
                return true;
            }
        }
        return false;
    }

    /// One stage, one sample: Biquad::process with the state in the caller's locals
    /// (a non-finite input resets the stage and yields 0).
    static float stageStep(const BiquadCoefficients& c, float& z1, float& z2, float x) noexcept {
        if (!detail::isFiniteBits(x)) {
            z1 = 0.0f;
            z2 = 0.0f;
            return 0.0f;
        }
        const float output = c.b0 * x + z1;
        z1 = detail::flushDenormal(c.b1 * x - c.a1 * output + z2);
        z2 = detail::flushDenormal(c.b2 * x - c.a2 * output);
        return output;
    }

    void storeState(const std::array<float, NumStages>& z1, const std::array<float, NumStages>& z2) noexcept {
        for (size_t s = 0; s < NumStages; ++s) {
            stages_[s].z1_ = z1[s];
            stages_[s].z2_ = z2[s];
        }
    }

#if KRATE_BIQUAD_CASCADE_SSE2
    /// Four stages skewed across the lanes of one vector: at step t lane s runs stage s on
    /// sample t - s, fed by lane s - 1's output of the previous step. The first and last
    /// three steps (the pipeline filling and draining) run the lanes that hold a sample
    /// with stageStep. Each lane's arithmetic is stageStep's: products, then the sums in
    /// source order, the denormal flush as the same two compares, and a non-finite stage
    /// input zeroing that stage's output and state. numSamples >= 4.
    ///
    /// One instance is one cascade's pipeline (coefficient vectors, state, the last step's
    /// outputs); processBlock runs one, processBlockPair two in one loop, whose independent
    /// recursions then overlap.
    struct Skewed4 {
        std::array<BiquadCoefficients, 4> c;
        std::array<float, 4> z1{};
        std::array<float, 4> z2{};
        std::array<float, 4> y{};
        __m128 b0, b1, b2, a1, a2, vz1, vz2, vy;

        explicit Skewed4(const BiquadCascade& cascade) noexcept {
            for (size_t s = 0; s < 4; ++s) {
                c[s] = cascade.stages_[s].coeffs_;
                z1[s] = cascade.stages_[s].z1_;
                z2[s] = cascade.stages_[s].z2_;
            }
            b0 = _mm_setr_ps(c[0].b0, c[1].b0, c[2].b0, c[3].b0);
            b1 = _mm_setr_ps(c[0].b1, c[1].b1, c[2].b1, c[3].b1);
            b2 = _mm_setr_ps(c[0].b2, c[1].b2, c[2].b2, c[3].b2);
            a1 = _mm_setr_ps(c[0].a1, c[1].a1, c[2].a1, c[3].a1);
            a2 = _mm_setr_ps(c[0].a2, c[1].a2, c[2].a2, c[3].a2);
            vz1 = _mm_setzero_ps();
            vz2 = _mm_setzero_ps();
            vy = _mm_setzero_ps();
        }

        /// Steps 0-2: after step t, y[s] holds stage s's output of sample t - s.
        void fill(const float* buffer) noexcept {
            for (size_t t = 0; t < 3; ++t) {
                for (size_t s = t + 1; s-- > 0;) {  // highest lane first: it reads y[s - 1] of step t - 1
                    y[s] = stageStep(c[s], z1[s], z2[s], s == 0 ? buffer[t] : y[s - 1]);
                }
            }
            vz1 = _mm_setr_ps(z1[0], z1[1], z1[2], z1[3]);
            vz2 = _mm_setr_ps(z2[0], z2[1], z2[2], z2[3]);
            vy = _mm_setr_ps(y[0], y[1], y[2], 0.0f);
        }

        /// Step t >= 3: lane s runs stage s on sample t - s; returns stage 3's output of
        /// sample t - 3 (behind the read position, so in place is safe).
        float step(float in) noexcept {
            const __m128 posThr = _mm_set1_ps(kDenormalThreshold);
            const __m128 negThr = _mm_set1_ps(-kDenormalThreshold);
            const __m128i expMask = _mm_set1_epi32(0x7F800000);
            __m128 x = _mm_castsi128_ps(_mm_slli_si128(_mm_castps_si128(vy), 4));
            x = _mm_move_ss(x, _mm_set_ss(in));
            const __m128i bits = _mm_and_si128(_mm_castps_si128(x), expMask);
            const __m128 nonFinite = _mm_castsi128_ps(_mm_cmpeq_epi32(bits, expMask));
            __m128 y0 = _mm_add_ps(_mm_mul_ps(b0, x), vz1);
            __m128 nz1 = _mm_add_ps(_mm_sub_ps(_mm_mul_ps(b1, x), _mm_mul_ps(a1, y0)), vz2);
            __m128 nz2 = _mm_sub_ps(_mm_mul_ps(b2, x), _mm_mul_ps(a2, y0));
            nz1 = _mm_andnot_ps(_mm_and_ps(_mm_cmpgt_ps(nz1, negThr), _mm_cmplt_ps(nz1, posThr)), nz1);
            nz2 = _mm_andnot_ps(_mm_and_ps(_mm_cmpgt_ps(nz2, negThr), _mm_cmplt_ps(nz2, posThr)), nz2);
            vy = _mm_andnot_ps(nonFinite, y0);
            vz1 = _mm_andnot_ps(nonFinite, nz1);
            vz2 = _mm_andnot_ps(nonFinite, nz2);
            return _mm_cvtss_f32(_mm_shuffle_ps(vy, vy, _MM_SHUFFLE(3, 3, 3, 3)));
        }

        /// Lanes 1-3 finish the last three samples, then the state goes back to @p cascade.
        void drain(float* buffer, size_t numSamples, BiquadCascade& cascade) noexcept {
            alignas(16) std::array<float, 4> tmp{};
            _mm_store_ps(tmp.data(), vy);
            y = tmp;
            _mm_store_ps(tmp.data(), vz1);
            z1 = tmp;
            _mm_store_ps(tmp.data(), vz2);
            z2 = tmp;
            for (size_t t = 0; t < 3; ++t) {
                for (size_t s = 3; s > t; --s) {  // highest lane first, as in fill()
                    y[s] = stageStep(c[s], z1[s], z2[s], y[s - 1]);
                }
                buffer[numSamples - 3 + t] = y[3];
            }
            for (size_t s = 0; s < 4; ++s) {
                cascade.stages_[s].z1_ = z1[s];
                cascade.stages_[s].z2_ = z2[s];
            }
        }
    };
#endif

    std::array<Biquad, NumStages> stages_;
};

// =============================================================================
// Common Cascade Type Aliases
// =============================================================================

using Biquad12dB = Biquad;               ///< 12 dB/oct (2-pole)
using Biquad24dB = BiquadCascade<2>;     ///< 24 dB/oct (4-pole)
using Biquad36dB = BiquadCascade<3>;     ///< 36 dB/oct (6-pole)
using Biquad48dB = BiquadCascade<4>;     ///< 48 dB/oct (8-pole)

// =============================================================================
// SmoothedBiquad Class
// =============================================================================

/// @brief Biquad filter with smoothed coefficient updates for click-free modulation.
class SmoothedBiquad {
public:
    // =========================================================================
    // Configuration
    // =========================================================================

    /// Set smoothing time for coefficient transitions
    /// @param milliseconds Transition time (1-100ms typical, default 10ms)
    /// @param sampleRate Current sample rate
    void setSmoothingTime(float milliseconds, float sampleRate) noexcept {
        const float timeSeconds = milliseconds * 0.001f;
        smootherB0_.setTime(timeSeconds, sampleRate);
        smootherB1_.setTime(timeSeconds, sampleRate);
        smootherB2_.setTime(timeSeconds, sampleRate);
        smootherA1_.setTime(timeSeconds, sampleRate);
        smootherA2_.setTime(timeSeconds, sampleRate);
        sampleRate_ = sampleRate;
    }

    /// Set target filter parameters (will smooth towards these)
    void setTarget(
        FilterType type,
        float frequency,
        float Q,
        float gainDb,
        float sampleRate
    ) noexcept {
        target_ = BiquadCoefficients::calculate(type, frequency, Q, gainDb, sampleRate);
        sampleRate_ = sampleRate;
    }

    /// Immediately jump to target (no smoothing, may click)
    void snapToTarget() noexcept {
        smootherB0_.reset(target_.b0);
        smootherB1_.reset(target_.b1);
        smootherB2_.reset(target_.b2);
        smootherA1_.reset(target_.a1);
        smootherA2_.reset(target_.a2);
        filter_.setCoefficients(target_);
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// Process single sample with coefficient interpolation
    [[nodiscard]] float process(float input) noexcept {
        // Update filter with smoothed coefficients
        BiquadCoefficients smoothed;
        smoothed.b0 = smootherB0_.process(target_.b0);
        smoothed.b1 = smootherB1_.process(target_.b1);
        smoothed.b2 = smootherB2_.process(target_.b2);
        smoothed.a1 = smootherA1_.process(target_.a1);
        smoothed.a2 = smootherA2_.process(target_.a2);

        filter_.setCoefficients(smoothed);
        return filter_.process(input);
    }

    /// Process buffer with coefficient interpolation
    void processBlock(float* buffer, size_t numSamples) noexcept {
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] = process(buffer[i]);
        }
    }

    // =========================================================================
    // State
    // =========================================================================

    /// Check if smoothing is still in progress
    [[nodiscard]] bool isSmoothing() const noexcept {
        // Use 1e-5 threshold - tighter values cause excessive smoothing time
        // For audio, coefficient precision beyond 1e-5 is inaudible
        constexpr float epsilon = 1e-5f;
        return std::abs(smootherB0_.getValue() - target_.b0) > epsilon ||
               std::abs(smootherB1_.getValue() - target_.b1) > epsilon ||
               std::abs(smootherB2_.getValue() - target_.b2) > epsilon ||
               std::abs(smootherA1_.getValue() - target_.a1) > epsilon ||
               std::abs(smootherA2_.getValue() - target_.a2) > epsilon;
    }

    /// Clear filter and smoother state
    void reset() noexcept {
        filter_.reset();
        snapToTarget();
    }

private:
    Biquad filter_;
    BiquadCoefficients target_;  // Default: b0=1, others=0 (bypass)

    // One-pole smoothers for each coefficient (inline implementation)
    // Double coefficient and state (block-rate audit T5.61): a float state stalled where
    // coeff * (state - target) rounded back onto the same float, short of the target by
    // ulp / (2 (1 - coeff)), which left the filter -11.9 dB off a 100 Hz target at 192 kHz.
    struct Smoother {
        double coeff_ = 0.0;
        double state_ = 0.0;

        void setTime(float timeSeconds, float sampleRate) noexcept {
            if (timeSeconds <= 0.0f) {
                coeff_ = 0.0;
            } else {
                coeff_ = std::exp(-1.0 / (static_cast<double>(timeSeconds) * static_cast<double>(sampleRate)));
            }
        }

        [[nodiscard]] float process(float target) noexcept {
            const double t = static_cast<double>(target);
            state_ = t + coeff_ * (state_ - t);
            return static_cast<float>(state_);
        }

        void reset(float value) noexcept {
            state_ = static_cast<double>(value);
        }

        [[nodiscard]] float getValue() const noexcept {
            return static_cast<float>(state_);
        }
    };

    Smoother smootherB0_{.coeff_ = 0.0f, .state_ = 1.0f};   // Initialize to match target_.b0
    Smoother smootherB1_{.coeff_ = 0.0f, .state_ = 0.0f};
    Smoother smootherB2_{.coeff_ = 0.0f, .state_ = 0.0f};
    Smoother smootherA1_{.coeff_ = 0.0f, .state_ = 0.0f};
    Smoother smootherA2_{.coeff_ = 0.0f, .state_ = 0.0f};

    float sampleRate_ = 44100.0f;
};

// =============================================================================
// Coefficient Calculation Implementation
// =============================================================================

inline BiquadCoefficients BiquadCoefficients::calculate(
    FilterType type,
    float frequency,
    float Q,
    float gainDb,
    float sampleRate
) noexcept {
    // Return bypass for invalid sample rate
    if (sampleRate <= 0.0f) {
        return BiquadCoefficients{};  // Default bypass coefficients
    }

    // Clamp parameters to valid ranges
    frequency = detail::clampFrequency(frequency, sampleRate);
    Q = detail::clampQ(Q);

    // Common intermediate values
    const float omega = kTwoPi * frequency / sampleRate;
    const float sinOmega = std::sin(omega);
    const float cosOmega = std::cos(omega);
    const float alpha = sinOmega / (2.0f * Q);

    float b0 = 0.0f;
    float b1 = 0.0f;
    float b2 = 0.0f;
    float a0 = 0.0f;
    float a1 = 0.0f;
    float a2 = 0.0f;

    switch (type) {
        case FilterType::Lowpass: {
            b0 = (1.0f - cosOmega) / 2.0f;
            b1 = 1.0f - cosOmega;
            b2 = (1.0f - cosOmega) / 2.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::Highpass: {
            b0 = (1.0f + cosOmega) / 2.0f;
            b1 = -(1.0f + cosOmega);
            b2 = (1.0f + cosOmega) / 2.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::Bandpass: {
            b0 = alpha;
            b1 = 0.0f;
            b2 = -alpha;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::Notch: {
            b0 = 1.0f;
            b1 = -2.0f * cosOmega;
            b2 = 1.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::Allpass: {
            b0 = 1.0f - alpha;
            b1 = -2.0f * cosOmega;
            b2 = 1.0f + alpha;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::LowShelf: {
            const float A = std::sqrt(std::pow(10.0f, gainDb / 20.0f));
            const float beta = std::sqrt(A) / Q;

            b0 = A * ((A + 1.0f) - (A - 1.0f) * cosOmega + beta * sinOmega);
            b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosOmega);
            b2 = A * ((A + 1.0f) - (A - 1.0f) * cosOmega - beta * sinOmega);
            a0 = (A + 1.0f) + (A - 1.0f) * cosOmega + beta * sinOmega;
            a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cosOmega);
            a2 = (A + 1.0f) + (A - 1.0f) * cosOmega - beta * sinOmega;
            break;
        }
        case FilterType::HighShelf: {
            const float A = std::sqrt(std::pow(10.0f, gainDb / 20.0f));
            const float beta = std::sqrt(A) / Q;

            b0 = A * ((A + 1.0f) + (A - 1.0f) * cosOmega + beta * sinOmega);
            b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosOmega);
            b2 = A * ((A + 1.0f) + (A - 1.0f) * cosOmega - beta * sinOmega);
            a0 = (A + 1.0f) - (A - 1.0f) * cosOmega + beta * sinOmega;
            a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cosOmega);
            a2 = (A + 1.0f) - (A - 1.0f) * cosOmega - beta * sinOmega;
            break;
        }
        case FilterType::Peak: {
            const float A = std::sqrt(std::pow(10.0f, gainDb / 20.0f));

            b0 = 1.0f + alpha * A;
            b1 = -2.0f * cosOmega;
            b2 = 1.0f - alpha * A;
            a0 = 1.0f + alpha / A;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha / A;
            break;
        }
    }

    // Normalize coefficients (a0 = 1)
    BiquadCoefficients coeffs;
    const float invA0 = 1.0f / a0;
    coeffs.b0 = b0 * invA0;
    coeffs.b1 = b1 * invA0;
    coeffs.b2 = b2 * invA0;
    coeffs.a1 = a1 * invA0;
    coeffs.a2 = a2 * invA0;

    return coeffs;
}

constexpr BiquadCoefficients BiquadCoefficients::calculateConstexpr(
    FilterType type,
    float frequency,
    float Q,
    float gainDb,
    float sampleRate
) noexcept {
    // Return bypass for invalid sample rate
    if (sampleRate <= 0.0f) {
        return BiquadCoefficients{};  // Default bypass coefficients
    }

    // Clamp parameters to valid ranges
    const float maxFreq = sampleRate * detail::kMaxFrequencyRatio;
    // Ensure valid clamping bounds (maxFreq must be >= minFreq)
    if (maxFreq < kMinFilterFrequency) {
        frequency = maxFreq;
    } else {
        if (frequency < kMinFilterFrequency) {
            frequency = kMinFilterFrequency;
        } else if (frequency > maxFreq) {
            frequency = maxFreq;
        }
    }
    Q = std::clamp(Q, kMinQ, kMaxQ);

    // Common intermediate values using constexpr math
    const float omega = kTwoPi * frequency / sampleRate;
    const float sinOmega = detail::constexprSin(omega);
    const float cosOmega = detail::constexprCos(omega);
    const float alpha = sinOmega / (2.0f * Q);

    float b0 = 0.0f;
    float b1 = 0.0f;
    float b2 = 0.0f;
    float a0 = 0.0f;
    float a1 = 0.0f;
    float a2 = 0.0f;

    switch (type) {
        case FilterType::Lowpass: {
            b0 = (1.0f - cosOmega) / 2.0f;
            b1 = 1.0f - cosOmega;
            b2 = (1.0f - cosOmega) / 2.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::Highpass: {
            b0 = (1.0f + cosOmega) / 2.0f;
            b1 = -(1.0f + cosOmega);
            b2 = (1.0f + cosOmega) / 2.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::Bandpass: {
            b0 = alpha;
            b1 = 0.0f;
            b2 = -alpha;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::Notch: {
            b0 = 1.0f;
            b1 = -2.0f * cosOmega;
            b2 = 1.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::Allpass: {
            b0 = 1.0f - alpha;
            b1 = -2.0f * cosOmega;
            b2 = 1.0f + alpha;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha;
            break;
        }
        case FilterType::LowShelf: {
            const float A = detail::constexprSqrt(detail::constexprPow10(gainDb / 20.0f));
            const float beta = detail::constexprSqrt(A) / Q;

            b0 = A * ((A + 1.0f) - (A - 1.0f) * cosOmega + beta * sinOmega);
            b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosOmega);
            b2 = A * ((A + 1.0f) - (A - 1.0f) * cosOmega - beta * sinOmega);
            a0 = (A + 1.0f) + (A - 1.0f) * cosOmega + beta * sinOmega;
            a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cosOmega);
            a2 = (A + 1.0f) + (A - 1.0f) * cosOmega - beta * sinOmega;
            break;
        }
        case FilterType::HighShelf: {
            const float A = detail::constexprSqrt(detail::constexprPow10(gainDb / 20.0f));
            const float beta = detail::constexprSqrt(A) / Q;

            b0 = A * ((A + 1.0f) + (A - 1.0f) * cosOmega + beta * sinOmega);
            b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosOmega);
            b2 = A * ((A + 1.0f) + (A - 1.0f) * cosOmega - beta * sinOmega);
            a0 = (A + 1.0f) - (A - 1.0f) * cosOmega + beta * sinOmega;
            a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cosOmega);
            a2 = (A + 1.0f) - (A - 1.0f) * cosOmega - beta * sinOmega;
            break;
        }
        case FilterType::Peak: {
            const float A = detail::constexprSqrt(detail::constexprPow10(gainDb / 20.0f));

            b0 = 1.0f + alpha * A;
            b1 = -2.0f * cosOmega;
            b2 = 1.0f - alpha * A;
            a0 = 1.0f + alpha / A;
            a1 = -2.0f * cosOmega;
            a2 = 1.0f - alpha / A;
            break;
        }
    }

    // Normalize coefficients (a0 = 1)
    BiquadCoefficients coeffs;
    const float invA0 = 1.0f / a0;
    coeffs.b0 = b0 * invA0;
    coeffs.b1 = b1 * invA0;
    coeffs.b2 = b2 * invA0;
    coeffs.a1 = a1 * invA0;
    coeffs.a2 = a2 * invA0;

    return coeffs;
}

} // namespace Krate::DSP

