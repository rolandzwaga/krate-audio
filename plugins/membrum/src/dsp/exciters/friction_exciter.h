#pragma once

// ==============================================================================
// FrictionExciter -- Phase 2 (data-model.md §2.4, FR-013)
// ==============================================================================
// Friction (struck-bow) exciter built on Krate::DSP::BowExciter. Every hit
// starts with an open-loop strike: a short ADSR envelope ramps the bow up and
// releases within ≤ 50 ms. A held note then keeps bowing until release() (fix
// plan T6.11, "Held bow" below).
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
//
// Held bow (fix plan T6.11, user rulings 2026-11-25 and 2026-11-27, option
// A): after holdBow(), the end of that open-loop strike (41 ms) does not gate
// the bow off; the bow keeps moving (at the held speed of startHold()) and
// runs stick-slip against the body's velocity at the bow point until
// release().
// The caller feeds that velocity to process(): DrumVoice reads the modal
// bank's bowed-mode taps (ModalResonatorBank::setBowModeActive /
// getFeedbackVelocity) or WaveguideString::getFeedbackVelocity. Stick-slip is
// a limit cycle of the coupled loop, not of the friction curve alone: the
// junction is driven by the velocity difference between bow and resonator at
// the contact (J. O. Smith III, Physical Audio Signal Processing, "The
// Bow-String Scattering Junction"; M. E. McIntyre, R. T. Schumacher and
// J. Woodhouse, "On the oscillations of musical instruments", JASA 74(5),
// 1983), report section 6, MB-019's research note. The modal form is the
// banded-waveguide bowed bar the user's ruling names (G. Essl and P. R. Cook,
// "Banded Waveguides: Towards Physical Modeling of Bowed Bar Percussion
// Instruments", Proc. ICMC 1999; its STK implementation is BandedWG); the
// audit did not open that paper, it is cited from the ruling. The bow table
// is BowExciter's (STK BowTable up to its 0.01 / 0.98 clamp, slope
// 5 - 4 x pressure as STK's Bowed sets it). The held level is bounded by BowExciter's energy control (FR-010),
// and the force is DC-blocked so the held bow pushes zero-mean (T4.27's DC
// rule). Without holdBow() (the strike-normalisation probes, a bare exciter)
// the strike is the whole output, as before.
// ==============================================================================

#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/primitives/svf.h>
#include <krate/dsp/processors/bow_exciter.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace Membrum {

struct FrictionExciter
{
    void prepare(double sampleRate, std::uint32_t /*voiceId*/) noexcept
    {
        sampleRate_ = sampleRate;
        // Fix plan T4.39: the rosin noise keeps its 48 kHz share of the bow
        // force at every rate (opt-in, BowExciter::setRateReferencedNoise).
        core_.setRateReferencedNoise(true);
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
        // T6.11: the held stage's fade-in and release ramps and its DC blocker.
        const float sr = static_cast<float>(sampleRate);
        holdRampStep_    = 1.0f / std::max(1.0f, kHoldFadeInMs * 0.001f * sr);
        holdReleaseStep_ = 1.0f / std::max(1.0f, kHoldReleaseMs * 0.001f * sr);
        dcCoeff_ = std::exp(-2.0f * std::numbers::pi_v<float> * kHoldDcBlockHz / sr);
        bodyMsCoeff_ = 1.0f - std::exp(-1.0f / std::max(1.0f, kHeldLevelMs * 0.001f * sr));
        // T6.11 follow-up: the held loop's delay in seconds (processHeld).
        loopDelayExtra_ = std::clamp(
            static_cast<int>(std::lround(sampleRate / kHeldLoopRefRate)) - 1, 0, kLoopDelayHistory - 1);
        reset();
    }

