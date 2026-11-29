#pragma once

// ==============================================================================
// FeedbackExciter -- Phase 2 (data-model.md §2.6, FR-015, SC-008), T1.16
// ==============================================================================
// Custom per-voice energy-regulated feedback topology (research.md §3). Two
// parts with their own envelopes:
//
//   strike    = (noise * kStrikeNoiseLevel + 2-sample impulse
//                + kStrikePulseSec Hann pulse) * strikeEnv
//               strikeEnv = velocity, -60 dB after kStrikeDecaySec (fixed,
//               never gated), so the open-loop strike the voice's strike
//               normalisation probes is the strike the note plays. The
//               coherent pulse is the mallet-like part that drives the body's
//               low modes (and with them the tension glide).
//   loop      = (bodyFeedback * broadbandGain
//                + bp(bodyFeedback) * bpGain * energyGain) * loopEnv
//               broadbandGain = Amount x kBroadbandLoopGain / bodyLoopPeak:
//                           every mode of the body sees a loop gain of at
//                           most kBroadbandLoopGain (< 1), so this part only
//                           lengthens the body's own decay a little and can
//                           never self-oscillate (setLoopBody)
//               bp        = SVF bandpass, Q kLoopBandpassQ, tuned at note-on to
//                           the body's strongest mode at or above
//                           kLoopModeFloorHz x kLoopModeFloorReach (setLoopBody)
//               bpGain    = kLoopBandpassGain x (v + Amount x (1 - v))
//               energy    = RMS follower of |bp|
//               energyGain = clamp(2 - energy / (kEnergyThreshold * v), 0, 1)
//               loopEnv   = 1 for Amount x kMaxLoopHoldSec, then -60 dB after
//                           kMinLoopDecaySec (Amount 0) .. kMaxLoopDecaySec (1)
//   out       = dcBlocker(tanhADAA(lowpass(strike + loop)))
//
// The regulated part feeds ONE mode back (T4.30, MB-278): a single mode held
// at kEnergyThreshold x velocity RMS by the regulator is a limit cycle, a
// function of the parameters. The T1.16 loop fed the whole highpassed body
// back with a loop gain far above unity on many modes, held back only by the
// regulator: the modes competed through it, the loop was chaotic, and a
// last-bit change of the compiler's rounding moved a pad's centroid by up to
// 19 %. The body runs strike-normalised to kBodyHeadroom (T1.16 / MB-017), and
// Feedback Amount sets how long the loop envelope keeps the mode fed: the
// audible sustain. Velocity sets the strike level, the regulated loop level
// and, through the lowpass cutoff, the brightness (FR-016 / SC-004).
//
// Stability guarantee (SC-008): peak ≤ 0 dBFS for ANY bodyFeedback in [-1,+1]
// and ANY velocity in [0,1]. This is enforced by:
//   (a) broadbandGain_ ≤ kMaxFeedback, and the regulated loop's gain falls
//       to 0 at twice the threshold level
//   (b) tanhADAA hard-caps magnitude to |1| regardless of input
//   (c) a final ±1 clamp after the DC blocker
// The loop envelope decays to zero, so the sustain is always finite.
//
// NOTE: Uses Krate::DSP::SVF, TanhADAA, DCBlocker, EnvelopeFollower
//       — NOT Krate::DSP::FeedbackNetwork (block-oriented delay feedback; wrong
//       shape for per-sample single-voice feedback, see research.md §3).
// ==============================================================================

#include "dsp/float_guard.h"
#include "dsp/level_calibration.h"

#include <krate/dsp/core/noise_color.h>
#include <krate/dsp/primitives/dc_blocker.h>
#include <krate/dsp/primitives/noise_oscillator.h>
#include <krate/dsp/primitives/svf.h>
#include <krate/dsp/primitives/tanh_adaa.h>
#include <krate/dsp/processors/envelope_follower.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace Membrum {

