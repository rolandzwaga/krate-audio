// ==============================================================================
// Layer 3: System Component - FeedbackNetwork
// ==============================================================================
// Manages feedback loops for delay effects with filtering, saturation, and
// cross-feedback routing.
//
// Feature: 019-feedback-network
// Layer: 3 (System Component)
// Dependencies:
//   - Layer 3: DelayEngine (018)
//   - Layer 2: MultimodeFilter (008), SaturationProcessor (009)
//   - Layer 1: OnePoleSmoother
//   - Layer 0: BlockContext, stereoCrossBlend, db_utils (detail::isNaN, fast-math-immune)
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle IX: Layered Architecture (Layer 3 depends on Layer 0-2)
// - Principle X: DSP Constraints (feedback limiting, parameter smoothing)
// - Principle XI: Performance Budget (<1% CPU per instance)
// - Principle XII: Test-First Development
//
// Reference: specs/019-feedback-network/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/stereo_utils.h>
#include <krate/dsp/primitives/crossfading_delay_line.h>
#include <krate/dsp/primitives/dc_blocker.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/processors/multimode_filter.h>
#include <krate/dsp/processors/saturation_processor.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>


namespace Krate::DSP {

/// @brief Layer 3 System Component - Feedback Network for Delay Effects
///
/// Manages the feedback loop of a delay effect with:
/// - Adjustable feedback amount (0-120% for self-oscillation)
/// - Filter in feedback path (LP/HP/BP) for tone shaping
/// - Saturation in feedback path for warmth and limiting
/// - Freeze mode for infinite sustain
/// - Stereo cross-feedback for ping-pong effects
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety (noexcept, no allocations in process)
/// - Principle IX: Layer 3 (composes from Layer 0-2)
/// - Principle X: DSP Constraints (feedback limiting, parameter smoothing)
/// - Principle XI: Performance Budget (<1% CPU per instance)
class FeedbackNetwork {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr float kMinFeedback = 0.0f;
    static constexpr float kMaxFeedback = 1.2f;        ///< 120% for self-oscillation
    static constexpr float kMinCrossFeedback = 0.0f;
    static constexpr float kMaxCrossFeedback = 1.0f;
    static constexpr float kSmoothingTimeMs = 20.0f;

    // =========================================================================
    // Construction / Destruction
    // =========================================================================

    FeedbackNetwork() noexcept = default;
    ~FeedbackNetwork() = default;

    // Non-copyable, movable
    FeedbackNetwork(const FeedbackNetwork&) = delete;
    FeedbackNetwork& operator=(const FeedbackNetwork&) = delete;
    FeedbackNetwork(FeedbackNetwork&&) noexcept = default;
    FeedbackNetwork& operator=(FeedbackNetwork&&) noexcept = default;

    // =========================================================================
    // Lifecycle Methods (FR-007, FR-010)
    // =========================================================================

    /// @brief Prepare for processing
    void prepare(double sampleRate, size_t maxBlockSize, float maxDelayMs) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;
        maxDelayMs_ = maxDelayMs;

        // Convert to seconds for DelayLine
        const float maxDelaySeconds = maxDelayMs / 1000.0f;

        // Prepare delay lines
        delayLineL_.prepare(sampleRate, maxDelaySeconds);
        delayLineR_.prepare(sampleRate, maxDelaySeconds);

