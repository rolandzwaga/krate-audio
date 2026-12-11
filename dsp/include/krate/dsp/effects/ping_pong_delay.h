// ==============================================================================
// Layer 4: User Feature - PingPongDelay
// ==============================================================================
// Classic stereo ping-pong delay with alternating L/R bounces.
// Features L/R timing ratios, cross-feedback control, stereo width, tempo sync,
// and optional LFO modulation.
//
// Composes:
// - DelayLine (Layer 1): 2 instances for independent L/R delay buffers
// - LFO (Layer 1): 2 instances for stereo modulation (90° phase offset)
// - OnePoleSmoother (Layer 1): 6 instances for parameter smoothing
// - DynamicsProcessor (Layer 2): Feedback limiting for >100%
// - stereoCrossBlend (Layer 0): Cross-feedback routing
//
// Feature: 027-ping-pong-delay
// Layer: 4 (User Feature)
// Reference: specs/027-ping-pong-delay/spec.md
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 4 (composes only from Layer 0-3)
// - Principle X: DSP Constraints (parameter smoothing, click-free)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/crossfade_utils.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/core/stereo_utils.h>
#include <krate/dsp/primitives/crossfading_delay_line.h>  // LinearReadMatch (T9.8)
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/lfo.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/processors/dynamics_processor.h>
#include <krate/dsp/systems/delay_engine.h>  // For TimeMode enum

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>


namespace Krate::DSP {

// =============================================================================
// LRRatio Enumeration (FR-005)
// =============================================================================

/// @brief Preset L/R timing ratios for polyrhythmic ping-pong effects
///
/// Each ratio defines multipliers for left and right delay times:
/// - OneToOne: Classic even ping-pong (L=1.0, R=1.0)
/// - TwoToOne: Right is double speed (L=1.0, R=0.5)
/// - ThreeToTwo: Polyrhythmic triplet feel (L=1.0, R=0.667)
/// - FourToThree: Subtle polyrhythm (L=1.0, R=0.75)
/// - OneToTwo: Left is double speed (L=0.5, R=1.0)
/// - TwoToThree: Inverse triplet feel (L=0.667, R=1.0)
/// - ThreeToFour: Inverse subtle polyrhythm (L=0.75, R=1.0)
enum class LRRatio : uint8_t {
    OneToOne = 0,     ///< 1:1 - Classic even ping-pong
    TwoToOne = 1,     ///< 2:1 - R is double speed
    ThreeToTwo = 2,   ///< 3:2 - Polyrhythmic triplet feel
    FourToThree = 3,  ///< 4:3 - Subtle polyrhythm
    OneToTwo = 4,     ///< 1:2 - L is double speed
    TwoToThree = 5,   ///< 2:3 - Inverse triplet feel
    ThreeToFour = 6   ///< 3:4 - Inverse subtle polyrhythm
};

// =============================================================================
// PingPongDelay Class
// =============================================================================

/// @brief Layer 4 User Feature - Ping-Pong Delay
///
/// Classic stereo ping-pong delay with alternating left/right bounces.
/// Features L/R timing ratios for polyrhythmic patterns, adjustable cross-feedback,
/// stereo width control (0-200%), tempo sync, and optional LFO modulation.
///
/// @par User Controls
/// - Time: Delay time 1-10000ms with tempo sync option (FR-001 to FR-004)
/// - Ratio: L/R timing ratios for polyrhythmic effects (FR-005 to FR-008)
/// - Cross-Feedback: 0% (dual mono) to 100% (full ping-pong) (FR-009 to FR-013)
/// - Width: Stereo width 0% (mono) to 200% (ultra-wide) (FR-014 to FR-018)
/// - Modulation: LFO depth 0-100%, rate 0.1-10Hz (FR-019 to FR-023)
/// - Mix: Dry/wet balance 0-100% (FR-024, FR-027)
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety (noexcept, no allocations in process)
/// - Principle IX: Layer 4 composes from Layer 0-3 only
/// - Principle XII: Test-First Development
///
/// @par Usage
/// @code
/// PingPongDelay delay;
/// delay.prepare(44100.0, 512, 2000.0f);
/// delay.setDelayTimeMs(500.0f);
/// delay.setFeedback(0.5f);
/// delay.setCrossFeedback(1.0f);  // Full ping-pong
/// delay.setLRRatio(LRRatio::TwoToOne);
///
/// // In process callback
/// delay.process(left, right, numSamples, ctx);
/// @endcode
class PingPongDelay {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr float kMinDelayMs = 1.0f;           ///< Minimum delay (FR-001)
    static constexpr float kMaxDelayMs = 10000.0f;       ///< Maximum delay (FR-001)
    static constexpr float kDefaultDelayMs = 500.0f;     ///< Default delay
    static constexpr float kDefaultFeedback = 0.5f;      ///< Default feedback
    static constexpr float kDefaultCrossFeedback = 1.0f; ///< Default cross-feedback (full ping-pong)
    static constexpr float kDefaultWidth = 100.0f;       ///< Default width (natural stereo)
    static constexpr float kDefaultMix = 0.5f;           ///< Default mix
    static constexpr float kDefaultModulationDepth = 0.0f; ///< Default modulation depth (off)
    static constexpr float kDefaultModulationRate = 1.0f;  ///< Default modulation rate (Hz)
    static constexpr float kSmoothingTimeMs = 20.0f;     ///< Parameter smoothing (FR-026)
    static constexpr size_t kMaxDryBufferSize = 8192;    ///< Max samples for dry buffer

