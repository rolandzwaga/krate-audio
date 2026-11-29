#pragma once

// ==============================================================================
// NonlinearCoupling -- Phase 2.E.4 (data-model.md §7, unnatural_zone_contract.md)
// ==============================================================================
// Velocity-dependent, amplitude-driven nonlinear waveshaping that mimics one
// audible symptom of nonlinear plate/shell coupling -- amplitude-dependent
// spectral brightening (harder strike -> more high-frequency energy). It is a
// character knob, not a full physical model: the von Karman cubic coupling and
// the energy cascade from low to high modes (Ducceschi/Bilbao gong & cymbal
// models; Poirot 2024 coupled-filter matrix) require per-sample coupled
// nonlinear ODEs, too costly and stability-fragile for a flavour control. The
// accepted cheap, controllable approximation -- Buchla-style envelope-
// controlled waveshaping (drive a bounded shaper harder as amplitude rises ->
// more harmonics) -- is used here instead.
//
// Topology (M-3 / M-4, AUDIT-signal-path; make-up T4.15):
//   if (amount_ == 0.0f) return bodyOutput;        // exact bypass (FR-055)
//   env    = envFollower_.processSample(bodyOutput) // SUSTAINED RMS level
//   drive  = 1 + kDriveScale*velocity_*amount_*env  // amplitude-dependent
//   shaped = Sigmoid::recipSqrt(bodyOutput * drive) // odd-harmonic generation
//   y      = bodyOutput + amount_ * (shaped - bodyOutput)  // continuous in amount
//   msIn  <- 10 ms mean square of bodyOutput;  msOut <- 10 ms mean square of y
//   return y * (msOut > msIn ? sqrt(msIn / msOut) : 1)  // attenuate-only make-up
//
// Why env LEVEL, not the previous dEnv (envelope delta): the old design's
// modulation was proportional to dEnv, which -> 0 in sustain, so the effect
// was a brief attack-edge wiggle that vanished while the body rang (M-4), and
// the whole signal was always run through recipSqrt whenever amount != 0,
// acting as a fixed ~-18% compressor independent of amount and discontinuous
// from the amount=0 bypass (M-3). Driving the shaper from the sustained level
// makes louder = brighter for the full ring, and adding only the (shaped -
// body) excess scaled by amount keeps the stage continuous: amount -> 0 and
// quiet passages both approach exact passthrough.
//
// Why the make-up (T4.15, MB-234 / MB-061): for small x, y is
// x * (1 + amount*(drive - 1)), an in-phase gain above 1, so without it the
// stage was mostly a level EXPANDER (+4.3 to +6.0 dB at amount 1, v 1, with
// the centroid barely moving). The make-up scales y back to the input's RMS
// whenever it runs hotter, and never raises it (gain <= 1).
//
// What the stage guarantees: level within +/-0.5 dB of the bypass (energy
// over the first 300 ms of a hit); the knob changes timbre through the odd
// harmonics recipSqrt adds, and that added brightening builds over the first
// tens of milliseconds (follower attack 30-120 ms). On dark bodies (a Plate
// at material 0.6 has almost nothing above 4 kHz after 20 ms) the effect
// above 4 kHz is small in absolute terms. An audible HF bloom of the
// von Karman / wave-turbulence kind needs the energy-conserving coupled
// filter bank (Poirot, Bilbao and Kronland-Martinet, DAFx 2023, eq. 15/19),
// which this stage does not implement.
//
// Real-time safety (FR-056): one envelope-follower step, one recipSqrt, two
// one-pole mean squares and one sqrt; no allocation. Early-out when
// amount_ == 0 returns input unchanged (exact bit-identical bypass, contract
// item 8). Output peaks are owned downstream by the per-voice hardClip safety
// rail + the main-bus true-peak limiter (gain-staging design), not by this
// stage.
// ==============================================================================

#include <krate/dsp/core/sigmoid.h>
#include <krate/dsp/processors/envelope_follower.h>

#include <algorithm>
#include <cmath>

namespace Membrum {

class NonlinearCoupling
{
public:
    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = sampleRate;

        // Envelope follower for body energy tracking. Fast attack (~5 ms),
        // slightly slower release (~50 ms) so the dEnv term responds quickly
        // to transient onsets but decays smoothly during sustain.
        envFollower_.prepare(sampleRate, 1);
        envFollower_.setMode(Krate::DSP::DetectionMode::RMS);
        // Attack/release are re-set per note by setVelocity() (Phase 4). These
        // are just safe defaults for callers that never call setVelocity().
        envFollower_.setAttackTime(80.0f);
        envFollower_.setReleaseTime(200.0f);
        envFollower_.reset();

