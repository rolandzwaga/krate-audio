// ==============================================================================
// Layer 1: DSP Primitive - Parameter Smoother
// ==============================================================================
// Real-time safe parameter interpolation primitives for audio applications.
// Provides three smoother types:
// - OnePoleSmoother: Exponential approach for most parameters
// - LinearRamp: Constant rate for tape-like pitch effects
// - PreciseLinearRamp: double, sample-counted ramp (glides; rate or duration mode)
// - SlewLimiter: Maximum rate limiting with separate rise/fall rates
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, zero allocations in process)
// - Principle III: Modern C++ (constexpr, RAII, value semantics, C++20)
// - Principle IX: Layer 1 (depends only on Layer 0 / standard library)
// - Principle X: DSP Constraints (sample-accurate transitions)
// - Principle XII: Test-First Development
//
// Reference: specs/005-parameter-smoother/spec.md
// ==============================================================================

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

// Layer 0 dependency for shared math utilities
#include <krate/dsp/core/db_utils.h>


namespace Krate::DSP {

// =============================================================================
// Compiler Compatibility Macros
// =============================================================================

/// @brief Cross-platform noinline attribute to prevent function inlining.
/// Required to prevent branch elimination with NaN checks under /fp:fast.
#ifdef _MSC_VER
#define ITERUM_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#define ITERUM_NOINLINE __attribute__((noinline))
#else
#define ITERUM_NOINLINE
#endif

// =============================================================================
// Constants
// =============================================================================

/// Default smoothing time in milliseconds (5ms is standard for most parameters)
inline constexpr float kDefaultSmoothingTimeMs = 5.0f;

/// Threshold for detecting smoothing completion (below audible for normalized values)
inline constexpr float kCompletionThreshold = 0.0001f;

/// Minimum allowed smoothing time in milliseconds
inline constexpr float kMinSmoothingTimeMs = 0.1f;

/// Maximum allowed smoothing time in milliseconds
inline constexpr float kMaxSmoothingTimeMs = 1000.0f;

// Note: kDenormalThreshold, isNaN, isInf, flushDenormal, and constexprExp
// are provided by dsp/core/db_utils.h (Layer 0)

// =============================================================================
// Utility Functions
// =============================================================================

/// @brief Calculate one-pole smoothing coefficient from time constant and sample rate.
/// The coefficient determines the exponential smoothing rate.
/// Formula: coeff = exp(-1.0 / (tau * sampleRate))
/// where tau is derived from smoothTimeMs (time to reach ~99% = 5 * tau)
/// @param smoothTimeMs Time to reach 99% of target (in milliseconds)
/// @param sampleRate Sample rate in Hz
/// @return Coefficient for one-pole filter (0.0 to 1.0)
[[nodiscard]] constexpr float calculateOnePolCoefficient(
    float smoothTimeMs,
    float sampleRate
) noexcept {
    // Clamp smoothing time to valid range
    const float clampedTime = std::clamp(smoothTimeMs, kMinSmoothingTimeMs, kMaxSmoothingTimeMs);

    // Time to 99% ≈ 5 * tau, so tau = smoothTimeMs / 5.0
    // But we specify smoothTimeMs as time to 99%, so:
    // coefficient = exp(-1.0 / (tau * sampleRate))
    // where tau = smoothTimeMs / (5.0 * 1000.0) (convert ms to seconds, divide by 5)
    // Simplified: coeff = exp(-5000.0 / (smoothTimeMs * sampleRate))
    const float exponent = -5000.0f / (clampedTime * sampleRate);
    return detail::constexprExp(exponent);
}

/// @brief Calculate linear ramp increment per sample.
/// @param delta Total change (target - current)
/// @param rampTimeMs Duration of ramp in milliseconds
/// @param sampleRate Sample rate in Hz
/// @return Per-sample increment value
[[nodiscard]] constexpr float calculateLinearIncrement(
    float delta,
    float rampTimeMs,
    float sampleRate
) noexcept {
    if (rampTimeMs <= 0.0f) return delta;  // Instant transition
    const float numSamples = rampTimeMs * 0.001f * sampleRate;
    return (numSamples > 0.0f) ? delta / numSamples : delta;
}

namespace detail {

/// True when a float accumulator that adds `step` to a value of up to `magnitude` can
/// round each step by more than 0.1 % of it (step under 500 ulps of the magnitude), so
/// a ramp could end more than 0.1 % off its time (block-rate audit T5.61: a 5 s 0 -> 1
/// ramp at 192 kHz ended 1.34 % late). Such a ramp accumulates in double.
[[nodiscard]] inline bool floatStepNeedsDouble(float step, float magnitude) noexcept {
    const float s = std::abs(step);
    return s > 0.0f && s < 500.0f * 0x1.0p-23f * std::abs(magnitude);
}

} // namespace detail

/// @brief Convert rate from units/ms to units/sample.
/// @param unitsPerMs Rate in units per millisecond
/// @param sampleRate Sample rate in Hz
/// @return Rate in units per sample
[[nodiscard]] constexpr float calculateSlewRate(
    float unitsPerMs,
    float sampleRate
) noexcept {
    // Convert ms to seconds: unitsPerMs / 1000 = unitsPerSec
    // Divide by sampleRate to get unitsPerSample
    return unitsPerMs / (sampleRate * 0.001f);
}

// =============================================================================
// OnePoleSmoother
// =============================================================================

/// @brief Exponential smoothing for audio parameters.
///
/// Uses first-order IIR filter topology for natural exponential approach.
/// Formula: output = target + coefficient * (output - target)
///
/// Use for: gain, filter cutoff, mix levels, most UI parameters.
/// Characteristic: Fast initial response, asymptotic approach to target.
///
/// The value and the coefficient are kept in double (output float): a float step
/// stalls once (1 - coeff) x |d| < 0.5 ulp(target), which grows with the sample rate,
/// so a float smoother never reached kCompletionThreshold at high rates or long
/// times (BR-250). In double the stall point is far below the threshold, so every
/// smoother completes at kCompletionThreshold at every rate.
class OnePoleSmoother {
public:
    /// @brief Default constructor - initializes to 0 with default smoothing time.
    OnePoleSmoother() noexcept
        : coefficient_(0.0)
        , current_(0.0)
        , target_(0.0f)
        , timeMs_(kDefaultSmoothingTimeMs)
        , sampleRate_(44100.0f) {
        coefficient_ = coefficientFor(timeMs_, sampleRate_);
    }