        // Configure smoothers
        feedbackSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        delaySmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        crossFeedbackSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        inputMuteSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));

        // Initialize smoothers
        feedbackSmoother_.snapTo(feedbackAmount_);
        delaySmoother_.snapTo(0.0f);
        crossFeedbackSmoother_.snapTo(crossFeedbackAmount_);
        inputMuteSmoother_.snapTo(1.0f);  // Not muted

        // Prepare filter and saturation for each channel
        filterL_.prepare(sampleRate, maxBlockSize);
        filterR_.prepare(sampleRate, maxBlockSize);
        for (MultimodeFilter* hp : {&highpassL_, &highpassR_}) {
            hp->prepare(sampleRate, maxBlockSize);
            hp->setType(FilterType::Highpass);
            hp->setCutoff(highpassCutoffHz_);
        }
        saturatorL_.prepare(sampleRate, maxBlockSize);
        saturatorR_.prepare(sampleRate, maxBlockSize);

        // Configure default saturation for self-oscillation limiting
        saturatorL_.setType(SaturationType::Tape);
        saturatorR_.setType(SaturationType::Tape);
        saturatorL_.setInputGain(0.0f);  // No extra drive by default
        saturatorR_.setInputGain(0.0f);

        // Prepare DC blockers (10 Hz cutoff for feedback path)
        dcBlockerL_.prepare(sampleRate, 10.0f);
        dcBlockerR_.prepare(sampleRate, 10.0f);

        // Allocate feedback buffers
        feedbackBufferL_.resize(maxBlockSize);
        feedbackBufferR_.resize(maxBlockSize);

        leadOn_ = false;  // setOutputLeadSamples() after prepare() turns the early read on
        leadMs_ = 0.0f;
        prepared_ = true;
    }

    /// @brief Reset all internal state
    void reset() noexcept {
        startIncrementalReset();
        std::size_t unlimited = SIZE_MAX;
        (void)continueIncrementalReset(unlimited);
    }

    /// @brief Start a reset() whose delay-line clear is left to
    /// continueIncrementalReset() (see DelayLine::startIncrementalReset).
    /// Do not process until that has returned true.
    void startIncrementalReset() noexcept {
        delayLineL_.startIncrementalReset();
        delayLineR_.startIncrementalReset();
        feedbackSmoother_.snapTo(feedbackAmount_);
        delaySmoother_.snapTo(targetDelayMs_);  // Snap to current target, not 0
        crossFeedbackSmoother_.snapTo(crossFeedbackAmount_);
        inputMuteSmoother_.snapTo(frozen_ ? 0.0f : 1.0f);
        filterL_.reset();
        filterR_.reset();
        highpassL_.reset();
        highpassR_.reset();
        saturatorL_.reset();
        saturatorR_.reset();
        dcBlockerL_.reset();
        dcBlockerR_.reset();

        // Clear feedback state
        lastFeedbackL_ = 0.0f;
        lastFeedbackR_ = 0.0f;

        // Reset processing state so parameters can snap again
        hasProcessed_ = false;

        // The early read's lines (setOutputLeadSamples), cleared with the loop's and snapped again
        if (leadOn_) {
            leadLineL_.startIncrementalReset();
            leadLineR_.startIncrementalReset();
        }
        leadPrimed_ = false;
    }

    /// @brief Clear up to @p budget more delay-line samples (deducted from it).
    /// @return true once the started reset is complete.
    bool continueIncrementalReset(std::size_t& budget) noexcept {
        return delayLineL_.continueIncrementalReset(budget) &&
               delayLineR_.continueIncrementalReset(budget) &&
               (!leadOn_ || (leadLineL_.continueIncrementalReset(budget) &&
                             leadLineR_.continueIncrementalReset(budget)));
    }

    /// @brief Check if prepared
    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }

    // =========================================================================
    // Processing Methods (FR-008, FR-009, FR-015)
    // =========================================================================

    /// @brief Process mono audio buffer
    void process(float* buffer, size_t numSamples, const BlockContext& /*ctx*/) noexcept {
        if (!prepared_ || numSamples == 0) return;

        hasProcessed_ = true;

        // Update delay target
        delaySmoother_.setTarget(targetDelayMs_);

        for (size_t i = 0; i < numSamples; ++i) {
            // Get smoothed values
            const float feedback = feedbackSmoother_.process();
            const float delayMs = delaySmoother_.process();
            const float inputGain = inputMuteSmoother_.process();

            // Set delay time on crossfading delay line (handles large changes smoothly)
            delayLineL_.setDelayMs(delayMs);

            // Read delayed sample first (read-before-write pattern)
            // CrossfadingDelayLine handles the crossfading internally
            const float delayed = delayLineL_.read();

            // Calculate feedback signal
            float feedbackSignal = delayed;

            // Apply filter if enabled
            if (filterEnabled_) {
                feedbackSignal = filterL_.processSample(feedbackSignal);
            }
            if (highpassEnabled_) {
                feedbackSignal = highpassL_.processSample(feedbackSignal);
            }

            // Apply saturation if enabled
            if (saturationEnabled_) {
                feedbackSignal = saturatorL_.processSample(feedbackSignal);
            }

            // Apply DC blocking (prevents accumulation in feedback loop)
            feedbackSignal = dcBlockerL_.process(feedbackSignal);
            const float processed = feedbackSignal;

            // Scale by feedback amount
            feedbackSignal *= feedback;

            // Combine input with feedback
            const float input = buffer[i] * inputGain;
            const float toDelay = input + feedbackSignal;

            // Write mixed signal to delay line
            delayLineL_.write(toDelay);

            // Output is the delayed signal (wet only for feedback network), or with setOutputProcessed(true) that
            // signal after the loop's filters, saturation and DC blocker
            buffer[i] = outputProcessed_ ? processed : delayed;
        }
    }

    /// @brief Process stereo audio buffers
    void process(float* left, float* right, size_t numSamples, const BlockContext& /*ctx*/) noexcept {
        if (!prepared_ || numSamples == 0) return;

        hasProcessed_ = true;

        // Update delay target
        delaySmoother_.setTarget(targetDelayMs_);

        for (size_t i = 0; i < numSamples; ++i) {
            processStereoFrame(left[i], right[i]);
        }
    }

    /// @brief Process ONE stereo sample with this sample's delay time and feedback: the per-sample entry
    ///        BBDDelay and DigitalDelay drive (block-rate audit T2.24, design 2.19).
    ///
    /// Equal to setDelayTimeMs(delayMs); setFeedbackAmount(feedback); process(&left, &right, 1, ctx), the snap
    /// before the first processed sample included, without the per-call overhead. The output does not depend on
    /// how a caller cuts its buffer into calls. @p left and @p right may alias (dual mono): both are read before
    /// either is written, and @p right is written last.
    /// @param delayMs Delay time in milliseconds (the unit the network stores and smooths)
    void processSample(float& left, float& right, float delayMs, float feedback,
                       const BlockContext& /*ctx*/) noexcept {
        setDelayTimeMs(delayMs);
        setFeedbackAmount(feedback);
        if (!prepared_) return;

        hasProcessed_ = true;
        delaySmoother_.setTarget(targetDelayMs_);
        processStereoFrame(left, right);
    }

    /// @brief Also read the delay @p samples (at the prepared rate, may be fractional) EARLIER than the loop does,
    ///        for a stage after the network that delays the output by that much (block-rate audit T9.42: a stage
    ///        resampled to 44.1 kHz): the stage's output then lands on the delay time. The loop's read is
    ///        unchanged. A second pair of lines takes the loop's writes, so this allocates: call it after
    ///        prepare(), never on the audio thread. 0 (the state prepare() leaves) turns it off.
    ///        processSampleWithLead() returns the early read; its delay time comes in L samples ahead of the
    ///        loop's and is smoothed as the loop's, so the read leaves the stage on the loop's trajectory.
    void setOutputLeadSamples(double samples) noexcept {
        leadOn_ = prepared_ && samples > 0.0;
        if (!leadOn_) {
            leadMs_ = 0.0f;
            return;
        }
        leadMs_ = static_cast<float>(samples * 1000.0 / sampleRate_);
        leadDelaySmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate_));
        for (CrossfadingDelayLine* line : {&leadLineL_, &leadLineR_}) {
            line->prepare(sampleRate_, maxDelayMs_ / 1000.0f);
            // The early read keeps the 44.1 kHz read response of the delay time (T9.8)
            line->setReadMatchReferenceOffsetSamples(static_cast<float>(samples));
        }
        leadPrimed_ = false;
    }

    /// @brief Samples (at the prepared rate) by which the loop's delay time is shorter than the one the 44.1 kHz
    ///        render reads (negative: longer), for the lines' 44.1 kHz read response
    ///        (CrossfadingDelayLine::setReadMatchReferenceOffsetSamples, block-rate audit T9.75): a caller that
    ///        lengthens the delay time away from 44.1 kHz keeps that response. The early read's lines take it on top
    ///        of their lead, so call it after setOutputLeadSamples(). prepare() leaves 0.
    void setReadMatchReferenceOffsetSamples(float samples) noexcept {
        delayLineL_.setReadMatchReferenceOffsetSamples(samples);
        delayLineR_.setReadMatchReferenceOffsetSamples(samples);
        if (leadOn_) {
            const auto leadSamples = static_cast<float>(static_cast<double>(leadMs_) * sampleRate_ / 1000.0);
            leadLineL_.setReadMatchReferenceOffsetSamples(leadSamples + samples);
            leadLineR_.setReadMatchReferenceOffsetSamples(leadSamples + samples);
        }
    }

    /// @brief processSample(), and the read setOutputLeadSamples() asks for into @p leadLeft / @p leadRight (the
    ///        loop's own output when no lead is set). @p left / @p right are the loop's output, as from
    ///        processSample(). @p leadDelayMs is the delay time the loop will be given L samples from now (the
    ///        caller's control run that far ahead); it is smoothed as the loop's and read L earlier.
    void processSampleWithLead(float& left, float& right, float& leadLeft, float& leadRight, float delayMs,
                               float leadDelayMs, float feedback, const BlockContext& ctx) noexcept {
        processSample(left, right, delayMs, feedback, ctx);
        if (!leadOn_ || !prepared_) {
            leadLeft = left;
            leadRight = right;
            return;
        }
        // The loop's delay L samples from now, smoothed as the loop's (snapped with it), read L earlier; read
        // before this sample's write
        const float leadTarget = std::clamp(leadDelayMs, 0.0f, maxDelayMs_);
        if (!leadPrimed_) {
            leadDelaySmoother_.snapTo(leadTarget);
        } else {
            leadDelaySmoother_.setTarget(leadTarget);
        }
        const float readMs = leadDelaySmoother_.process() - leadMs_;
        if (!leadPrimed_) {
            leadLineL_.snapToDelayMs(readMs);
            leadLineR_.snapToDelayMs(readMs);
            leadPrimed_ = true;
        } else {
            leadLineL_.setDelayMs(readMs);
            leadLineR_.setDelayMs(readMs);
        }
        leadLeft = leadLineL_.read();
        leadRight = leadLineR_.read();
        leadLineL_.write(lastToDelayL_);
        leadLineR_.write(lastToDelayR_);
    }

    // =========================================================================
    // Feedback Parameters (FR-002, FR-011, FR-012, FR-013)
    // =========================================================================

    /// @brief Set feedback amount (0.0 - 1.2)
    void setFeedbackAmount(float amount) noexcept {
        // FR-013: Reject NaN
        if (detail::isNaN(amount)) return;

        // FR-012: Clamp to valid range
        amount = std::clamp(amount, kMinFeedback, kMaxFeedback);

        feedbackAmount_ = amount;
        if (!frozen_) {
            // If not yet processing, snap immediately for instant setup
            if (!hasProcessed_) {
                feedbackSmoother_.snapTo(amount);
            } else {
                feedbackSmoother_.setTarget(amount);
            }
        }
    }

    /// @brief Get current feedback amount
    [[nodiscard]] float getFeedbackAmount() const noexcept {
        return feedbackAmount_;
    }

    // =========================================================================
    // Delay Time Parameters
    // =========================================================================

    /// @brief Set delay time in milliseconds
    void setDelayTimeMs(float ms) noexcept {
        // Reject NaN
        if (detail::isNaN(ms)) return;

        // Clamp to valid range
        ms = std::clamp(ms, 0.0f, maxDelayMs_);
        targetDelayMs_ = ms;

        // If not yet processing, snap immediately for instant setup
        if (!hasProcessed_) {
            delaySmoother_.snapTo(ms);
            // Also snap the CrossfadingDelayLines to avoid crossfade transient
            delayLineL_.snapToDelayMs(ms);
            delayLineR_.snapToDelayMs(ms);
        }
    }

    /// @brief Get current delay time
    [[nodiscard]] float getCurrentDelayMs() const noexcept {
        return delaySmoother_.getCurrentValue();
    }

    // =========================================================================
    // Filter Parameters (FR-003, FR-014) - US3
    // =========================================================================

    void setFilterEnabled(bool enabled) noexcept { filterEnabled_ = enabled; }
    [[nodiscard]] bool isFilterEnabled() const noexcept { return filterEnabled_; }

    void setFilterType(FilterType type) noexcept {
        filterL_.setType(type);
        filterR_.setType(type);
    }

    void setFilterCutoff(float hz) noexcept {
        filterL_.setCutoff(hz);
        filterR_.setCutoff(hz);
    }

    void setFilterResonance(float q) noexcept {
        filterL_.setResonance(q);
        filterR_.setResonance(q);
    }

    /// @brief A highpass in the loop after the main filter, off by default (MultiTap's Feedback HP)
    void setHighpassEnabled(bool enabled) noexcept { highpassEnabled_ = enabled; }
    [[nodiscard]] bool isHighpassEnabled() const noexcept { return highpassEnabled_; }

    void setHighpassCutoff(float hz) noexcept {
        highpassCutoffHz_ = hz;
        highpassL_.setCutoff(hz);
        highpassR_.setCutoff(hz);
    }

    /// @brief Output the loop's processed signal (after its filters, saturation and DC blocker) instead of the raw
    /// delayed signal, so every pass through the network is filtered, the first included. Off by default.
    void setOutputProcessed(bool enabled) noexcept { outputProcessed_ = enabled; }
    [[nodiscard]] bool isOutputProcessed() const noexcept { return outputProcessed_; }

    // =========================================================================
    // Saturation Parameters (FR-004, FR-014) - US2, US4
    // =========================================================================

    void setSaturationEnabled(bool enabled) noexcept { saturationEnabled_ = enabled; }
    [[nodiscard]] bool isSaturationEnabled() const noexcept { return saturationEnabled_; }

    void setSaturationType(SaturationType type) noexcept {
        saturatorL_.setType(type);
        saturatorR_.setType(type);
    }

    void setSaturationDrive(float dB) noexcept {
        saturatorL_.setInputGain(dB);
        saturatorR_.setInputGain(dB);
    }

    // =========================================================================
    // Freeze Mode (FR-005) - US5
    // =========================================================================

    void setFreeze(bool freeze) noexcept {
        if (freeze == frozen_) return;

        frozen_ = freeze;
        if (freeze) {
            // Store current feedback and set to 100%
            preFreezeAmount_ = feedbackAmount_;
            feedbackSmoother_.setTarget(1.0f);
            inputMuteSmoother_.setTarget(0.0f);  // Mute input
        } else {
            // Restore previous feedback
            feedbackSmoother_.setTarget(preFreezeAmount_);
            inputMuteSmoother_.setTarget(1.0f);  // Unmute input
        }
    }

    [[nodiscard]] bool isFrozen() const noexcept { return frozen_; }

    // =========================================================================
    // Cross-Feedback (FR-006, FR-016) - US6
    // =========================================================================

    void setCrossFeedbackAmount(float amount) noexcept {
        // Reject NaN
        if (detail::isNaN(amount)) return;

        amount = std::clamp(amount, kMinCrossFeedback, kMaxCrossFeedback);
        crossFeedbackAmount_ = amount;

        // If not yet processing, snap immediately for instant setup
        if (!hasProcessed_) {
            crossFeedbackSmoother_.snapTo(amount);
        } else {
            crossFeedbackSmoother_.setTarget(amount);
        }
    }

    [[nodiscard]] float getCrossFeedbackAmount() const noexcept {
        return crossFeedbackAmount_;
    }

    // =========================================================================
    // Query
    // =========================================================================

    [[nodiscard]] static size_t getLatency() noexcept {
        // Latency comes from oversampling in filter/saturator
        // For now, return 0 (no additional latency beyond delay)
        return 0;
    }

