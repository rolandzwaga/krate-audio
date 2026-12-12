// ==============================================================================
// Layer 1: DSP Primitive - SampleRateReducer
// ==============================================================================
// Sample rate reduction with jitter, interpolation mode, and output smoothing.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20)
// - Principle IX: Layer 1 (no external dependencies except Layer 0)
//
// Reference: specs/021-character-processor/spec.md (FR-015)
// Reference: specs/021-character-processor/research.md Section 5
// ==============================================================================

#pragma once

#include <krate/dsp/core/rate_reference.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>


namespace Krate::DSP {

/// @brief Layer 1 DSP Primitive - Sample rate reduction
///
/// Reduces effective sample rate with configurable interpolation and jitter.
///
/// @par Modes
/// - ZOH (Zero-Order Hold): Classic staircase output
/// - Linear: Linearly interpolates between held samples for smoother transitions
///
/// @par Jitter
/// Randomizes the hold interval for analog-style irregularity.
///
/// @par Smoothing
/// One-pole low-pass on output to soften staircase edges.
///
/// @par Reference rate
/// Without setReferenceRate() the factor counts processing-rate samples. With a
/// reference set, the factor and the smoothing are against the reference rate:
/// factor 4 is refFs / 4 at every processing rate (block-rate audit design 2.18),
/// and a hold that is not a whole number of samples ends on a sub-sample edge.
/// Factor 1 stays the identity, and a reference equal to the rate is today's
/// arithmetic bit for bit.
class SampleRateReducer {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr float kMinReductionFactor = 1.0f;
    static constexpr float kMaxReductionFactor = 32.0f;
    static constexpr float kDefaultReductionFactor = 1.0f;

    enum class Mode : std::uint8_t { ZOH = 0, Linear = 1 };

    // =========================================================================
    // Lifecycle
    // =========================================================================

    SampleRateReducer() noexcept = default;

    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        updateRateScale();
        reset();
    }

    /// @brief Run the factor and the smoothing against a reference rate (block-rate
    /// audit BR-011, BR-117, BR-163, design 2.18): the effective rate is refFs / factor
    /// and the smoothing has its refFs time constant at every processing rate.
    /// refFs <= 0 (the default) means no reference: the factor counts processing-rate
    /// samples, exactly as without this call. Works before or after prepare().
    void setReferenceRate(double refFs) noexcept {
        referenceRate_ = refFs;
        updateRateScale();
    }

    void reset() noexcept {
        holdValue_ = 0.0f;
        prevHoldValue_ = 0.0f;
        holdCounter_ = effectiveFactor();
        smoothState_ = 0.0f;
        interpPhase_ = 0.0f;
    }

    // =========================================================================
    // Processing
    // =========================================================================

    [[nodiscard]] float process(float input) noexcept {
        holdCounter_ += 1.0f;

        // The hold in processing-rate samples: the factor against the reference rate when one is set
        const float effective = effectiveFactor();
        float threshold = effective;

        // Apply jitter: randomize threshold by up to ±jitter * factor
        if (jitter_ > 0.0f) {
            rngState_ ^= rngState_ << 13;
            rngState_ ^= rngState_ >> 17;
            rngState_ ^= rngState_ << 5;
            float rnd = static_cast<float>(rngState_ >> 8) / 16777215.0f - 0.5f;
            threshold += rnd * jitter_ * effective;
            threshold = std::max(threshold, 1.0f);
        }

        float edgeWeight = 1.0f;
        if (holdCounter_ >= threshold) {
            prevHoldValue_ = holdValue_;
            holdValue_ = input;
            holdCounter_ -= threshold;
            interpPhase_ = 0.0f;
            if (rateScaled_) {
                // Against a reference the hold is rarely a whole number of samples: the edge fell
                // holdCounter_ samples before this one. Snapped to the sample grid it jitters by up
                // to a sample and fills the hold's spectral nulls (at multiples of refFs / factor:
                // +9 dB in the 9.8-12.5 kHz band for factor 4 at 48 kHz). The edge sample takes the
                // share of an aperture of kEdgeAperture samples that lies after the edge; a whole
                // sample (pure area sampling) would roll the top octave off by sinc(f / fs) instead.
                const float sinceEdge = std::min(holdCounter_, 1.0f);
                edgeWeight = std::clamp((sinceEdge - 0.5f * (1.0f - kEdgeAperture)) / kEdgeAperture, 0.0f, 1.0f);
                interpPhase_ = (sinceEdge - 1.0f) / effective;
            }
        }

        // Advance interpolation phase (0 to 1 over the hold period)
        if (reductionFactor_ > 1.0f) {
            interpPhase_ += 1.0f / effective;
            interpPhase_ = std::min(interpPhase_, 1.0f);
        } else {
            interpPhase_ = 1.0f;
        }

        // Select output based on mode
        float output;
        if (mode_ == Mode::Linear) {
            output = prevHoldValue_ + interpPhase_ * (holdValue_ - prevHoldValue_);
        } else if (edgeWeight < 1.0f) {
            output = prevHoldValue_ + edgeWeight * (holdValue_ - prevHoldValue_);
        } else {
            output = holdValue_;
        }

        // Apply smoothing (one-pole LP)
        if (smoothCoeff_ > 0.0f) {
            smoothState_ += smoothCoeff_ * (output - smoothState_);
            output = smoothState_;
        }

        return output;
    }

