// ==============================================================================
// Layer 3: System Component - Granular Engine
// ==============================================================================
// Core granular synthesis engine combining pool, scheduler, and processing.
// Part of Granular Delay feature (spec 034)
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 3 (composes Layer 0-2)
// - Principle X: DSP Constraints (parameter smoothing)
// ==============================================================================
#pragma once

#include <krate/dsp/core/grain_envelope.h>
#include <krate/dsp/core/random.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/grain_pool.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/processors/grain_processor.h>
#include <krate/dsp/processors/grain_scheduler.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Krate::DSP {

/// Core granular processing engine combining pool, scheduler, and buffer.
/// This is the main granular synthesis component that manages all grain
/// lifecycle and processing.
class GranularEngine {
public:
    static constexpr float kDefaultMaxDelaySeconds = 2.0f;
    static constexpr float kDefaultSmoothTimeMs = 20.0f;
    static constexpr float kFreezeCrossfadeMs = 50.0f;

    /// Prepare engine for processing
    /// @param sampleRate Current sample rate
    /// @param maxDelaySeconds Maximum delay buffer length in seconds
    void prepare(double sampleRate, float maxDelaySeconds = kDefaultMaxDelaySeconds) noexcept {
        sampleRate_ = sampleRate;
        maxPositionMs_ = maxDelaySeconds * 1000.0f;

        // Prepare delay buffers
        delayL_.prepare(sampleRate, maxDelaySeconds);
        delayR_.prepare(sampleRate, maxDelaySeconds);

        // Prepare grain components
        pool_.prepare(sampleRate);
        scheduler_.prepare(sampleRate);
        processor_.prepare(sampleRate);

        // Configure parameter smoothers
        grainSizeSmoother_.configure(kDefaultSmoothTimeMs, static_cast<float>(sampleRate));
        pitchSmoother_.configure(kDefaultSmoothTimeMs, static_cast<float>(sampleRate));
        positionSmoother_.configure(kDefaultSmoothTimeMs, static_cast<float>(sampleRate));

        // Configure gain scaling smoother (very fast response to track overlap changes)
        // Use 2ms for fast response while still avoiding clicks
        gainScaleSmoother_.configure(2.0f, static_cast<float>(sampleRate));

        // Configure freeze crossfade
        freezeCrossfade_.configure(kFreezeCrossfadeMs, static_cast<float>(sampleRate));

        reset();
    }

    /// Reset engine state
    void reset() noexcept {
        startIncrementalReset();
        std::size_t unlimited = SIZE_MAX;
        (void)continueIncrementalReset(unlimited);
    }

    /// @brief Clear up to @p budget more delay-line samples (deducted from it).
    /// @return true once the reset started by startIncrementalReset() is complete.
    bool continueIncrementalReset(std::size_t& budget) noexcept {
        return delayL_.continueIncrementalReset(budget) &&
               delayR_.continueIncrementalReset(budget);
    }

    /// @brief Start a reset() whose delay-line clear is left to
    /// continueIncrementalReset() (see DelayLine::startIncrementalReset).
    /// Do not process until that has returned true.
    void startIncrementalReset() noexcept {
        delayL_.startIncrementalReset();
        delayR_.startIncrementalReset();
        pool_.reset();
        scheduler_.reset();  // restarts its jitter stream at its configured seed
        processor_.reset();
        rng_ = Xorshift32(seed_);

        // Snap smoothers to current values
        grainSizeSmoother_.snapTo(grainSizeMs_);
        pitchSmoother_.snapTo(pitchSemitones_);
        positionSmoother_.snapTo(positionMs_);

        // Snap gain scaling to 1.0 (no grains active after reset)
        gainScaleSmoother_.snapTo(1.0f);

        freezeCrossfade_.snapTo(frozen_ ? 1.0f : 0.0f);
        currentSample_ = 0;
    }

    // === Parameter Setters ===

    /// Set grain size in milliseconds (10-500ms)
    void setGrainSize(float ms) noexcept {
        grainSizeMs_ = std::clamp(ms, 10.0f, 500.0f);
        grainSizeSmoother_.setTarget(grainSizeMs_);
    }

    /// Set grain density (grains per second, 1-100 Hz)
    void setDensity(float grainsPerSecond) noexcept {
        density_ = std::clamp(grainsPerSecond, 1.0f, 100.0f);
        scheduler_.setDensity(density_);
    }

    /// Set base pitch shift in semitones (-24 to +24)
    void setPitch(float semitones) noexcept {
        pitchSemitones_ = std::clamp(semitones, -24.0f, 24.0f);
        pitchSmoother_.setTarget(pitchSemitones_);
    }