private:
    // Layer 1 primitives
    CrossfadingDelayLine delayLineL_;
    CrossfadingDelayLine delayLineR_;

    // The early read (setOutputLeadSamples): a second pair of lines written as the loop's, read leadMs_ earlier
    CrossfadingDelayLine leadLineL_;
    CrossfadingDelayLine leadLineR_;
    float leadMs_ = 0.0f;
    OnePoleSmoother leadDelaySmoother_;  ///< the loop's delaySmoother_, run on the delay time L samples ahead
    bool leadOn_ = false;
    bool leadPrimed_ = false;  ///< the lead lines have been snapped since setOutputLeadSamples() / reset
    float lastToDelayL_ = 0.0f;  ///< the sample processStereoFrame() wrote to the loop's lines last
    float lastToDelayR_ = 0.0f;
    OnePoleSmoother feedbackSmoother_;
    OnePoleSmoother delaySmoother_;
    OnePoleSmoother crossFeedbackSmoother_;
    OnePoleSmoother inputMuteSmoother_;

    // Layer 2 processors
    MultimodeFilter filterL_;
    MultimodeFilter filterR_;
    MultimodeFilter highpassL_;
    MultimodeFilter highpassR_;
    SaturationProcessor saturatorL_;
    SaturationProcessor saturatorR_;

    // DC blockers for feedback path (prevents accumulation)
    DCBlocker dcBlockerL_;
    DCBlocker dcBlockerR_;

    // Scratch buffers
    std::vector<float> feedbackBufferL_;
    std::vector<float> feedbackBufferR_;

    // Feedback state
    float lastFeedbackL_ = 0.0f;
    float lastFeedbackR_ = 0.0f;

    // Parameters
    float feedbackAmount_ = 0.5f;
    float targetDelayMs_ = 0.0f;
    float crossFeedbackAmount_ = 0.0f;
    float preFreezeAmount_ = 0.5f;

    // Feature enable flags
    bool filterEnabled_ = false;
    bool highpassEnabled_ = false;
    float highpassCutoffHz_ = 20.0f;
    bool outputProcessed_ = false;
    bool saturationEnabled_ = false;
    bool frozen_ = false;

    // Runtime state
    double sampleRate_ = 0.0;
    float maxDelayMs_ = 0.0f;
    size_t maxBlockSize_ = 0;
    bool prepared_ = false;
    bool hasProcessed_ = false;  ///< True after first process() call

    // Helper
    [[nodiscard]] float msToSamples(float ms) const noexcept {
        return static_cast<float>(ms * sampleRate_ / 1000.0);
    }

    /// @brief One stereo frame of the loop (the stereo process() body, shared with processSample()).
    ///        Reads both inputs before it writes either output, and writes @p right last.
    void processStereoFrame(float& left, float& right) noexcept {
        // Get smoothed values
        const float feedback = feedbackSmoother_.process();
        const float delayMs = delaySmoother_.process();
        const float crossFeedback = crossFeedbackSmoother_.process();
        const float inputGain = inputMuteSmoother_.process();

        // Set delay time on crossfading delay lines (handles large changes smoothly)
        delayLineL_.setDelayMs(delayMs);
        delayLineR_.setDelayMs(delayMs);

        // Read delayed samples first (read-before-write pattern)
        // CrossfadingDelayLine handles the crossfading internally
        const float delayedL = delayLineL_.read();
        const float delayedR = delayLineR_.read();

        // Calculate feedback signal
        float feedbackL = delayedL;
        float feedbackR = delayedR;

        // Apply filter if enabled
        if (filterEnabled_) {
            feedbackL = filterL_.processSample(feedbackL);
            feedbackR = filterR_.processSample(feedbackR);
        }
        if (highpassEnabled_) {
            feedbackL = highpassL_.processSample(feedbackL);
            feedbackR = highpassR_.processSample(feedbackR);
        }

        // Apply saturation if enabled
        if (saturationEnabled_) {
            feedbackL = saturatorL_.processSample(feedbackL);
            feedbackR = saturatorR_.processSample(feedbackR);
        }

        // Apply DC blocking (prevents accumulation in feedback loop)
        feedbackL = dcBlockerL_.process(feedbackL);
        feedbackR = dcBlockerR_.process(feedbackR);
        const float processedL = feedbackL;
        const float processedR = feedbackR;

        // Apply cross-feedback (stereo routing)
        float crossedL;
        float crossedR;
        stereoCrossBlend(feedbackL, feedbackR, crossFeedback, crossedL, crossedR);

        // Scale by feedback amount
        crossedL *= feedback;
        crossedR *= feedback;

        // Combine input with feedback
        const float inputL = left * inputGain;
        const float inputR = right * inputGain;
        const float toDelayL = inputL + crossedL;
        const float toDelayR = inputR + crossedR;

        // Write mixed signal to delay lines
        delayLineL_.write(toDelayL);
        delayLineR_.write(toDelayR);
        lastToDelayL_ = toDelayL;  // for the early read's lines (processSampleWithLead)
        lastToDelayR_ = toDelayR;

        // Output is the delayed signal, or with setOutputProcessed(true) that signal after the loop's filters,
        // saturation and DC blocker (before the cross-feedback)
        left = outputProcessed_ ? processedL : delayedL;
        right = outputProcessed_ ? processedR : delayedR;
    }
};

} // namespace Krate::DSP

