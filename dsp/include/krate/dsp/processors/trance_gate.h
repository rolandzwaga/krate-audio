// ==============================================================================
// Layer 2: Processor - Trance Gate (Rhythmic Energy Shaper)
// ==============================================================================
// Pattern-driven VCA that applies a repeating step pattern as multiplicative
// gain to an audio signal. Provides click-free transitions via asymmetric
// one-pole smoothing, Euclidean pattern generation, depth-controlled mixing,
// tempo-synced and free-running modes, and per-voice/global clock modes.
//
// Designed for placement post-distortion, pre-VCA in the Ruinae voice chain.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocation, no locks, no IO)
// - Principle III: Modern C++ (C++20, constexpr, std::array, RAII)
// - Principle IX: Layer 2 (depends on Layer 0: EuclideanPattern, NoteValue;
//                          Layer 1: OnePoleSmoother)
// - Principle X: DSP Constraints (per-sample smoothing, no oversampling needed)
//
// Reference: specs/039-trance-gate/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/euclidean_pattern.h>
#include <krate/dsp/core/musical_step_clock.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/core/transport_sync.h>
#include <krate/dsp/primitives/smoother.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>


namespace Krate::DSP {

// =============================================================================
// GateStep (FR-001)
// =============================================================================

/// @brief A single step in the trance gate pattern.
///
/// Holds a float gain level in [0.0, 1.0], enabling nuanced patterns with
/// ghost notes, accents, and silence -- not just boolean on/off.
struct GateStep {
    float level{1.0f};  ///< Gain level: 0.0 = silence, 1.0 = full volume
};

// =============================================================================
// TranceGateParams (FR-001 through FR-012)
// =============================================================================

/// @brief Configuration parameters for the TranceGate processor.
///
/// Uses NoteValue/NoteModifier enums (Layer 0) for tempo sync, consistent
/// with SequencerCore and delay effects.
struct TranceGateParams {
    int numSteps{16};                                ///< Active steps: [2, 32]
    float rateHz{4.0f};                              ///< Free-run step rate in Hz [0.1, 100.0]
    float depth{1.0f};                               ///< Gate depth [0.0, 1.0]: 0 = bypass, 1 = full
    float attackMs{2.0f};                            ///< Attack ramp time [1.0, 20.0] ms
    float releaseMs{10.0f};                          ///< Release ramp time [1.0, 50.0] ms
    float phaseOffset{0.0f};                         ///< Pattern rotation [0.0, 1.0]
    bool tempoSync{true};                            ///< true = tempo sync, false = free-run
    NoteValue noteValue{NoteValue::Sixteenth};       ///< Step note value (tempo sync)
    NoteModifier noteModifier{NoteModifier::None};   ///< Step note modifier (tempo sync)
    bool perVoice{true};                             ///< true = reset on noteOn, false = free-run clock
    float retriggerDepth{0.0f};                      ///< Step boundary dip [0.0, 1.0]: 0 = no dip, 1 = full snap to 0
};

// =============================================================================
// TranceGate Class (Layer 2 Processor)
// =============================================================================

/// @brief Rhythmic energy shaper -- pattern-driven VCA for amplitude gating.
///
/// Applies a repeating step pattern as a multiplicative gain to the input
/// signal, with per-sample exponential smoothing for click-free transitions.
/// Designed for placement post-distortion, pre-VCA in the Ruinae voice chain.
///
/// @par Key Features
/// - Float-level step patterns (0.0-1.0) for ghost notes and accents (FR-001)
/// - Asymmetric attack/release one-pole smoothing (FR-003)
/// - Depth control for subtle rhythmic motion (FR-004)
/// - Tempo-synced and free-running modes (FR-005, FR-006)
/// - Euclidean pattern generation via EuclideanPattern (L0) (FR-007)
/// - Modulation output: current gate envelope value (FR-008)
/// - Per-voice and global clock modes (FR-010)
///
/// @par Real-Time Safety
/// All processing methods are noexcept and allocation-free (Constitution II).
class TranceGate {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr int kMaxSteps = 32;        ///< Maximum pattern length
    static constexpr int kMinSteps = 2;         ///< Minimum pattern length
    static constexpr float kMinAttackMs = 1.0f;
    static constexpr float kMaxAttackMs = 20.0f;
    static constexpr float kMinReleaseMs = 1.0f;
    static constexpr float kMaxReleaseMs = 50.0f;
    static constexpr float kMinRateHz = 0.1f;
    static constexpr float kMaxRateHz = 100.0f;
    static constexpr double kMinTempoBPM = 20.0;
    static constexpr double kMaxTempoBPM = 300.0;
    static constexpr double kDefaultSampleRate = 44100.0;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    /// @brief Default constructor. All steps default to 1.0 (passthrough).
    TranceGate() noexcept {
        pattern_.fill(1.0f);
        attackSmoother_.snapTo(1.0f);
        releaseSmoother_.snapTo(1.0f);

        stepClock_.prepare(sampleRate_);
        updateStepDuration();
        attackSmoother_.configure(params_.attackMs, static_cast<float>(sampleRate_));
        releaseSmoother_.configure(params_.releaseMs, static_cast<float>(sampleRate_));
    }

