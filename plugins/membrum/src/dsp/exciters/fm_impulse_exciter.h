#pragma once

// ==============================================================================
// FMImpulseExciter -- Phase 2 (data-model.md §2.5, FR-014)
// ==============================================================================
// Chowning-style bell-like FM impulse:
//   carrier (FMOperator)   at f = referenceHz * 6.25^velocity
//   modulator (FMOperator) at f = carrier * modulatorRatio (1..4, default 1.4)
//   ampEnv       gates carrier amplitude over ≤ 100 ms
//   modIndexEnv  scales modulator amplitude (= modulation index) over ≤ 30 ms
//     → modIndexEnv decays FASTER than ampEnv (FR-014)
//
// referenceHz (T1.18, MB-261): DrumVoice sets it to the struck body's natural
// fundamental at every note-on, so the carrier and its sidebands sit at fixed
// multiples of the body's pitch whatever the Size: an FM Ratio step no longer
// moves a sideband on or off one long-ringing mode of a fixed-Hz spectrum.
// Without a body (the exciter on its own) it stays at 400 Hz, the former
// fixed 400 -> 2500 Hz carrier sweep.
//
// Velocity mapping (FR-014):
//   modulation index = lerp(0.5, 3.0, velocity)
//   amplitude        = velocity
//   carrier          = referenceHz * 6.25^velocity (FR-016 / SC-004 brightness)
//
// NOTE: FMOperator::prepare() is NOT real-time safe (wavetable generation).
//       prepare() runs only from ExciterBank::prepare() inside
//       DrumVoice::prepare() (host setup), never on the audio thread: when
//       ExciterBank selects this type again it calls reset(), which restores
//       the post-prepare state (the operator ratio and feedback set below are
//       never changed afterwards; frequency and level are set before use).
//
// Oversampling (fix plan T4.39, user ruling Q1 (A), 2026-11-27): below
// kOversampleBelowRate (88.2 kHz) the two operators and the envelopes run at
// twice the host rate and a polyphase IIR halfband decimator brings the strike
// back to the host rate. A hard strike's sidebands reach far above 24 kHz;
// sampled at 44.1 / 48 kHz they folded back into the audio band (an ideal FM
// strike read 2.68 dB off a 384 kHz render in its octave bands at 48 kHz,
// 0.48 dB at 96 kHz), so a pad sounded different at 96 kHz. At 88.2 kHz and
// above the exciter runs at the host rate, as before.
// ==============================================================================

#include <krate/dsp/primitives/polyphase_halfband_oversampler.h>
#include <krate/dsp/processors/fm_operator.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Membrum {

struct FMImpulseExciter
{
    /// T4.39: host rates below this run the exciter at twice the rate.
    static constexpr double kOversampleBelowRate = 88200.0;

    void prepare(double sampleRate, std::uint32_t /*voiceId*/) noexcept
    {
        sampleRate_ = sampleRate;
        oversampled_ = sampleRate < kOversampleBelowRate;
        // T4.39: the operators and the envelopes run at the internal rate.
        const double rate = oversampled_ ? 2.0 * sampleRate : sampleRate;
        decimator_.setFactor(2);
        carrier_.prepare(rate);
        modulator_.prepare(rate);

        carrier_.setRatio(1.0f);
        modulator_.setRatio(1.0f);
        carrier_.setFeedback(0.0f);
        modulator_.setFeedback(0.0f);

        // Envelope coefficients: exponential decay y[n] = y[n-1] * coeff, with
        // coeff chosen so the envelope reaches ~1e-3 at the target time.
        //   coeff = exp(ln(1e-3) / (tau * sampleRate))
        //         = exp(-6.9078 / (tau * sampleRate))
        // FR-014: modIndex decays FASTER than amp.
        constexpr float kAmpTauSec      = 0.080f; // 80 ms (≤ 100 ms)
        constexpr float kModIndexTauSec = 0.030f; // 30 ms — faster than amp
        ampCoeff_      = std::exp(-6.9078f / (kAmpTauSec      * static_cast<float>(rate)));
        modIndexCoeff_ = std::exp(-6.9078f / (kModIndexTauSec * static_cast<float>(rate)));

        reset();
    }

    void reset() noexcept
    {
        carrier_.reset();
        modulator_.reset();
        decimator_.reset();
        ampEnv_      = 0.0f;
        modIndexEnv_ = 0.0f;
        active_      = false;
    }

    void trigger(float velocity) noexcept
    {
        velocity = std::clamp(velocity, 0.0f, 1.0f);

        // Reset operator phases for glitch-free retrigger (and, T4.39, the
        // decimator, which a strike starts from rest as it starts the phases).
        carrier_.reset();
        modulator_.reset();
        decimator_.reset();

        // Chowning bell: carrier:modulator = 1:1.4 (FR-014).
        // FR-016 / SC-004: velocity scales the base frequency so the spectral
        // centroid doubles between v=0.23 and v=1.0: referenceHz (soft) to
        // 6.25 x referenceHz (hard), i.e. 400 → 2500 Hz at the 400 Hz default.
        // The carrier:modulator ratio is preserved at every velocity.
        // T1.18 (MB-261): referenceHz is the body's natural fundamental, so the
        // carrier-to-body ratio does not depend on Size.
        constexpr float kCarrierRatio  = 1.0f;
        // FM Ratio parameter: norm [0,1] -> [1.0, 4.0] (default norm 0.13333
        // reproduces the classic 1.4 Chowning-bell ratio).
        const float kModulatorRatio = 1.0f + 3.0f * modulatorRatioNorm_;
        carrierRatio_   = kCarrierRatio;
        modulatorRatio_ = kModulatorRatio;
        const float baseFreq = referenceHz_ * std::pow(6.25f, velocity);

        carrier_.setFrequency(baseFreq * kCarrierRatio);
        modulator_.setFrequency(baseFreq * kModulatorRatio);

        // Modulation index (radians of phase modulation applied to carrier):
        //   velocity 0 → 0.5 rad, velocity 1 → 3.0 rad.
        modulationIndex_ = 0.5f + (3.0f - 0.5f) * velocity;

        // Amplitude from velocity.
        carrierAmplitude_ = velocity;

        // Start envelopes at full and let them decay exponentially.
        ampEnv_      = 1.0f;
        modIndexEnv_ = 1.0f;
        active_      = true;
    }

