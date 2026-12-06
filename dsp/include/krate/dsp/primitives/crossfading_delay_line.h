// ==============================================================================
// Layer 1: DSP Primitive - CrossfadingDelayLine
// ==============================================================================
// Delay line with click-free delay time changes using two-tap crossfading.
//
// When delay time changes significantly, instead of moving the read position
// (which causes pitch artifacts), this class crossfades between two taps:
// one at the old delay time and one at the new delay time.
//
// This eliminates discontinuities completely because each tap reads
// continuously from its position - we just blend between the two outputs.
//
// Uses equal-power crossfade (sine/cosine curves) to maintain constant
// perceived loudness during transitions. This avoids the -3dB dip at the
// midpoint that occurs with linear crossfading.
//
// Reference: https://music.arts.uci.edu/dobrian/maxcookbook/abstraction-crossfading-between-delay-times
// Reference: https://www.dsprelated.com/freebooks/pasp/Time_Varying_Delay_Effects.html
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (RAII, value semantics, C++20)
// - Principle IX: Layer 1 (depends only on Layer 0 / standard library)
// - Principle XII: Test-First Development
// - Principle XIV: ODR Prevention (uses shared crossfade_utils.h)
// ==============================================================================

#pragma once

#include <krate/dsp/core/crossfade_utils.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/delay_line.h>
#include <algorithm>
#include <cmath>

namespace Krate::DSP {

/// @brief Delay line with click-free delay time changes using two-tap crossfading.
///
/// When the delay time changes by more than a threshold, this class initiates
/// a crossfade between the old delay position (tap A) and the new position (tap B).
/// The threshold is 2.2676 ms (100 samples at the 44.1 kHz reference) at every rate.
/// This eliminates the pitch artifacts and discontinuities that occur when
/// simply smoothing the read position.
///
/// @par How It Works
/// - Two virtual "taps" read from the same underlying delay buffer
/// - One tap (active) is at full volume, the other (inactive) is at zero
/// - When delay time changes, the inactive tap jumps to the new position
/// - A crossfade ramps down the old tap while ramping up the new tap
/// - After crossfade completes, the roles swap and we're ready for the next change
///
/// @par When to Use
/// Use this instead of plain DelayLine when:
/// - User can change delay time via UI knob/automation
/// - Large delay time jumps are possible (e.g., tempo sync changes)
/// - Click-free operation is required
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety (noexcept, no allocations in process)
/// - Principle IX: Layer 1 (wraps DelayLine primitive)
class CrossfadingDelayLine {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    /// Default crossfade time in milliseconds
    static constexpr float kDefaultCrossfadeTimeMs = 20.0f;

    /// Minimum crossfade time (prevents clicks from too-fast fades)
    static constexpr float kMinCrossfadeTimeMs = 5.0f;

    /// Maximum crossfade time
    static constexpr float kMaxCrossfadeTimeMs = 100.0f;

    /// The crossfade threshold in samples AT 44.1 kHz; the line uses
    /// thresholdSamplesFor(fs), the same time (2.2676 ms) at every rate (BR-116).
    /// A target that drifts less than the threshold from the live tap is not applied.
    static constexpr float kCrossfadeThresholdSamplesAt44k1 = 100.0f;

    /// @brief The crossfade threshold in samples at @p sampleRate: 100 at 44.1 kHz
    /// (by a branch), llround(100 x fs / 44100) elsewhere.
    [[nodiscard]] static float thresholdSamplesFor(double sampleRate) noexcept {
        return static_cast<float>(referenceScaledSamples(kCrossfadeThresholdSamplesAt44k1, sampleRate));
    }

    // =========================================================================
    // Construction / Destruction
    // =========================================================================

    CrossfadingDelayLine() noexcept = default;
    ~CrossfadingDelayLine() = default;

    // Non-copyable, movable
    CrossfadingDelayLine(const CrossfadingDelayLine&) = delete;
    CrossfadingDelayLine& operator=(const CrossfadingDelayLine&) = delete;
    CrossfadingDelayLine(CrossfadingDelayLine&&) noexcept = default;
    CrossfadingDelayLine& operator=(CrossfadingDelayLine&&) noexcept = default;

    // =========================================================================
    // Lifecycle Methods
    // =========================================================================