    /// @brief Prepare for processing at given sample rate.
    /// @param sampleRate Sample rate in Hz
    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        prepared_ = true;
        attackSmoother_.configure(params_.attackMs, static_cast<float>(sampleRate_));
        releaseSmoother_.configure(params_.releaseMs, static_cast<float>(sampleRate_));
        stepClock_.prepare(sampleRate_);
        updateStepDuration();
    }

    /// @brief Reset gate state based on mode.
    void reset() noexcept {
        if (params_.perVoice) {
            stepClock_.reset();
            currentStep_ = 0;
            const int effectiveStep = rotationOffset_ % numSteps_;
            const float level = pattern_[static_cast<size_t>(effectiveStep)];
            attackSmoother_.snapTo(level);
            releaseSmoother_.snapTo(level);
            currentGainValue_ = 1.0f + (level - 1.0f) * params_.depth;
        }
        // Global mode: no-op
    }

    // =========================================================================
    // Configuration
    // =========================================================================

    /// @brief Set all gate parameters at once.
    void setParams(const TranceGateParams& requested) noexcept {
        // A non-finite field keeps its current value: std::clamp passes NaN, which
        // would reach the smoother coefficients, the gain and a size_t cast.
        TranceGateParams params = requested;
        const auto keepFinite = [](float& v, float current) noexcept {
            if (!detail::isFinite(v)) v = current;
        };
        keepFinite(params.rateHz, params_.rateHz);
        keepFinite(params.depth, params_.depth);
        keepFinite(params.attackMs, params_.attackMs);
        keepFinite(params.releaseMs, params_.releaseMs);
        keepFinite(params.phaseOffset, params_.phaseOffset);
        keepFinite(params.retriggerDepth, params_.retriggerDepth);

        const float clampedAttack = std::clamp(params.attackMs, kMinAttackMs, kMaxAttackMs);
        const float clampedRelease = std::clamp(params.releaseMs, kMinReleaseMs, kMaxReleaseMs);

        params_ = params;
        params_.numSteps = std::clamp(params.numSteps, kMinSteps, kMaxSteps);
        params_.depth = std::clamp(params.depth, 0.0f, 1.0f);
        params_.attackMs = clampedAttack;
        params_.releaseMs = clampedRelease;
        params_.rateHz = std::clamp(params.rateHz, kMinRateHz, kMaxRateHz);
        params_.phaseOffset = std::clamp(params.phaseOffset, 0.0f, 1.0f);
        params_.retriggerDepth = std::clamp(params.retriggerDepth, 0.0f, 1.0f);

        numSteps_ = params_.numSteps;
        rotationOffset_ = static_cast<int>(params_.phaseOffset * static_cast<float>(numSteps_));

        attackSmoother_.configure(params_.attackMs, static_cast<float>(sampleRate_));
        releaseSmoother_.configure(params_.releaseMs, static_cast<float>(sampleRate_));
        updateStepDuration();
    }

    /// @brief Set gate depth [0.0, 1.0] without reconfiguring other params.
    void setDepth(float depth) noexcept {
        if (!detail::isFinite(depth)) return;
        params_.depth = std::clamp(depth, 0.0f, 1.0f);
    }

    /// @brief Set free-run rate in Hz (only effective when tempoSync is off).
    void setRate(float hz) noexcept {
        if (!detail::isFinite(hz)) return;
        params_.rateHz = std::clamp(hz, 0.1f, 100.0f);
        updateStepDuration();
    }

    /// @brief Set tempo in BPM. Called once per processing block.
    void setTempo(double bpm) noexcept {
        tempoBPM_ = std::clamp(bpm, kMinTempoBPM, kMaxTempoBPM);
        updateStepDuration();
    }

    // =========================================================================
    // Pattern Control
    // =========================================================================

