// ==============================================================================
// Layer 2: DSP Processor - Envelope Follower
// ==============================================================================
// Tracks the amplitude envelope of an audio signal with configurable
// attack/release times and three detection modes (Amplitude, RMS, Peak).
//
// Performance optimizations:
// - JUCE-style coefficient formula (2π factor) for faster response
// - No NaN/Inf input validation (caller responsibility for max speed)
// - RMS mode uses asymmetric smoothing in squared domain (for dynamics)
// - Denormal flushing retained (host FTZ/DAZ not guaranteed)
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII, constexpr)
// - Principle IX: Layer 2 (depends only on Layer 0/1)
// - Principle X: DSP Constraints (sample-accurate, denormal handling)
// - Principle XII: Test-First Development
//
// Reference: specs/010-envelope-follower/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/primitives/biquad.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>


namespace Krate::DSP {

// =============================================================================
// DetectionMode Enumeration
// =============================================================================

/// @brief Detection algorithm type selection
enum class DetectionMode : uint8_t {
    Amplitude = 0,  ///< Full-wave rectification + asymmetric smoothing
    RMS = 1,        ///< Squared signal + smoothing + square root
    Peak = 2        ///< Instant attack (at min attack time), configurable release
};

// =============================================================================
// EnvelopeFollower Class
// =============================================================================

/// @brief Layer 2 DSP Processor - Amplitude envelope tracker
///
/// Tracks the amplitude envelope of an audio signal with configurable
/// attack/release times and three detection modes.
///
/// @par Features
/// - Three detection modes: Amplitude, RMS, Peak (FR-001 to FR-003)
/// - Configurable attack time [0.1-500ms] (FR-005)
/// - Configurable release time [1-5000ms] (FR-006)
/// - Optional sidechain highpass filter [20-500Hz] (FR-008 to FR-010)
/// - Real-time safe: noexcept, no allocations in process (FR-019 to FR-021)
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety
/// - Principle III: Modern C++ (C++20)
/// - Principle IX: Layer 2 (depends only on Layer 0/1)
/// - Principle XII: Test-First Development
///
/// @par Usage
/// @code
/// EnvelopeFollower env;
/// env.prepare(44100.0, 512);
/// env.setMode(DetectionMode::RMS);
/// env.setAttackTime(10.0f);
/// env.setReleaseTime(100.0f);
///
/// // In process callback
/// env.process(inputBuffer, outputBuffer, numSamples);
/// // Or per-sample:
/// float envelope = env.processSample(inputSample);
/// @endcode
class EnvelopeFollower {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr float kMinAttackMs = 0.1f;
    static constexpr float kMaxAttackMs = 500.0f;
    static constexpr float kMinReleaseMs = 1.0f;
    static constexpr float kMaxReleaseMs = 5000.0f;
    static constexpr float kDefaultAttackMs = 10.0f;
    static constexpr float kDefaultReleaseMs = 100.0f;
    static constexpr float kMinSidechainHz = 20.0f;
    static constexpr float kMaxSidechainHz = 500.0f;
    static constexpr float kDefaultSidechainHz = 80.0f;

    // =========================================================================
    // Lifecycle (FR-014, FR-015)
    // =========================================================================

    /// @brief Prepare processor for given sample rate
    /// @param sampleRate Audio sample rate in Hz
    /// @param maxBlockSize Maximum samples per process() call
    /// @note Call before any processing; call again if sample rate changes
    void prepare(double sampleRate, size_t maxBlockSize) noexcept {
        (void)maxBlockSize;  // Not needed for this processor
        sampleRate_ = static_cast<float>(sampleRate);

        // Recalculate coefficients for new sample rate
        updateAttackCoeff();
        updateReleaseCoeff();

        // Configure sidechain filter
        sidechainFilter_.configure(
            FilterType::Highpass,
            sidechainCutoffHz_,
            kButterworthQ,
            0.0f,
            sampleRate_
        );

        reset();
    }

    /// @brief Reset internal state without reallocation
    /// @note Clears envelope and filter state
    void reset() noexcept {
        envelope_ = 0.0;
        squaredEnvelope_ = 0.0;
        sidechainFilter_.reset();
    }

    // =========================================================================
    // Processing (FR-016, FR-017, FR-018)
    // =========================================================================

    /// @brief Process a block of audio, writing envelope to output buffer
    /// @param input Input audio buffer (read-only)
    /// @param output Output envelope buffer (written)
    /// @param numSamples Number of samples to process
    /// @pre prepare() has been called
    void process(const float* input, float* output, size_t numSamples) noexcept {
        for (size_t i = 0; i < numSamples; ++i) {
            output[i] = processSample(input[i]);
        }
    }