    /// @brief Prepare the delay line for processing.
    /// @param sampleRate Sample rate in Hz
    /// @param maxDelaySeconds Maximum delay time in seconds
    void prepare(double sampleRate, float maxDelaySeconds) noexcept {
        sampleRate_ = sampleRate;
        thresholdSamples_ = thresholdSamplesFor(sampleRate);

        // Single delay buffer shared by both taps
        delayLine_.prepare(sampleRate, maxDelaySeconds);

        // Initialize both taps to same position
        tapADelaySamples_ = 0.0f;
        tapBDelaySamples_ = 0.0f;
        targetDelaySamples_ = 0.0f;

        // Tap A starts active (gain = 1.0), tap B inactive (gain = 0.0)
        tapAGain_ = 1.0f;
        tapBGain_ = 0.0f;
        activeIsTapA_ = true;
        crossfading_ = false;
        crossfadePosition_ = 0.0f;
        refreshActiveTap();  // after delayLine_.prepare: the clamp reads its maximum

        // Calculate crossfade increment per sample
        setCrossfadeTime(kDefaultCrossfadeTimeMs);
    }

    /// @brief Reset all state to silence.
    void reset() noexcept {
        delayLine_.reset();
        resetTaps();
    }

    /// @brief Start a reset() whose buffer clear is left to
    /// continueIncrementalReset() (see DelayLine::startIncrementalReset).
    void startIncrementalReset() noexcept {
        delayLine_.startIncrementalReset();
        resetTaps();
    }

    /// @brief Clear up to @p budget more samples (deducted from it).
    /// @return true once the started reset is complete.
    bool continueIncrementalReset(std::size_t& budget) noexcept {
        return delayLine_.continueIncrementalReset(budget);
    }

    // =========================================================================
    // Configuration
    // =========================================================================

    /// @brief Set the crossfade duration.
    /// @param timeMs Crossfade time in milliseconds [5, 100]
    void setCrossfadeTime(float timeMs) noexcept {
        crossfadeTimeMs_ = std::clamp(timeMs, kMinCrossfadeTimeMs, kMaxCrossfadeTimeMs);

        // Calculate per-sample increment for crossfade position (uses shared utility)
        crossfadeIncrement_ = crossfadeIncrement(crossfadeTimeMs_, sampleRate_);
    }

    /// @brief Set the target delay time in samples.
    /// @param delaySamples Target delay in samples
    /// @note If change is large enough, triggers a crossfade
    ///
    /// The crossfade is triggered when the target delay drifts far enough from
    /// the active tap position (where we're currently reading). This handles both:
    /// - Sudden jumps: detected immediately
    /// - Gradual smoothed changes: detected when cumulative drift exceeds threshold
    ///
    /// Key insight: The ACTIVE tap stays fixed at the last crossfade position,
    /// while the INACTIVE tap tracks the current target. This prevents pitch
    /// artifacts from moving the read position. When drift exceeds threshold,
    /// we crossfade to the inactive tap (which is already at the target).
    void setDelaySamples(float delaySamples) noexcept {
        const float clampedDelay = std::max(0.0f, delaySamples);
        targetDelaySamples_ = clampedDelay;

        // Always update the INACTIVE tap to track the current target
        // (This tap is at 0 gain, so updating it has no audible effect)
        if (activeIsTapA_) {
            tapBDelaySamples_ = clampedDelay;
        } else {
            tapADelaySamples_ = clampedDelay;
        }

        if (crossfading_) {
            // Already crossfading - just keep updating inactive tap (done above)
            return;
        }

        // Check if target has drifted far from the ACTIVE tap position
        // This detects both sudden jumps AND gradual smoothed changes
        const float activePosition = activeIsTapA_ ? tapADelaySamples_ : tapBDelaySamples_;
        const float driftFromActive = std::abs(clampedDelay - activePosition);

        if (driftFromActive >= thresholdSamples_) {
            // Large drift - initiate crossfade to the inactive tap
            // The inactive tap is already at the target (updated above)
            crossfading_ = true;
            crossfadePosition_ = 0.0f;  // Start equal-power crossfade from beginning
        }
        // For small changes: active tap stays put (no pitch artifacts),
        // inactive tap silently tracks the target for when crossfade happens
    }

