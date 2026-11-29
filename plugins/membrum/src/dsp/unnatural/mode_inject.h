#pragma once

// ==============================================================================
// ModeInject -- Phase 2.E.3 (data-model.md §7, unnatural_zone_contract.md)
// ==============================================================================
// Wraps Krate::DSP::HarmonicOscillatorBank with per-voice phase randomization
// via Krate::DSP::XorShift32. Phase 2 uses a fixed harmonic preset: integer
// ratios 1, 2, 3, 4, 5, 6, 7, 8 at the body's fundamental. On every trigger()
// the starting phases are re-randomized (spec 135 mandate).
//
// FR-052 zero-leak bypass: when amount_ == 0.0f, process() returns 0.0f
// immediately without calling the oscillator bank. No leftover state contributes
// to the output (contract item 5).
//
// Real-time safety (FR-056): HarmonicOscillatorBank is pre-allocated in
// prepare(). trigger() writes new phase values via loadFrame(); no allocation.
// XorShift32 is per-voice, thread-local to the audio thread (spec 135 + spec
// 137 research.md §6).
// ==============================================================================

#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/xorshift32.h>
#include <krate/dsp/processors/harmonic_oscillator_bank.h>
#include <krate/dsp/processors/harmonic_types.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Membrum {

class ModeInject
{
public:
    /// Number of integer-harmonic partials injected when enabled.
    static constexpr int kNumPartials = 8;

    /// Fix plan T2.16 (MB-045, MB-177): worst-case peak of the injected series
    /// at amount 1. Equals DrumVoice::kBodyHeadroom, the -6 dBFS strike-peak
    /// budget the body is normalised to (drum_voice.h static_asserts the two
    /// stay equal; this header cannot include drum_voice.h, which includes it).
    static constexpr float kTargetPeak = 0.5f;

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        sampleRate_ = sampleRate;
        voiceId_    = voiceId;

        bank_.prepare(sampleRate);
        rng_.seed(voiceId);
        updateEnvCoeff();  // D2: coeff depends on the sample rate