    /// @brief Construct with initial value.
    /// @param initialValue Starting value for both current and target
    explicit OnePoleSmoother(float initialValue) noexcept
        : coefficient_(0.0)
        , current_(static_cast<double>(initialValue))
        , target_(initialValue)
        , timeMs_(kDefaultSmoothingTimeMs)
        , sampleRate_(44100.0f) {
        coefficient_ = coefficientFor(timeMs_, sampleRate_);
    }

    /// @brief Configure smoothing time and sample rate.
    /// @param smoothTimeMs Time to reach 99% of target (in milliseconds)
    /// @param sampleRate Sample rate in Hz
    void configure(float smoothTimeMs, float sampleRate) noexcept {
        timeMs_ = smoothTimeMs;
        sampleRate_ = sampleRate;
        coefficient_ = coefficientFor(timeMs_, sampleRate_);
    }

    /// @brief Set the target value to approach.
    /// NaN is treated as 0, infinity is clamped.
    /// Uses noinline to ensure NaN detection works under /fp:fast.
    /// @param target New target value
    ITERUM_NOINLINE void setTarget(float target) noexcept {
        if (detail::isNaN(target)) {
            target_ = 0.0f;
            current_ = 0.0;
            return;
        }
        if (detail::isInf(target)) {
            target_ = (target > 0.0f) ? 1e10f : -1e10f;
            return;
        }
        target_ = target;
    }