    /// @brief Set a single step's level.
    void setStep(int index, float level) noexcept {
        if (index < 0 || index >= kMaxSteps || !detail::isFinite(level)) {
            return;
        }
        pattern_[static_cast<size_t>(index)] = std::clamp(level, 0.0f, 1.0f);
    }

    /// @brief Set the entire pattern from an array.
    void setPattern(const std::array<float, kMaxSteps>& pattern,
                    int numSteps) noexcept {
        numSteps_ = std::clamp(numSteps, kMinSteps, kMaxSteps);
        params_.numSteps = numSteps_;
        for (int i = 0; i < kMaxSteps; ++i) {
            pattern_[static_cast<size_t>(i)] = std::clamp(pattern[static_cast<size_t>(i)], 0.0f, 1.0f);
        }
        updateStepDuration();
    }

    /// @brief Generate a Euclidean pattern.
    void setEuclidean(int hits, int steps, int rotation = 0) noexcept {
        steps = std::clamp(steps, kMinSteps, kMaxSteps);
        numSteps_ = steps;
        params_.numSteps = steps;

        const uint32_t bitmask = EuclideanPattern::generate(hits, steps, rotation);
        for (int i = 0; i < steps; ++i) {
            pattern_[static_cast<size_t>(i)] = EuclideanPattern::isHit(bitmask, i, steps) ? 1.0f : 0.0f;
        }
        // Clear remaining steps
        for (int i = steps; i < kMaxSteps; ++i) {
            pattern_[static_cast<size_t>(i)] = 0.0f;
        }
        updateStepDuration();
    }

    // =========================================================================
    // Processing (FR-012, FR-013)
    // =========================================================================

    /// @brief Process a single sample.
    [[nodiscard]] float process(float input) noexcept {
        if (!prepared_) {
            return input;  // FR-014: passthrough when not prepared
        }

        // Early-out when depth == 0.0 (bypass)
        if (params_.depth == 0.0f) {
            // Still advance timing to keep step position correct
            advanceTimingOnly();
            currentGainValue_ = 1.0f;
            return input;
        }

        // Read effective step with phase offset
        const int effectiveStep = (currentStep_ + rotationOffset_) % numSteps_;
        const float targetLevel = pattern_[static_cast<size_t>(effectiveStep)];

        // Set target on both smoothers
        attackSmoother_.setTarget(targetLevel);
        releaseSmoother_.setTarget(targetLevel);

        // Select smoother based on direction
        float smoothedGain;
        if (targetLevel > attackSmoother_.getCurrentValue()) {
            // Rising: use attack smoother
            smoothedGain = attackSmoother_.process();
            releaseSmoother_.snapTo(smoothedGain);
        } else {
            // Falling or steady: use release smoother
            smoothedGain = releaseSmoother_.process();
            attackSmoother_.snapTo(smoothedGain);
        }

        // Apply depth: finalGain = lerp(1.0, smoothedGain, depth)
        const float finalGain = 1.0f + (smoothedGain - 1.0f) * params_.depth;
        currentGainValue_ = finalGain;

        // One sample on; arriving on a step edge starts the next step at the next sample
        if (advanceTimingOnly() && params_.retriggerDepth > 0.0f) {
            // Retrigger: dip smoothers at step boundary for audible step separation
            const float currentVal = attackSmoother_.getCurrentValue();
            const float dippedVal = currentVal * (1.0f - params_.retriggerDepth);
            attackSmoother_.snapTo(dippedVal);
            releaseSmoother_.snapTo(dippedVal);
        }

        return input * finalGain;
    }