        // Build the static harmonic frame shape. Amplitudes follow the natural
        // harmonic falloff 1/k (-6 dB/oct, the sawtooth/bowed spectrum). The
        // earlier 1/k^2 (-12 dB/oct) was the triangle/plucked spectrum, which is
        // fundamental-dominated and dull (audit §3-B); 1/k gives the injected
        // series a brighter, more distinctive timbre. Phases are overwritten on
        // every trigger(). The bank plays these amplitudes as-is (trigger()
        // skips its RMS normaliser); the level is set by outputScale_ below.
        float amplitudeSum = 0.0f;
        for (int k = 0; k < kNumPartials; ++k)
        {
            const int harmonicIndex = k + 1;
            frame_.partials[k].harmonicIndex       = harmonicIndex;
            frame_.partials[k].relativeFrequency   = static_cast<float>(harmonicIndex);
            frame_.partials[k].inharmonicDeviation = 0.0f;
            frame_.partials[k].amplitude           = 1.0f / static_cast<float>(harmonicIndex);
            frame_.partials[k].phase               = 0.0f;
            frame_.partials[k].bandwidth           = 0.0f;
            frame_.partials[k].stability           = 1.0f;
            frame_.partials[k].age                 = 0;
            frame_.partials[k].frequency           = 0.0f;
            frame_.partials[k].sourceId            = 0;
            amplitudeSum += frame_.partials[k].amplitude;
        }
        // T2.16: the 1/k series sums to 2.718, its worst-case in-phase peak.
        // Scale it so that peak equals the body budget at amount 1; the bank
        // output was previously added unscaled onto the 0.5-normalised body
        // and pinned the voice on its hardClip rail.
        outputScale_ = kTargetPeak / amplitudeSum;
        frame_.numPartials     = kNumPartials;
        frame_.f0              = fundamentalHz_;
        frame_.f0Confidence    = 1.0f;
        frame_.spectralCentroid = 0.0f;
        frame_.brightness      = 0.0f;
        frame_.noisiness       = 0.0f;
        frame_.globalAmplitude = 1.0f;
    }

    void reset() noexcept
    {
        bank_.reset();
        held_ = false;
    }

    void setAmount(float amount) noexcept { amount_ = amount; }

    /// D2 (06-orchestralKit-fix-plan.md): decay envelope T60 in seconds.
    /// Without an envelope any amount > 0 rang as an undamped flat plateau
    /// (~-20 dBFS) outlasting the drum -- the "synth bass note" class of bug.
    /// DrumVoice ties this to the pad's decay at noteOn; the default keeps
    /// the series finite even for callers that never wire it.
    void setDecaySeconds(float t60Seconds) noexcept
    {
        decayT60Sec_ = std::clamp(t60Seconds, 0.05f, 20.0f);
        updateEnvCoeff();
    }

    void setFundamentalHz(float hz) noexcept
    {
        fundamentalHz_ = hz;
        if (hz > 0.0f)
            bank_.setTargetPitch(hz);
    }

    [[nodiscard]] float getAmount() const noexcept { return amount_; }

    /// Fix plan T3.4 / T4.40: the phase generator's state. DrumVoice's strike
    /// probe sets a fixed state per probe draw, triggers and plays this
    /// inject, then restores the generator, so the note's own trigger() draws
    /// the phases it would have drawn without the probe.
    [[nodiscard]] std::uint32_t phaseGeneratorState() const noexcept { return rng_.state; }
    void restorePhaseGeneratorState(std::uint32_t state) noexcept { rng_.state = state; }
    /// Fix plan T3.4: back to the phase generator prepare() seeded, so a
    /// strike-probe voice (DrumVoice::resetForStrikeProbe) measures the same
    /// phases whatever it measured before.
    void restartPhaseGenerator() noexcept { rng_.seed(voiceId_); }

    /// Trigger randomizes the starting phase of each injected partial
    /// independently via XorShift32 and (re)loads the harmonic frame into
    /// the bank. Called from DrumVoice::noteOn().
    void trigger() noexcept
    {
        // Randomize 8 phases in [0, 2*pi).
        for (int k = 0; k < kNumPartials; ++k)
        {
            const float r = rng_.nextFloat();                     // [0, 1)
            frame_.partials[k].phase = r * 2.0f * Krate::DSP::kPi; // [0, 2*pi)
        }

        // Clear bank state so the next loadFrame() re-initialises oscillator
        // phases from the supplied partial.phase values (HarmonicOscillatorBank
        // only sets sin/cos state from partial.phase when !frameLoaded_).
        bank_.reset();

        const float f0 = (fundamentalHz_ > 0.0f) ? fundamentalHz_ : 440.0f;
        frame_.f0      = f0;

        // skipNormalization=true: the bank plays the 1/k amplitudes as given
        // and process() scales the sum to the body budget (outputScale_); the
        // bank's adaptive RMS normaliser would override that level.
        bank_.loadFrame(frame_, f0, /*skipNormalization=*/true);

        // D2: re-arm the decay envelope for this note.
        env_ = 1.0f;
        updateEnvCoeff();
        held_ = false;
    }

    /// Fix plan T6.11 (user ruling 2026-11-25, T6.10 / MB-184): hold the
    /// series at its triggered level (a flat plateau) until release(), which
    /// starts the T60 decay. Call after trigger(); trigger() clears it, so a
    /// caller that never holds (DrumVoice's strike probes) decays from the
    /// trigger as before. DrumVoice::noteOn holds; a MIDI note-off releases.
    void hold() noexcept { held_ = true; }

    /// T6.11: end the plateau; the series decays from its current level with
    /// the setDecaySeconds() T60. A no-op when not held.
    void release() noexcept { held_ = false; }

    /// T6.11: true while the plateau holds (between hold() and release()).
    [[nodiscard]] bool isHeld() const noexcept { return held_; }

    /// Fix plan T8.7 (retirement ruling): the series still sounds: a non-zero
    /// amount and the decay envelope less than kSilentEnvelope (60 dB) under
    /// the triggered level, so at most its T60 after release() (or after
    /// trigger() when never held).
    static constexpr float kSilentEnvelope = 1.0e-3f;
    [[nodiscard]] bool isSounding() const noexcept
    {
        return amount_ != 0.0f && env_ > kSilentEnvelope;
    }

    /// Process one sample. FR-052 zero-leak: returns 0 when amount_ is 0,
    /// without calling the oscillator bank. D2: the one-pole decay envelope
    /// makes the injected series die with the drum instead of ringing as an
    /// undamped plateau; T6.11: it holds while the note is held.
    [[nodiscard]] float process() noexcept
    {
        if (amount_ == 0.0f)
            return 0.0f;

        const float s = amount_ * outputScale_ * env_ * bank_.process();
        if (!held_)
            env_ *= envCoeff_;
        return s;
    }

private:
    void updateEnvCoeff() noexcept
    {
        // T60: 60 dB (factor 10^-3) over decayT60Sec_ seconds.
        const double n = std::max(1.0, sampleRate_ * static_cast<double>(decayT60Sec_));
        envCoeff_ = static_cast<float>(std::pow(10.0, -3.0 / n));
    }

    Krate::DSP::HarmonicOscillatorBank bank_;
    Krate::DSP::XorShift32             rng_;
    Krate::DSP::HarmonicFrame          frame_{};

    float  amount_        = 0.0f;
    float  outputScale_   = 1.0f;   // T2.16: kTargetPeak / sum of amplitudes, set in prepare()
    float  fundamentalHz_ = 440.0f;
    float  decayT60Sec_   = 1.5f;   // D2 default: finite even if never wired
    float  env_           = 1.0f;
    float  envCoeff_      = 1.0f;
    bool   held_          = false;  // T6.11: plateau until release()
    double sampleRate_    = 44100.0;
    std::uint32_t voiceId_ = 0;
};

} // namespace Membrum