    /// @brief Get the current target value.
    /// @return Current target
    [[nodiscard]] float getTarget() const noexcept {
        return target_;
    }

    /// @brief Get the current smoothed value without advancing state.
    /// @return Current smoothed value
    [[nodiscard]] float getCurrentValue() const noexcept {
        return static_cast<float>(current_);
    }

    /// @brief Process one sample and return smoothed value.
    /// @return Current smoothed value after one step
    [[nodiscard]] float process() noexcept {
        const double target = static_cast<double>(target_);

        // Check if already complete
        if (std::abs(current_ - target) < static_cast<double>(kCompletionThreshold)) {
            current_ = target;
            return target_;
        }

        // Exponential smoothing: output = target + coeff * (output - target).
        // No denormal flush: the step completes 1e-4 from the target, so the
        // double state never gets near the denormal range.
        current_ = target + coefficient_ * (current_ - target);

        return static_cast<float>(current_);
    }

    /// @brief Process a block of samples, writing smoothed values.
    /// @param output Buffer to write smoothed values
    /// @param numSamples Number of samples to process
    void processBlock(float* output, size_t numSamples) noexcept {
        if (isComplete()) {
            // Fill with constant value for efficiency
            for (size_t i = 0; i < numSamples; ++i) {
                output[i] = target_;
            }
            return;
        }

        for (size_t i = 0; i < numSamples; ++i) {
            output[i] = process();
        }
    }

    /// @brief Check if smoothing is complete (within threshold of target).
    /// @return true if current value is within kCompletionThreshold of target
    [[nodiscard]] bool isComplete() const noexcept {
        return std::abs(current_ - static_cast<double>(target_)) < static_cast<double>(kCompletionThreshold);
    }

    /// @brief Advance the smoother by N samples in O(1) using closed-form.
    ///
    /// Equivalent to calling process() N times but uses the exponential
    /// formula: current = target + (current - target) * coeff^N.
    /// Essential for correct smoothing when processing once per audio block.
    ///
    /// @param numSamples Number of samples to advance
    void advanceSamples(size_t numSamples) noexcept {
        if (numSamples == 0 || isComplete()) {
            return;
        }
        const double target = static_cast<double>(target_);
        const double coeffN = std::pow(coefficient_, static_cast<double>(numSamples));
        current_ = target + (current_ - target) * coeffN;
        if (std::abs(current_ - target) < static_cast<double>(kCompletionThreshold)) {
            current_ = target;
        }
    }

    /// @brief Immediately set current value to target (no smoothing).
    void snapToTarget() noexcept {
        current_ = target_;
    }

    /// @brief Immediately set both current and target to a new value.
    /// @param value New value for both current and target
    void snapTo(float value) noexcept {
        if (detail::isNaN(value)) {
            value = 0.0f;
        }
        if (detail::isInf(value)) {
            value = (value > 0.0f) ? 1e10f : -1e10f;
        }
        current_ = value;
        target_ = value;
    }

    /// @brief Reset to initial state (value 0, target 0).
    void reset() noexcept {
        current_ = 0.0f;
        target_ = 0.0f;
    }

    /// @brief Update sample rate (recalculates coefficient).
    /// @param sampleRate New sample rate in Hz
    void setSampleRate(float sampleRate) noexcept {
        sampleRate_ = sampleRate;
        coefficient_ = coefficientFor(timeMs_, sampleRate_);
    }