    /// @brief Process a mono block in-place.
    void processBlock(float* buffer, size_t numSamples) noexcept {
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] = process(buffer[i]);
        }
    }

    /// @brief Process a stereo block in-place.
    void processBlock(float* left, float* right, size_t numSamples) noexcept {
        for (size_t i = 0; i < numSamples; ++i) {
            const float gain = processGain();
            left[i] *= gain;
            right[i] *= gain;
        }
    }

    // =========================================================================
    // Queries (FR-008, FR-009)
    // =========================================================================

    /// @brief Get current smoothed, depth-adjusted gate value.
    [[nodiscard]] float getGateValue() const noexcept {
        return currentGainValue_;
    }

    /// @brief Get current step index.
    [[nodiscard]] int getCurrentStep() const noexcept {
        return currentStep_;
    }

    /// @brief Sync this gate's timing to another gate's position.
    /// Used to keep newly allocated voices in phase with existing voices.
    void syncTo(const TranceGate& other) noexcept {
        currentStep_ = other.currentStep_;
        stepClock_ = other.stepClock_;
        ranSinceSync_ = other.ranSinceSync_;  // the copied clock is as current as the other gate's
        stepClock_.setStepSamples(stepSamples_);  // this gate's own step length, as before (no-op when equal)
        // Snap smoothers to the current step's level to avoid transition artifacts
        const int effectiveStep = (currentStep_ + rotationOffset_) % numSteps_;
        const float level = pattern_[static_cast<size_t>(effectiveStep)];
        attackSmoother_.snapTo(level);
        releaseSmoother_.snapTo(level);
        currentGainValue_ = 1.0f + (level - 1.0f) * params_.depth;
    }

    /// @brief Sync gate position directly from host musical time (PPQ).
    /// Call at block start when transport is playing and tempo sync is enabled.
    /// Calculates the correct step and sub-step position from the host's
    /// projectTimeMusic, so transport start/stop/reposition/loop all work.
    /// The host's position only corrects the step clock (MusicalStepClock::syncToPpq): a clock within 2 samples of
    /// it does not move, and nothing else changes, so a sync at every call start renders what one sync renders
    /// whatever the host's block size (block-rate audit BR-173). Only a sync that moved the clock (a transport
    /// jump, a loop, a start) sets the pattern step from the PPQ and snaps the smoothers when the step changed.
    void syncToMusicalPosition(double projectTimeMusic) noexcept {
        if (!params_.tempoSync || !prepared_) return;

        const std::uint64_t indexBefore = stepClock_.stepIndex();
        const std::size_t toNextBefore = stepClock_.samplesToNextStep();
        // A gate not processed since its last sync (an idle voice's) stood still while the host moved on by the
        // whole call, however short: re-anchor it to the host, never take its position for a drift. In 2-sample
        // calls an idle clock stayed within the 2-sample drift tolerance and a note-on found it a sample late.
        if (!ranSinceSync_) stepClock_.reset();
        ranSinceSync_ = false;
        const float beatsPerNote = getBeatsForNote(params_.noteValue, params_.noteModifier);
        stepClock_.syncToPpq(projectTimeMusic, static_cast<double>(beatsPerNote), tempoBPM_);
        const bool onEdge = stepClock_.samplesToNextStep() == 0;
        if (stepClock_.stepIndex() == indexBefore && stepClock_.samplesToNextStep() == toNextBefore) return;

        const auto pos = calculateMusicalStepPosition(
            projectTimeMusic, params_.noteValue, params_.noteModifier, numSteps_);
        // On a step edge the clock has already started the step there; a PPQ that lands just before the boundary
        // (an ulp, or under half a sample) maps to the step before it.
        const int step = (onEdge && pos.stepFraction > 0.5) ? (pos.step + 1) % numSteps_ : pos.step;

        // Only snap smoothers if the step actually changed
        if (step != currentStep_) {
            const int effectiveStep = (step + rotationOffset_) % numSteps_;
            const float level = pattern_[static_cast<size_t>(effectiveStep)];
            attackSmoother_.snapTo(level);
            releaseSmoother_.snapTo(level);
            currentGainValue_ = 1.0f + (level - 1.0f) * params_.depth;
        }

        currentStep_ = step;
    }

    /// @brief Get samples per step (debug): llround of the exact step length.
    [[nodiscard]] size_t getSamplesPerStep() const noexcept {
        return static_cast<size_t>(std::llround(stepSamples_));
    }

    /// @brief Get current tempo (debug).
    [[nodiscard]] double getTempoBPM() const noexcept {
        return tempoBPM_;
    }

    /// @brief Get number of active steps (debug).
    [[nodiscard]] int getNumSteps() const noexcept {
        return numSteps_;
    }

    /// @brief Get whether tempo sync is enabled (debug).
    [[nodiscard]] bool isTempoSync() const noexcept {
        return params_.tempoSync;
    }

    /// @brief Get sample counter within current step (debug): samples since the current step's edge.
    [[nodiscard]] size_t getSampleCounter() const noexcept {
        const std::size_t toNext = stepClock_.samplesToNextStep();
        return toNext == 0 ? std::size_t{0} : stepClock_.currentStepSamples() - toNext;
    }

