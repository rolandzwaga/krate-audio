// ==============================================================================
// Layer 3: System Component - FlexibleFeedbackNetwork
// ==============================================================================
// Feedback loop with processor injection for shimmer, freeze, and effects.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 3 (composes Layer 0-2)
// - Principle X: DSP Constraints (parameter smoothing, click-free transitions)
//
// Features:
// - Processor injection with mix control (IFeedbackProcessor interface)
// - Freeze mode (100% feedback + input mute)
// - Feedback filtering (one-pole, 6 dB/oct per pass round the loop)
// - Feedback limiting for >100% feedback stability
// - Latency reporting (aggregates injected processor latency)
// - Hot-swap with crossfade
//
// Design Notes:
// - Hybrid sample-by-sample delay loop with block-based processor
// - At 512 samples/44.1kHz, processor effects have ~11.6ms feedback latency
// ==============================================================================
#pragma once

#include <krate/dsp/primitives/i_feedback_processor.h>
#include <krate/dsp/primitives/crossfading_delay_line.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/biquad.h>   // FilterType
#include <krate/dsp/primitives/one_pole.h>
#include <krate/dsp/processors/dynamics_processor.h>
#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/crossfade_utils.h>
#include <krate/dsp/core/rate_reference.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace Krate::DSP {

/// @brief Feedback network with injectable processor support
///
/// Unlike the simpler FeedbackNetwork (spec 019), this component allows
/// arbitrary processing in the feedback path via IFeedbackProcessor.
/// This enables effects like shimmer delay (pitch shifting) and freeze mode.
class FlexibleFeedbackNetwork {
public:
    /// @brief Maximum delay time in milliseconds
    static constexpr float kMaxDelayMs = 10000.0f;

    /// @brief Capacity of the bypass path's latency compensation
    static constexpr float kMaxLatencyCompSeconds = 0.2f;

    /// @brief Default constructor
    FlexibleFeedbackNetwork() = default;

    // -------------------------------------------------------------------------
    // Lifecycle
    // -------------------------------------------------------------------------

    /// @brief Prepare the network for audio processing
    /// @param sampleRate Sample rate in Hz
    /// @param maxBlockSize Maximum samples per process() call
    void prepare(double sampleRate, std::size_t maxBlockSize) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;

        // Prepare delay lines (10 second max delay)
        constexpr float kMaxDelaySeconds = kMaxDelayMs / 1000.0f;
        delayL_.prepare(sampleRate, kMaxDelaySeconds);
        delayR_.prepare(sampleRate, kMaxDelaySeconds);

        // Pre-allocate processing buffers (sized to maxBlockSize)
        feedbackL_.resize(maxBlockSize, 0.0f);
        feedbackR_.resize(maxBlockSize, 0.0f);
        processedL_.resize(maxBlockSize, 0.0f);
        processedR_.resize(maxBlockSize, 0.0f);
        oldProcessedL_.resize(maxBlockSize, 0.0f);
        oldProcessedR_.resize(maxBlockSize, 0.0f);
        bypassL_.resize(maxBlockSize, 0.0f);
        bypassR_.resize(maxBlockSize, 0.0f);
        loopGain_.resize(maxBlockSize, 0.0f);

        // Prepare latency compensation delay lines for bypass path alignment
        // Max 200ms to handle any pitch mode (Granular ~46ms, PhaseVocoder ~116ms)
        bypassCompL_.prepare(sampleRate, kMaxLatencyCompSeconds);
        bypassCompR_.prepare(sampleRate, kMaxLatencyCompSeconds);
        processorLatencyComp_ = 0;

        // Configure smoothers (20ms smoothing time)
        constexpr float kSmoothTimeMs = 20.0f;
        feedbackSmoother_.configure(kSmoothTimeMs, static_cast<float>(sampleRate));
        processorMixSmoother_.configure(kSmoothTimeMs, static_cast<float>(sampleRate));
        freezeMixSmoother_.configure(kSmoothTimeMs, static_cast<float>(sampleRate));
        delayTimeSmoother_.configure(kSmoothTimeMs, static_cast<float>(sampleRate));
        routeMixSmoother_.configure(kSmoothTimeMs, static_cast<float>(sampleRate));