struct FeedbackExciter
{
    static constexpr float kMaxFeedback     = 0.85f;
    static constexpr float kFilterCutoffHz  = 3000.0f;
    // T1.16 (MB-017) loop and strike law, chosen against the strike-normalised
    // body (test_feedback_exciter_headroom.cpp): a velocity-1 Feedback hit
    // stays under the body budget, Amount 0 -> 1 lengthens the -40 dB fall
    // time and adds more than 3 dB of sustain on Membrane and Plate, the
    // longest sustain retires no later than the same pad struck by Mallet, and
    // the strike moves the body's low modes enough for the tension glide
    // ("Phase 8E: tension glide also fires on the slow (Feedback) path").
    // T4.30 (MB-278): the regulated loop feeds one mode, the broadband loop
    // stays below unity; design values chosen against the same tests and
    // test_feedback_loop_determinism.cpp (not physical constants).
    static constexpr float kEnergyThreshold   = 0.04f;  // bandpassed body RMS the loop holds at velocity 1
    static constexpr float kLoopModeFloorHz   = 700.0f; // the regulated mode is the strongest at or above this
    static constexpr float kLoopBandpassQ     = 4.0f;   // bandpass around the regulated mode
    // T4.41: the floor reaches half the bandpass's bandwidth below
    // kLoopModeFloorHz (700 x (1 - 1 / (2 Q)) = 612.5 Hz), so a mode the
    // stiffness law puts a percent under 700 Hz still counts as at the floor
    // (T4.16 moved the top Size 0.8 Membrane modes there, and the loop fell
    // back to a far weaker mode above it). Still far above the low modes the
    // floor keeps the loop off (the 141 Hz plate mode, T4.30).
    static constexpr float kLoopModeFloorReach = 1.0f - 0.5f / kLoopBandpassQ;
    static constexpr float kLoopBandpassGain  = 0.5f;   // regulated-loop gain at velocity 1 / Amount 1
    static constexpr float kBroadbandLoopGain = 0.35f;  // largest per-mode broadband loop gain, Amount 1
    static constexpr float kSaturatorDrive    = 1.5f;   // tanh slope at small signal
    static constexpr float kDefaultLoopModeHz = 1000.0f; // regulated mode with no modal body
    static constexpr float kStrikeDecaySec   = 0.15f;  // strike -60 dB time, fixed
    static constexpr float kStrikeNoiseLevel = 0.3f;   // strike noise, x velocity
    static constexpr float kStrikePulseLevel = 1.0f;   // coherent strike pulse peak, x velocity
    static constexpr float kStrikePulseSec   = 0.001f; // coherent strike pulse length (Hann)
    static constexpr float kMaxLoopHoldSec   = 0.8f;   // loop hold at Feedback Amount 1 (0 at Amount 0)
    static constexpr float kMinLoopDecaySec  = 0.15f;  // loop -60 dB time after the hold, Amount 0
    static constexpr float kMaxLoopDecaySec  = 0.6f;   // loop -60 dB time after the hold, Amount 1

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        sampleRate_ = sampleRate;
        floorCos_   = std::cos(std::min(
            2.0f * std::numbers::pi_v<float> * kLoopModeFloorHz * kLoopModeFloorReach
                / static_cast<float>(sampleRate),
            std::numbers::pi_v<float>));
        filter_.prepare(sampleRate);
        filter_.setMode(Krate::DSP::SVFMode::Lowpass);
        filter_.setCutoff(kFilterCutoffHz);
        filter_.setResonance(0.707f);
        filter_.snapToTarget();

        loopBandpass_.prepare(sampleRate);
        loopBandpass_.setMode(Krate::DSP::SVFMode::Bandpass);
        loopBandpass_.setCutoff(loopModeHz_);
        loopBandpass_.setResonance(kLoopBandpassQ);
        loopBandpass_.snapToTarget();

        saturator_.setDrive(kSaturatorDrive);

        dcBlocker_.prepare(sampleRate, 10.0f);

        energyFollower_.prepare(sampleRate, 512);
        energyFollower_.setMode(Krate::DSP::DetectionMode::RMS);
        energyFollower_.setAttackTime(2.0f);
        energyFollower_.setReleaseTime(50.0f);