    /// @brief Set delay time in milliseconds.
    /// @param delayMs Delay time in milliseconds
    void setDelayMs(float delayMs) noexcept {
        setDelaySamples(delayMs * 0.001f * static_cast<float>(sampleRate_));
    }

    /// @brief Snap to a delay position immediately without crossfading.
    /// @param delaySamples Target delay in samples
    /// @note Use this during initialization or after reset to avoid crossfade transient.
    void snapToDelaySamples(float delaySamples) noexcept {
        const float clampedDelay = std::max(0.0f, delaySamples);
        targetDelaySamples_ = clampedDelay;
        tapADelaySamples_ = clampedDelay;
        tapBDelaySamples_ = clampedDelay;
        // Land on the same steady state reset() leaves (tap A live at 1.0f,
        // tap B at 0.0f). Before 2026-09-13 a snap taken MID-crossfade kept the
        // interrupted equal-power gains (e.g. 0.707 / 0.707) forever, so the
        // line sat at a fixed gain of ~1.41 until the next crossfade completed;
        // with the taps co-located that is the only observable difference.
        tapAGain_ = 1.0f;
        tapBGain_ = 0.0f;
        activeIsTapA_ = true;
        crossfading_ = false;
        crossfadePosition_ = 0.0f;
        refreshActiveTap();
    }

