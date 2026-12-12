// ==============================================================================
// Layer 4: User Feature - TapeDelay
// ==============================================================================
// Classic tape delay emulation composing Layer 3 components.
// Emulates vintage tape echo units (Roland RE-201, Echoplex, Watkins Copicat).
//
// Composes:
// - TapManager (Layer 3): Multi-head echo patterns with per-tap feedback
// - CharacterProcessor (Layer 3): Tape character (wow/flutter, hiss, rolloff)
//
// Feature: 024-tape-delay
// Layer: 4 (User Feature)
// Reference: specs/024-tape-delay/spec.md
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 4 (composes only from Layer 0-3)
// - Principle X: DSP Constraints (parameter smoothing, click-free)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/systems/character_processor.h>
#include <krate/dsp/systems/tap_manager.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>


namespace Krate::DSP {

// =============================================================================
// TapeHead Structure (FR-015 to FR-020)
// =============================================================================

/// @brief Configuration for a single tape playback head
///
/// Represents one of the 3 playback heads (like RE-201 Space Echo).
/// Head timing is relative to Motor Speed via the ratio field.
struct TapeHead {
    float ratio = 1.0f;        ///< Timing ratio (1.0, 1.5, 2.0 typical)
    float levelDb = 0.0f;      ///< Output level [-96, +6] dB (FR-017)
    float pan = 0.0f;          ///< Stereo position [-100, +100] (FR-018)
    bool enabled = true;       ///< Head output enable (FR-016)
};

// =============================================================================
// MotorController Class (FR-001 to FR-004)
// =============================================================================

/// @brief Manages delay time with motor inertia simulation
///
/// Provides realistic tape machine behavior where delay time changes smoothly
/// with pitch artifacts, like a real tape motor speeding up or slowing down.
///
/// @par Motor Inertia
/// - Default transition time: 300ms (configurable 100-1000ms)
/// - Creates pitch sweep during transitions (tape speed-up/slow-down effect)
class MotorController {
public:
    static constexpr float kDefaultInertiaMs = 300.0f;
    static constexpr float kMinInertiaMs = 100.0f;
    static constexpr float kMaxInertiaMs = 1000.0f;

    MotorController() noexcept = default;

    /// @brief Prepare for processing
    /// @param sampleRate Sample rate in Hz
    /// @param maxBlockSize Maximum samples per process call
    void prepare(float sampleRate, size_t /*maxBlockSize*/) noexcept {
        sampleRate_ = sampleRate;
        delaySmoother_.configure(kDefaultInertiaMs, sampleRate);
        delaySmoother_.snapTo(0.0f);
        inertiaTimeMs_ = kDefaultInertiaMs;
    }

    /// @brief Reset to current target
    void reset() noexcept {
        delaySmoother_.snapToTarget();
    }

    /// @brief Set target delay time in milliseconds
    /// @param ms Delay time [0, maxDelay]
    void setTargetDelayMs(float ms) noexcept {
        targetDelayMs_ = ms;
        delaySmoother_.setTarget(ms);
    }

    /// @brief Get current (smoothed) delay time
    [[nodiscard]] float getCurrentDelayMs() const noexcept {
        return delaySmoother_.getCurrentValue();
    }

    /// @brief Get target delay time
    [[nodiscard]] float getTargetDelayMs() const noexcept {
        return targetDelayMs_;
    }

    /// @brief Set motor inertia time
    /// @param ms Transition time [100, 1000]
    void setInertiaTimeMs(float ms) noexcept {
        ms = std::clamp(ms, kMinInertiaMs, kMaxInertiaMs);
        inertiaTimeMs_ = ms;
        delaySmoother_.configure(ms, sampleRate_);
    }

    /// @brief Immediately snap to target (bypasses inertia)
    void snapToTarget() noexcept {
        delaySmoother_.snapToTarget();
    }

    /// @brief Check if currently transitioning
    [[nodiscard]] bool isTransitioning() const noexcept {
        return !delaySmoother_.isComplete();
    }