    // Limiter constants (for feedback > 100%)
    static constexpr float kLimiterThresholdDb = -0.5f;  ///< Limiter threshold
    static constexpr float kLimiterRatio = 100.0f;       ///< True limiting ratio
    static constexpr float kLimiterKneeDb = 6.0f;        ///< Soft knee width

    // =========================================================================
    // Construction / Destruction
    // =========================================================================

    PingPongDelay() noexcept = default;
    ~PingPongDelay() = default;

    // Non-copyable, movable
    PingPongDelay(const PingPongDelay&) = delete;
    PingPongDelay& operator=(const PingPongDelay&) = delete;
    PingPongDelay(PingPongDelay&&) noexcept = default;
    PingPongDelay& operator=(PingPongDelay&&) noexcept = default;

    // =========================================================================
    // Lifecycle Methods
    // =========================================================================

    /// @brief Prepare for processing (allocates memory)
    /// @param sampleRate Audio sample rate in Hz
    /// @param maxBlockSize Maximum samples per process() call
    /// @param maxDelayMs Maximum delay time in milliseconds
    /// @post Ready for process() calls
    void prepare(double sampleRate, size_t maxBlockSize, float maxDelayMs) noexcept {
        restoreConstructionSettings();
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;
        maxDelayMs_ = std::min(maxDelayMs, kMaxDelayMs);

        // Convert to seconds for DelayLine
        const float maxDelaySeconds = maxDelayMs_ / 1000.0f;

        // Prepare delay lines (Layer 1)
        delayLineL_.prepare(sampleRate, maxDelaySeconds);
        delayLineR_.prepare(sampleRate, maxDelaySeconds);

        // The 44.1 kHz read response above 44.1 kHz (T9.8): none at and below it.
        const LinearReadMatchTable* readMatchTable = LinearReadMatchTable::forRate(sampleRate, ownReadMatchTable_);
        for (auto& match : readMatch_)
            match.setTable(readMatchTable);
        readMatchOn_ = readMatchTable != nullptr;

        // Prepare modulation LFOs (Layer 1)
        lfoL_.prepare(sampleRate);
        lfoR_.prepare(sampleRate);
        lfoL_.setWaveform(Waveform::Sine);
        lfoR_.setWaveform(Waveform::Sine);
        lfoR_.setPhaseOffset(90.0f);  // 90° phase offset for stereo modulation

        // Prepare limiter (Layer 2) - for feedback > 100%
        limiter_.prepare(sampleRate, maxBlockSize);
        limiter_.setThreshold(kLimiterThresholdDb);
        limiter_.setRatio(kLimiterRatio);
        limiter_.setKneeWidth(kLimiterKneeDb);
        limiter_.setDetectionMode(DynamicsDetectionMode::Peak);

        // Configure smoothers (Layer 1)
        timeSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        feedbackSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        crossFeedbackSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        widthSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        mixSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        modulationDepthSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        ratioFadeIncrement_ = crossfadeIncrement(kSmoothingTimeMs, sampleRate);

        // Initialize to defaults
        timeSmoother_.snapTo(kDefaultDelayMs);
        feedbackSmoother_.snapTo(kDefaultFeedback);
        crossFeedbackSmoother_.snapTo(kDefaultCrossFeedback);
        widthSmoother_.snapTo(kDefaultWidth);
        mixSmoother_.snapTo(kDefaultMix);
        modulationDepthSmoother_.snapTo(0.0f);
        snapRatio();
        primed_ = false;

        prepared_ = true;
    }