    /// calculateOnePolCoefficient's formula, exp(-5000 / (T x fs)), in double: at
    /// 1000 ms / 192 kHz 1 - coeff is 2.6e-5, which a float coefficient holds only
    /// to about 0.1 %. A rate that is not positive gives 0 (an instant step).
    /// Public so the lane-batched transcriptions of advanceSamples (HarmonicCloud's
    /// drift lanes, EntropyProcessor's OU banks) hold exactly this coefficient.
    [[nodiscard]] static double coefficientFor(float smoothTimeMs, float sampleRate) noexcept {
        const double samplesTimes1000 =
            static_cast<double>(std::clamp(smoothTimeMs, kMinSmoothingTimeMs, kMaxSmoothingTimeMs)) *
            static_cast<double>(sampleRate);
        if (!(samplesTimes1000 > 0.0)) {
            return 0.0;
        }
        return std::exp(-5000.0 / samplesTimes1000);
    }

private:
    double coefficient_;  ///< Smoothing coefficient (0.0-1.0)
    double current_;      ///< Current smoothed value
    float target_;       ///< Target value to approach
    float timeMs_;       ///< Configured smoothing time in ms
    float sampleRate_;   ///< Sample rate in Hz
};

// =============================================================================
// LinearRamp
// =============================================================================

/// @brief Constant-rate parameter changes for predictable transitions.
///
/// The rate of change is constant throughout the transition.
///
/// Use for: delay time (creates tape-like pitch effect), crossfades.
/// Characteristic: Predictable duration, constant rate of change.
class LinearRamp {
public:
    /// @brief Default constructor - initializes to 0 with default ramp time.
    LinearRamp() noexcept
        : increment_(0.0f)
        , current_(0.0f)
        , target_(0.0f)
        , rampTimeMs_(kDefaultSmoothingTimeMs)
        , sampleRate_(44100.0f) {
    }

    /// @brief Construct with initial value.
    /// @param initialValue Starting value for both current and target
    explicit LinearRamp(float initialValue) noexcept
        : increment_(0.0f)
        , current_(initialValue)
        , target_(initialValue)
        , rampTimeMs_(kDefaultSmoothingTimeMs)
        , sampleRate_(44100.0f) {
    }

    /// @brief Configure ramp time and sample rate.
    /// @param rampTimeMs Time to complete full 0-1 ramp (in milliseconds)
    /// @param sampleRate Sample rate in Hz
    void configure(float rampTimeMs, float sampleRate) noexcept {
        rampTimeMs_ = rampTimeMs;
        sampleRate_ = sampleRate;
        // Recalculate increment if we have an active transition
        if (current_ != target_) {
            increment_ = calculateLinearIncrement(target_ - current_, rampTimeMs_, sampleRate_);
            updatePrecision();
        }
    }

    /// @brief Set the target value to ramp toward.
    /// Recalculates increment based on distance to target.
    /// Uses noinline to ensure NaN detection works under /fp:fast.
    /// @param target New target value
    ITERUM_NOINLINE void setTarget(float target) noexcept {
        if (detail::isNaN(target)) {
            target_ = 0.0f;
            current_ = 0.0f;
            increment_ = 0.0f;
            precise_ = false;
            return;
        }
        if (detail::isInf(target)) {
            target = (target > 0.0f) ? 1e10f : -1e10f;
        }
        target_ = target;
        increment_ = calculateLinearIncrement(target_ - current_, rampTimeMs_, sampleRate_);
        updatePrecision();
    }

    /// @brief Get the current target value.
    /// @return Current target
    [[nodiscard]] float getTarget() const noexcept {
        return target_;
    }

    /// @brief Get the current ramped value without advancing state.
    /// @return Current value
    [[nodiscard]] float getCurrentValue() const noexcept {
        return current_;
    }

    /// @brief Process one sample and return ramped value.
    /// @return Current ramped value after one step
    [[nodiscard]] float process() noexcept {
        // Check if at target
        if (current_ == target_) {
            return current_;
        }

        if (precise_) {
            // A step under 500 ulps of the value (detail::floatStepNeedsDouble): accumulate in double
            const double target = static_cast<double>(target_);
            preciseCurrent_ += preciseIncrement_;
            if ((preciseIncrement_ > 0.0 && preciseCurrent_ >= target) ||
                (preciseIncrement_ < 0.0 && preciseCurrent_ <= target)) {
                preciseCurrent_ = target;
            }
            current_ = detail::flushDenormal(static_cast<float>(preciseCurrent_));
            if (current_ == target_) {
                precise_ = false;
            }
            return current_;
        }

        // Apply increment
        // float-state-ok: the float path runs only where detail::floatStepNeedsDouble is false (step resolved to 0.1 %, T5.61)
        current_ += increment_;

        // Clamp to prevent overshoot
        if ((increment_ > 0.0f && current_ > target_) ||
            (increment_ < 0.0f && current_ < target_)) {
            current_ = target_;
        }

        // Flush denormals
        current_ = detail::flushDenormal(current_);

        return current_;
    }

