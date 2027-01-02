// ==============================================================================
// Layer 2: DSP Processor - Sample & Hold Modulation Source
// ==============================================================================
// Periodically samples a configurable input and holds the value with
// optional slew limiting for smooth transitions.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20)
// - Principle IX: Layer 2 (depends only on Layer 0-1)
//
// Reference: specs/008-modulation-system/spec.md (FR-036 to FR-040)
// ==============================================================================

#pragma once

#include <krate/dsp/core/modulation_source.h>
#include <krate/dsp/core/modulation_types.h>
#include <krate/dsp/core/random.h>
#include <krate/dsp/primitives/lfo.h>
#include <krate/dsp/primitives/smoother.h>

#include <algorithm>
#include <cstddef>
#include <utility>


namespace Krate::DSP {

/// @brief Sample & Hold modulation source.
///
/// Samples a selectable input at a configurable rate and holds the value.
/// Supports 4 input sources: Random, LFO 1, LFO 2, External (audio).
///
/// @par Output Range: [-1, +1] for Random/LFO sources; [0, +1] for External
class SampleHoldSource : public ModulationSource {
public:
    /// Wide enough for every synced note value (4/1 dotted at 20 BPM: 0.014 Hz, 1/64 triplet at 300 BPM:
    /// 120 Hz, RUI-069). The free Rate parameters of Ruinae and Disrumpo limit themselves to 0.1-50 Hz.
    static constexpr float kMinRate = 0.005f;
    static constexpr float kMaxRate = 200.0f;
    static constexpr float kDefaultRate = 4.0f;
    static constexpr float kMinSlew = 0.0f;
    static constexpr float kMaxSlew = 500.0f;
    static constexpr float kDefaultSlew = 0.0f;

    SampleHoldSource() noexcept = default;

    /// @brief Restarts the random sequence (kSeed), so the output does not depend on how
    /// often prepare() or reset() ran before.
    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        outputSmoother_.configure(5.0f, static_cast<float>(sampleRate));
        reset();
    }

    /// @brief Restarts the random sequence (kSeed). The first process() / processBlock() samples the input it finds
    /// then, so the source has a value from its first period (RUI-086).
    void reset() noexcept {
        phase_ = 0.0f;
        rng_.seed(kSeed);
        heldValue_ = 0.0f;
        outputSmoother_.reset();
        firstSamplePending_ = true;
    }

    /// @brief Process a block at control rate (more efficient than per-sample).
    ///
    /// Advances phase by the full block duration and samples the input for
    /// any triggers that occurred.
    ///
    /// @param numSamples Number of samples in the block
    void processBlock(size_t numSamples) noexcept {
        takeFirstSample();
        float phaseInc = rate_ / static_cast<float>(sampleRate_);
        phase_ += static_cast<double>(phaseInc * static_cast<float>(numSamples));

        while (phase_ >= 1.0) {
            phase_ -= 1.0;
            heldValue_ = sampleCurrentInput();
        }

        if (slewMs_ <= 0.01f) {
            outputSmoother_.snapTo(heldValue_);
        } else {
            outputSmoother_.configure(slewMs_, static_cast<float>(sampleRate_));
            outputSmoother_.setTarget(heldValue_);
        }
        // Advance the slew by the whole block: one process() step per call made
        // Slew numSamples times slower, so it followed the host's block size.
        outputSmoother_.advanceSamples(numSamples);
    }

    /// @brief Process one sample.
    void process() noexcept {
        takeFirstSample();
        float phaseInc = rate_ / static_cast<float>(sampleRate_);
        phase_ += static_cast<double>(phaseInc);

        if (phase_ >= 1.0) {
            phase_ -= 1.0;
            heldValue_ = sampleCurrentInput();
        }

        // Apply slew
        if (slewMs_ <= 0.01f) {
            outputSmoother_.snapTo(heldValue_);
        } else {
            outputSmoother_.configure(slewMs_, static_cast<float>(sampleRate_));
            outputSmoother_.setTarget(heldValue_);
        }

        static_cast<void>(outputSmoother_.process());
    }