    /// @brief Process a block of audio in-place (writes envelope over input)
    /// @param buffer Audio buffer (overwritten with envelope)
    /// @param numSamples Number of samples to process
    /// @pre prepare() has been called
    void process(float* buffer, size_t numSamples) noexcept {
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] = processSample(buffer[i]);
        }
    }

    /// @brief Process a single sample and return envelope value
    /// @param input Input sample
    /// @return Current envelope value
    /// @pre prepare() has been called
    /// @note NaN/Inf input resets the state and returns 0: one bad sample must
    ///       not latch envelope_/squaredEnvelope_ for good (D-013)
    [[nodiscard]] float processSample(float input) noexcept {
        if (!detail::isFinite(input)) {
            reset();
            return 0.0f;
        }

        // Apply sidechain filter if enabled
        float sample = sidechainEnabled_ ? sidechainFilter_.process(input) : input;

        // Detection based on mode
        switch (mode_) {
            case DetectionMode::Amplitude:
                processAmplitude(sample);
                break;

            case DetectionMode::RMS:
                processRMS(sample);
                break;

            case DetectionMode::Peak:
                processPeak(sample);
                break;
        }

        // Flush denormals (SC-007, T096)
        // the test of detail::flushDenormal, on the double state
        if (std::abs(envelope_) < static_cast<double>(kDenormalThreshold))
            envelope_ = 0.0;
        if (std::abs(squaredEnvelope_) < static_cast<double>(kDenormalThreshold))
            squaredEnvelope_ = 0.0;

        return static_cast<float>(envelope_);
    }

    /// @brief Get current envelope value without advancing state
    /// @return Current envelope value [0.0, 1.0+]
    [[nodiscard]] float getCurrentValue() const noexcept {
        return static_cast<float>(envelope_);
    }

    /// @brief Overwrite the detector state (tests: a consumer's non-finite guard). Since T5.72 the
    /// double state cannot be overflowed by a finite input sample.
    void setStateForTest(double envelope, double squaredEnvelope) noexcept {
        envelope_ = envelope;
        squaredEnvelope_ = squaredEnvelope;
    }

    // =========================================================================
    // Parameter Setters (FR-004 to FR-010)
    // =========================================================================

    /// @brief Set detection algorithm mode
    /// @param mode Detection mode (Amplitude, RMS, Peak)
    void setMode(DetectionMode mode) noexcept {
        if (mode_ == mode) return;

        // When switching modes, sync internal state to prevent discontinuities
        // RMS mode uses squaredEnvelope_, others use envelope_
        if (mode_ == DetectionMode::RMS && mode != DetectionMode::RMS) {
            // Switching FROM RMS: squaredEnvelope_ is valid, envelope_ may be stale
            // envelope_ is already sqrt(squaredEnvelope_), which is maintained in processRMS
        } else if (mode_ != DetectionMode::RMS && mode == DetectionMode::RMS) {
            // Switching TO RMS: sync squaredEnvelope_ from envelope_
            squaredEnvelope_ = envelope_ * envelope_;
        }

        mode_ = mode;
    }

    /// @brief Set attack time
    /// @param ms Attack time in milliseconds, clamped to [0.1, 500]
    void setAttackTime(float ms) noexcept {
        attackTimeMs_ = std::clamp(ms, kMinAttackMs, kMaxAttackMs);
        updateAttackCoeff();
    }

    /// @brief Set release time
    /// @param ms Release time in milliseconds, clamped to [1, 5000]
    void setReleaseTime(float ms) noexcept {
        releaseTimeMs_ = std::clamp(ms, kMinReleaseMs, kMaxReleaseMs);
        updateReleaseCoeff();
    }

    /// @brief Enable or disable sidechain highpass filter
    /// @param enabled true to enable, false to bypass
    void setSidechainEnabled(bool enabled) noexcept {
        sidechainEnabled_ = enabled;
    }

    /// @brief Set sidechain filter cutoff frequency
    /// @param hz Cutoff frequency in Hz, clamped to [20, 500]
    void setSidechainCutoff(float hz) noexcept {
        sidechainCutoffHz_ = std::clamp(hz, kMinSidechainHz, kMaxSidechainHz);
        sidechainFilter_.configure(
            FilterType::Highpass,
            sidechainCutoffHz_,
            kButterworthQ,
            0.0f,
            sampleRate_
        );
    }

    // =========================================================================
    // Parameter Getters
    // =========================================================================

    /// @brief Get current detection mode
    [[nodiscard]] DetectionMode getMode() const noexcept {
        return mode_;
    }

    /// @brief Get attack time in milliseconds
    [[nodiscard]] float getAttackTime() const noexcept {
        return attackTimeMs_;
    }

    /// @brief Get release time in milliseconds
    [[nodiscard]] float getReleaseTime() const noexcept {
        return releaseTimeMs_;
    }

    /// @brief Check if sidechain filter is enabled
    [[nodiscard]] bool isSidechainEnabled() const noexcept {
        return sidechainEnabled_;
    }

    /// @brief Get sidechain filter cutoff in Hz
    [[nodiscard]] float getSidechainCutoff() const noexcept {
        return sidechainCutoffHz_;
    }

    // =========================================================================
    // Info (FR-013)
    // =========================================================================

    /// @brief Get processing latency in samples
    /// @return Latency (0 - Biquad filter is zero-latency)
    [[nodiscard]] static size_t getLatency() noexcept {
        return 0;  // Biquad (TDF2) has zero latency
    }