    /// @brief Reset all internal state
    /// @post Delay lines cleared, smoothers snapped to current values
    void reset() noexcept {
        startIncrementalReset();
        std::size_t unlimited = SIZE_MAX;
        (void)continueIncrementalReset(unlimited);
    }

    /// @brief Start a reset() whose delay-line clear is left to
    /// continueIncrementalReset(), so it fits a real-time callback (the lines
    /// hold up to 5 s each). Do not process until that has returned true.
    void startIncrementalReset() noexcept {
        delayLineL_.startIncrementalReset();
        delayLineR_.startIncrementalReset();
        for (auto& match : readMatch_)
            match.reset();
        lfoL_.reset();
        lfoR_.reset();
        limiter_.reset();

        // Snap all smoothers to their current target values for instant response
        timeSmoother_.snapTo(delayTimeMs_);
        feedbackSmoother_.snapTo(feedback_);
        crossFeedbackSmoother_.snapTo(crossFeedback_);
        widthSmoother_.snapTo(width_);
        mixSmoother_.snapTo(mix_);
        modulationDepthSmoother_.snapTo(modulationDepth_);
        snapRatio();
        primed_ = false;
    }

    /// @brief Clear up to @p budget more delay-line samples (deducted from it).
    /// @return true once the started reset is complete.
    bool continueIncrementalReset(std::size_t& budget) noexcept {
        return delayLineL_.continueIncrementalReset(budget) &&
               delayLineR_.continueIncrementalReset(budget);
    }

    /// @brief Snap all smoothers to current targets (for immediate parameter application)
    /// @note Call after setting multiple parameters for tests or preset loads
    void snapParameters() noexcept {
        timeSmoother_.snapTo(delayTimeMs_);
        feedbackSmoother_.snapTo(feedback_);
        crossFeedbackSmoother_.snapTo(crossFeedback_);
        widthSmoother_.snapTo(width_);
        mixSmoother_.snapTo(mix_);
        modulationDepthSmoother_.snapTo(modulationDepth_);
        snapRatio();
        // The synced time needs the next call's tempo: that call snaps to it.
        primed_ = false;
    }

    /// @brief Check if prepared for processing
    [[nodiscard]] bool isPrepared() const noexcept {
        return prepared_;
    }

    // =========================================================================
    // Time Control (FR-001 to FR-004)
    // =========================================================================

    /// @brief Set delay time in milliseconds
    /// @param ms Delay time in milliseconds [1, 10000]
    void setDelayTimeMs(float ms) noexcept {
        ms = std::clamp(ms, kMinDelayMs, maxDelayMs_);
        delayTimeMs_ = ms;
        timeSmoother_.setTarget(ms);
    }

    /// @brief Get current delay time
    [[nodiscard]] float getDelayTimeMs() const noexcept {
        return delayTimeMs_;
    }

    /// @brief Set time mode (free or synced)
    /// @param mode TimeMode::Free or TimeMode::Synced
    void setTimeMode(TimeMode mode) noexcept {
        timeMode_ = mode;
    }

    /// @brief Get current time mode
    [[nodiscard]] TimeMode getTimeMode() const noexcept {
        return timeMode_;
    }

    /// @brief Set note value for tempo sync (FR-003)
    /// @param note Note value (quarter, eighth, etc.)
    /// @param modifier Note modifier (none, dotted, triplet)
    void setNoteValue(NoteValue note, NoteModifier modifier = NoteModifier::None) noexcept {
        noteValue_ = note;
        noteModifier_ = modifier;
    }

    /// @brief Get current note value
    [[nodiscard]] NoteValue getNoteValue() const noexcept {
        return noteValue_;
    }

    // =========================================================================
    // L/R Ratio Control (FR-005 to FR-008)
    // =========================================================================