    void reset() noexcept
    {
        core_.reset();
        bowEnvelope_.reset();
        bodyFilter_.reset();
        sampleCounter_ = 0;
        active_        = false;
        clearHold();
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
        // T9.68: every strike starts from BowExciter's reset state, as on a
        // fresh voice (its strike-norm probes end in a reset). The held stage
        // feeds the energy control (processHeld: up to kHeldMaxEnergyRatio x
        // target) and nothing cleared that reading, the hair filter or the
        // noise high-pass, so a strike on a reused voice ran against them and
        // came out 20-26 dB weak. The parameters and the hit seed are set
        // after it (without a hit seed the noise restarts its default stream).
        core_.reset();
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
        // T6.11: a trigger plays the open-loop strike; holdBow() re-arms the
        // held stage for a note.
        clearHold();
        heldVelocity_    = velocity;
        // BowExciter's friction slope for the pressure this note latched
        // (computeFrictionSample: clamp(5 - 4 pressure, 1, 10)).
        heldSlope_       = std::clamp(5.0f - 4.0f * pressureAmount_, 1.0f, 10.0f);
        strikePeak_      = 0.0f;  // the voice measures this strike's (setStrikePeak)
        heldEnergyTarget_ = velocity * (0.2f + (0.8f - 0.2f) * velocity);  // BowExciter's target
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

    /// T6.11: keep bowing after the open-loop strike until release(): at the
    /// strike's end (autoReleaseSamples_) the bow enters the held stage
    /// instead of gating off. Call after trigger() (which clears it); a
    /// no-op on an idle exciter. DrumVoice::noteOn calls it for the note it
    /// plays, never for its strike probes.
    void holdBow() noexcept
    {
        holdArmed_ = active_;
    }

    /// T6.11: armed and still in the open-loop strike (the held stage starts
    /// after samplesUntilHold() more process() calls).
    [[nodiscard]] bool isHoldPending() const noexcept
    {
        return holdArmed_ && !holding_ && active_;
    }

    /// T6.11: process() calls left before the held stage starts (0: the next
    /// call starts it). Meaningful while isHoldPending().
    [[nodiscard]] int samplesUntilHold() const noexcept
    {
        return std::max(0, autoReleaseSamples_ - sampleCounter_);
    }

    /// T6.11: the held (closed-loop) stage runs, including its release fade.
    /// The caller feeds process() the body's velocity at the bow point.
    [[nodiscard]] bool isHolding() const noexcept { return holding_; }

    void release() noexcept
    {
        bowEnvelope_.gate(false);
        core_.release();
        // T6.11: a held bow fades out over kHoldReleaseMs; an armed bow
        // still in its strike ends it as before.
        holdArmed_ = false;
        if (holding_)
            holdReleasing_ = true;
    }

    /// `bodyVelocity` is the body's velocity at the bow point (the bowed-mode
    /// taps, in body-output units). Only the held stage reads it (T6.11);
    /// the open-loop strike runs on zero feedback as before.
    [[nodiscard]] float process(float bodyVelocity) noexcept
    {
        if (!active_)
            return 0.0f;
        if (holding_)
            return processHeld(bodyVelocity);

        // FR-013 "auto-releases bow at envelope completion": once the attack +
        // decay stages have elapsed (~41 ms), fire gate(false) to enter release.
        // T6.11: a held bow enters its closed-loop stage there instead.
        if (sampleCounter_ == autoReleaseSamples_)
        {
            if (holdArmed_)
            {
                startHold();
                return processHeld(bodyVelocity);
            }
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
        return active_ && (holding_ || bowEnvelope_.isActive());
    }

private:
    // Bandpass centre at velocity 1.0 (400 x 20^1); the output-gain reference.
    static constexpr float kMaxCutoffHz = 8000.0f;

    // T6.11 held stage. Design values, no published source (none of the
    // sources above was used for a constant):
    //   kHeldVelocityRef: body-output velocity that counts as unit bow
    //     velocity (the tap velocity is divided by it), so at the held level
    //     the body's velocity at the contact swings across the bow's and the
    //     bow sticks and slips.
    //   kHeldDriveGain: bow force into the body at the reference slope
    //     kHeldDriveSlopeRef (Friction Pressure 0.5); it sets the loop gain,
    //     the energy control and the friction curve bound the level. The
    //     drive scales with the slope (startHold): at the held operating point
    //     slope x velocity = kHeldSlipPoint the table's force goes as
    //     1 / slope, so an unscaled drive made a heavy bow (slope 1) 14 dB
    //     hotter than a light one (slope 5) and pushed its held peaks past
    //     the strike's; Pressure now shapes the held stick-slip (how sharply
    //     the bow catches) more than its level.
    //   kHeldLevelRatio: the held body-output RMS the energy control holds
    //     the bow to, relative to the strike's body peak (setStrikePeak), 22 dB
    //     under it; the stick-slip waveform's crest (about 12 dB) then keeps
    //     the held peaks under the strike's. Relative to the pad's own strike,
    //     not to the nominal kBodyHeadroom x velocity: a pad whose strike sits
    //     well under the nominal (its level factor, Body Trim) held its bow up
    //     to 11.5 dB above its strike (Experimental FX Kit 64).
    //   kHeldLevelMs: time constant of the body-output mean-square detector.
    //   kHeldSlipPoint: friction slope x bow velocity of the held bow
    //     (startHold).
    //   kHeldMaxEnergyRatio: ceiling of the energy reading (processHeld):
    //     the bow's force floor is 1 / (1 + 2 (1e4 - 1)), -86 dB, and the
    //     EMA recovers from the ceiling in ln(1e4) x 10 ms, about 90 ms.
    //   kHoldFadeInMs: the held force fades in after the strike, so the
    //     bow's DC-blocked force does not step at 41 ms.
    //   kHoldReleaseMs: the note-off fade, the strike envelope's R (5 ms).
    //   kHoldDcBlockHz: one-pole DC blocker on the held force (zero-mean).
    static constexpr float kHeldVelocityRef = 0.1f;
    static constexpr float kHeldDriveGain   = 1.0f;
    static constexpr float kHeldDriveSlopeRef = 3.0f;
    static constexpr float kHeldLevelRatio  = 0.08f;
    static constexpr float kHeldLevelMs     = 10.0f;
    static constexpr float kHeldSlipPoint   = 1.0f;
    static constexpr float kHeldMaxEnergyRatio = 1.0e4f;
    static constexpr float kHoldFadeInMs    = 20.0f;
    static constexpr float kHoldReleaseMs   = 5.0f;
    static constexpr float kHoldDcBlockHz   = 10.0f;
    //   kHeldLoopRefRate: the rate whose one-sample loop delay (20.8 us) the
    //     held loop keeps at every rate (processHeld, T6.11 follow-up).
    //   kLoopDelayHistory: the body-velocity history of that delay (a power
    //     of 2; 16 samples cover rates up to 768 kHz).
    static constexpr double kHeldLoopRefRate = 48000.0;
    static constexpr int    kLoopDelayHistory = 16;

    void clearHold() noexcept
    {
        holdArmed_     = false;
        holding_       = false;
        holdReleasing_ = false;
        holdGain_      = 0.0f;
        dcX1_          = 0.0f;
        dcY1_          = 0.0f;
        bodyMs_        = 0.0f;
        bodyOut_       = 0.0f;
        velocityHistory_.fill(0.0f);
        historyPos_    = 0;
    }

    void startHold() noexcept
    {
        holding_   = true;
        holdArmed_ = false;
        holdGain_  = 0.0f;
        dcX1_      = 0.0f;
        dcY1_      = 0.0f;
        bodyMs_    = 0.0f;
        // The strike's envelope ends here as it would without the hold; the
        // bow itself keeps moving at its velocity ceiling (maxVelocity x
        // speed), where the strike's acceleration already put it.
        bowEnvelope_.reset();
        core_.setEnvelopeValue(1.0f);
        // Held bow speed: the bow table's operating point slope x (bow
        // velocity) = kHeldSlipPoint, inside the falling branch of the
        // friction curve (force d / (s d + 0.75)^4 falls with d once
        // s d > 0.25), where friction is a negative resistance and the loop
        // can start. At the strike's ceiling (velocity x (0.2 + 0.6 velocity))
        // a light, fast bow sat on the curve's 0.01 clamp (slope 5 at
        // velocity 1: s d = 4), where the force only damps the body and a
        // held String fell silent. BowExciter clamps the bow velocity to the
        // new ceiling (a slower bow within a sample, a faster one through
        // the held acceleration within a few ms).
        const float vel = std::max(heldVelocity_, 1.0e-3f);
        core_.setSpeed(std::min(1.0f, kHeldSlipPoint / (heldSlope_ * vel)));
        heldDrive_ = kHeldDriveGain * heldSlope_ / kHeldDriveSlopeRef;
        // The held level follows the strike's body peak (setStrikePeak; the
        // nominal kBodyHeadroom x velocity without one). The strike leaves the
        // body near that peak: start the level detector there, so the energy
        // control holds the bow back from the first held sample instead of
        // after the detector's rise.
        const float strikePeak = strikePeak_ > 0.0f ? strikePeak_ : 0.5f * heldVelocity_;
        heldLevel_ = kHeldLevelRatio * strikePeak;
        const float strikeRms = strikePeak * 0.70710678f;
        bodyMs_ = strikeRms * strikeRms;
    }

public:
    /// T6.11: the strike's body-output peak (the voice measures it over the
    /// open-loop strike); the held level is set against it when the held
    /// stage starts. trigger() clears it.
    void setStrikePeak(float peak) noexcept { strikePeak_ = std::max(peak, 0.0f); }

    /// T6.11: the body's output of the previous sample (in the voice's body
    /// units, the strike peaking near kBodyHeadroom x velocity), for the held
    /// stage's level detector. The caller sets it before each process() of
    /// the held stage.
    void setBodyOutput(float y) noexcept { bodyOut_ = y; }

private:
    /// One sample of the held stage: stick-slip against `bodyVelocity`.
    [[nodiscard]] float processHeld(float bodyVelocity) noexcept
    {
        // Loop delay in seconds (T6.11 follow-up): the caller feeds the body's
        // velocity of the previous sample, so the loop closes one sample late,
        // 20.8 us at 48 kHz but 10.4 us at 96 kHz. The stick-slip limit cycle
        // depends on it (the slip's phase against a mode at f is 2 pi f x the
        // delay): at 96 kHz Glass Bell Garden 61's held tone sat 2.5-3.9 dB
        // under 48 kHz's above 500 Hz (T4.39's rate sweep: band distance
        // 1.27 dB, 1.06 dB over its 48 kHz floor). The bow reads the velocity
        // round(fs / 48 kHz) - 1 samples further back, so the loop closes in
        // round(fs / 48 kHz) samples: 20.8 us at 48 / 96 / 192 kHz, 22.7 us
        // at 44.1 / 88.2 / 176.4 kHz (one sample is the least). At 44.1 and
        // 48 kHz nothing is delayed (a branch: the render is unchanged).
        if (loopDelayExtra_ > 0)
        {
            constexpr unsigned kMask = kLoopDelayHistory - 1;
            velocityHistory_[historyPos_ & kMask] = bodyVelocity;
            bodyVelocity = velocityHistory_[(historyPos_ - static_cast<unsigned>(loopDelayExtra_)) & kMask];
            ++historyPos_;
        }
        const float v = bodyVelocity * (1.0f / kHeldVelocityRef);
        // Level: BowExciter's energy control (FR-010) attenuates the force by
        // 1 / (1 + 2 (r - 1)) once its energy reading r = E / target exceeds 1.
        // It is fed (rms / heldLevel)^16 x target, so it holds the body
        // output near heldLevel_: a loop gain G settles at
        // rms = heldLevel_ x ((G + 1) / 2)^(1/16), +0.9 dB at G = 10 and
        // +3.4 dB at G = 1000, where the plain reading (rms^2) let a long
        // ringing mode run up to the voice's clip rail. The reading is capped
        // at kHeldMaxEnergyRatio: BowExciter smooths it with a 10 ms EMA, and
        // an uncapped reading of the strike's ring (up to 1e15 x target) kept
        // that EMA, and with it the bow, near zero for some 350 ms, long
        // enough for a short body to die out and the voice to auto-release.
        bodyMs_ += bodyMsCoeff_ * (bodyOut_ * bodyOut_ - bodyMs_);
        // (q is clamped first so the power stays finite: 3.2^8 = 1.1e4, just
        // past the ceiling.)
        const float q  = std::min(bodyMs_ / std::max(heldLevel_ * heldLevel_, 1.0e-12f), 3.2f);
        const float q2 = q * q;
        const float q4 = q2 * q2;
        const float r  = std::min(q4 * q4, kHeldMaxEnergyRatio);
        core_.setResonatorEnergy(heldEnergyTarget_ * r);
        const float f = core_.process(v);
        // DC blocker: y[n] = x[n] - x[n-1] + a y[n-1].
        const float y = f - dcX1_ + dcCoeff_ * dcY1_;
        dcX1_ = f;
        dcY1_ = y;

        if (holdReleasing_)
        {
            holdGain_ -= holdReleaseStep_;
            if (holdGain_ <= 0.0f)
            {
                clearHold();
                active_ = false;
                return 0.0f;
            }
        }
        else if (holdGain_ < 1.0f)
        {
            holdGain_ = std::min(1.0f, holdGain_ + holdRampStep_);
        }
        return y * heldDrive_ * holdGain_;
    }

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
    // T6.11 held stage.
    bool   holdArmed_          = false;  // holdBow() called, strike still running
    bool   holding_            = false;  // closed-loop stage (incl. its release fade)
    bool   holdReleasing_      = false;  // release() during the held stage
    float  holdGain_           = 0.0f;   // fade-in / release gain of the held force
    float  holdRampStep_       = 0.0f;
    float  holdReleaseStep_    = 0.0f;
    float  dcCoeff_            = 0.0f;
    float  dcX1_               = 0.0f;
    float  dcY1_               = 0.0f;
    float  heldVelocity_       = 0.0f;   // the trigger velocity
    float  heldSlope_          = 3.0f;   // the trigger's friction slope
    float  heldDrive_          = 0.0f;   // kHeldDriveGain x slope / kHeldDriveSlopeRef (startHold)
    float  heldLevel_          = 0.0f;   // kHeldLevelRatio x the strike peak (startHold)
    float  strikePeak_         = 0.0f;   // setStrikePeak(); 0 = none
    float  heldEnergyTarget_   = 0.0f;   // BowExciter's target, velocity x speed
    float  bodyOut_            = 0.0f;   // setBodyOutput()
    float  bodyMs_             = 0.0f;   // body-output mean square (kHeldLevelMs)
    float  bodyMsCoeff_        = 0.0f;
    int    loopDelayExtra_     = 0;      // round(fs / kHeldLoopRefRate) - 1 (prepare)
    std::array<float, kLoopDelayHistory> velocityHistory_{};  // processHeld's loop delay
    unsigned historyPos_       = 0;
};

} // namespace Membrum