    /// @brief Process a block of samples, writing ramped values.
    /// @param output Buffer to write ramped values
    /// @param numSamples Number of samples to process
    void processBlock(float* output, size_t numSamples) noexcept {
        if (isComplete()) {
            for (size_t i = 0; i < numSamples; ++i) {
                output[i] = target_;
            }
            return;
        }

        for (size_t i = 0; i < numSamples; ++i) {
            output[i] = process();
        }
    }

    /// @brief Check if ramp is complete (at target).
    /// @return true if current value equals target
    [[nodiscard]] bool isComplete() const noexcept {
        return current_ == target_;
    }

    /// @brief Immediately set current value to target (no ramping).
    void snapToTarget() noexcept {
        current_ = target_;
        increment_ = 0.0f;
        precise_ = false;
    }

    /// @brief Immediately set both current and target to a new value.
    /// @param value New value for both current and target
    void snapTo(float value) noexcept {
        if (detail::isNaN(value)) {
            value = 0.0f;
        }
        if (detail::isInf(value)) {
            value = (value > 0.0f) ? 1e10f : -1e10f;
        }
        current_ = value;
        target_ = value;
        increment_ = 0.0f;
        precise_ = false;
    }

    /// @brief Reset to initial state (value 0, target 0).
    void reset() noexcept {
        current_ = 0.0f;
        target_ = 0.0f;
        increment_ = 0.0f;
        precise_ = false;
    }

    /// @brief Update sample rate (affects ramp rate).
    /// @param sampleRate New sample rate in Hz
    void setSampleRate(float sampleRate) noexcept {
        sampleRate_ = sampleRate;
        if (current_ != target_) {
            increment_ = calculateLinearIncrement(target_ - current_, rampTimeMs_, sampleRate_);
            updatePrecision();
        }
    }

private:
    /// Picks the double accumulator for a step under 500 ulps of the ramp's values (block-rate
    /// audit T5.61); a ramp already in double keeps its double position.
    void updatePrecision() noexcept {
        const double samples = static_cast<double>(rampTimeMs_) * 0.001 * static_cast<double>(sampleRate_);
        const bool precise = samples > 0.0 &&
            detail::floatStepNeedsDouble(increment_, std::max(std::abs(current_), std::abs(target_)));
        if (precise) {
            if (!precise_) {
                preciseCurrent_ = static_cast<double>(current_);
            }
            preciseIncrement_ = (static_cast<double>(target_) - preciseCurrent_) / samples;
        }
        precise_ = precise;
    }

    float increment_;    ///< Per-sample increment
    float current_;      ///< Current ramped value
    float target_;       ///< Target value to reach
    float rampTimeMs_;   ///< Configured ramp time in ms
    float sampleRate_;   ///< Sample rate in Hz
    double preciseCurrent_ = 0.0;    ///< The double path's position (precise_ only)
    double preciseIncrement_ = 0.0;  ///< The double path's step
    bool precise_ = false;           ///< A step under 500 ulps of the value: accumulate in double
};

// =============================================================================
// PreciseLinearRamp
// =============================================================================

/// @brief Double-precision linear ramp counted in samples (block-rate audit design 2.12).
///
/// The position is computed from an integer sample count, never accumulated, so
/// a glide's length does not drift with the sample rate or its duration:
/// - Rate mode (the default, setRatePerSample): start + sign(d) x min(rate x n, |d|),
///   landing on the first sample where rate x n >= |d|. A rate of 0 never lands:
///   the ramp is then a pure counter between start and target.
/// - Duration mode (setDurationSamples): start + d x n / N, landing after exactly
///   N = llround(samples) samples (an integer compare), at every rate.
/// Landing assigns the target exactly. This is MonoHandler's ConstantRate /
/// Quantized glide (Profundum Phase 4, D-13), moved here unchanged.
class PreciseLinearRamp {
public:
    /// @brief start = target = value, no glide.
    void snapTo(double value) noexcept {
        start_ = value;
        target_ = value;
        n_ = 0;
        active_ = false;
    }