    /// @brief Process one sample and return smoothed delay
    [[nodiscard]] float process() noexcept {
        return delaySmoother_.process();
    }

private:
    float sampleRate_ = 44100.0f;
    float targetDelayMs_ = 0.0f;
    float inertiaTimeMs_ = kDefaultInertiaMs;
    OnePoleSmoother delaySmoother_;
};

// =============================================================================
// TapeDelay Class (FR-001 to FR-036)
// =============================================================================

/// @brief Layer 4 User Feature - Classic Tape Delay Emulation
///
/// Emulates vintage tape echo units (Roland RE-201, Echoplex, Watkins Copicat).
/// Composes Layer 3 components: TapManager, FeedbackNetwork, CharacterProcessor.
///
/// @par User Controls
/// - Motor Speed: Delay time with motor inertia (FR-001 to FR-004)
/// - Wear: Wow/flutter depth + hiss level (FR-005 to FR-009)
/// - Saturation: Tape drive amount (FR-010 to FR-014)
/// - Age: EQ rolloff + noise + degradation (FR-021 to FR-025)
/// - Echo Heads: 3 playback heads at fixed ratios (FR-015 to FR-020)
/// - Feedback: Echo repeats with filtering (FR-026 to FR-030)
/// - Mix: Dry/wet balance (FR-031 to FR-033)
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety (noexcept, no allocations in process)
/// - Principle IX: Layer 4 composes from Layer 0-3 only
/// - Principle XII: Test-First Development
///
/// @par Usage
/// @code
/// TapeDelay delay;
/// delay.prepare(44100.0, 512, 2000.0f);
/// delay.setMotorSpeed(500.0f);  // 500ms delay
/// delay.setWear(0.3f);          // Moderate wow/flutter
/// delay.setFeedback(0.5f);      // 50% feedback
///
/// // In process callback
/// delay.process(left, right, numSamples);
/// @endcode
class TapeDelay {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr size_t kNumHeads = 3;           ///< Number of playback heads
    static constexpr float kMinDelayMs = 20.0f;      ///< Minimum delay (FR-002)
    /// Upper bound for prepare()'s maxDelayMs (FR-002). Was 2000; raised so a host that prepares
    /// for 5 s (Ruinae, R-094) gets it. A caller preparing for 2000 ms is unchanged.
    static constexpr float kMaxDelayMs = 5000.0f;
    static constexpr float kHeadRatio1 = 1.0f;       ///< Head 1 timing ratio
    static constexpr float kHeadRatio2 = 1.5f;       ///< Head 2 timing ratio
    static constexpr float kHeadRatio3 = 2.0f;       ///< Head 3 timing ratio
    static constexpr float kSmoothingTimeMs = 20.0f; ///< Parameter smoothing
    static constexpr float kDefaultFeedback = 0.5f;  ///< Feedback at construction
    static constexpr float kDefaultMix = 0.5f;       ///< Mix at construction

    // FR-007: Wow rate scaling constants
    // Wow rate scales inversely with delay time (tape speed)
    // At short delay (fast tape): higher wow rate (~1-2 Hz)
    // At long delay (slow tape): lower wow rate (~0.2-0.4 Hz)
    static constexpr float kBaseWowRate = 0.5f;      ///< Base wow rate at reference delay
    static constexpr float kReferenceDelayMs = 500.0f; ///< Reference delay for base rate
    static constexpr float kMinWowRate = 0.15f;      ///< Minimum wow rate (slowest tape)
    static constexpr float kMaxWowRate = 2.0f;       ///< Maximum wow rate (fastest tape)

    // FR-023: Splice artifact constants
    static constexpr float kSpliceClickDurationMs = 2.0f;  ///< Duration of splice click
    static constexpr float kSpliceMaxLevel = 0.15f;  ///< Maximum splice artifact level (-16dB)
    /// Click length at 44.1 kHz: 2 ms truncated to samples, as voiced (0.002 x 44100 = 88.2)
    static constexpr size_t kSpliceClickSamplesAt44k1 = 88;
    /// Capacity of the resampled click (2 ms up to 512 kHz)
    static constexpr size_t kMaxSpliceClickSamples = 1024;

    // =========================================================================
    // Construction / Destruction
    // =========================================================================

    TapeDelay() noexcept {
        // Initialize heads with default ratios
        heads_[0].ratio = kHeadRatio1;
        heads_[1].ratio = kHeadRatio2;
        heads_[2].ratio = kHeadRatio3;
    }

    ~TapeDelay() = default;

    // Non-copyable, movable
    TapeDelay(const TapeDelay&) = delete;
    TapeDelay& operator=(const TapeDelay&) = delete;
    TapeDelay(TapeDelay&&) noexcept = default;
    TapeDelay& operator=(TapeDelay&&) noexcept = default;

    // =========================================================================
    // Lifecycle Methods (FR-034 to FR-036)
    // =========================================================================

    /// @brief Prepare for processing (allocates memory)
    /// @param sampleRate Audio sample rate in Hz
    /// @param maxBlockSize Maximum samples per process() call
    /// @param maxDelayMs Maximum delay time in milliseconds
    /// @post Ready for process() calls
    void prepare(double sampleRate, size_t maxBlockSize, float maxDelayMs) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;
        maxDelayMs_ = std::min(maxDelayMs, kMaxDelayMs);

        // Prepare TapManager with 3 heads at fixed ratios
        tapManager_.prepare(static_cast<float>(sampleRate), maxBlockSize, maxDelayMs_);