    /// @brief Snap to a delay position immediately without crossfading.
    /// @param delayMs Target delay in milliseconds
    void snapToDelayMs(float delayMs) noexcept {
        snapToDelaySamples(delayMs * 0.001f * static_cast<float>(sampleRate_));
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// @brief Write a sample to the delay line.
    /// @param sample Input sample
    void write(float sample) noexcept {
        delayLine_.write(sample);
    }

    /// @brief Add to a sample already written (see DelayLine::addToRecent)
    void addToRecent(size_t delaySamples, float value) noexcept {
        delayLine_.addToRecent(delaySamples, value);
    }

    /// @brief Read from the delay line with crossfading.
    /// @return Crossfaded output from both taps
    ///
    /// Uses equal-power crossfade (sine/cosine curves) to maintain constant
    /// perceived loudness during the transition. This eliminates the -3dB dip
    /// that occurs with linear crossfading at the midpoint.
    [[nodiscard]] float read() noexcept {
        // Outside a crossfade exactly one tap is live at gain 1.0f and the other
        // sits at 0.0f (reset, snap and every completion assign the literals), so
        // the idle tap's interpolated read is pure cost. Reading only the live
        // tap is value-identical except for the sign of an exact zero (x * 1.0f
        // + y * 0.0f can turn -0.0f into +0.0f); no tolerance-based criterion in
        // this repo observes that. Measured 2026-09-13 (Vorago Phase 5 stage
        // probe): six lines cost 62 091 ns per 512-block at 48 kHz, about half
        // of it in the idle read.
        //
        // The live tap does not move outside a crossfade (setDelaySamples only
        // retargets the idle one), so its clamp / floor / index split is cached
        // in activeTap_ wherever the live position or its identity changes.
        // makeLinearTap + readLinear(tap) is readLinear(float)'s arithmetic
        // split in two, so the result is bit-identical.
        if (!crossfading_) {
            return delayLine_.readLinear(activeTap_);
        }

        // Read from both taps
        const float tapAOutput = delayLine_.readLinear(tapADelaySamples_);
        const float tapBOutput = delayLine_.readLinear(tapBDelaySamples_);

        // Mix based on current gains
        float output = tapAOutput * tapAGain_ + tapBOutput * tapBGain_;

        // Update crossfade if in progress
        if (crossfading_) {
            // Advance crossfade position
            crossfadePosition_ += crossfadeIncrement_;

            // Calculate equal-power gains from position
            float fadeOut;
            float fadeIn;
            equalPowerGains(crossfadePosition_, fadeOut, fadeIn);

            if (activeIsTapA_) {
                // Fading from A (out) to B (in)
                tapAGain_ = fadeOut;
                tapBGain_ = fadeIn;

                if (crossfadePosition_ >= 1.0f) {
                    // Crossfade complete - B is now active
                    tapAGain_ = 0.0f;
                    tapBGain_ = 1.0f;
                    activeIsTapA_ = false;
                    crossfading_ = false;
                    crossfadePosition_ = 0.0f;

                    // Sync the inactive tap (A) to current target for next crossfade
                    tapADelaySamples_ = targetDelaySamples_;
                    refreshActiveTap();
                }
            } else {
                // Fading from B (out) to A (in)
                tapBGain_ = fadeOut;
                tapAGain_ = fadeIn;

                if (crossfadePosition_ >= 1.0f) {
                    // Crossfade complete - A is now active
                    tapBGain_ = 0.0f;
                    tapAGain_ = 1.0f;
                    activeIsTapA_ = true;
                    crossfading_ = false;
                    crossfadePosition_ = 0.0f;

                    // Sync the inactive tap (B) to current target for next crossfade
                    tapBDelaySamples_ = targetDelaySamples_;
                    refreshActiveTap();
                }
            }
        }

        return output;
    }

    /// @brief Process a single sample (write + read).
    /// @param input Input sample
    /// @return Delayed and crossfaded output
    [[nodiscard]] float process(float input) noexcept {
        write(input);
        return read();
    }

    // =========================================================================
    // Query
    // =========================================================================

    /// @brief Check if a crossfade is currently in progress.
    [[nodiscard]] bool isCrossfading() const noexcept {
        return crossfading_;
    }

    /// @brief Get current effective delay in samples.
    /// @brief Shortest delay either tap reads at, or will once it reaches its target
    [[nodiscard]] float getShortestDelaySamples() const noexcept {
        return std::min({tapADelaySamples_, tapBDelaySamples_, targetDelaySamples_});
    }

    [[nodiscard]] float getCurrentDelaySamples() const noexcept {
        // Weighted average based on tap gains
        return tapADelaySamples_ * tapAGain_ + tapBDelaySamples_ * tapBGain_;
    }

    /// @brief The crossfade threshold in samples at the prepared rate.
    [[nodiscard]] float getCrossfadeThresholdSamples() const noexcept {
        return thresholdSamples_;
    }

    /// @brief Get maximum delay in samples.
    [[nodiscard]] size_t maxDelaySamples() const noexcept {
        return delayLine_.maxDelaySamples();
    }

private:
    /// The non-buffer part of reset(): taps back on the target, no crossfade.
    void resetTaps() noexcept {
        tapADelaySamples_ = targetDelaySamples_;
        tapBDelaySamples_ = targetDelaySamples_;
        tapAGain_ = 1.0f;
        tapBGain_ = 0.0f;
        activeIsTapA_ = true;
        crossfading_ = false;
        crossfadePosition_ = 0.0f;
        refreshActiveTap();
    }

    /// Re-derive activeTap_ from the live tap's position. Every write to
    /// activeIsTapA_, to the live tap's position, or to the buffer's maximum
    /// delay (prepare) is followed by a call.
    void refreshActiveTap() noexcept {
        activeTap_ = delayLine_.makeLinearTap(activeIsTapA_ ? tapADelaySamples_
                                                            : tapBDelaySamples_);
    }

    DelayLine delayLine_;               ///< Underlying delay buffer
    DelayLine::LinearTap activeTap_{};  ///< The live tap's split, valid outside a crossfade

    // Tap positions (in samples)
    float tapADelaySamples_ = 0.0f;     ///< Tap A read position
    float tapBDelaySamples_ = 0.0f;     ///< Tap B read position
    float targetDelaySamples_ = 0.0f;   ///< Target delay position

    // Tap gains for crossfading
    float tapAGain_ = 1.0f;             ///< Tap A output gain [0, 1]
    float tapBGain_ = 0.0f;             ///< Tap B output gain [0, 1]

    // Crossfade state
    bool activeIsTapA_ = true;          ///< Which tap is currently primary
    bool crossfading_ = false;          ///< Crossfade in progress
    float crossfadePosition_ = 0.0f;    ///< Crossfade progress [0.0 = start, 1.0 = complete]
    float crossfadeIncrement_ = 0.01f;  ///< Per-sample position increment
    float crossfadeTimeMs_ = kDefaultCrossfadeTimeMs;
    float thresholdSamples_ = kCrossfadeThresholdSamplesAt44k1;  ///< thresholdSamplesFor(sampleRate_)

    double sampleRate_ = 44100.0;
};

} // namespace Krate::DSP