    /// @brief Glide from current() to target; the count restarts.
    void retarget(double target) noexcept {
        start_ = current();
        target_ = target;
        n_ = 0;
        active_ = (start_ != target_);
    }

    /// @brief Rate mode, a fixed slope (units per sample, >= 0). The remainder
    /// restarts from current() with the target kept.
    void setRatePerSample(double unitsPerSample) noexcept {
        restartFrom(current());
        rate_ = unitsPerSample;
        durationMode_ = false;
    }

    /// @brief Duration mode: each glide lasts llround(samples) samples (at least 1).
    /// The remainder restarts from current() with the target kept.
    void setDurationSamples(double samples) noexcept {
        restartFrom(current());
        const double clamped = detail::isFinite(samples) ? std::clamp(samples, 1.0, kMaxDurationSamples) : 1.0;
        durationN_ = static_cast<std::uint64_t>(std::llround(clamped));
        durationMode_ = true;
    }

    /// @brief start = value, the count restarts, the target is kept; the glide
    /// stays active only if it was and value differs from the target.
    void restartFrom(double value) noexcept {
        start_ = value;
        n_ = 0;
        active_ = active_ && (value != target_);
    }

    [[nodiscard]] double current() const noexcept {
        if (!active_) {
            return target_;
        }
        if (durationMode_) {
            const double v = start_ + (target_ - start_) * (static_cast<double>(n_) / static_cast<double>(durationN_));
            return target_ >= start_ ? std::min(v, target_) : std::max(v, target_);
        }
        const double distance = target_ >= start_ ? target_ - start_ : start_ - target_;
        const double moved = std::min(rate_ * static_cast<double>(n_), distance);
        return target_ >= start_ ? start_ + moved : start_ - moved;
    }

    [[nodiscard]] double start() const noexcept { return start_; }
    [[nodiscard]] double target() const noexcept { return target_; }

    /// @brief Samples counted since the glide (re)started.
    [[nodiscard]] std::uint64_t elapsed() const noexcept { return n_; }

    [[nodiscard]] bool isActive() const noexcept { return active_; }

    /// @brief Advance one sample.
    void advance() noexcept {
        if (active_) {
            ++n_;
            if (hasLanded()) {
                land();
            }
        }
    }

    /// @brief Advance n samples; equals n calls of advance(), landing included
    /// (the landing predicate is monotonic in the count).
    void advanceSamples(std::size_t n) noexcept {
        if (active_ && n > 0) {
            n_ += static_cast<std::uint64_t>(n);
            if (hasLanded()) {
                land();
            }
        }
    }

private:
    /// Upper bound of a duration (about 650 years at 48 kHz): keeps llround in range.
    static constexpr double kMaxDurationSamples = 1e15;

    [[nodiscard]] bool hasLanded() const noexcept {
        if (durationMode_) {
            return n_ >= durationN_;
        }
        const double distance = target_ >= start_ ? target_ - start_ : start_ - target_;
        return rate_ * static_cast<double>(n_) >= distance;
    }

    void land() noexcept {
        start_ = target_;  // exactly the target, by assignment
        n_ = 0;
        active_ = false;
    }