        // Prepare character processor (restoreConstructionSettings() puts it in Tape mode)
        character_.prepare(sampleRate, maxBlockSize);

        // Prepare smoothers
        feedbackSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        mixSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));

        // The motor, the heads, the character and every value a setter writes, from construction values
        restoreConstructionSettings();

        feedbackSmoother_.snapTo(feedback_);
        mixSmoother_.snapTo(mix_);

        // Splice click (BR-166): the 44.1 kHz click waveform in time at every rate.
        // At 44.1 kHz generateSpliceClick() keeps today's expression (a branch);
        // elsewhere it reads the 44.1 kHz click band-limited (sinc) resampled to
        // this rate, so its in-band level and spectrum match.
        spliceAtReference_ = (sampleRate == kVoicingReferenceRateHz);
        const std::int64_t clickSamples = referenceScaledSamples(
            static_cast<double>(kSpliceClickDurationMs) * 0.001 * kVoicingReferenceRateHz, sampleRate);
        spliceClickSamples_ = std::min(static_cast<size_t>(std::max<std::int64_t>(clickSamples, 0)),
                                       kMaxSpliceClickSamples);
        spliceClickTable_.fill(0.0f);
        if (!spliceAtReference_) {
            for (size_t i = 0; i < spliceClickSamples_; ++i) {
                const double t44 = static_cast<double>(i) * kVoicingReferenceRateHz / sampleRate;
                double sum = 0.0;
                for (size_t k = 0; k < kSpliceClickSamplesAt44k1; ++k) {
                    const double d = std::numbers::pi * (t44 - static_cast<double>(k));
                    const double sinc = (std::abs(d) < 1e-9) ? 1.0 : std::sin(d) / d;
                    sum += static_cast<double>(spliceClickWaveform44k1(k, kSpliceClickSamplesAt44k1)) * sinc;
                }
                spliceClickTable_[i] = static_cast<float>(sum);
            }
        }

        prepared_ = true;
    }

    /// @brief Reset all internal state
    /// @post Delay lines cleared; every value a setter writes back at its construction value, so the owner's
    /// next parameter set glides from there as on a fresh delay (block-rate T6.21, design 2.20)
    void reset() noexcept {
        if (prepared_) {
            restoreConstructionSettings();
        }
        startIncrementalReset();
        std::size_t unlimited = SIZE_MAX;
        (void)continueIncrementalReset(unlimited);
    }

    /// @brief Jump to the values the setters last wrote, without a glide: the motor, the mix and feedback
    /// smoothers and the heads' smoothers. reset() returns to the construction state; snapParameters() after
    /// the setters starts the render on them. Nothing else changes (the delay line, filters and character keep
    /// their state). No allocation.
    void snapParameters() noexcept {
        motor_.snapToTarget();
        tapManager_.snapSmoothers();
        feedbackSmoother_.snapTo(feedback_);
        mixSmoother_.snapTo(mix_);
    }

    /// @brief Start a reset() whose delay-line clear is left to
    /// continueIncrementalReset(), so it fits a real-time callback (the line
    /// holds up to 5 s). Do not process until that has returned true.
    void startIncrementalReset() noexcept {
        motor_.reset();
        tapManager_.startIncrementalReset();
        character_.reset();

        feedbackSmoother_.snapTo(feedback_);
        mixSmoother_.snapTo(mix_);

        // Reset splice artifact state
        spliceSampleCounter_ = 0;
    }

    /// @brief Clear up to @p budget more delay-line samples (deducted from it).
    /// @return true once the started reset is complete.
    bool continueIncrementalReset(std::size_t& budget) noexcept {
        return tapManager_.continueIncrementalReset(budget);
    }

    /// @brief Check if prepared for processing
    [[nodiscard]] bool isPrepared() const noexcept {
        return prepared_;
    }

    // =========================================================================
    // Motor Speed / Delay Time (FR-001 to FR-004)
    // =========================================================================

    /// @brief Set delay time (Motor Speed control)
    /// @param ms Delay time in milliseconds [20, the maxDelayMs given to prepare()]
    /// @note Changes smoothly with motor inertia (200-500ms transition)
    /// @note FR-007: Also updates wow rate (inversely proportional to delay)
    void setMotorSpeed(float ms) noexcept {
        ms = std::clamp(ms, kMinDelayMs, maxDelayMs_);
        motor_.setTargetDelayMs(ms);
        updateHeadDelayTimes();
        updateWowRate();           // FR-007: Update wow rate for new speed
        updateSpliceInterval();    // FR-023: Update splice timing
        updateCharacter();         // Apply the new wow rate to CharacterProcessor
    }

    /// @brief Get current (smoothed) delay time
    [[nodiscard]] float getCurrentDelayMs() const noexcept {
        return motor_.getCurrentDelayMs();
    }

    /// @brief Get target delay time
    [[nodiscard]] float getTargetDelayMs() const noexcept {
        return motor_.getTargetDelayMs();
    }

    /// @brief Set motor inertia time
    /// @param ms Transition time in milliseconds [100, 1000]
    void setMotorInertia(float ms) noexcept {
        motor_.setInertiaTimeMs(ms);
    }

    // =========================================================================
    // Wear (Wow/Flutter/Hiss) (FR-005 to FR-009)
    // =========================================================================

    /// @brief Set wear amount
    /// @param amount Wear [0, 1] - controls wow/flutter depth and hiss level
    void setWear(float amount) noexcept {
        wear_ = std::clamp(amount, 0.0f, 1.0f);
        updateCharacter();
    }

    /// @brief Get current wear amount
    [[nodiscard]] float getWear() const noexcept {
        return wear_;
    }

    /// @brief Get current wow rate (FR-007: scales inversely with Motor Speed)
    /// @return Wow rate in Hz (lower at slow tape speed, higher at fast tape speed)
    [[nodiscard]] float getWowRate() const noexcept {
        return currentWowRate_;
    }

    // =========================================================================
    // Saturation (FR-010 to FR-014)
    // =========================================================================

    /// @brief Set tape saturation amount
    /// @param amount Saturation [0, 1] - controls tape drive/warmth
    void setSaturation(float amount) noexcept {
        saturation_ = std::clamp(amount, 0.0f, 1.0f);
        updateCharacter();
    }

    /// @brief Get current saturation amount
    [[nodiscard]] float getSaturation() const noexcept {
        return saturation_;
    }

    // =========================================================================
    // Age / Degradation (FR-021 to FR-025)
    // =========================================================================

    /// @brief Set age/degradation amount
    /// @param amount Age [0, 1] - controls EQ rolloff, noise, degradation, and artifact intensity
    /// @note FR-024: Age controls splice artifact intensity when splice is enabled (unless manually overridden)
    void setAge(float amount) noexcept {
        age_ = std::clamp(amount, 0.0f, 1.0f);
        // FR-024: Age controls artifact intensity when splice is enabled
        // (but only if intensity wasn't manually set via setSpliceIntensity)
        if (spliceEnabled_ && !spliceIntensityManual_) {
            spliceIntensity_ = age_;
        }
        updateCharacter();
    }

    /// @brief Get current age amount
    [[nodiscard]] float getAge() const noexcept {
        return age_;
    }

    // =========================================================================
    // Splice Artifacts (FR-023, FR-024)
    // =========================================================================

    /// @brief Enable/disable splice artifacts
    /// @param enabled Whether splice artifacts are active
    /// @note FR-023: Optional periodic transients at tape loop point
    void setSpliceEnabled(bool enabled) noexcept {
        spliceEnabled_ = enabled;
        if (enabled) {
            // When enabled, splice intensity is controlled by Age (unless manual override is active)
            if (!spliceIntensityManual_) {
                spliceIntensity_ = age_;
            }
        } else {
            spliceIntensity_ = 0.0f;
            spliceIntensityManual_ = false;  // Reset manual flag when disabled
        }
    }

    /// @brief Check if splice artifacts are enabled
    [[nodiscard]] bool isSpliceEnabled() const noexcept {
        return spliceEnabled_;
    }

    /// @brief Set splice artifact intensity manually
    /// @param intensity Intensity [0, 1]
    /// @note Overrides Age-based intensity control until setSpliceEnabled(false) is called
    void setSpliceIntensity(float intensity) noexcept {
        spliceIntensity_ = std::clamp(intensity, 0.0f, 1.0f);
        spliceIntensityManual_ = true;  // Mark as manually controlled
    }

    /// @brief Get current splice artifact intensity
    /// @return Intensity [0, 1] (0 when splice disabled or Age is 0)
    [[nodiscard]] float getSpliceIntensity() const noexcept {
        return spliceIntensity_;
    }

    /// @brief The splice click as voiced at 44.1 kHz, before intensity and level
    /// (envelope x click pattern)
    /// @param index Sample within the click at 44.1 kHz
    /// @param clickSamplesAt44k1 Length of the click at 44.1 kHz
    /// @return The waveform sample; 0 outside [0, clickSamplesAt44k1)
    [[nodiscard]] static float spliceClickWaveform44k1(std::size_t index,
                                                       std::size_t clickSamplesAt44k1) noexcept {
        if (index >= clickSamplesAt44k1) return 0.0f;

        // Generate a short transient/click
        // Using a simple decaying impulse with some randomness
        const float position = static_cast<float>(index) / static_cast<float>(clickSamplesAt44k1);

        // Quick attack, exponential decay envelope
        float envelope = 0.0f;
        if (position < 0.1f) {
            // Attack phase
            envelope = position / 0.1f;
        } else {
            // Decay phase
            envelope = std::exp(-5.0f * (position - 0.1f));
        }

        // Add some "click" character with a mix of impulse and noise
        float click = 0.0f;
        if (index == 0) {
            click = 1.0f;  // Initial impulse
        } else {
            // Decaying noise-like component
            // Simple pseudo-random using sample position
            const uint32_t seed = static_cast<uint32_t>(index * 1103515245 + 12345);
            const float noise = (static_cast<float>(seed % 1000) / 500.0f) - 1.0f;
            click = noise * 0.5f;
        }

        return click * envelope;
    }

    /// @brief One sample of the splice click at the prepared rate, at the current
    /// intensity (the value process() adds); 0 past the click's end
    [[nodiscard]] float spliceClickSample(std::size_t sampleInClick) const noexcept {
        if (sampleInClick >= spliceClickSamples_) return 0.0f;
        return generateSpliceClick(sampleInClick, spliceClickSamples_);
    }

    // =========================================================================
    // Echo Heads (FR-015 to FR-020)
    // =========================================================================

    /// @brief Set head enabled state
    /// @param headIndex Head index [0, 2]
    /// @param enabled Whether head contributes to output
    void setHeadEnabled(size_t headIndex, bool enabled) noexcept {
        if (headIndex >= kNumHeads) return;
        heads_[headIndex].enabled = enabled;
        tapManager_.setTapEnabled(headIndex, enabled);
    }

    /// @brief Set head output level
    /// @param headIndex Head index [0, 2]
    /// @param levelDb Level in dB [-96, +6]
    void setHeadLevel(size_t headIndex, float levelDb) noexcept {
        if (headIndex >= kNumHeads) return;
        levelDb = std::clamp(levelDb, -96.0f, 6.0f);
        heads_[headIndex].levelDb = levelDb;
        tapManager_.setTapLevelDb(headIndex, levelDb);
    }

    /// @brief Set head pan position
    /// @param headIndex Head index [0, 2]
    /// @param pan Pan position [-100, +100]
    void setHeadPan(size_t headIndex, float pan) noexcept {
        if (headIndex >= kNumHeads) return;
        pan = std::clamp(pan, -100.0f, 100.0f);
        heads_[headIndex].pan = pan;
        tapManager_.setTapPan(headIndex, pan);
    }

    /// @brief Get head configuration
    /// @param headIndex Head index [0, 2]
    /// @return Copy of head configuration
    [[nodiscard]] TapeHead getHead(size_t headIndex) const noexcept {
        if (headIndex >= kNumHeads) return TapeHead{};
        return heads_[headIndex];
    }

    /// @brief Check if head is enabled
    [[nodiscard]] bool isHeadEnabled(size_t headIndex) const noexcept {
        if (headIndex >= kNumHeads) return false;
        return heads_[headIndex].enabled;
    }

    // =========================================================================
    // Feedback (FR-026 to FR-030)
    // =========================================================================

    /// @brief Set feedback amount
    /// @param amount Feedback [0, 1.2] (>1.0 enables self-oscillation)
    void setFeedback(float amount) noexcept {
        feedback_ = std::clamp(amount, 0.0f, 1.2f);
        feedbackSmoother_.setTarget(feedback_);
    }

    /// @brief Get current feedback amount
    [[nodiscard]] float getFeedback() const noexcept {
        return feedback_;
    }

    // =========================================================================
    // Mix (FR-031)
    // =========================================================================

    /// @brief Set dry/wet mix
    /// @param amount Mix [0, 1] (0 = dry, 1 = wet)
    void setMix(float amount) noexcept {
        mix_ = std::clamp(amount, 0.0f, 1.0f);
        mixSmoother_.setTarget(mix_);
    }

    /// @brief Get current mix amount
    [[nodiscard]] float getMix() const noexcept {
        return mix_;
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// @brief Process stereo audio in-place
    /// @param left Left channel buffer (modified in-place)
    /// @param right Right channel buffer (modified in-place)
    /// @param numSamples Number of samples per channel
    /// @pre prepare() has been called
    /// @note noexcept, allocation-free (FR-034, FR-035)
    void process(float* left, float* right, size_t numSamples) noexcept {
        if (!prepared_ || numSamples == 0) return;

        // The dry signal is saved in a 4096-sample stack buffer below: a longer block runs as chunks of that size, so
        // every sample gets the mix (a block over 4096 used to leave its tail 100 % wet)
        constexpr size_t kMaxChunk = 4096;
        if (numSamples > kMaxChunk) {
            for (size_t offset = 0; offset < numSamples; offset += kMaxChunk) {
                process(left + offset, right + offset, std::min(kMaxChunk, numSamples - offset));
            }
            return;
        }

        // Calculate splice click duration in samples
        const size_t spliceClickSamples = spliceClickSamples_;

        // Save dry signal BEFORE processing (required for dry/wet mix)
        // Use stack-allocated temp buffers for real-time safety
        constexpr size_t kMaxBlockSize = 4096;
        const size_t safeSamples = std::min(numSamples, kMaxBlockSize);
        float dryLeft[kMaxBlockSize];
        float dryRight[kMaxBlockSize];
        for (size_t i = 0; i < safeSamples; ++i) {
            dryLeft[i] = left[i];
            dryRight[i] = right[i];
        }

        // The TapManager (multi-head delay with master feedback via per-tap)
        // runs one sample at a time with that sample's head times and
        // feedback. Run once per call, it only saw the call's last head times
        // and feedback, which stepped at the caller's buffer boundaries, so
        // the output depended on the buffer size (R-150).
        for (size_t i = 0; i < numSamples; ++i) {
            // Get smoothed motor delay and update head times
            const float currentDelayMs = motor_.process();

            // Update head delay times based on motor speed
            for (size_t h = 0; h < kNumHeads; ++h) {
                const float headDelay = currentDelayMs * heads_[h].ratio;
                tapManager_.setTapTimeMs(h, std::min(headDelay, maxDelayMs_));
            }

            // Update per-tap feedback amounts from master feedback
            // All taps get the same feedback, providing master feedback behavior
            const float currentFeedback = feedbackSmoother_.process() * 100.0f;  // Convert to percentage
            for (size_t h = 0; h < kNumHeads; ++h) {
                if (heads_[h].enabled) {
                    tapManager_.setTapFeedback(h, currentFeedback);
                }
            }

            tapManager_.process(left + i, right + i, left + i, right + i, 1);
        }

        // Process through CharacterProcessor (tape character)
        character_.processStereo(left, right, numSamples);

        // FR-023: Add splice artifacts if enabled
        if (spliceEnabled_ && spliceIntensity_ > 0.0f && spliceIntervalSamples_ > 0) {
            for (size_t i = 0; i < numSamples; ++i) {
                // Check if we're within a splice click window
                if (spliceSampleCounter_ < spliceClickSamples) {
                    const float spliceArtifact = generateSpliceClick(
                        spliceSampleCounter_, spliceClickSamples);
                    left[i] += spliceArtifact;
                    right[i] += spliceArtifact;
                }

                // Increment counter and wrap at splice interval
                spliceSampleCounter_++;
                if (spliceSampleCounter_ >= spliceIntervalSamples_) {
                    spliceSampleCounter_ = 0;
                }
            }
        }

        // Apply mix using saved dry signal
        for (size_t i = 0; i < safeSamples; ++i) {
            const float wetMix = mixSmoother_.process();
            const float dryMix = 1.0f - wetMix;

            left[i] = dryLeft[i] * dryMix + left[i] * wetMix;
            right[i] = dryRight[i] * dryMix + right[i] * wetMix;
        }
    }

    /// @brief Process mono audio in-place
    /// @param buffer Mono buffer (modified in-place)
    /// @param numSamples Number of samples
    void process(float* buffer, size_t numSamples) noexcept {
        if (!prepared_ || numSamples == 0) return;

        // Calculate splice click duration in samples
        const size_t spliceClickSamples = spliceClickSamples_;

        // Save dry signal BEFORE processing (required for dry/wet mix)
        constexpr size_t kMaxBlockSize = 4096;
        const size_t safeSamples = std::min(numSamples, kMaxBlockSize);
        float dryBuffer[kMaxBlockSize];
        for (size_t i = 0; i < safeSamples; ++i) {
            dryBuffer[i] = buffer[i];
        }

        // Update per-tap feedback amounts from master feedback
        const float currentFeedback = feedback_ * 100.0f;  // Convert to percentage
        for (size_t h = 0; h < kNumHeads; ++h) {
            if (heads_[h].enabled) {
                tapManager_.setTapFeedback(h, currentFeedback);
            }
        }

        // For mono, process as dual mono through the tap manager (with
        // feedback), one sample at a time with that sample's head times, as
        // the stereo path does (R-150)
        for (size_t i = 0; i < numSamples; ++i) {
            const float currentDelayMs = motor_.process();

            for (size_t h = 0; h < kNumHeads; ++h) {
                const float headDelay = currentDelayMs * heads_[h].ratio;
                tapManager_.setTapTimeMs(h, std::min(headDelay, maxDelayMs_));
            }
            tapManager_.process(buffer + i, buffer + i, buffer + i, buffer + i, 1);
        }

        // Process through character
        character_.process(buffer, numSamples);

        // FR-023: Add splice artifacts if enabled
        if (spliceEnabled_ && spliceIntensity_ > 0.0f && spliceIntervalSamples_ > 0) {
            for (size_t i = 0; i < numSamples; ++i) {
                // Check if we're within a splice click window
                if (spliceSampleCounter_ < spliceClickSamples) {
                    const float spliceArtifact = generateSpliceClick(
                        spliceSampleCounter_, spliceClickSamples);
                    buffer[i] += spliceArtifact;
                }

                // Increment counter and wrap at splice interval
                spliceSampleCounter_++;
                if (spliceSampleCounter_ >= spliceIntervalSamples_) {
                    spliceSampleCounter_ = 0;
                }
            }
        }

        // Apply mix using saved dry signal
        for (size_t i = 0; i < safeSamples; ++i) {
            const float wetMix = mixSmoother_.process();
            const float dryMix = 1.0f - wetMix;

            buffer[i] = dryBuffer[i] * dryMix + buffer[i] * wetMix;
        }
    }

    // =========================================================================
    // Query Methods
    // =========================================================================

    /// @brief Get number of active (enabled) heads
    [[nodiscard]] size_t getActiveHeadCount() const noexcept {
        size_t count = 0;
        for (size_t i = 0; i < kNumHeads; ++i) {
            if (heads_[i].enabled) ++count;
        }
        return count;
    }

    /// @brief Check if currently transitioning (motor inertia active)
    [[nodiscard]] bool isTransitioning() const noexcept {
        return motor_.isTransitioning();
    }

private:
    // =========================================================================
    // Internal Helpers
    // =========================================================================

    /// @brief Return every member a setter writes to its construction value and apply it to the prepared
    /// motor, heads and CharacterProcessor (Tape mode), so a re-prepared or re-activated delay glides to its
    /// owner's parameters as a fresh one does (block-rate design 2.20, T6.21; RULE-1210). prepare() and
    /// reset() only: startIncrementalReset() keeps the values (Ruinae sets this delay's mix once, in its
    /// prepare(), and clears the line through it on a delay-type switch). No allocation.
    void restoreConstructionSettings() noexcept {
        motor_ = MotorController{};
        motor_.prepare(static_cast<float>(sampleRate_), maxBlockSize_);

        heads_ = {TapeHead{.ratio = kHeadRatio1}, TapeHead{.ratio = kHeadRatio2}, TapeHead{.ratio = kHeadRatio3}};
        for (size_t i = 0; i < kNumHeads; ++i) {
            tapManager_.setTapEnabled(i, heads_[i].enabled);
            tapManager_.setTapLevelDb(i, heads_[i].levelDb);
            tapManager_.setTapPan(i, heads_[i].pan);
            // The head times and feedback TapManager::prepare() starts from (the motor writes them per sample)
            tapManager_.setTapTimeMs(i, 0.0f);
            tapManager_.setTapFeedback(i, 0.0f);
        }

        wear_ = 0.0f;
        saturation_ = 0.0f;
        age_ = 0.0f;
        feedback_ = kDefaultFeedback;
        mix_ = kDefaultMix;
        currentWowRate_ = kBaseWowRate;
        spliceEnabled_ = false;
        spliceIntensity_ = 0.0f;
        spliceIntensityManual_ = false;
        spliceIntervalSamples_ = 0;

        // The character's own defaults (hiss on at -60 dB), then Wear, Saturation and Age over them
        character_.restoreConstructionSettings();
        character_.setMode(CharacterMode::Tape);
        updateCharacter();
    }

    /// @brief Update head delay times based on motor speed
    void updateHeadDelayTimes() noexcept {
        const float baseDelay = motor_.getTargetDelayMs();
        for (size_t i = 0; i < kNumHeads; ++i) {
            const float headDelay = baseDelay * heads_[i].ratio;
            tapManager_.setTapTimeMs(i, std::min(headDelay, maxDelayMs_));
        }
    }

    /// @brief Update CharacterProcessor from Wear, Saturation, Age controls
    void updateCharacter() noexcept {
        // FR-007: Calculate wow rate based on motor speed
        // Wow rate scales inversely with delay time (proportional to tape speed)
        // Shorter delay = faster tape = higher wow rate
        // Longer delay = slower tape = lower wow rate
        updateWowRate();

        // Wear controls wow/flutter depth and hiss
        // Wear 0-1 maps to:
        // - Wow depth: 0-0.5 (moderate at max)
        // - Flutter depth: 0-0.3
        // - Hiss level: off at Wear 0 and Age 0; -80 dB to -40 dB with Wear; +0 to +10 dB with Age
        character_.setTapeWowDepth(wear_ * 0.5f);
        character_.setTapeFlutterDepth(wear_ * 0.3f);
        character_.setTapeHissLevel(-80.0f + wear_ * 40.0f);

        // Apply the calculated wow rate (FR-007)
        character_.setTapeWowRate(currentWowRate_);

        // Saturation controls tape drive
        character_.setTapeSaturation(saturation_);

        // Age controls rolloff and hiss boost
        // Rolloff: 12kHz down to 4kHz as age increases
        const float rolloffHz = 12000.0f - age_ * 8000.0f;
        character_.setTapeRolloffFreq(rolloffHz);

        // Boost hiss further with age
        if (age_ > 0.0f) {
            const float ageHissBoost = age_ * 10.0f;  // Extra 0-10dB
            character_.setTapeHissLevel(-80.0f + wear_ * 40.0f + ageHissBoost);
        }
        // No hiss without Wear or Age, so silence in stays silence out (R-154)
        character_.setTapeHissEnabled(wear_ > 0.0f || age_ > 0.0f);
    }

    /// @brief Update wow rate based on current motor speed (FR-007)
    void updateWowRate() noexcept {
        const float targetDelay = motor_.getTargetDelayMs();
        if (targetDelay <= 0.0f) {
            currentWowRate_ = kMaxWowRate;
            return;
        }

        // Wow rate scales inversely with delay time
        // At reference delay (500ms): base rate (0.5 Hz)
        // At shorter delay: higher rate (faster tape)
        // At longer delay: lower rate (slower tape)
        //
        // Formula: rate = baseRate * (referenceDelay / currentDelay)
        // This gives inverse scaling with delay time
        const float ratio = kReferenceDelayMs / targetDelay;
        currentWowRate_ = std::clamp(kBaseWowRate * ratio, kMinWowRate, kMaxWowRate);
    }

    /// @brief Update splice interval based on current delay time
    void updateSpliceInterval() noexcept {
        const float targetDelay = motor_.getTargetDelayMs();
        if (targetDelay <= 0.0f || sampleRate_ <= 0.0) {
            spliceIntervalSamples_ = 0;
            return;
        }
        // Splice occurs once per tape loop (at the delay time interval)
        spliceIntervalSamples_ = static_cast<size_t>(targetDelay * 0.001 * sampleRate_);
    }

    /// @brief Generate a splice artifact sample
    /// @param sampleInClick Sample position within the click (0 to clickDurationSamples)
    /// @param clickDurationSamples Total duration of the click in samples
    /// @return Artifact sample value
    [[nodiscard]] float generateSpliceClick(size_t sampleInClick, size_t clickDurationSamples) const noexcept {
        if (clickDurationSamples == 0) return 0.0f;
        if (spliceAtReference_) {
            return spliceClickWaveform44k1(sampleInClick, clickDurationSamples) * spliceIntensity_ *
                   kSpliceMaxLevel;
        }
        if (sampleInClick >= std::min(clickDurationSamples, spliceClickSamples_)) return 0.0f;
        return spliceClickTable_[sampleInClick] * spliceIntensity_ * kSpliceMaxLevel;
    }

    // =========================================================================
    // Member Variables
    // =========================================================================

    // Configuration
    double sampleRate_ = 44100.0;
    size_t maxBlockSize_ = 512;
    float maxDelayMs_ = kMaxDelayMs;
    bool prepared_ = false;

    // Motor controller (inertia)
    MotorController motor_;

    // Layer 3 components
    TapManager tapManager_;
    CharacterProcessor character_;

    // Tape heads (3 fixed-ratio heads)
    std::array<TapeHead, kNumHeads> heads_;

    // Parameters
    float wear_ = 0.0f;           // Wow/flutter depth (0-1)
    float saturation_ = 0.0f;     // Tape drive (0-1)
    float age_ = 0.0f;            // Degradation (0-1)
    float feedback_ = kDefaultFeedback; // Feedback amount (0-1.2)
    float mix_ = kDefaultMix;           // Dry/wet (0-1)

    // FR-007: Wow rate state (scales with motor speed)
    float currentWowRate_ = kBaseWowRate;

    // FR-023: Splice artifact state
    bool spliceEnabled_ = false;      // Splice artifacts disabled by default
    float spliceIntensity_ = 0.0f;    // Intensity [0, 1], controlled by Age
    bool spliceIntensityManual_ = false; // True if intensity was set manually via setSpliceIntensity
    size_t spliceSampleCounter_ = 0;  // Counter for splice timing
    size_t spliceIntervalSamples_ = 0; // Samples between splice points
    size_t spliceClickSamples_ = kSpliceClickSamplesAt44k1; // Click length at the prepared rate
    bool spliceAtReference_ = true;   // Prepared at 44.1 kHz: today's click expression
    std::array<float, kMaxSpliceClickSamples> spliceClickTable_{}; // 44.1 kHz click at the prepared rate

    // Smoothers
    OnePoleSmoother feedbackSmoother_;
    OnePoleSmoother mixSmoother_;
};

} // namespace Krate::DSP