    void process(float* buffer, size_t numSamples) noexcept {
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] = process(buffer[i]);
        }
    }

    // =========================================================================
    // Parameters
    // =========================================================================

    void setReductionFactor(float factor) noexcept {
        reductionFactor_ = std::clamp(factor, kMinReductionFactor, kMaxReductionFactor);
    }

    [[nodiscard]] float getReductionFactor() const noexcept {
        return reductionFactor_;
    }

    /// @brief Set jitter amount [0, 1]
    void setJitter(float amount) noexcept {
        jitter_ = std::clamp(amount, 0.0f, 1.0f);
    }

    /// @brief Set interpolation mode (ZOH or Linear)
    void setMode(Mode mode) noexcept { mode_ = mode; }

    /// @brief Set output smoothing [0, 1]
    /// 0 = no smoothing, 1 = heavy smoothing
    void setSmoothness(float amount) noexcept {
        smoothAmount_ = std::clamp(amount, 0.0f, 1.0f);
        updateSmoothCoeff();
    }

private:
    /// Aperture (in samples) of a sub-sample edge, with a reference set: the trade between the edge
    /// jitter of point sampling and the top-octave roll-off of a whole-sample area (block-rate audit T5.13)
    static constexpr float kEdgeAperture = 0.75f;

    /// The hold in processing-rate samples. Factor 1 stays the identity at every rate
    /// (a hold of rateScale_ samples would add one the reference does not have).
    [[nodiscard]] float effectiveFactor() const noexcept {
        if (!rateScaled_ || reductionFactor_ <= kMinReductionFactor) {
            return reductionFactor_;
        }
        return std::max(reductionFactor_ * rateScale_, 1.0f);
    }

    /// rateScale_ = fs / refFs. No reference, or a rate equal to it, is the identity by a
    /// branch (fast-math: never arithmetic that happens to cancel); a relative tolerance
    /// catches a reference computed as 44100 x (rate / hostRate).
    void updateRateScale() noexcept {
        rateScaled_ = referenceRate_ > 0.0 && sampleRate_ > 0.0 &&
                      std::abs(sampleRate_ - referenceRate_) > 1e-9 * referenceRate_;
        rateScale_ = rateScaled_ ? static_cast<float>(sampleRate_ / referenceRate_) : 1.0f;
        updateSmoothCoeff();
    }

    void updateSmoothCoeff() noexcept {
        const float amount = smoothAmount_;
        // Map [0,1] to coefficient: 0 = bypass, 1 = very smooth (low coeff)
        // coeff near 1.0 = no filtering, coeff near 0 = heavy filtering
        if (amount <= 0.0f) {
            smoothCoeff_ = 0.0f; // bypass
        } else {
            // Exponential mapping: small amount = gentle, large = heavy
            // coeff = 1 - amount^2 * 0.99 gives range [1.0, 0.01]
            // But we want higher amount = more smoothing = lower coeff
            smoothCoeff_ = 1.0f - amount * amount * 0.99f;
            if (rateScaled_) {
                // The coefficient is the reference rate's: the same time constant at fs
                smoothCoeff_ = static_cast<float>(onePoleCoeffAtRate(
                    static_cast<double>(smoothCoeff_), sampleRate_ * kVoicingReferenceRateHz / referenceRate_));
            }
        }
    }

    // =========================================================================
    // Private Data
    // =========================================================================

    float reductionFactor_ = kDefaultReductionFactor;
    float holdValue_ = 0.0f;
    float prevHoldValue_ = 0.0f;
    float holdCounter_ = 1.0f;
    float interpPhase_ = 0.0f;

    // Jitter
    float jitter_ = 0.0f;
    uint32_t rngState_ = 0x5A3E7B91u;

    // Mode
    Mode mode_ = Mode::ZOH;

    // Smoothing
    float smoothAmount_ = 0.0f;
    float smoothCoeff_ = 0.0f; // 0 = bypass
    float smoothState_ = 0.0f;

    // Reference rate (setReferenceRate): the factor and the smoothing against it
    double sampleRate_ = kVoicingReferenceRateHz;
    double referenceRate_ = 0.0;  // <= 0: no reference
    float rateScale_ = 1.0f;      // sampleRate_ / referenceRate_, exactly 1 without a reference
    bool rateScaled_ = false;
};

} // namespace Krate::DSP