    /// @brief Set L/R timing ratio
    /// @param ratio Preset ratio selection
    void setLRRatio(LRRatio ratio) noexcept {
        lrRatio_ = ratio;
    }

    /// @brief Get current L/R ratio
    [[nodiscard]] LRRatio getLRRatio() const noexcept {
        return lrRatio_;
    }

    // =========================================================================
    // Feedback Control (FR-009 to FR-013)
    // =========================================================================

    /// @brief Set feedback amount
    /// @param amount Feedback [0, 1.2] (>1.0 enables self-oscillation with limiting)
    void setFeedback(float amount) noexcept {
        feedback_ = std::clamp(amount, 0.0f, 1.2f);
        feedbackSmoother_.setTarget(feedback_);
    }

    /// @brief Get current feedback amount
    [[nodiscard]] float getFeedback() const noexcept {
        return feedback_;
    }

    /// @brief Set cross-feedback amount
    /// @param amount Cross-feedback [0, 1] (0 = dual mono, 1 = full ping-pong)
    void setCrossFeedback(float amount) noexcept {
        crossFeedback_ = std::clamp(amount, 0.0f, 1.0f);
        crossFeedbackSmoother_.setTarget(crossFeedback_);
    }

    /// @brief Get current cross-feedback amount
    [[nodiscard]] float getCrossFeedback() const noexcept {
        return crossFeedback_;
    }

    // =========================================================================
    // Stereo Width Control (FR-014 to FR-018)
    // =========================================================================

    /// @brief Set stereo width
    /// @param widthPercent Width [0, 200] (0 = mono, 100 = natural, 200 = ultra-wide)
    void setWidth(float widthPercent) noexcept {
        width_ = std::clamp(widthPercent, 0.0f, 200.0f);
        widthSmoother_.setTarget(width_);
    }

    /// @brief Get current stereo width
    [[nodiscard]] float getWidth() const noexcept {
        return width_;
    }

    // =========================================================================
    // Modulation Control (FR-019 to FR-023)
    // =========================================================================

    /// @brief Set modulation depth
    /// @param depth Modulation depth [0, 1]
    void setModulationDepth(float depth) noexcept {
        modulationDepth_ = std::clamp(depth, 0.0f, 1.0f);
        modulationDepthSmoother_.setTarget(modulationDepth_);
    }

    /// @brief Get modulation depth
    [[nodiscard]] float getModulationDepth() const noexcept {
        return modulationDepth_;
    }

    /// @brief Set modulation rate
    /// @param rateHz Rate in Hz [0.1, 10]
    void setModulationRate(float rateHz) noexcept {
        rateHz = std::clamp(rateHz, 0.1f, 10.0f);
        modulationRate_ = rateHz;
        lfoL_.setFrequency(rateHz);
        lfoR_.setFrequency(rateHz);
    }

    /// @brief Get modulation rate
    [[nodiscard]] float getModulationRate() const noexcept {
        return modulationRate_;
    }

    // =========================================================================
    // Mix (FR-024, FR-027)
    // =========================================================================

    /// @brief Set dry/wet mix
    /// @param amount Mix [0, 1] (0 = dry, 1 = wet)
    void setMix(float amount) noexcept {
        mix_ = std::clamp(amount, 0.0f, 1.0f);
        mixSmoother_.setTarget(mix_);
    }

    /// @brief Get mix amount
    [[nodiscard]] float getMix() const noexcept {
        return mix_;
    }

    // =========================================================================
    // Processing (FR-028 to FR-034)
    // =========================================================================