    // ModulationSource interface
    [[nodiscard]] float getCurrentValue() const noexcept override {
        return outputSmoother_.getCurrentValue();
    }

    [[nodiscard]] std::pair<float, float> getSourceRange() const noexcept override {
        if (inputType_ == SampleHoldInputType::External) {
            return {0.0f, 1.0f};
        }
        return {-1.0f, 1.0f};
    }

    // Parameter setters
    void setInputType(SampleHoldInputType type) noexcept { inputType_ = type; }
    void setRate(float hz) noexcept { rate_ = std::clamp(hz, kMinRate, kMaxRate); }
    void setSlewTime(float ms) noexcept { slewMs_ = std::clamp(ms, kMinSlew, kMaxSlew); }

    /// @brief The place in the current period: it steps where the phase reaches 1.
    [[nodiscard]] double getPhase() const noexcept { return phase_; }

    /// @brief Move the place in the period, e.g. onto the song position (ModulationEngine). The held value stays
    /// until the phase next reaches 1; from 1 on that is in the next process() / processBlock().
    void setPhase(double phase) noexcept { phase_ = phase; }

    /// @brief Set pointers to LFO sources (called by engine during init).
    void setLFOPointers(const LFO* lfo1, const LFO* lfo2) noexcept {
        lfo1Ptr_ = lfo1;
        lfo2Ptr_ = lfo2;
    }

    /// @brief Set current external input level (audio amplitude).
    void setExternalLevel(float level) noexcept {
        externalLevel_ = std::clamp(level, 0.0f, 1.0f);
    }

    // Parameter getters
    [[nodiscard]] SampleHoldInputType getInputType() const noexcept { return inputType_; }
    [[nodiscard]] float getRate() const noexcept { return rate_; }
    [[nodiscard]] float getSlewTime() const noexcept { return slewMs_; }

private:
    /// The value of the first period, without a slew from 0. Not taken in reset(): the input type and the external
    /// level are usually set after it.
    void takeFirstSample() noexcept {
        if (!firstSamplePending_) return;
        firstSamplePending_ = false;
        heldValue_ = (inputType_ == SampleHoldInputType::Random) ? Xorshift32{kFirstValueSeed}.nextFloat()
                                                                 : sampleCurrentInput();
        outputSmoother_.snapTo(heldValue_);
    }

    [[nodiscard]] float sampleCurrentInput() noexcept {
        switch (inputType_) {
            case SampleHoldInputType::Random:
                return rng_.nextFloat();  // [-1, 1]
            case SampleHoldInputType::LFO1:
                if (lfo1Ptr_) {
                    // Read current LFO value (query, don't process)
                    // Use last output which engine has already computed
                    return 0.0f;  // Will be set via external mechanism
                }
                return rng_.nextFloat();
            case SampleHoldInputType::LFO2:
                if (lfo2Ptr_) {
                    return 0.0f;  // Will be set via external mechanism
                }
                return rng_.nextFloat();
            case SampleHoldInputType::External:
                return externalLevel_;  // [0, 1]
        }
        return 0.0f;
    }

    SampleHoldInputType inputType_ = SampleHoldInputType::Random;
    float rate_ = kDefaultRate;
    float slewMs_ = kDefaultSlew;
    // double (block-rate audit T5.73): per sample at 192 kHz a slow rate stepped a float phase by
    // a few ulps near 1, and 1 Hz triggered 0.17 % slow, 0.1 Hz 0.78 % fast
    double phase_ = 0.0;
    float heldValue_ = 0.0f;
    bool firstSamplePending_ = true;
    float externalLevel_ = 0.0f;

    static constexpr uint32_t kSeed = 54321;  ///< restored by prepare() and reset()
    /// The value of the first period comes from a draw of its own, so every step after it is the one it always was.
    static constexpr uint32_t kFirstValueSeed = kSeed ^ 0x9E3779B9u;
    Xorshift32 rng_{kSeed};
    OnePoleSmoother outputSmoother_;
    double sampleRate_ = 44100.0;

    const LFO* lfo1Ptr_ = nullptr;
    const LFO* lfo2Ptr_ = nullptr;
};

} // namespace Krate::DSP