    /// Set pitch spray/randomization (0-1)
    void setPitchSpray(float amount) noexcept {
        pitchSpray_ = std::clamp(amount, 0.0f, 1.0f);
    }

    /// Set base delay position in milliseconds (0 to the maxDelaySeconds given to prepare())
    void setPosition(float ms) noexcept {
        positionMs_ = std::clamp(ms, 0.0f, maxPositionMs_);
        positionSmoother_.setTarget(positionMs_);
    }

    /// Set position spray/randomization (0-1)
    void setPositionSpray(float amount) noexcept {
        positionSpray_ = std::clamp(amount, 0.0f, 1.0f);
    }

    /// Set reverse playback probability (0-1)
    void setReverseProbability(float probability) noexcept {
        reverseProbability_ = std::clamp(probability, 0.0f, 1.0f);
    }

    /// Set pan spray/randomization (0-1)
    void setPanSpray(float amount) noexcept {
        panSpray_ = std::clamp(amount, 0.0f, 1.0f);
    }

    /// Set timing jitter (0-1)
    /// Controls randomness of grain timing: 0 = regular, 1 = maximum randomness (±50%)
    void setJitter(float amount) noexcept {
        scheduler_.setJitter(amount);
    }

    /// Set envelope type for new grains
    void setEnvelopeType(GrainEnvelopeType type) noexcept {
        envelopeType_ = type;
        processor_.setEnvelopeType(type);
    }

    /// Set pitch quantization mode (Phase 2.2)
    void setPitchQuantMode(PitchQuantMode mode) noexcept {
        pitchQuantMode_ = mode;
    }

    /// Get current pitch quantization mode
    [[nodiscard]] PitchQuantMode getPitchQuantMode() const noexcept {
        return pitchQuantMode_;
    }

    /// Set texture/chaos amount (Phase 2.3)
    /// Controls grain amplitude variation: 0 = uniform, 1 = maximum variation
    void setTexture(float amount) noexcept {
        texture_ = std::clamp(amount, 0.0f, 1.0f);
    }

    /// Get current texture amount
    [[nodiscard]] float getTexture() const noexcept {
        return texture_;
    }

    /// Enable/disable freeze mode
    void setFreeze(bool frozen) noexcept {
        if (frozen != frozen_) {
            frozen_ = frozen;
            freezeCrossfade_.setTarget(frozen ? 1.0f : 0.0f);
        }
    }

    /// Check if frozen
    [[nodiscard]] bool isFrozen() const noexcept { return frozen_; }

    // === Processing ===

    /// Process stereo audio (most common case)
    /// @param inputL Left input sample
    /// @param inputR Right input sample
    /// @param outputL Reference to left output sample
    /// @param outputR Reference to right output sample
    void process(float inputL, float inputR,
                 float& outputL, float& outputR) noexcept {
        // Get smoothed parameters
        const float smoothedGrainSize = grainSizeSmoother_.process();
        const float smoothedPitch = pitchSmoother_.process();
        const float smoothedPosition = positionSmoother_.process();
        const float freezeAmount = freezeCrossfade_.process();

        // Write to delay buffers (unless fully frozen)
        const bool writes = (freezeAmount < 1.0f) || !frozen_;
        if (freezeAmount < 1.0f) {
            // Crossfade: blend new input with existing buffer during transition
            const float writeAmount = 1.0f - freezeAmount;
            delayL_.write(inputL * writeAmount);
            delayR_.write(inputR * writeAmount);
        } else if (!frozen_) {
            // Not frozen, write normally
            delayL_.write(inputL);
            delayR_.write(inputR);
        }

        // Check if we should trigger a new grain
        if (scheduler_.process()) {
            triggerNewGrain(smoothedGrainSize, smoothedPitch, smoothedPosition);
        }

        // Process all active grains
        float sumL = 0.0f;
        float sumR = 0.0f;
        float envelopeSum = 0.0f;

        for (Grain* grain : pool_.activeGrains()) {
            if (grain->active) {
                envelopeSum += processor_.envelopeValue(*grain);
                auto [grainL, grainR] = processor_.processGrain(
                    *grain, delayL_, delayR_, writes ? 1.0f : 0.0f);
                sumL += grainL;
                sumR += grainR;

                // Check if grain completed
                if (Krate::DSP::GrainProcessor::isGrainComplete(*grain)) {
                    pool_.releaseGrain(grain);
                }
            }
        }

        // Overlap-add normalisation: divide by the summed envelopes once they
        // exceed 1. Grains that read the same audio (pitch 0, no spray) then sum
        // back to the delayed signal at unity at any density, instead of growing
        // as sqrt(overlap) the way a 1/sqrt(n) gain lets them. Below an overlap
        // of 1 the grains are left as they are. Smoothed against clicks.
        const float targetGain = 1.0f / std::max(1.0f, envelopeSum);
        gainScaleSmoother_.setTarget(targetGain);
        const float smoothedGain = gainScaleSmoother_.process();

        outputL = sumL * smoothedGain;
        outputR = sumR * smoothedGain;

        ++currentSample_;
    }