    /// @brief Process stereo audio in-place
    /// @param left Left channel buffer (modified in-place)
    /// @param right Right channel buffer (modified in-place)
    /// @param numSamples Number of samples per channel
    /// @param ctx Block context with tempo/transport info
    /// @pre prepare() has been called
    /// @note noexcept, allocation-free
    void process(float* left, float* right, size_t numSamples,
                 const BlockContext& ctx) noexcept {
        if (!prepared_ || numSamples == 0) return;

        // Store dry signal for mixing
        for (size_t i = 0; i < numSamples && i < kMaxDryBufferSize; ++i) {
            dryBufferL_[i] = left[i];
            dryBufferR_[i] = right[i];
        }

        // Calculate base delay time (tempo sync or free)
        float baseDelayMs = delayTimeMs_;
        if (timeMode_ == TimeMode::Synced) {
            baseDelayMs = calculateTempoSyncedDelay(ctx);
        }
        // Both modes read the delay time through timeSmoother_, so a tempo or note-value
        // change glides instead of jumping the tap at the call start (BR-004).
        timeSmoother_.setTarget(baseDelayMs);

        // A fresh or reset instance starts on its synced time and ratio, as before the
        // smoothing (ruling R20 (a)). Free mode keeps its glide from the reset value.
        if (!primed_) {
            if (timeMode_ == TimeMode::Synced) {
                timeSmoother_.snapToTarget();
            }
            snapRatio();
            primed_ = true;
        }

        // Sample-by-sample processing
        for (size_t i = 0; i < numSamples; ++i) {
            // Get smoothed parameters
            const float currentDelayMs = timeSmoother_.process();
            const float currentFeedback = feedbackSmoother_.process();
            const float currentCrossFeedback = crossFeedbackSmoother_.process();
            const float currentWidth = widthSmoother_.process();
            const float currentMix = mixSmoother_.process();
            const float currentModDepth = modulationDepthSmoother_.process();

            // An L/R ratio change crossfades from the old ratio's taps to the new ones
            // over kSmoothingTimeMs (BR-004): a glide of the tap would sweep the pitch.
            // Started per sample, so the fade does not depend on how calls are cut.
            if (ratioFadeGain_ >= 1.0f && activeRatio_ != lrRatio_) {
                fadeFromLeftMult_ = activeLeftMult_;
                fadeFromRightMult_ = activeRightMult_;
                activeRatio_ = lrRatio_;
                getRatioMultipliers(activeRatio_, activeLeftMult_, activeRightMult_);
                ratioFadeGain_ = 0.0f;
                // A tap that fades out keeps its read section; the one fading in
                // starts from silence, as its gain does (T9.8).
                if (fadeFromLeftMult_ != activeLeftMult_) {
                    readMatch_[kMatchFadeL] = readMatch_[kMatchL];
                    readMatch_[kMatchL].reset();
                }
                if (fadeFromRightMult_ != activeRightMult_) {
                    readMatch_[kMatchFadeR] = readMatch_[kMatchR];
                    readMatch_[kMatchR].reset();
                }
            }

            // Keep LFOs running even when not applied
            const float lfoValueL = lfoL_.process();
            const float lfoValueR = lfoR_.process();

            // L/R delay time with ratio and modulation, in samples
            const auto tapDelaySamples = [&](float mult, float lfoValue) noexcept {
                float delayMs = currentDelayMs * mult;
                if (currentModDepth > 0.0f) {
                    const float mod = lfoValue * currentModDepth * 0.1f * delayMs;
                    delayMs = std::clamp(delayMs + mod, kMinDelayMs, maxDelayMs_);
                }
                return msToSamples(delayMs);
            };

            // Above 44.1 kHz a read goes through its LinearReadMatch section
            // (T9.8): the 44.1 kHz read's response at the same delay in ms, or,
            // while the LFO sweeps the delay, that response averaged over the sweep.
            const auto read = [&](DelayLine& line, std::size_t match, float delaySamples) noexcept {
                const float y = line.readLinear(delaySamples);
                if (!readMatchOn_)
                    return y;
                if (currentModDepth > 0.0f)
                    readMatch_[match].setSweepAverage();
                else
                    readMatch_[match].setDelaySamples(delaySamples);
                return readMatch_[match].process(y);
            };

            // Read delayed samples
            float delayedL = read(delayLineL_, kMatchL, tapDelaySamples(activeLeftMult_, lfoValueL));
            float delayedR = read(delayLineR_, kMatchR, tapDelaySamples(activeRightMult_, lfoValueR));
            if (ratioFadeGain_ < 1.0f) {
                ratioFadeGain_ = std::min(1.0f, ratioFadeGain_ + ratioFadeIncrement_);
                const float fadeOut = 1.0f - ratioFadeGain_;
                if (fadeFromLeftMult_ != activeLeftMult_) {
                    const float oldL = read(delayLineL_, kMatchFadeL, tapDelaySamples(fadeFromLeftMult_, lfoValueL));
                    delayedL = oldL * fadeOut + delayedL * ratioFadeGain_;
                }
                if (fadeFromRightMult_ != activeRightMult_) {
                    const float oldR = read(delayLineR_, kMatchFadeR, tapDelaySamples(fadeFromRightMult_, lfoValueR));
                    delayedR = oldR * fadeOut + delayedR * ratioFadeGain_;
                }
            }

            // Apply feedback
            float feedbackL = delayedL * currentFeedback;
            float feedbackR = delayedR * currentFeedback;

            // Always apply soft limiting to prevent distortion during feedback transitions
            // Previously only ran when feedback > 100%, but when feedback drops, the limiter
            // stopped instantly while delay line still contained high-amplitude signal
            feedbackL = softLimit(feedbackL);
            feedbackR = softLimit(feedbackR);

            // Cross inputs for ping-pong routing (stereoCrossBlend from Layer 0)
            // At crossAmount=1.0: left input → right delay, right input → left delay
            // This makes first echo appear on opposite channel with correct timing
            float writeL;
            float writeR;
            stereoCrossBlend(left[i] + feedbackL, right[i] + feedbackR,
                           currentCrossFeedback, writeL, writeR);
            delayLineL_.write(writeL);
            delayLineR_.write(writeR);

            // Apply stereo width using M/S technique
            // Delay outputs go directly to their respective channels (no output crossing)
            const float mid = (delayedL + delayedR) * 0.5f;
            const float side = (delayedL - delayedR) * 0.5f * (currentWidth / 100.0f);
            float wetL = mid + side;
            float wetR = mid - side;

            // Mix dry/wet
            const size_t bufIdx = i % kMaxDryBufferSize;
            left[i] = dryBufferL_[bufIdx] * (1.0f - currentMix) + wetL * currentMix;
            right[i] = dryBufferR_[bufIdx] * (1.0f - currentMix) + wetR * currentMix;
        }
    }

private:
    // =========================================================================
    // Internal Helpers
    // =========================================================================