private:
    // =========================================================================
    // Internal Helpers
    // =========================================================================

    /// @brief Compute gain for one sample (used by stereo processBlock).
    [[nodiscard]] float processGain() noexcept {
        if (!prepared_) {
            currentGainValue_ = 1.0f;
            return 1.0f;
        }

        if (params_.depth == 0.0f) {
            advanceTimingOnly();
            currentGainValue_ = 1.0f;
            return 1.0f;
        }

        const int effectiveStep = (currentStep_ + rotationOffset_) % numSteps_;
        const float targetLevel = pattern_[static_cast<size_t>(effectiveStep)];

        attackSmoother_.setTarget(targetLevel);
        releaseSmoother_.setTarget(targetLevel);

        float smoothedGain;
        if (targetLevel > attackSmoother_.getCurrentValue()) {
            smoothedGain = attackSmoother_.process();
            releaseSmoother_.snapTo(smoothedGain);
        } else {
            smoothedGain = releaseSmoother_.process();
            attackSmoother_.snapTo(smoothedGain);
        }

        const float finalGain = 1.0f + (smoothedGain - 1.0f) * params_.depth;
        currentGainValue_ = finalGain;

        // One sample on; arriving on a step edge starts the next step at the next sample
        if (advanceTimingOnly() && params_.retriggerDepth > 0.0f) {
            // Retrigger: dip smoothers at step boundary for audible step separation
            const float currentVal = attackSmoother_.getCurrentValue();
            const float dippedVal = currentVal * (1.0f - params_.retriggerDepth);
            attackSmoother_.snapTo(dippedVal);
            releaseSmoother_.snapTo(dippedVal);
        }

        return finalGain;
    }

    /// @brief Advance timing one sample without computing gain (also the bypass path).
    /// The step clock puts edge k at llround(k x exact step) whatever the calls were (block-rate audit BR-173); the
    /// clock arriving on an edge starts the next pattern step for the sample at the edge.
    /// @return true when the clock arrived on a step edge.
    bool advanceTimingOnly() noexcept {
        stepClock_.advance(1);
        ranSinceSync_ = true;
        if (stepClock_.samplesToNextStep() != 0) return false;
        currentStep_ = (currentStep_ + 1) % numSteps_;
        return true;
    }

    /// @brief The exact step length in samples from the current params/tempo, handed to the step clock as a double:
    /// the clock rounds each edge from it, so a step of 5512.5 samples (120 BPM, 1/16, 44.1 kHz) does not drift
    /// half a sample per step. Same product as MusicalStepClock::syncToPpq's, so a sync at the same tempo finds
    /// the same length. Tempo or a shorter step that moves the clock past edges advances the pattern by as many.
    void updateStepDuration() noexcept {
        double exact = 0.0;
        if (params_.tempoSync) {
            const float beatsPerNote = getBeatsForNote(params_.noteValue, params_.noteModifier);
            exact = static_cast<double>(beatsPerNote) * (60.0 / tempoBPM_) * sampleRate_;
        } else {
            const float clampedRate = std::clamp(params_.rateHz, kMinRateHz, kMaxRateHz);
            exact = sampleRate_ / static_cast<double>(clampedRate);
        }
        if (!detail::isFinite(exact)) return;
        // Ensure at least 1 sample per step
        stepSamples_ = std::max(exact, 1.0);
        const std::uint64_t indexBefore = stepClock_.stepIndex();
        stepClock_.setStepSamples(stepSamples_);
        const std::uint64_t crossed = stepClock_.stepIndex() - indexBefore;
        if (crossed > 0) {
            currentStep_ = static_cast<int>((static_cast<std::uint64_t>(currentStep_) + crossed) %
                                            static_cast<std::uint64_t>(numSteps_));
        }
    }

    // =========================================================================
    // State
    // =========================================================================

    std::array<float, kMaxSteps> pattern_{};     ///< Step levels
    int numSteps_{16};                           ///< Active step count
    int currentStep_{0};                         ///< Current step index
    MusicalStepClock stepClock_;                 ///< Step edges at llround of the exact boundaries
    bool ranSinceSync_{false};                   ///< The clock advanced since the last host sync
    double stepSamples_{5512.5};                 ///< Exact step length in samples
    double sampleRate_{kDefaultSampleRate};       ///< Sample rate in Hz
    double tempoBPM_{120.0};                     ///< Current tempo
    OnePoleSmoother attackSmoother_;              ///< Rising transition smoother
    OnePoleSmoother releaseSmoother_;             ///< Falling transition smoother
    float currentGainValue_{1.0f};               ///< Last computed gain
    TranceGateParams params_{};                  ///< Current configuration
    bool prepared_{false};                       ///< Whether prepare() was called
    int rotationOffset_{0};                      ///< Step read offset from phaseOffset
};

} // namespace Krate::DSP