private:
    // =========================================================================
    // Detection Mode Processing
    // =========================================================================

    /// Process Amplitude mode: full-wave rectification + asymmetric smoothing
    void processAmplitude(float sample) noexcept {
        const float rectified = std::abs(sample);

        // Asymmetric smoothing: attack when rising, release when falling
        if (rectified > envelope_) {
            // Attack: envelope rising toward input
            envelope_ = rectified + attackCoeff_ * (envelope_ - rectified);
        } else {
            // Release: envelope falling toward input
            envelope_ = rectified + releaseCoeff_ * (envelope_ - rectified);
        }
    }

    /// Process RMS mode: squared signal + asymmetric smoothing + square root
    /// Uses attack/release coefficients in the squared domain for dynamics processing.
    /// Technical note: True RMS of sine = peak/sqrt(2) = 0.707
    void processRMS(float sample) noexcept {
        // squared in double, explicitly: the result does not depend on whether fast-math keeps
        // the float rounding of sample * sample (T5.72)
        const double squared = static_cast<double>(sample) * static_cast<double>(sample);

        // Asymmetric smoothing in squared domain (for dynamics processing)
        if (squared > squaredEnvelope_) {
            // Attack: power level rising
            squaredEnvelope_ = squared + attackCoeff_ * (squaredEnvelope_ - squared);
        } else {
            // Release: power level falling
            squaredEnvelope_ = squared + releaseCoeff_ * (squaredEnvelope_ - squared);
        }

        // Output is square root of smoothed squared envelope
        envelope_ = std::sqrt(squaredEnvelope_);
    }

    /// Process Peak mode: instant attack (at min attack), configurable release
    void processPeak(float sample) noexcept {
        const float rectified = std::abs(sample);

        // Peak mode: instant capture when input exceeds envelope
        // (when attack time is at minimum), otherwise use attack coeff
        if (rectified > envelope_) {
            if (attackTimeMs_ <= kMinAttackMs + 0.01f) {
                // Near-instant attack
                envelope_ = rectified;
            } else {
                // Use attack coefficient
                envelope_ = rectified + attackCoeff_ * (envelope_ - rectified);
            }
        } else {
            // Release: exponential decay
            envelope_ = rectified + releaseCoeff_ * (envelope_ - rectified);
        }
    }

    // =========================================================================
    // Coefficient Calculation (JUCE-style for faster response)
    // =========================================================================

    /// Calculate one-pole coefficient using JUCE-style formula (~99% settling)
    /// Formula: coeff = exp(-2π / (time_ms * 0.001 * sampleRate))
    /// This gives faster response than traditional 63% time constant formula.
    /// With this formula, attack/release time represents near-complete settling.
    /// Double, like the state it drives (T5.72): a float coefficient put a release to silence
    /// 0.1 dB off at -60 dB at 192 kHz.
    [[nodiscard]] double calculateCoefficient(float timeMs) const noexcept {
        if (sampleRate_ <= 0.0f || timeMs <= 0.0f) {
            return 0.0;
        }
        const double timeSamples = static_cast<double>(timeMs) * 0.001 * static_cast<double>(sampleRate_);
        return std::exp(-2.0 * std::numbers::pi / timeSamples);
    }

    void updateAttackCoeff() noexcept {
        attackCoeff_ = calculateCoefficient(attackTimeMs_);
    }

    void updateReleaseCoeff() noexcept {
        releaseCoeff_ = calculateCoefficient(releaseTimeMs_);
    }

    // =========================================================================
    // Member Variables
    // =========================================================================

    // Detection mode
    DetectionMode mode_ = DetectionMode::Amplitude;

    // Time parameters
    float attackTimeMs_ = kDefaultAttackMs;
    float releaseTimeMs_ = kDefaultReleaseMs;

    // Coefficients (recalculated when time or sample rate changes)
    double attackCoeff_ = 0.0;  // double, like the state (T5.72)
    double releaseCoeff_ = 0.0;

    // Envelope state
    double envelope_ = 0.0;         // double at every rate (T5.72): float stalled 0.08 dB short at 192 kHz
    double squaredEnvelope_ = 0.0;  // For RMS mode

    // Sample rate
    float sampleRate_ = 44100.0f;

    // Sidechain filter (US5)
    bool sidechainEnabled_ = false;
    float sidechainCutoffHz_ = kDefaultSidechainHz;
    Biquad sidechainFilter_;
};

} // namespace Krate::DSP