        // T4.15: 10 ms mean-square followers for the attenuate-only make-up.
        msAlpha_ = std::exp(-1.0f / (0.010f * static_cast<float>(sampleRate)));
        msIn_    = 0.0f;
        msOut_   = 0.0f;

        // M-4: the follower now supplies the SUSTAINED body level that drives
        // the waveshaper (no delta state needed).
        prepared_ = true;
    }

    void reset() noexcept
    {
        envFollower_.reset();
        msIn_  = 0.0f;
        msOut_ = 0.0f;
    }

    void setAmount(float amount) noexcept { amount_ = amount; }

    /// Set the strike velocity for this note. Phase 4: this also sets the
    /// envelope-follower attack SLOW and velocity-dependent (30-120 ms) so the
    /// waveshaper drive RISES over the first tens of ms after the strike rather
    /// than spiking at the onset edge -- the delayed-HF "bloom" of a struck
    /// plate (Ducceschi/Touze wave-turbulence cascade). Harder hits bloom
    /// faster; softer hits build more slowly. Release is slow so the
    /// brightening rides the early decay rather than fluttering.
    void setVelocity(float velocity) noexcept
    {
        velocity_ = velocity;
        if (prepared_) {
            envFollower_.setAttackTime(120.0f - 90.0f * std::clamp(velocity, 0.0f, 1.0f));
            envFollower_.setReleaseTime(200.0f);
        }
    }

    [[nodiscard]] float getAmount() const noexcept { return amount_; }

    /// Process a single sample. When amount_ == 0, returns bodyOutput
    /// unchanged with no envelope follower update (exact bit-identical
    /// bypass, FR-055/contract item 8).
    [[nodiscard]] float processSample(float bodyOutput) noexcept
    {
        if (amount_ == 0.0f)
            return bodyOutput;

        // Sustained body RMS level: drives the shaper harder when the body is
        // louder, so the brightening tracks amplitude through the whole ring
        // instead of only the attack edge (M-4).
        const float env = envFollower_.processSample(bodyOutput);

        // Amplitude-dependent waveshaper drive. velocity_ defaults to 1.0 so
        // tests that do not set it still see coupling proportional to amount_.
        // kDriveScale sets how hard a unit-velocity, full-amount, loud hit is
        // driven (drive ~ 1 + kDriveScale*env at the loudest). Kept moderate:
        // recipSqrt is a soft clipper, so an over-hot drive squares a tonal
        // body (lowers crest, sustains) -- reintroducing the very compressor
        // character M-3 removed. This value brightens audibly while leaving a
        // tonal pad's envelope/crest recognisably drum-like.
        constexpr float kDriveScale = 6.0f;
        const float drive  = 1.0f + kDriveScale * velocity_ * amount_ * env;

        // recipSqrt(x) = x / sqrt(x^2 + 1): a bounded, odd-symmetric soft
        // clipper. Driven harder it generates progressively more odd harmonics
        // -> brighter. Add only the (shaped - body) excess scaled by amount so
        // the stage is continuous in amount and approaches exact passthrough
        // for quiet passages / small amount (M-3).
        const float shaped = Krate::DSP::Sigmoid::recipSqrt(bodyOutput * drive);
        const float y      = bodyOutput + amount_ * (shaped - bodyOutput);

        // T4.15 (MB-234, MB-061): attenuate-only RMS make-up. For small x the
        // line above is x * (1 + amount*(drive - 1)), an in-phase gain, so on
        // its own the stage is mostly a level expander. Both mean squares
        // track over 10 ms; whenever the output runs hotter than the input,
        // scale it back to the input's RMS. g <= 1 always, so the stage can
        // no longer add level; the ratio is positive, so sqrt needs no clamp.
        msIn_  = msAlpha_ * msIn_  + (1.0f - msAlpha_) * bodyOutput * bodyOutput;
        msOut_ = msAlpha_ * msOut_ + (1.0f - msAlpha_) * y * y;
        const float g = (msOut_ > msIn_ && msOut_ > 1e-12f) ? std::sqrt(msIn_ / msOut_) : 1.0f;
        return y * g;
    }

private:
    Krate::DSP::EnvelopeFollower envFollower_;
    // T4.15 make-up: one-pole mean-square followers of the stage's input and
    // output. 10 ms is a design choice, not a published value: shorter than
    // the drive follower's 30-120 ms attack, so the make-up tracks the drive.
    float  msAlpha_      = 0.0f;
    float  msIn_         = 0.0f;
    float  msOut_        = 0.0f;
    float  amount_       = 0.0f;
    float  velocity_     = 1.0f;  // default 1.0 so tests without setVelocity work
    double sampleRate_   = 44100.0;
    bool   prepared_     = false;
};

} // namespace Membrum