    double start_ = 0.0;            ///< Glide start position
    double target_ = 0.0;           ///< Glide target position
    double rate_ = 0.0;             ///< Rate mode: units per sample
    std::uint64_t n_ = 0;           ///< Samples elapsed since the glide (re)start
    std::uint64_t durationN_ = 1;   ///< Duration mode: glide length in samples
    bool active_ = false;           ///< True while a glide runs
    bool durationMode_ = false;     ///< Duration mode (else rate mode)
};

// =============================================================================
// SlewLimiter
// =============================================================================

/// @brief Rate-limited parameter changes with separate rise/fall rates.
///
/// Limits the maximum rate of change per sample. Small changes happen
/// instantly if within the rate limit.
///
/// Use for: feedback amount (prevent sudden jumps), physical controller smoothing.
/// Characteristic: Maximum rate of change, different up/down speeds possible.
class SlewLimiter {
public:
    /// @brief Default constructor - initializes to 0 with default rates.
    SlewLimiter() noexcept
        : riseRate_(0.01f)
        , fallRate_(0.01f)
        , current_(0.0f)
        , target_(0.0f)
        , riseRatePerMs_(1.0f)
        , fallRatePerMs_(1.0f)
        , sampleRate_(44100.0f) {
        riseRate_ = calculateSlewRate(riseRatePerMs_, sampleRate_);
        fallRate_ = calculateSlewRate(fallRatePerMs_, sampleRate_);
    }

    /// @brief Construct with initial value.
    /// @param initialValue Starting value for both current and target
    explicit SlewLimiter(float initialValue) noexcept
        : riseRate_(0.01f)
        , fallRate_(0.01f)
        , current_(initialValue)
        , target_(initialValue)
        , riseRatePerMs_(1.0f)
        , fallRatePerMs_(1.0f)
        , sampleRate_(44100.0f) {
        riseRate_ = calculateSlewRate(riseRatePerMs_, sampleRate_);
        fallRate_ = calculateSlewRate(fallRatePerMs_, sampleRate_);
    }

    /// @brief Configure slew rates and sample rate (asymmetric).
    /// @param riseRatePerMs Maximum rise rate in units per millisecond
    /// @param fallRatePerMs Maximum fall rate in units per millisecond
    /// @param sampleRate Sample rate in Hz
    void configure(float riseRatePerMs, float fallRatePerMs, float sampleRate) noexcept {
        riseRatePerMs_ = (riseRatePerMs > 0.0f) ? riseRatePerMs : 0.0001f;
        fallRatePerMs_ = (fallRatePerMs > 0.0f) ? fallRatePerMs : 0.0001f;
        sampleRate_ = sampleRate;
        riseRate_ = calculateSlewRate(riseRatePerMs_, sampleRate_);
        fallRate_ = calculateSlewRate(fallRatePerMs_, sampleRate_);
        updatePrecision();
    }

    /// @brief Configure with symmetric rise/fall rate.
    /// @param ratePerMs Maximum rate in units per millisecond (both directions)
    /// @param sampleRate Sample rate in Hz
    void configure(float ratePerMs, float sampleRate) noexcept {
        configure(ratePerMs, ratePerMs, sampleRate);
    }

    /// @brief Set the target value to approach (rate-limited).
    /// Uses noinline to ensure NaN detection works under /fp:fast.
    /// @param target New target value
    ITERUM_NOINLINE void setTarget(float target) noexcept {
        if (detail::isNaN(target)) {
            target_ = 0.0f;
            current_ = 0.0f;
            precise_ = false;
            return;
        }
        if (detail::isInf(target)) {
            target = (target > 0.0f) ? 1e10f : -1e10f;
        }
        target_ = target;
        updatePrecision();
    }

    /// @brief Get the current target value.
    /// @return Current target
    [[nodiscard]] float getTarget() const noexcept {
        return target_;
    }

    /// @brief Get the current limited value without advancing state.
    /// @return Current value
    [[nodiscard]] float getCurrentValue() const noexcept {
        return current_;
    }