        // Internal noise source: the strike, audible even when bodyFeedback
        // is zero (unit-test scenario and the open-loop strike probe).
        seedNoise_.prepare(sampleRate);
        seedNoise_.setColor(Krate::DSP::NoiseColor::White);
        seedNoise_.setSeed(0xFEEDu ^ voiceId);
        // T2.13 (MB-024): the White strike noise through the Lowpass (Q 0.707)
        // at the velocity's cutoff keeps its 48 kHz energy at every rate.
        seedRateGain_.build(Krate::DSP::NoiseColor::White, sampleRate, 0.707,
                            Krate::DSP::SVFMode::Lowpass, cutoffForVelocity);

        strikeCoeff_ = decayCoeffFor(kStrikeDecaySec);
        pulseLen_    = std::max(1, static_cast<int>(kStrikePulseSec * static_cast<float>(sampleRate)));
        reset();
    }

    void reset() noexcept
    {
        filter_.reset();
        loopBandpass_.reset();
        saturator_.reset();
        dcBlocker_.reset();
        energyFollower_.reset();
        seedNoise_.reset();
        broadbandGain_           = 0.0f;
        bandpassGain_            = 0.0f;
        strikeEnv_              = 0.0f;
        loopEnv_                 = 0.0f;
        loopHoldRemaining_       = 0;
        impulseSamplesRemaining_ = 0;
        pulsePos_                = pulseLen_;
        active_                  = false;
    }

    /// Set the Feedback Amount from a normalized [0,1] host value
    /// (plugin_ids.h kExciterFeedbackAmountId). It sets the sustain: the loop
    /// envelope holds for Amount x kMaxLoopHoldSec, then falls -60 dB in
    /// kMinLoopDecaySec (0) .. kMaxLoopDecaySec (1); it also raises the
    /// regulated loop's gain above the velocity-derived baseline and scales
    /// the broadband loop (0 = off, 1 = kBroadbandLoopGain per mode). Applied
    /// on the next trigger(). SC-008 is preserved because the broadband gain
    /// is capped at kMaxFeedback and the output is tanh-bounded and clamped.
    void setFeedbackAmount(float normalized) noexcept
    {
        feedbackDrive_ = std::clamp(normalized, 0.0f, 1.0f);
    }

    /// T4.30 (MB-278): the modal body the loop closes over, read from the
    /// configured bank: its coupled-form coefficients (epsilon, radius), input
    /// gains and output gain. The voice calls it at note-on (before trigger(),
    /// selectMode = true) and again every time it pushes new modes into the
    /// bank during the note (pitch envelope, tension glide, morph, live edits;
    /// selectMode = false). Sets
    /// - the broadband loop's normalisation: the largest gain any mode closes
    ///   around the loop for a unit exciter gain (the resonator's gain at its
    ///   own frequency x |input gain| x output gain x the saturator's slope).
    ///   It is re-read on every push because the modes' radii move with their
    ///   frequencies: a pitch envelope that settles an octave lower raises the
    ///   strongest mode's gain about fourfold, and a gain read only at note-on
    ///   would let the broadband loop pass unity there;
    /// - the regulated mode: at note-on, the mode at or above kLoopModeFloorHz
    ///   x kLoopModeFloorReach with the largest resonator gain x |input gain|
    ///   (the strongest mode below it when the body has none above it); later
    ///   pushes retune the bandpass to that same mode's new frequency.
    /// Without a call (the exciter on its own) the loop uses a unit body and a
    /// kDefaultLoopModeHz mode; a body with no modes (the String waveguide)
    /// gets no broadband loop and that default mode.
    void setLoopBody(const float* epsilon, const float* radius, const float* inputGain,
                     int numModes, float outputGain, bool selectMode) noexcept
    {
        float peak      = 0.0f;
        float bestScore = -1.0f;
        int   best      = -1;
        for (int k = 0; k < numModes; ++k)
        {
            const float score = modeLoopGain(epsilon[k], radius[k])
                                * std::fabs(inputGain[k]);
            if (!(score > 0.0f))
                continue;
            peak = std::max(peak, score);
            if (selectMode)
            {
                // At or above the floor <=> pole angle >= floor angle.
                const float ranked = poleCos(epsilon[k], radius[k]) <= floorCos_
                    ? score : score * 1.0e-3f;
                if (ranked > bestScore)
                {
                    bestScore = ranked;
                    best      = k;
                }
            }
        }
        if (selectMode)
            loopModeIndex_ = best;
        bodyLoopPeak_ = peak * std::fabs(outputGain) * kSaturatorDrive;

        loopModeHz_ = kDefaultLoopModeHz;
        if (loopModeIndex_ >= 0 && loopModeIndex_ < numModes && epsilon[loopModeIndex_] > 0.0f)
        {
            const float w = std::acos(poleCos(epsilon[loopModeIndex_], radius[loopModeIndex_]));
            loopModeHz_ = std::clamp(
                w * static_cast<float>(sampleRate_) / (2.0f * std::numbers::pi_v<float>),
                20.0f, 0.45f * static_cast<float>(sampleRate_));
        }

        // A push during the note takes effect at once: the loop must stay
        // below unity on the body as it is now.
        if (active_)
        {
            broadbandGain_ = broadbandGainFor(bodyLoopPeak_);
            loopBandpass_.setCutoff(loopModeHz_);
        }
    }

    /// T2.23 (MB-025): this hit's noise seed (hit_seed.h); the next trigger()
    /// re-seeds the strike noise from it. Without one the noise runs on.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        hitSeed_    = seed ^ 0xFEEDu;
        hasHitSeed_ = true;
    }

    void trigger(float velocity) noexcept
    {
        if (hasHitSeed_)
        {
            seedNoise_.setSeed(hitSeed_);
            seedNoise_.reset();
        }

        velocity        = std::clamp(velocity, 0.0f, 1.0f);
        broadbandGain_  = broadbandGainFor(bodyLoopPeak_);
        bandpassGain_   = kLoopBandpassGain * (velocity + feedbackDrive_ * (1.0f - velocity));
        loopBandpass_.setCutoff(loopModeHz_);
        loopBandpass_.snapToTarget();
        strikeEnv_       = velocity;
        loopEnv_         = 1.0f;
        loopHoldRemaining_ = static_cast<int>(
            feedbackDrive_ * kMaxLoopHoldSec * static_cast<float>(sampleRate_));
        loopCoeff_       = decayCoeffFor(
            kMinLoopDecaySec + feedbackDrive_ * (kMaxLoopDecaySec - kMinLoopDecaySec));
        energyThreshold_ = kEnergyThreshold * velocity;
        // FR-016 / SC-004: velocity drives spectral content — open the lowpass
        // as velocity rises so the centroid ratio clears 2.0 between v=0.23
        // and v=1.0.
        const float cutoff = cutoffForVelocity(velocity); // ~400→10 kHz
        filter_.setCutoff(cutoff);
        filter_.snapToTarget();
        seedNoiseGain_ = kStrikeNoiseLevel * seedRateGain_.at(velocity);

        // A click 2 samples long at 48 kHz and the coherent pulse at the start
        // of the strike. T2.13 (MB-024): the click's length is set in time and
        // scaled so its area is the same at every rate (exactly 2 samples at
        // scale 1 at 48 kHz).
        const double clickExact = 2.0 * sampleRate_ / kLevelCalibrationSampleRate;
        impulseSamplesRemaining_ = std::max(1, static_cast<int>(std::lround(clickExact)));
        impulseScale_ = sampleRate_ == kLevelCalibrationSampleRate
            ? 1.0f
            : static_cast<float>(clickExact / static_cast<double>(impulseSamplesRemaining_));
        pulsePos_ = 0;
        active_ = velocity > 0.0f;
    }

    /// T4.13 (MB-229): the strike level DrumVoice scales the parallel noise
    /// layer by. The closed loop is a sustained drive whose level has no
    /// closed form in velocity (the regulator holds the body at a threshold
    /// that scales with velocity), so this returns 1: the layer keeps its
    /// former law (the amp envelope's velocity only).
    [[nodiscard]] static float strikeLevel(float /*velocity*/) noexcept
    {
        return 1.0f;
    }

    void release() noexcept
    {
        // No sustain stage; both envelopes decay on their own.
    }

    [[nodiscard]] float process(float bodyFeedback) noexcept
    {
        if (!active_)
            return 0.0f;

        // Sanitize non-finite body feedback BEFORE it reaches the energy
        // follower. A closed feedback loop can emit NaN/Inf under sustained
        // drive; the RMS EnvelopeFollower does not validate its input, so a
        // single bad sample would poison its smoothing state permanently (NaN
        // survives flushDenormal, and an Inf becomes Inf*0 = NaN downstream)
        // and silently disable the energy regulator for the life of the voice.
        // isNonFinite() lives in a -fno-fast-math TU because an inline check
        // would be folded away under the SDK's global -ffast-math
        // (-ffinite-math-only) -- see dsp/float_guard.h.
        if (Membrum::DSP::isNonFinite(bodyFeedback))
            bodyFeedback = 0.0f;

        // Loop: the body's regulated mode, held near energyThreshold_ (the
        // gain falls from 1 at the threshold to 0 at twice it), plus the
        // sub-unity broadband loop, both faded by the loop envelope Feedback
        // Amount sets.
        const float bp = loopBandpass_.process(bodyFeedback);
        const float energy = energyFollower_.processSample(bp < 0.0f ? -bp : bp);
        const float energyGain = std::clamp(
            2.0f - energy / std::max(energyThreshold_, 1.0e-6f), 0.0f, 1.0f);
        float raw = (bodyFeedback * broadbandGain_ + bp * bandpassGain_ * energyGain) * loopEnv_;

        // Strike: noise, a short click (2 samples at 48 kHz) and a coherent pulse under the
        // fixed strike envelope, never gated by the loop, so the note's strike
        // is the probed strike.
        raw += seedNoise_.process() * strikeEnv_ * seedNoiseGain_;
        if (impulseSamplesRemaining_ > 0)
        {
            raw += strikeEnv_ * impulseScale_;
            --impulseSamplesRemaining_;
        }
        if (pulsePos_ < pulseLen_)
        {
            const float ph = static_cast<float>(pulsePos_) / static_cast<float>(pulseLen_);
            raw += kStrikePulseLevel * strikeEnv_ * 0.5f
                 * (1.0f - std::cos(2.0f * std::numbers::pi_v<float> * ph));
            ++pulsePos_;
        }
        const float filtered = filter_.process(raw);
        const float saturated = saturator_.process(filtered);
        float out = dcBlocker_.process(saturated);

        // Hard safety rail: final |out| ≤ 1.0 regardless of what the chain
        // produced (SC-008), even across sample-rate changes and under
        // extreme body feedback.
        out = std::min(out, 1.0f);
        out = std::max(out, -1.0f);

        strikeEnv_ *= strikeCoeff_;
        if (loopHoldRemaining_ > 0)
            --loopHoldRemaining_;
        else
            loopEnv_ *= loopCoeff_;
        if (strikeEnv_ < 0.001f && loopEnv_ < 0.001f)
        {
            active_ = false;
        }
        return out;
    }

    [[nodiscard]] bool isActive() const noexcept { return active_; }