    /// Get current active grain count
    [[nodiscard]] size_t activeGrainCount() const noexcept {
        return pool_.activeCount();
    }

    /// Seed RNG for reproducible behavior (testing); reset() and
    /// startIncrementalReset() restart both streams at these seeds.
    void seed(uint32_t seedValue) noexcept {
        seed_ = seedValue;
        rng_ = Xorshift32(seedValue);
        scheduler_.seed(seedValue + 1);
    }

    /// Seed of the grain-parameter stream of an engine that seed() was never called on
    static constexpr std::uint32_t kDefaultSeed = 54321;

private:
    void triggerNewGrain(float grainSizeMs, float pitchSemitones,
                         float positionMs) noexcept {
        Grain* grain = pool_.acquireGrain(currentSample_);
        if (grain == nullptr) {
            return;  // No grain available (shouldn't happen with stealing)
        }

        // Apply randomization (spray)
        float effectivePitch = pitchSemitones;
        if (pitchSpray_ > 0.0f) {
            // Random offset: +/- (pitchSpray * 24) semitones
            effectivePitch += pitchSpray_ * 24.0f * rng_.nextFloat();
        }

        // Apply pitch quantization (Phase 2.2)
        effectivePitch = quantizePitch(effectivePitch, pitchQuantMode_);

        float effectivePositionMs = positionMs;
        if (positionSpray_ > 0.0f) {
            // Random offset: 0 to (positionSpray * positionMs)
            effectivePositionMs += positionSpray_ * positionMs * rng_.nextUnipolar();
        }

        float pan = 0.0f;
        if (panSpray_ > 0.0f) {
            // Random pan: -panSpray to +panSpray
            pan = panSpray_ * rng_.nextFloat();
        }

        const bool reverse = (rng_.nextUnipolar() < reverseProbability_);

        // Convert position from ms to samples
        const float positionSamples =
            effectivePositionMs * static_cast<float>(sampleRate_) / 1000.0f;

        GrainParams params{
            .grainSizeMs = grainSizeMs,
            .pitchSemitones = effectivePitch,
            .positionSamples = positionSamples,
            .pan = pan,
            .reverse = reverse,
            .envelopeType = envelopeType_,
            .frozenBuffer = frozen_
        };

        processor_.initializeGrain(*grain, params);

        // Apply texture-based amplitude variation (Phase 2.3)
        // At texture=0: amplitude is always 1.0 (uniform)
        // At texture=1: amplitude ranges from 0.2 to 1.0 (maximum variation)
        if (texture_ > 0.0f) {
            const float minAmplitude = 1.0f - texture_ * 0.8f;  // Range: 1.0 to 0.2
            grain->amplitude = minAmplitude + rng_.nextUnipolar() * (1.0f - minAmplitude);
        }
    }

    // Components
    DelayLine delayL_;
    DelayLine delayR_;
    GrainPool pool_;
    GrainScheduler scheduler_;
    GrainProcessor processor_;
    std::uint32_t seed_ = kDefaultSeed;
    Xorshift32 rng_{kDefaultSeed};

    // Parameter smoothers
    OnePoleSmoother grainSizeSmoother_;
    OnePoleSmoother pitchSmoother_;
    OnePoleSmoother positionSmoother_;

    // Output gain scaling smoother (overlap-add normalisation by the envelope sum)
    OnePoleSmoother gainScaleSmoother_;

    // Freeze crossfade
    LinearRamp freezeCrossfade_;
    bool frozen_ = false;

    // Current parameter values (raw, pre-smoothing)
    float grainSizeMs_ = 100.0f;
    float density_ = 10.0f;
    float pitchSemitones_ = 0.0f;
    float pitchSpray_ = 0.0f;
    float positionMs_ = 500.0f;
    float maxPositionMs_ = kDefaultMaxDelaySeconds * 1000.0f;
    float positionSpray_ = 0.0f;
    float reverseProbability_ = 0.0f;
    float panSpray_ = 0.0f;
    GrainEnvelopeType envelopeType_ = GrainEnvelopeType::Hann;
    PitchQuantMode pitchQuantMode_ = PitchQuantMode::Off;  // Phase 2.2
    float texture_ = 0.0f;  // Phase 2.3: grain amplitude variation

    size_t currentSample_ = 0;
    double sampleRate_ = 44100.0;
};

}  // namespace Krate::DSP