    /// @brief Process one sample and return rate-limited value.
    /// @return Current limited value after one step
    [[nodiscard]] float process() noexcept {
        if (precise_) {
            // A rate under 500 ulps of the value (detail::floatStepNeedsDouble): accumulate in double
            const double target = static_cast<double>(target_);
            const double delta = target - preciseCurrent_;
            if (delta > static_cast<double>(riseRate_)) {
                preciseCurrent_ += static_cast<double>(riseRate_);
            } else if (delta < -static_cast<double>(fallRate_)) {
                preciseCurrent_ -= static_cast<double>(fallRate_);
            } else {
                preciseCurrent_ = target;
            }
            current_ = detail::flushDenormal(static_cast<float>(preciseCurrent_));
            return current_;
        }

        const float delta = target_ - current_;

        if (delta > riseRate_) {
            // float-state-ok: the float path runs only where detail::floatStepNeedsDouble is false (T5.61)
            current_ += riseRate_;
        } else if (delta < -fallRate_) {
            // float-state-ok: the float path runs only where detail::floatStepNeedsDouble is false (T5.61)
            current_ -= fallRate_;
        } else {
            current_ = target_;  // Within rate limit, snap to target
        }

        // Flush denormals
        current_ = detail::flushDenormal(current_);

        return current_;
    }

    /// @brief Process a block of samples, writing rate-limited values.
    /// @param output Buffer to write limited values
    /// @param numSamples Number of samples to process
    void processBlock(float* output, size_t numSamples) noexcept {
        if (isComplete()) {
            for (size_t i = 0; i < numSamples; ++i) {
                output[i] = target_;
            }
            return;
        }

        for (size_t i = 0; i < numSamples; ++i) {
            output[i] = process();
        }
    }

    /// @brief Check if limiting is complete (at target).
    /// @return true if current value equals target
    [[nodiscard]] bool isComplete() const noexcept {
        return current_ == target_;
    }

    /// @brief Immediately set current value to target (no limiting).
    void snapToTarget() noexcept {
        current_ = target_;
        precise_ = false;
    }

    /// @brief Immediately set both current and target to a new value.
    /// @param value New value for both current and target
    void snapTo(float value) noexcept {
        if (detail::isNaN(value)) {
            value = 0.0f;
        }
        if (detail::isInf(value)) {
            value = (value > 0.0f) ? 1e10f : -1e10f;
        }
        current_ = value;
        target_ = value;
        precise_ = false;
    }

    /// @brief Reset to initial state (value 0, target 0).
    void reset() noexcept {
        current_ = 0.0f;
        target_ = 0.0f;
        precise_ = false;
    }

    /// @brief Update sample rate (affects rates).
    /// @param sampleRate New sample rate in Hz
    void setSampleRate(float sampleRate) noexcept {
        sampleRate_ = sampleRate;
        riseRate_ = calculateSlewRate(riseRatePerMs_, sampleRate_);
        fallRate_ = calculateSlewRate(fallRatePerMs_, sampleRate_);
        updatePrecision();
    }

private:
    /// Picks the double accumulator for a rate under 500 ulps of the values it moves between
    /// (block-rate audit T5.61); a slew already in double keeps its double position.
    void updatePrecision() noexcept {
        const bool precise = current_ != target_ &&
            detail::floatStepNeedsDouble(std::min(riseRate_, fallRate_), std::max(std::abs(current_), std::abs(target_)));
        if (precise && !precise_) {
            preciseCurrent_ = static_cast<double>(current_);
        }
        precise_ = precise;
    }

    double preciseCurrent_ = 0.0;  ///< The double path's position (precise_ only)
    bool precise_ = false;         ///< A rate under 500 ulps of the value: accumulate in double
    float riseRate_;       ///< Max positive rate per sample
    float fallRate_;       ///< Max negative rate per sample
    float current_;        ///< Current limited value
    float target_;         ///< Target value to approach
    float riseRatePerMs_;  ///< User-specified rise rate
    float fallRatePerMs_;  ///< User-specified fall rate
    float sampleRate_;     ///< Sample rate in Hz
};

} // namespace Krate::DSP