    /// @brief Get L/R multipliers for a ratio preset
    static void getRatioMultipliers(LRRatio ratio, float& leftMult, float& rightMult) noexcept {
        switch (ratio) {
            case LRRatio::OneToOne:
                leftMult = 1.0f; rightMult = 1.0f;
                break;
            case LRRatio::TwoToOne:
                leftMult = 1.0f; rightMult = 0.5f;
                break;
            case LRRatio::ThreeToTwo:
                leftMult = 1.0f; rightMult = 2.0f / 3.0f;
                break;
            case LRRatio::FourToThree:
                leftMult = 1.0f; rightMult = 0.75f;
                break;
            case LRRatio::OneToTwo:
                leftMult = 0.5f; rightMult = 1.0f;
                break;
            case LRRatio::TwoToThree:
                leftMult = 2.0f / 3.0f; rightMult = 1.0f;
                break;
            case LRRatio::ThreeToFour:
                leftMult = 0.75f; rightMult = 1.0f;
                break;
            default:
                leftMult = 1.0f; rightMult = 1.0f;
                break;
        }
    }

    /// @brief Return every member a setter writes to its construction value, and the
    /// LFOs setModulationRate() configures to never-used ones (block-rate design 2.20,
    /// BR-162): a re-prepared delay then glides to its owner's parameters as a fresh
    /// one does. prepare() only; reset() keeps the held values (a mode switch).
    void restoreConstructionSettings() noexcept {
        std::destroy_at(&lfoL_);
        std::construct_at(&lfoL_);
        std::destroy_at(&lfoR_);
        std::construct_at(&lfoR_);
        delayTimeMs_ = kDefaultDelayMs;
        feedback_ = kDefaultFeedback;
        crossFeedback_ = kDefaultCrossFeedback;
        width_ = kDefaultWidth;
        mix_ = kDefaultMix;
        modulationDepth_ = kDefaultModulationDepth;
        modulationRate_ = kDefaultModulationRate;
        timeMode_ = TimeMode::Free;
        noteValue_ = NoteValue::Quarter;
        noteModifier_ = NoteModifier::None;
        lrRatio_ = LRRatio::OneToOne;
    }