private:
    // Per-sample multiplier that takes an envelope to -60 dB in `seconds`.
    [[nodiscard]] float decayCoeffFor(float seconds) const noexcept
    {
        return std::exp(-6.9078f / (seconds * static_cast<float>(sampleRate_)));
    }

    // Cosine of the pole angle of the bank's coupled-form mode
    // s' = R(s + e c) + x, c' = R(c - e s'): its poles solve
    // z^2 - (2R - R^2 e^2) z + R^2 = 0, so they sit at radius R and angle
    // theta with cos(theta) = 1 - R e^2 / 2.
    [[nodiscard]] static float poleCos(float e, float r) noexcept
    {
        return std::clamp(1.0f - 0.5f * r * e * e, -1.0f, 1.0f);
    }

    // The mode's gain from the bank input to its output at its own pole
    // angle: H(z) = z (z - R) / ((z - R e^{j theta})(z - R e^{-j theta})), so
    // |H| = |e^{j theta} - R| / ((1 - R) |e^{j theta} - R e^{-j theta}|).
    // 0 for an inactive mode. Square-root arguments are clamped at their
    // domain edge (fast-math).
    [[nodiscard]] static float modeLoopGain(float e, float r) noexcept
    {
        if (!(e > 0.0f) || !(r > 0.0f))
            return 0.0f;
        const float c   = poleCos(e, r);
        const float num = std::sqrt(std::max(1.0f - 2.0f * r * c + r * r, 0.0f));
        const float den = std::max(1.0f - r, 1.0e-7f)
            * std::sqrt(std::max(1.0f - 2.0f * r * (2.0f * c * c - 1.0f) + r * r, 1.0e-12f));
        return num / den;
    }

    // Strike lowpass cutoff: velocity opens it ~400 Hz -> 10 kHz (FR-016 / SC-004).
    [[nodiscard]] static float cutoffForVelocity(float velocity) noexcept
    {
        return 400.0f * std::pow(25.0f, velocity);
    }

    // Broadband loop gain for a body whose strongest mode closes the loop
    // with gain `bodyPeak` per unit exciter gain: Amount x kBroadbandLoopGain
    // on that mode (below unity), capped at kMaxFeedback.
    [[nodiscard]] float broadbandGainFor(float bodyPeak) const noexcept
    {
        return bodyPeak > 0.0f
            ? std::min(feedbackDrive_ * kBroadbandLoopGain / bodyPeak, kMaxFeedback)
            : 0.0f;
    }

    Krate::DSP::SVF              filter_{};
    Krate::DSP::SVF              loopBandpass_{};
    Krate::DSP::TanhADAA         saturator_{};
    Krate::DSP::DCBlocker        dcBlocker_{};
    Krate::DSP::EnvelopeFollower energyFollower_{};
    Krate::DSP::NoiseOscillator  seedNoise_{};
    // T2.13 (MB-024): the strike noise's sample-rate factor over velocity.
    LevelCalibration::RateGainCurve<17> seedRateGain_{};
    double sampleRate_              = 44100.0;
    float  broadbandGain_           = 0.0f;
    float  bandpassGain_            = 0.0f;
    // The body the loop closes over (setLoopBody); body-config state, kept
    // across reset() like feedbackDrive_.
    float  bodyLoopPeak_            = 1.0f;
    float  loopModeHz_              = kDefaultLoopModeHz;
    int    loopModeIndex_           = -1;   // the regulated mode, chosen at note-on
    float  floorCos_                = 1.0f; // cos of the reached floor's angle (prepare)
    // User Feedback Amount [0,1]. Persists across reset()/retrigger (it is a
    // host parameter, not voice state); ExciterBank replays it after a
    // variant swap.
    float  feedbackDrive_           = 0.0f;
    float  strikeEnv_               = 0.0f;
    float  strikeCoeff_             = 0.0f;
    float  loopEnv_                 = 0.0f;
    float  loopCoeff_               = 0.0f;
    float  energyThreshold_         = 0.0f;
    int    loopHoldRemaining_       = 0;
    int    impulseSamplesRemaining_ = 0;
    float  impulseScale_            = 1.0f; // strike click area per sample (T2.13)
    float  seedNoiseGain_           = kStrikeNoiseLevel; // x the rate factor (T2.13)
    int    pulseLen_                = 1;
    int    pulsePos_                = 1;
    bool   active_                  = false;
    std::uint32_t hitSeed_          = 0;      // T2.23: setHitSeed() value ^ 0xFEED
    bool   hasHitSeed_              = false;
};

} // namespace Membrum
