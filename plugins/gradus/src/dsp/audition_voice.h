#pragma once

// ==============================================================================
// AuditionVoice — Minimal single voice for pattern auditioning
// ==============================================================================
// Simple: PolyBlepOscillator + linear ADSR + gain.
// Not a production synth — just so users can hear arp patterns.
//
// One voice of a polyphonic pool. Note-to-voice routing lives in
// Krate::DSP::VoiceAllocator (Layer 3); this class owns no note identity, only
// a frequency handed to it at noteOn. processBlock ACCUMULATES into the output
// buffers, so a pool sums simply by rendering each voice in turn.
// ==============================================================================

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/polyblep_oscillator.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Gradus {

class AuditionVoice {
public:
    /// The release time after a note-off (the processor's getTailSamples reads it, BR-136).
    static constexpr float kReleaseMs = 30.0f;
    /// The attack time; the polyphony gain falls in the same time (processor.h).
    static constexpr float kAttackMs = 2.0f;

    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        // Above 44.1 kHz the saw / square edges roll off in Hz as at 44.1 kHz (B3, BR-200).
        osc_.setReferenceRate(Krate::DSP::kVoicingReferenceRateHz);
        osc_.prepare(sampleRate);
        osc_.setWaveform(Krate::DSP::OscWaveform::Sine);
    }

    void setWaveform(int type) noexcept {
        switch (type) {
            case 0: osc_.setWaveform(Krate::DSP::OscWaveform::Sine); break;
            case 1: osc_.setWaveform(Krate::DSP::OscWaveform::Sawtooth); break;
            case 2: osc_.setWaveform(Krate::DSP::OscWaveform::Square); break;
            default: osc_.setWaveform(Krate::DSP::OscWaveform::Sine); break;
        }
    }

    void setDecay(float ms) noexcept {
        decayMs_ = std::max(1.0f, ms);
    }

    void setVolume(float vol) noexcept {
        volume_ = std::clamp(vol, 0.0f, 1.0f);
    }

    /// @param frequencyHz Pre-computed pitch. VoiceAllocator already derives it
    ///        from the MIDI note, so the voice does not repeat a std::pow on the
    ///        audio thread the way the old monophonic path did.
    /// A voice that still sounds attacks from its present level and glides to the new velocity over the attack time: a
    /// jump of either is a click (GRA-042). A fresh voice starts at level 0, with its velocity and its wave at phase 0:
    /// a wave that ran on from the last note would be at another place at every sample rate.
    /// @param semitonesAway Where the pitch starts, from the note's own (a Slide step, GRA-075); it moves to its own
    ///        evenly in semitones in `slideMs`. 0 of either: the note starts at its own pitch.
    void noteOn(float frequencyHz, uint8_t velocity, int semitonesAway = 0, float slideMs = 0.0f) noexcept {
        frequencyHz_ = frequencyHz;
        osc_.setFrequency(frequencyHz);
        const double slideSamples = static_cast<double>(slideMs) * 0.001 * sampleRate_;
        slideLeft_ = semitonesAway == 0 ? 0 : static_cast<int>(std::lround(slideSamples));
        if (slideLeft_ > 0) {
            const double octaves = static_cast<double>(semitonesAway) / 12.0;
            slideHz_ = static_cast<double>(frequencyHz) * std::exp2(octaves);
            slideRatio_ = std::exp2(-octaves / static_cast<double>(slideLeft_));
            osc_.setFrequency(static_cast<float>(slideHz_));
        }
        velocityTarget_ = static_cast<float>(velocity) / 127.0f;
        velocityGlide_ = 0;
        if (active_ && envLevel_ > 0.0f) {
            velocityGlide_ = std::max(1, static_cast<int>(kAttackMs * 0.001f * static_cast<float>(sampleRate_)));
            velocityStep_ = (velocityTarget_ - velocity_) / static_cast<float>(velocityGlide_);
        } else {
            velocity_ = velocityTarget_;
            osc_.reset();
        }
        envPhase_ = EnvPhase::Attack;
        active_ = true;
    }

    void noteOff() noexcept {
        if (active_) {
            envPhase_ = EnvPhase::Release;
            // Pre-calculate fixed release rate so it's sample-rate-independent
            releaseRate_ = envLevel_ /
                std::max(1.0f, kReleaseMs * 0.001f * static_cast<float>(sampleRate_));
        }
    }

    /// @param levels When given, the envelope level of every sample written is added to it: the sum over the voices
    ///        bounds their summed output, since oscillator, velocity and volume are at most 1.
    /// @return The samples written: numSamples while the voice stays active, the index of the sample at which its
    ///         release reached 0 when it ends inside the call, 0 for an inactive voice.
    size_t processBlock(float* outL, float* outR, size_t numSamples, float* levels = nullptr) noexcept {
        if (!active_) return 0;

        const float attackInc = 1.0f / (kAttackMs * 0.001f * static_cast<float>(sampleRate_));
        const float decayInc = (1.0f - kSustainLevel) /
            (decayMs_ * 0.001f * static_cast<float>(sampleRate_));

        for (size_t i = 0; i < numSamples; ++i) {
            // Advance envelope
            switch (envPhase_) {
                case EnvPhase::Attack:
                    envLevel_ += attackInc;
                    if (envLevel_ >= 1.0f) {
                        envLevel_ = 1.0f;
                        envPhase_ = EnvPhase::Decay;
                    }
                    break;
                case EnvPhase::Decay:
                    envLevel_ -= decayInc;
                    if (envLevel_ <= kSustainLevel) {
                        envLevel_ = kSustainLevel;
                        envPhase_ = EnvPhase::Sustain;
                    }
                    break;
                case EnvPhase::Sustain:
                    // Hold at sustain level
                    break;
                case EnvPhase::Release:
                    envLevel_ -= releaseRate_;
                    if (envLevel_ <= 0.0f) {
                        envLevel_ = 0.0f;
                        active_ = false;
                        return i; // Stop processing
                    }
                    break;
            }

            if (velocityGlide_ > 0) {
                --velocityGlide_;
                velocity_ = velocityGlide_ == 0 ? velocityTarget_ : velocity_ + velocityStep_;
            }
            if (levels != nullptr) levels[i] += envLevel_;

            float sample = osc_.process() * envLevel_ * velocity_ * volume_;
            // Sanitize NaN/Inf from oscillator or arithmetic edge cases
            if (!Krate::DSP::detail::isFinite(sample)) sample = 0.0f;
            outL[i] += sample;
            outR[i] += sample;

            if (slideLeft_ > 0) {
                --slideLeft_;
                slideHz_ *= slideRatio_;
                osc_.setFrequency(slideLeft_ == 0 ? frequencyHz_ : static_cast<float>(slideHz_));
            }
        }
        return numSamples;
    }

    /// @brief Silence the voice immediately and drop its envelope state.
    /// `active_` otherwise only clears from inside processBlock, so a voice
    /// that stops being rendered (deactivation) would stay flagged active forever.
    void reset() noexcept {
        envPhase_ = EnvPhase::Release;
        envLevel_ = 0.0f;
        releaseRate_ = 0.0f;
        velocity_ = 0.0f;
        velocityGlide_ = 0;
        slideLeft_ = 0;
        active_ = false;
    }

    [[nodiscard]] bool isActive() const noexcept { return active_; }

private:
    enum class EnvPhase : std::uint8_t { Attack, Decay, Sustain, Release };

    static constexpr float kSustainLevel = 0.6f;

    Krate::DSP::PolyBlepOscillator osc_;
    double sampleRate_ = 44100.0;
    float velocity_ = 0.0f;
    float velocityTarget_ = 0.0f;
    float velocityStep_ = 0.0f;
    int velocityGlide_ = 0;  ///< Samples until velocity_ is velocityTarget_ (a voice struck again while it sounds)
    float frequencyHz_ = 440.0f;  ///< The note's own pitch
    double slideHz_ = 440.0;
    double slideRatio_ = 1.0;     ///< Per sample
    int slideLeft_ = 0;           ///< Samples until the pitch is frequencyHz_
    float volume_ = 0.7f;
    float decayMs_ = 200.0f;
    float envLevel_ = 0.0f;
    float releaseRate_ = 0.0f;  // Pre-calculated at noteOff for SR-independence
    EnvPhase envPhase_ = EnvPhase::Release;
    bool active_ = false;
};

} // namespace Gradus
