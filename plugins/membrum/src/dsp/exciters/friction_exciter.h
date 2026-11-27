#pragma once

// ==============================================================================
// FrictionExciter -- Phase 2 (data-model.md §2.4, FR-013)
// ==============================================================================
// Transient friction (struck-bow) exciter built on Krate::DSP::BowExciter.
// Phase 2 uses BowExciter in transient mode only: a short ADSR envelope ramps
// the bow pressure up and releases within ≤ 50 ms. Sustained bowing is out of
// scope (deferred to Phase 4).
//
// Parameter and velocity mapping (FR-013, FR-016):
//   bow pressure = Friction Pressure [0, 1], the full BowExciter range: the
//                  friction slope 5 - 4p runs 5 -> 1 at every velocity (T5.1,
//                  MB-023)
//   bow speed    = lerp(0.2, 0.8, velocity)
//   bandpass     = 400 x 20^velocity Hz (brightness, SC-004)
//   output gain  = velocity x bandpass / 8 kHz (T1.17, MB-019)
// The output gain makes the peak rise with velocity (v 0.1 -> 1.0: +20 dB),
// so the voice's strike normalisation at velocity 1.0 calibrates the loudest
// hit, as for the other exciters. Without it the exciter was loudest at the
// softest hit (-23 dB from v 0.1 to 1.0) and soft hits drove the body into
// the voice's hardClip rail.
//
// Envelope (A=1ms, D=40ms, S=0, R=5ms) → total duration ≈ 46 ms ≤ 50 ms.
// The bow auto-releases when the envelope reaches its decay stage's sustain
// level (0) — we explicitly gate off at the end of the envelope's decay so
// the bow naturally stops oscillating.
// ==============================================================================

#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/primitives/svf.h>
#include <krate/dsp/processors/bow_exciter.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Membrum {

struct FrictionExciter
{
    void prepare(double sampleRate, std::uint32_t /*voiceId*/) noexcept
    {
        sampleRate_ = sampleRate;
        core_.prepare(sampleRate);
        bowEnvelope_.prepare(static_cast<float>(sampleRate));
        // Transient envelope: A=1ms, D=40ms, S=0, R=5ms → ≤50 ms total (FR-013).
        bowEnvelope_.setAttack(1.0f);
        bowEnvelope_.setDecay(40.0f);
        bowEnvelope_.setSustain(0.0f);
        bowEnvelope_.setRelease(5.0f);
        // Auto-release timer: 41 ms ≈ end of decay → triggers release.
        autoReleaseSamples_ = static_cast<int>(0.041f * static_cast<float>(sampleRate));
        // Bandpass post-filter, velocity-driven cutoff for FR-016/SC-004.
        bodyFilter_.prepare(sampleRate);
        bodyFilter_.setMode(Krate::DSP::SVFMode::Bandpass);
        bodyFilter_.setResonance(1.5f);
        bodyFilter_.setCutoff(800.0f);
        bodyFilter_.snapToTarget();
        reset();
    }

    void reset() noexcept
    {
        core_.reset();
        bowEnvelope_.reset();
        bodyFilter_.reset();
        sampleCounter_ = 0;
        active_        = false;
    }

    /// Set the Friction Pressure from a normalized [0,1] host value
    /// (plugin_ids.h kExciterFrictionPressureId). It IS the bow pressure, over
    /// BowExciter's whole [0, 1] range at every velocity: 0 is the lightest
    /// bow (friction slope 5), 1 the heaviest (slope 1). Applied on the next
    /// trigger().
    void setPressure(float normalized) noexcept
    {
        pressureAmount_ = std::clamp(normalized, 0.0f, 1.0f);
    }