        // Prepare filters
        for (auto* lp : {&lowpassL_, &lowpassR_}) {
            lp->prepare(sampleRate);
            lp->setCutoff(4000.0f);
        }
        for (auto* hp : {&highpassL_, &highpassR_}) {
            hp->prepare(sampleRate);
            hp->setCutoff(4000.0f);
        }
        filterType_ = FilterType::Lowpass;
        // Above 44.1 kHz the lowpass carries the 44.1 kHz magnitude (design 2.24)
        matchLowpass_ = sampleRate > kVoicingReferenceRateHz;
        if (matchLowpass_) {
            const MatchTable* cached = cachedMatchTable(sampleRate);
            matchTable_ = (cached != nullptr) ? *cached : buildMatchTable(sampleRate);
            updateMatchSection(4000.0f);
            matchL_.reset();
            matchR_.reset();
        }

        // Prepare limiters for >100% feedback stability
        limiterL_.prepare(sampleRate, maxBlockSize);
        limiterR_.prepare(sampleRate, maxBlockSize);
        limiterL_.setDetectionMode(DynamicsDetectionMode::Peak);
        limiterR_.setDetectionMode(DynamicsDetectionMode::Peak);
        limiterL_.setThreshold(0.0f);  // 0 dB threshold
        limiterR_.setThreshold(0.0f);
        limiterL_.setRatio(100.0f);    // Hard limiting (100:1)
        limiterR_.setRatio(100.0f);
        limiterL_.setAttackTime(0.1f);   // Fast attack
        limiterR_.setAttackTime(0.1f);
        limiterL_.setReleaseTime(50.0f);
        limiterR_.setReleaseTime(50.0f);

        // Initialize smoothers to target values
        snapParameters();