    /// T4.13 (MB-229): the level a strike at `velocity` delivers, relative to
    /// a full-velocity strike: the carrier amplitude above, velocity.
    /// DrumVoice scales the parallel noise layer by it.
    [[nodiscard]] static float strikeLevel(float velocity) noexcept
    {
        return std::clamp(velocity, 0.0f, 1.0f);
    }

    void release() noexcept
    {
        // Impulse; release is a no-op.
    }

    /// Set the carrier:modulator FM ratio from a normalized [0,1] host value,
    /// mapped linearly to [1.0, 4.0] (plugin_ids.h kExciterFMRatioId). Applied
    /// on the next trigger(). The default reproduces the historical 1.4
    /// Chowning-bell ratio so an un-set parameter does not change the timbre.
    void setModulatorRatio(float normalized) noexcept
    {
        modulatorRatioNorm_ = std::clamp(normalized, 0.0f, 1.0f);
    }

    /// T1.18 (MB-261): the frequency the carrier sweep starts from (the
    /// carrier is hz x 6.25^velocity). DrumVoice passes the body's natural
    /// fundamental before each trigger(); applied on the next trigger().
    /// FMOperator clamps the resulting frequencies below Nyquist.
    void setReferenceFrequencyHz(float hz) noexcept
    {
        referenceHz_ = std::max(hz, 0.0f);
    }

    [[nodiscard]] float process(float /*bodyFeedback*/) noexcept
    {
        if (!active_)
            return 0.0f;
        if (!oversampled_)
            return step();
        // T4.39: two steps at twice the host rate, decimated. Sized for the decimator's
        // kMaxFactor: its factor-4 branch, which never runs here, reads 4 (GCC -Warray-bounds).
        std::array<float, Krate::DSP::PolyphaseHalfbandOversampler::kMaxFactor> twoX{};
        twoX[0] = step();
        twoX[1] = step();
        return decimator_.downsample(twoX.data());
    }

    [[nodiscard]] bool isActive() const noexcept { return active_; }

    /// T4.39: true when the exciter runs at twice the host rate.
    [[nodiscard]] bool isOversampled() const noexcept { return oversampled_; }

    /// One sample at the internal rate (the host rate, or twice it), before
    /// the decimator; process() calls it once or twice per host sample.
    /// Public so the contract test bounds the FM operator at its internal
    /// rate (T4.39 ruling Q-A, 2026-11-27): the halfband decimator is
    /// unscaled, so the host-rate output may reach 1.48 at 44.1 / 48 kHz.
    [[nodiscard]] float step() noexcept
    {
        // Step 1: Modulator at UNIT level; the modulation index (radians of PM)
        //   is applied as an explicit gain on the modulator output. L-3
        //   (AUDIT-signal-path): routing modulationIndex_ (0.5..3.0) through
        //   FMOperator::setLevel clamps it to [0,1], pinning the index at 1.0
        //   for any velocity >= 0.2 -- killing the upper ~67% of the FM
        //   brightness range and all index/velocity sensitivity. Scaling a
        //   unit-level modulator preserves the full 0.5..3.0 rad range.
        modulator_.setLevel(1.0f);
        const float modOut = modulator_.process(0.0f) * (modulationIndex_ * modIndexEnv_);

        // Step 2: Carrier phase-modulated by modulator output.
        carrier_.setLevel(carrierAmplitude_ * ampEnv_);
        const float carrierOut = carrier_.process(modOut);

        // Step 3: Advance envelopes.
        ampEnv_      *= ampCoeff_;
        modIndexEnv_ *= modIndexCoeff_;

        // Flag idle when amp envelope drops below audible threshold (~-60 dB).
        if (ampEnv_ < 0.001f)
        {
            active_ = false;
        }
        return carrierOut;
    }

private:
    Krate::DSP::FMOperator carrier_{};
    Krate::DSP::FMOperator modulator_{};
    // T4.39: the halfband decimator (factor 2) of the oversampled strike.
    Krate::DSP::PolyphaseHalfbandOversampler decimator_{};
    double sampleRate_       = 44100.0;
    bool   oversampled_      = false;
    float  ampEnv_           = 0.0f;
    float  modIndexEnv_      = 0.0f;
    float  ampCoeff_         = 0.0f;
    float  modIndexCoeff_    = 0.0f;
    float  carrierRatio_     = 1.0f;
    float  modulatorRatio_   = 1.4f;
    // Normalized FM ratio; default (1.4-1.0)/3.0 -> 1.4 modulator ratio.
    float  modulatorRatioNorm_ = (1.4f - 1.0f) / 3.0f;
    float  referenceHz_      = 400.0f;  // T1.18: set per note from the body
    float  modulationIndex_  = 0.0f;
    float  carrierAmplitude_ = 0.0f;
    bool   active_           = false;
};

} // namespace Membrum