    void trigger(float velocity) noexcept
    {
        velocity = std::clamp(velocity, 0.0f, 1.0f);

        // T5.1 (MB-023): Friction Pressure sets the bow pressure over its full
        // range. It used to add +0.5 to a velocity baseline lerp(0.1, 0.5, v),
        // so at velocity 1 the knob spanned only 0.5 -> 1.0 (slope 3 -> 1) and
        // the change was lost under the click and noise layers at the voice
        // output. Velocity keeps the bow speed, the brightness and the gain.
        core_.setPressure(pressureAmount_);
        // FR-013: velocity → speed.
        core_.setSpeed(0.2f + (0.8f - 0.2f) * velocity);
        core_.setPosition(0.13f); // default bridge-ish position

        // FR-016/SC-004: velocity drives spectral centroid via bandpass cutoff.
        const float cutoff = brightnessCutoffHz(velocity); // 400 → 8000 Hz
        bodyFilter_.setCutoff(cutoff);
        bodyFilter_.snapToTarget();
        bodyFilter_.reset();

        // T1.17 (MB-019): output gain = velocity x cutoff / 8 kHz. The SVF
        // bandpass has a constant 0 dB PEAK, so below its centre it passes the
        // bow-force onset (the part that drives the body's modes) at about
        // f / (Q x cutoff): moving the centre up 20x for brightness also cut
        // the low end 20x, and the exciter came out 23 dB quieter at velocity
        // 1.0 than at 0.1. The cutoff factor makes the skirt velocity-
        // independent (constant-skirt bandpass, the peak rises with the
        // centre), and the velocity factor sets the amplitude linearly, as
        // Impulse and FMImpulse do. At velocity 1.0 the gain is 1, so the
        // full-velocity hit, and with it the voice's strike-normalisation
        // probe, is unchanged. The bow speed mapping above holds the stick-
        // slip texture (US1-4); the pressure is the Friction Pressure knob.
        outputGain_ = velocity * (cutoff / kMaxCutoffHz);

        // Retrigger-safe: reset envelope and sample counter before gating.
        bowEnvelope_.reset();
        bowEnvelope_.gate(true);
        sampleCounter_ = 0;
        if (hasHitSeed_)
            core_.setNoiseSeed(hitSeed_);
        core_.trigger(velocity);
        active_ = true;
    }

    /// FR-016 / SC-004: the bow's velocity brightness, the bandpass centre
    /// 400 x 20^v Hz (400 -> 8000 Hz). StringBody's noise burst follows it on
    /// a bowed string (T4.38).
    [[nodiscard]] static float brightnessCutoffHz(float velocity) noexcept
    {
        return 400.0f * std::pow(20.0f, std::clamp(velocity, 0.0f, 1.0f));
    }

    /// T4.13 (MB-229): the strike level DrumVoice scales the parallel noise
    /// layer by. The bow is a sustained drive whose level has no closed form
    /// in velocity (the stick-slip regime moves with pressure and speed), so
    /// this returns 1: the layer keeps its former law (the amp envelope's
    /// velocity only).
    [[nodiscard]] static float strikeLevel(float /*velocity*/) noexcept
    {
        return 1.0f;
    }

    /// T2.23 (MB-025): this hit's noise seed (hit_seed.h); the next trigger()
    /// seeds the bow's rosin-jitter noise from it. Without one the bow keeps
    /// BowExciter's default stream.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        hitSeed_    = seed ^ 0xB0E5u;
        hasHitSeed_ = true;
    }

    void release() noexcept
    {
        bowEnvelope_.gate(false);
        core_.release();
    }

    [[nodiscard]] float process(float /*bodyFeedback*/) noexcept
    {
        if (!active_)
            return 0.0f;

        // FR-013 "auto-releases bow at envelope completion": once the attack +
        // decay stages have elapsed (~41 ms), fire gate(false) to enter release.
        if (sampleCounter_ == autoReleaseSamples_)
        {
            bowEnvelope_.gate(false);
        }
        ++sampleCounter_;

        const float envValue = bowEnvelope_.process();
        core_.setEnvelopeValue(envValue);

        // BowExciter consumes the body-feedback velocity normally; Phase 2 runs
        // the transient mode with zero feedback so the stick-slip signature
        // still emerges from the internal rosin jitter and friction junction.
        const float raw = core_.process(0.0f);
        const float out = bodyFilter_.process(raw) * outputGain_;

        if (!bowEnvelope_.isActive())
        {
            active_ = false;
        }
        return out;
    }

    [[nodiscard]] bool isActive() const noexcept
    {
        return active_ && bowEnvelope_.isActive();
    }

private:
    // Bandpass centre at velocity 1.0 (400 x 20^1); the output-gain reference.
    static constexpr float kMaxCutoffHz = 8000.0f;

    Krate::DSP::BowExciter   core_{};
    Krate::DSP::ADSREnvelope bowEnvelope_{};
    Krate::DSP::SVF          bodyFilter_{};
    double sampleRate_         = 44100.0;
    int    sampleCounter_      = 0;
    int    autoReleaseSamples_ = 0;
    // User Friction Pressure [0,1] = the bow pressure (T5.1).
    float  pressureAmount_     = 0.0f;
    // Per-trigger output gain, velocity x cutoff / kMaxCutoffHz (T1.17).
    float  outputGain_         = 1.0f;
    bool   active_             = false;
    std::uint32_t hitSeed_     = 0;      // T2.23: setHitSeed() value ^ 0xB0E5
    bool   hasHitSeed_         = false;
};

} // namespace Membrum