        // Prepare injected processor if set
        if (processor_) {
            processor_->prepare(sampleRate, maxBlockSize);
        }
    }

    /// @brief Reset all internal state
    void reset() noexcept {
        delayL_.reset();
        delayR_.reset();

        lowpassL_.reset();
        lowpassR_.reset();
        matchL_.reset();
        matchR_.reset();
        highpassL_.reset();
        highpassR_.reset();

        limiterL_.reset();
        limiterR_.reset();

        // Reset latency compensation delay lines
        bypassCompL_.reset();
        bypassCompR_.reset();

        // Clear all processing buffers
        std::fill(feedbackL_.begin(), feedbackL_.end(), 0.0f);
        std::fill(feedbackR_.begin(), feedbackR_.end(), 0.0f);
        std::fill(processedL_.begin(), processedL_.end(), 0.0f);
        std::fill(processedR_.begin(), processedR_.end(), 0.0f);
        std::fill(oldProcessedL_.begin(), oldProcessedL_.end(), 0.0f);
        std::fill(oldProcessedR_.begin(), oldProcessedR_.end(), 0.0f);
        std::fill(bypassL_.begin(), bypassL_.end(), 0.0f);
        std::fill(bypassR_.begin(), bypassR_.end(), 0.0f);

        // Reset injected processor
        if (processor_) {
            processor_->reset();
        }

        // Reset crossfade state
        crossfadePosition_ = 0.0f;
        oldProcessor_ = nullptr;
    }

    // -------------------------------------------------------------------------
    // Processing
    // -------------------------------------------------------------------------

    /// @brief Process stereo audio through the feedback network
    /// @param left Left channel buffer (modified in-place)
    /// @param right Right channel buffer (modified in-place)
    /// @param numSamples Number of samples to process
    /// @param ctx Block context for tempo sync
    void process(float* left, float* right, std::size_t numSamples,
                 [[maybe_unused]] const BlockContext& ctx) noexcept {
        if (numSamples == 0 || !left || !right) return;

        // The processor, filter and limiter sit inside the loop, so a chunk's
        // feedback is known only once the whole chunk has been through them. No
        // chunk is longer than the delay: every delayed sample it reads was written
        // before it started, and its feedback is added to its own writes before
        // anything reads them.
        std::size_t done = 0;
        while (done < numSamples) {
            const std::size_t chunk = std::min(numSamples - done, maxChunkSamples());
            processChunk(left + done, right + done, chunk);
            done += chunk;
        }
    }

    // -------------------------------------------------------------------------
    // Processor Injection
    // -------------------------------------------------------------------------

    /// @brief Set the processor to use in the feedback path
    /// @param processor Pointer to processor (ownership not transferred)
    /// @param crossfadeMs Crossfade time for hot-swap (0 = immediate)
    /// @note Pass nullptr to remove processor
    void setProcessor(IFeedbackProcessor* processor,
                      float crossfadeMs = 50.0f) noexcept {
        if (processor == processor_) return;

        if (crossfadeMs > 0.0f && processor_ != nullptr) {
            // Hot-swap with crossfade
            oldProcessor_ = processor_;
            crossfadeSamples_ = msToSamples(crossfadeMs);
            crossfadePosition_ = 0.0f;
        }

        processor_ = processor;

        // Prepare new processor if we have a valid sample rate
        if (processor_ && sampleRate_ > 0) {
            processor_->prepare(sampleRate_, maxBlockSize_);
        }
    }

    /// @brief Set the mix amount for the injected processor (DEPRECATED)
    /// @param mix Mix amount (0-100%, 0 = bypass processor)
    /// @note Use setProcessorRouteMix() for shimmer-style effects to avoid
    ///       comb filtering artifacts from latency mismatch
    void setProcessorMix(float mix) noexcept {
        processorMix_ = std::clamp(mix / 100.0f, 0.0f, 1.0f);
        processorMixSmoother_.setTarget(processorMix_);
        // Also update route mix for backward compatibility
        processorRouteMix_ = processorMix_;
        routeMixSmoother_.setTarget(processorRouteMix_);
    }

    /// @brief Set the routing mix between bypass and processor paths
    /// @param mix Route mix (0-100%, 0 = full bypass, 100 = full processor)
    ///
    /// Uses equal-power crossfade between bypass (unprocessed feedback) and
    /// processed feedback to avoid comb filtering artifacts that occur when
    /// blending signals with different latencies at the sample level.
    ///
    /// For shimmer effects, use this instead of setProcessorMix() and remove
    /// internal blending from the processor. The processor should do ONLY
    /// pitch shifting, while this method controls the wet/dry routing.
    void setProcessorRouteMix(float mix) noexcept {
        processorRouteMix_ = std::clamp(mix / 100.0f, 0.0f, 1.0f);
        routeMixSmoother_.setTarget(processorRouteMix_);
    }

    /// @brief Snap route mix to target value immediately (no smoothing)
    void snapRouteMix() noexcept {
        routeMixSmoother_.snapTo(processorRouteMix_);
    }

    /// @brief Latency the processor adds beyond its 44.1 kHz run (a stage
    /// resampled to 44.1 kHz, block-rate audit T5.51), in samples: the delay
    /// is read that much earlier and the bypass path delayed by as much, so
    /// both paths still come round after the delay time. 0 (the default, and
    /// after prepare()) leaves the loop as it is. Call after prepare().
    void setProcessorLatencyCompensation(std::size_t samples) noexcept {
        const auto capacity = static_cast<std::size_t>(kMaxLatencyCompSeconds * sampleRate_);
        processorLatencyComp_ = std::min(samples, capacity);
        // The read is earlier than the 44.1 kHz render's by as much (T9.8).
        delayL_.setReadMatchReferenceOffsetSamples(static_cast<float>(processorLatencyComp_));
        delayR_.setReadMatchReferenceOffsetSamples(static_cast<float>(processorLatencyComp_));
        bypassCompL_.reset();
        bypassCompR_.reset();
    }

    // -------------------------------------------------------------------------
    // Feedback Parameters
    // -------------------------------------------------------------------------

    /// @brief Set the feedback amount
    /// @param amount Feedback amount (0-120%, >100% requires limiting)
    void setFeedbackAmount(float amount) noexcept {
        feedbackAmount_ = std::clamp(amount, 0.0f, 1.2f);
        feedbackSmoother_.setTarget(feedbackAmount_);
    }

    /// @brief Set the delay time in milliseconds
    /// @param ms Delay time (0 to kMaxDelayMs)
    void setDelayTimeMs(float ms) noexcept {
        delayTimeMs_ = std::clamp(ms, 0.0f, kMaxDelayMs);
        delayTimeSmoother_.setTarget(msToSamples(delayTimeMs_));
    }

    // -------------------------------------------------------------------------
    // Freeze Mode
    // -------------------------------------------------------------------------

    /// @brief Enable/disable freeze mode
    /// @param enabled True to freeze (100% feedback, mute input)
    void setFreezeEnabled(bool enabled) noexcept {
        freezeEnabled_ = enabled;
        freezeMixSmoother_.setTarget(enabled ? 1.0f : 0.0f);
    }

    /// @brief Check if freeze mode is active
    [[nodiscard]] bool isFreezeEnabled() const noexcept {
        return freezeEnabled_;
    }

    // -------------------------------------------------------------------------
    // Filter
    // -------------------------------------------------------------------------

    /// @brief Enable/disable the feedback filter
    /// @param enabled True to enable filtering
    void setFilterEnabled(bool enabled) noexcept {
        filterEnabled_ = enabled;
    }

    /// @brief Set the filter cutoff frequency
    /// @param hz Cutoff frequency in Hz
    void setFilterCutoff(float hz) noexcept {
        if (matchLowpass_) {
            // The 44.1 kHz one-pole clamps its cutoff at 0.99 x 22.05 kHz
            lowpassL_.setCutoff(std::min(hz, kMatchMaxHzF));
            lowpassR_.setCutoff(std::min(hz, kMatchMaxHzF));
            updateMatchSection(hz);
        } else {
            lowpassL_.setCutoff(hz);
            lowpassR_.setCutoff(hz);
        }
        highpassL_.setCutoff(hz);
        highpassR_.setCutoff(hz);
    }

    /// @brief Set the filter type
    /// @param type Highpass, Bandpass, or Lowpass (any other type filters as Lowpass)
    void setFilterType(FilterType type) noexcept {
        filterType_ = type;
    }

    // -------------------------------------------------------------------------
    // Latency
    // -------------------------------------------------------------------------

    /// @brief Get total latency (delay line + injected processor)
    [[nodiscard]] std::size_t getLatencySamples() const noexcept {
        std::size_t latency = 0;

        // Add processor latency if present
        if (processor_) {
            latency += processor_->getLatencySamples();
        }

        return latency;
    }

    // -------------------------------------------------------------------------
    // Parameter Snapping
    // -------------------------------------------------------------------------

    /// @brief Snap all smoothed parameters to their targets
    void snapParameters() noexcept {
        feedbackSmoother_.snapTo(feedbackAmount_);
        processorMixSmoother_.snapTo(processorMix_);
        freezeMixSmoother_.snapTo(freezeEnabled_ ? 1.0f : 0.0f);
        delayTimeSmoother_.snapTo(msToSamples(delayTimeMs_));
        routeMixSmoother_.snapTo(processorRouteMix_);

        // Also snap CrossfadingDelayLines to avoid crossfade transient on init
        const float readMs = (processorLatencyComp_ > 0)
                                 ? loopReadSamples(msToSamples(delayTimeMs_)) / static_cast<float>(sampleRate_) * 1000.0f
                                 : delayTimeMs_;
        delayL_.snapToDelayMs(readMs);
        delayR_.snapToDelayMs(readMs);
    }