    /// @brief Read at the multipliers of lrRatio_ at once, ending any ratio crossfade
    void snapRatio() noexcept {
        activeRatio_ = lrRatio_;
        getRatioMultipliers(activeRatio_, activeLeftMult_, activeRightMult_);
        fadeFromLeftMult_ = activeLeftMult_;
        fadeFromRightMult_ = activeRightMult_;
        ratioFadeGain_ = 1.0f;
    }

    /// @brief Calculate tempo-synced delay time
    [[nodiscard]] float calculateTempoSyncedDelay(const BlockContext& ctx) const noexcept {
        size_t delaySamples = ctx.tempoToSamples(noteValue_, noteModifier_);
        return static_cast<float>(delaySamples * 1000.0 / ctx.sampleRate);
    }

    /// @brief Convert milliseconds to samples
    [[nodiscard]] float msToSamples(float ms) const noexcept {
        return static_cast<float>(ms * sampleRate_ / 1000.0);
    }

    /// @brief Simple soft limiter for feedback > 100%
    [[nodiscard]] static float softLimit(float x) noexcept {
        // tanh-based soft limiting
        return std::tanh(x);
    }

    // =========================================================================
    // Member Variables
    // =========================================================================

    // Configuration
    double sampleRate_ = 44100.0;
    size_t maxBlockSize_ = 512;
    float maxDelayMs_ = kMaxDelayMs;
    bool prepared_ = false;

    // Layer 1 primitives
    DelayLine delayLineL_;
    DelayLine delayLineR_;

    // The 44.1 kHz read response above 44.1 kHz (T9.8): one section per read
    // tap (the live and the fading-out tap of each channel), the table they
    // share (owned only at a non-standard rate), and whether there is one.
    static constexpr std::size_t kMatchL = 0;
    static constexpr std::size_t kMatchFadeL = 1;
    static constexpr std::size_t kMatchR = 2;
    static constexpr std::size_t kMatchFadeR = 3;
    std::unique_ptr<LinearReadMatchTable> ownReadMatchTable_;
    std::array<LinearReadMatch, 4> readMatch_{};
    bool readMatchOn_ = false;
    LFO lfoL_;
    LFO lfoR_;

    // Layer 2 processors
    DynamicsProcessor limiter_;

    // Smoothers
    OnePoleSmoother timeSmoother_;
    OnePoleSmoother feedbackSmoother_;
    OnePoleSmoother crossFeedbackSmoother_;
    OnePoleSmoother widthSmoother_;
    OnePoleSmoother mixSmoother_;
    OnePoleSmoother modulationDepthSmoother_;
    /// False after prepare() / reset / snapParameters(): the next process() snaps the synced
    /// time and the L/R ratio to their targets instead of gliding or crossfading to them.
    bool primed_ = false;

    // L/R ratio crossfade (BR-004): the taps read at activeRatio_'s multipliers; while
    // ratioFadeGain_ < 1 the taps of the previous ratio fade out against them.
    LRRatio activeRatio_ = LRRatio::OneToOne;
    float activeLeftMult_ = 1.0f;
    float activeRightMult_ = 1.0f;
    float fadeFromLeftMult_ = 1.0f;
    float fadeFromRightMult_ = 1.0f;
    float ratioFadeGain_ = 1.0f;       ///< 1 = no crossfade running
    float ratioFadeIncrement_ = 1.0f;  ///< per sample, kSmoothingTimeMs from 0 to 1

    // Parameters
    float delayTimeMs_ = kDefaultDelayMs;
    float feedback_ = kDefaultFeedback;
    float crossFeedback_ = kDefaultCrossFeedback;
    float width_ = kDefaultWidth;
    float mix_ = kDefaultMix;
    float modulationDepth_ = kDefaultModulationDepth;
    float modulationRate_ = kDefaultModulationRate;

    // Mode selections
    TimeMode timeMode_ = TimeMode::Free;
    NoteValue noteValue_ = NoteValue::Quarter;
    NoteModifier noteModifier_ = NoteModifier::None;
    LRRatio lrRatio_ = LRRatio::OneToOne;

    // Dry signal buffer for mixing (avoid allocation in process)
    std::array<float, kMaxDryBufferSize> dryBufferL_ = {};
    std::array<float, kMaxDryBufferSize> dryBufferR_ = {};
};

} // namespace Krate::DSP