private:
    // Sample rate
    double sampleRate_ = 44100.0;
    std::size_t maxBlockSize_ = 512;

    // Delay lines (stereo) - CrossfadingDelayLine for click-free delay time changes
    CrossfadingDelayLine delayL_;
    CrossfadingDelayLine delayR_;

    // Latency compensation delay lines for bypass path alignment
    // These delay the bypass signal to match the processor's internal latency,
    // ensuring both paths are time-aligned when crossfading to avoid comb filtering.
    DelayLine bypassCompL_;
    DelayLine bypassCompR_;
    std::size_t processorLatencyComp_ = 0;  // see setProcessorLatencyCompensation()

    // Injected processor
    IFeedbackProcessor* processor_ = nullptr;
    IFeedbackProcessor* oldProcessor_ = nullptr;  // For crossfade
    float crossfadeSamples_ = 0.0f;
    float crossfadePosition_ = 0.0f;

    // Parameter smoothers
    OnePoleSmoother feedbackSmoother_;
    OnePoleSmoother processorMixSmoother_;
    OnePoleSmoother freezeMixSmoother_;
    OnePoleSmoother delayTimeSmoother_;
    OnePoleSmoother routeMixSmoother_;

    // Target values
    float feedbackAmount_ = 0.5f;
    float processorMix_ = 1.0f;
    float processorRouteMix_ = 1.0f;  // Route mix: 0 = bypass, 1 = full processor
    float delayTimeMs_ = 500.0f;
    bool freezeEnabled_ = false;

    // Filter
    // One pole each: the filter sits in the loop and repeat k passes it k times,
    // so a gentle 6 dB/oct per pass still darkens or thins every repeat further.
    bool filterEnabled_ = false;
    FilterType filterType_ = FilterType::Lowpass;
    OnePoleLP lowpassL_;
    OnePoleLP lowpassR_;
    OnePoleHP highpassL_;
    OnePoleHP highpassR_;

    // The 44.1 kHz voicing of the lowpass above 44.1 kHz (block-rate audit
    // T5.51, shared-design 2.24): the one-pole at fs followed by a second-order
    // section fitted with fitSectionToReference so that together they carry
    // the 44.1 kHz one-pole's magnitude up to 22.05 kHz. The sections are
    // fitted in prepare() at kMatchNodes cutoffs (log-spaced, once per process
    // for the standard rates) and a cutoff change interpolates between the two
    // nearest (the stable (a1, a2) region is convex, so the blend is stable).
    // Off at 44.1 kHz and below, where the loop filter is the one-pole alone.
    struct MatchSection {
        double b0 = 1.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;
    };
    static constexpr int kMatchNodes = 32;
    static constexpr double kMatchMinHz = 20.0;
    static constexpr double kMatchMaxHz = 0.99 * kVoicingReferenceNyquistHz;  // OnePoleLP's clamp at 44.1 kHz
    static constexpr float kMatchMaxHzF = static_cast<float>(kMatchMaxHz);
    using MatchTable = std::array<MatchSection, kMatchNodes>;
    bool matchLowpass_ = false;
    MatchTable matchTable_{};
    Biquad matchL_;
    Biquad matchR_;

    // Limiter for >100% feedback
    DynamicsProcessor limiterL_;
    DynamicsProcessor limiterR_;

    // Pre-allocated buffers (resized in prepare() to maxBlockSize)
    std::vector<float> feedbackL_;
    std::vector<float> feedbackR_;
    std::vector<float> processedL_;
    std::vector<float> processedR_;
    std::vector<float> oldProcessedL_;
    std::vector<float> oldProcessedR_;
    std::vector<float> bypassL_;      // Unprocessed feedback for route-based crossfade
    std::vector<float> bypassR_;
    std::vector<float> loopGain_;     // Feedback gain per sample of the current chunk


    /// @brief Longest chunk whose delayed samples are all written before it starts
    [[nodiscard]] std::size_t maxChunkSamples() const noexcept {
        const float shortest = std::min({delayL_.getShortestDelaySamples(),
                                         delayR_.getShortestDelaySamples(),
                                         loopReadSamples(delayTimeSmoother_.getCurrentValue()),
                                         loopReadSamples(msToSamples(delayTimeMs_))});
        return std::max<std::size_t>(1, static_cast<std::size_t>(shortest));
    }

    /// @brief Where the delay line is read for a delay time: earlier by the
    /// processor's latency compensation (the delay itself when there is none)
    [[nodiscard]] float loopReadSamples(float delaySamples) const noexcept {
        if (processorLatencyComp_ == 0)
            return delaySamples;
        return std::max(delaySamples - static_cast<float>(processorLatencyComp_), 0.0f);
    }

    /// @brief |H| of OnePoleLP (y = (1 - p) x + p y[n-1], p = exp(-2 pi fc / rate)) at f
    [[nodiscard]] static double onePoleLowpassMagnitude(double fc, double rate, double f) noexcept {
        constexpr double kTwoPiD = 2.0 * std::numbers::pi;
        const double p = std::exp(-kTwoPiD * fc / rate);
        const double w = kTwoPiD * f / rate;
        return (1.0 - p) / std::sqrt(std::max(1.0 + p * p - 2.0 * p * std::cos(w), 1e-300));
    }

    /// @brief |H| of a matching section at f
    [[nodiscard]] static double sectionMagnitude(const MatchSection& s, double fs, double f) noexcept {
        const double w = 2.0 * std::numbers::pi * f / fs;
        const double c1 = std::cos(w);
        const double s1 = std::sin(w);
        const double c2 = std::cos(2.0 * w);
        const double s2 = std::sin(2.0 * w);
        const double nr = s.b0 + s.b1 * c1 + s.b2 * c2;
        const double ni = -(s.b1 * s1 + s.b2 * s2);
        const double dr = 1.0 + s.a1 * c1 + s.a2 * c2;
        const double di = -(s.a1 * s1 + s.a2 * s2);
        return std::sqrt((nr * nr + ni * ni) / std::max(dr * dr + di * di, 1e-300));
    }

    /// @brief The fitted sections at fs for the kMatchNodes cutoffs (control thread)
    [[nodiscard]] static MatchTable buildMatchTable(double fs) noexcept {
        MatchTable table{};
        // The band match is degenerate at some rates (88.2 kHz, twice the reference, has a family of exact
        // matches that differ only above the band), so the plain fit of a node can land in another family than
        // its neighbour, and the blend between them (updateMatchSection) then misses the band (0.07 dB at an 8 kHz
        // cutoff, on one compiler and not another). Each node is fitted plain and seeded with the previous node's
        // choice, and keeps the one nearer that choice: one family across the table, without the seeded chain
        // drifting along a flat direction where the plain fits already agree (96 kHz).
        ReferenceSectionFit previous{};
        const auto distance = [](const ReferenceSectionFit& a, const ReferenceSectionFit& b) noexcept {
            const double d0 = a.b0 - b.b0;
            const double d1 = a.b1 - b.b1;
            const double d2 = a.b2 - b.b2;
            const double d3 = a.a1 - b.a1;
            const double d4 = a.a2 - b.a2;
            return d0 * d0 + d1 * d1 + d2 * d2 + d3 * d3 + d4 * d4;
        };
        for (int k = 0; k < kMatchNodes; ++k) {
            const double fc = kMatchMinHz * std::pow(kMatchMaxHz / kMatchMinHz,
                                                     static_cast<double>(k) / static_cast<double>(kMatchNodes - 1));
            const double fcAtFs = std::min(fc, 0.99 * 0.5 * fs);
            const auto target = [fc](double f) { return onePoleLowpassMagnitude(fc, kVoicingReferenceRateHz, f); };
            const auto current = [fcAtFs, fs](double f) { return onePoleLowpassMagnitude(fcAtFs, fs, f); };
            ReferenceSectionFit fit = fitSectionToReference(target, current, fs, kMatchMinHz,
                                                            kVoicingReferenceNyquistHz, 2);
            if (k > 0) {
                const ReferenceSectionFit seeded = fitSectionToReference(target, current, fs, kMatchMinHz,
                                                                         kVoicingReferenceNyquistHz, 2, &previous);
                if (distance(seeded, previous) < distance(fit, previous))
                    fit = seeded;
            }
            previous = fit;
            // Unity at DC exactly, as the one-pole: a loop at 100 % feedback
            // (freeze) must not grow by the fit's residual there.
            const double num = fit.b0 + fit.b1 + fit.b2;
            const double den = 1.0 + fit.a1 + fit.a2;
            double scale = (std::fabs(num) > 1e-12) ? den / num : 1.0;
            MatchSection s{.b0 = fit.b0 * scale, .b1 = fit.b1 * scale, .b2 = fit.b2 * scale, .a1 = fit.a1, .a2 = fit.a2};
            // Nor above unity anywhere up to fs / 2 (the fit's band ends at
            // 22.05 kHz; above it the section is free): the one-pole never is.
            double peak = 1.0;
            constexpr int kPeakPoints = 1024;
            for (int i = 0; i <= kPeakPoints; ++i) {
                const double f = 0.5 * fs * static_cast<double>(i) / kPeakPoints;
                peak = std::max(peak, sectionMagnitude(s, fs, f) * onePoleLowpassMagnitude(fcAtFs, fs, f));
            }
            scale = 1.0 / peak;
            s.b0 *= scale;
            s.b1 *= scale;
            s.b2 *= scale;
            table[static_cast<std::size_t>(k)] = s;
        }
        return table;
    }

    /// @brief The table of a standard rate, fitted once per process; nullptr for other rates
    [[nodiscard]] static const MatchTable* cachedMatchTable(double fs) noexcept {
        if (fs == 48000.0) {
            static const MatchTable table = buildMatchTable(48000.0);
            return &table;
        }
        if (fs == 88200.0) {
            static const MatchTable table = buildMatchTable(88200.0);
            return &table;
        }
        if (fs == 96000.0) {
            static const MatchTable table = buildMatchTable(96000.0);
            return &table;
        }
        if (fs == 176400.0) {
            static const MatchTable table = buildMatchTable(176400.0);
            return &table;
        }
        if (fs == 192000.0) {
            static const MatchTable table = buildMatchTable(192000.0);
            return &table;
        }
        return nullptr;
    }

    /// @brief The matching section for a cutoff: the blend of the two nearest
    /// fitted nodes in log frequency (a cutoff below 20 Hz takes the 20 Hz node)
    void updateMatchSection(float hz) noexcept {
        const double fc = detail::isFinite(hz) ? std::clamp(static_cast<double>(hz), kMatchMinHz, kMatchMaxHz)
                                               : kMatchMinHz;
        const double x = std::log(fc / kMatchMinHz) / std::log(kMatchMaxHz / kMatchMinHz) *
                         static_cast<double>(kMatchNodes - 1);
        const int k = std::clamp(static_cast<int>(x), 0, kMatchNodes - 2);
        const double a = std::clamp(x - static_cast<double>(k), 0.0, 1.0);
        const MatchSection& lo = matchTable_[static_cast<std::size_t>(k)];
        const MatchSection& hi = matchTable_[static_cast<std::size_t>(k) + 1];
        BiquadCoefficients c;
        c.b0 = static_cast<float>(lo.b0 + a * (hi.b0 - lo.b0));
        c.b1 = static_cast<float>(lo.b1 + a * (hi.b1 - lo.b1));
        c.b2 = static_cast<float>(lo.b2 + a * (hi.b2 - lo.b2));
        c.a1 = static_cast<float>(lo.a1 + a * (hi.a1 - lo.a1));
        c.a2 = static_cast<float>(lo.a2 + a * (hi.a2 - lo.a2));
        matchL_.setCoefficients(c);
        matchR_.setCoefficients(c);
    }

    /// @brief The loop filter: one-pole lowpass or highpass, or both in series
    /// for bandpass with +6 dB, so the centre comes round at unity each pass
    void applyLoopFilter(float* left, float* right, std::size_t numSamples) noexcept {
        const bool lowpass = filterType_ != FilterType::Highpass;
        const bool highpass = filterType_ == FilterType::Highpass || filterType_ == FilterType::Bandpass;
        if (lowpass) {
            lowpassL_.processBlock(left, numSamples);
            lowpassR_.processBlock(right, numSamples);
            if (matchLowpass_) {
                matchL_.processBlock(left, numSamples);
                matchR_.processBlock(right, numSamples);
            }
        }
        if (highpass) {
            highpassL_.processBlock(left, numSamples);
            highpassR_.processBlock(right, numSamples);
        }
        if (filterType_ == FilterType::Bandpass) {
            for (std::size_t i = 0; i < numSamples; ++i) {
                left[i] *= 2.0f;
                right[i] *= 2.0f;
            }
        }
    }

    /// @brief One pass round the loop for at most one delay's worth of samples
    void processChunk(float* left, float* right, std::size_t numSamples) noexcept {
        for (std::size_t i = 0; i < numSamples; ++i) {
            // Get smoothed parameters
            const float feedback = feedbackSmoother_.process();
            const float freezeMix = freezeMixSmoother_.process();
            const float delayTimeSamples = delayTimeSmoother_.process();

            // Effective feedback amount (interpolate to 100% in freeze mode)
            loopGain_[i] = feedback + freezeMix * (1.0f - feedback);

            // Convert delay time to ms for CrossfadingDelayLine
            const float delayMs = loopReadSamples(delayTimeSamples) / static_cast<float>(sampleRate_) * 1000.0f;

            // Set delay time on crossfading delay lines (handles large changes smoothly)
            delayL_.setDelayMs(delayMs);
            delayR_.setDelayMs(delayMs);

            // Read delayed sample FIRST (read-before-write pattern)
            // CrossfadingDelayLine handles the crossfading internally
            feedbackL_[i] = delayL_.read();
            feedbackR_[i] = delayR_.read();

            // Write the input (muted in freeze mode); the feedback is added below,
            // once the processor, filter and limiter have run on this chunk
            delayL_.write(left[i] * (1.0f - freezeMix));
            delayR_.write(right[i] * (1.0f - freezeMix));
        }

        // Apply injected processor to feedback signal (if present)
        if (processor_) {
            // Copy feedback to bypass buffer BEFORE processing
            // This preserves the unprocessed signal for route-based crossfading
            std::copy(feedbackL_.begin(), feedbackL_.begin() + numSamples, bypassL_.begin());
            std::copy(feedbackR_.begin(), feedbackR_.begin() + numSamples, bypassR_.begin());
            if (processorLatencyComp_ > 0) {
                // The bypass comes round after the delay time, as the processed path
                for (std::size_t i = 0; i < numSamples; ++i) {
                    bypassCompL_.write(bypassL_[i]);
                    bypassCompR_.write(bypassR_[i]);
                    bypassL_[i] = bypassCompL_.read(processorLatencyComp_);
                    bypassR_[i] = bypassCompR_.read(processorLatencyComp_);
                }
            }

            std::copy(feedbackL_.begin(), feedbackL_.begin() + numSamples, processedL_.begin());
            std::copy(feedbackR_.begin(), feedbackR_.begin() + numSamples, processedR_.begin());

            processor_->process(processedL_.data(), processedR_.data(), numSamples);

            // Handle crossfade if hot-swapping processors
            if (oldProcessor_ && crossfadePosition_ < crossfadeSamples_) {
                std::copy(feedbackL_.begin(), feedbackL_.begin() + numSamples, oldProcessedL_.begin());
                std::copy(feedbackR_.begin(), feedbackR_.begin() + numSamples, oldProcessedR_.begin());

                oldProcessor_->process(oldProcessedL_.data(), oldProcessedR_.data(), numSamples);

                for (std::size_t i = 0; i < numSamples; ++i) {
                    const float fadePos = (crossfadePosition_ + static_cast<float>(i)) / crossfadeSamples_;
                    const float newGain = std::min(1.0f, fadePos);
                    const float oldGain = 1.0f - newGain;
                    processedL_[i] = processedL_[i] * newGain + oldProcessedL_[i] * oldGain;
                    processedR_[i] = processedR_[i] * newGain + oldProcessedR_[i] * oldGain;
                }

                crossfadePosition_ += static_cast<float>(numSamples);
                if (crossfadePosition_ >= crossfadeSamples_) {
                    oldProcessor_ = nullptr;
                }
            }

            // Route-based crossfade between bypass and processed paths
            // At extremes (0% or 100%), use direct path to avoid feedback loop changes.
            // In between, use equal-power crossfade for smooth transition.
            // Note: There IS comb filtering potential at intermediate values due to
            // processor latency mismatch, but latency-compensating the bypass path
            // in a feedback loop changes the loop timing and creates worse artifacts.
            for (std::size_t i = 0; i < numSamples; ++i) {
                const float routeMix = routeMixSmoother_.process();

                // At extremes, use direct path to preserve correct feedback loop timing
                if (routeMix <= 0.001f) {
                    // Full bypass - feedbackL_ stays unchanged (already has unprocessed signal)
                    // No operation needed - feedbackL_ already contains bypassL_,
                    // unless the bypass carries the latency compensation
                    if (processorLatencyComp_ > 0) {
                        feedbackL_[i] = bypassL_[i];
                        feedbackR_[i] = bypassR_[i];
                    }
                } else if (routeMix >= 0.999f) {
                    // Full processed
                    feedbackL_[i] = processedL_[i];
                    feedbackR_[i] = processedR_[i];
                } else {
                    // Intermediate - equal-power crossfade
                    float bypassGain;
                    float processGain;
                    equalPowerGains(routeMix, bypassGain, processGain);
                    feedbackL_[i] = bypassL_[i] * bypassGain + processedL_[i] * processGain;
                    feedbackR_[i] = bypassR_[i] * bypassGain + processedR_[i] * processGain;
                }
            }
        }

        // Apply filter to feedback if enabled
        if (filterEnabled_) {
            applyLoopFilter(feedbackL_.data(), feedbackR_.data(), numSamples);
        }

        // Apply limiting if feedback > 100%
        if (feedbackAmount_ > 1.0f) {
            limiterL_.process(feedbackL_.data(), numSamples);
            limiterR_.process(feedbackR_.data(), numSamples);

            // Apply soft clipping as safety net (catches transients during attack time)
            for (std::size_t i = 0; i < numSamples; ++i) {
                feedbackL_[i] = std::tanh(feedbackL_[i]);
                feedbackR_[i] = std::tanh(feedbackR_[i]);
            }
        }

        // The processed signal is both the output and what goes round again
        for (std::size_t i = 0; i < numSamples; ++i) {
            left[i] = feedbackL_[i];
            right[i] = feedbackR_[i];
            const std::size_t back = numSamples - 1 - i;
            delayL_.addToRecent(back, feedbackL_[i] * loopGain_[i]);
            delayR_.addToRecent(back, feedbackR_[i] * loopGain_[i]);
        }
    }

    // Helper methods
    float msToSamples(float ms) const noexcept {
        return static_cast<float>(ms * sampleRate_ / 1000.0);
    }
};

} // namespace Krate::DSP
