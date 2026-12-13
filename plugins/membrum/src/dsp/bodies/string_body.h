#pragma once

// ==============================================================================
// StringBody -- Phase 2 (data-model.md §3.6)
// ==============================================================================
// Owns a Krate::DSP::WaveguideString. Ignores the shared ModalResonatorBank
// entirely (FR-023, first body model to break out of the shared bank).
//
// The waveguide lifecycle used here is:
//   configureForNoteOn()
//     -> setFrequency / setDecay / setHighFrequencyDecay / setPickPosition
//     -> noteOn(f0, velocity)  (initializes delay-line lengths + loop state;
//                               f0 = the pitch envelope's start when it is
//                               active, else the mapper's f0)
//   retune(pitchHz)            (pitch envelope: WaveguideString::retune moves
//                               the loop length while it rings, T4.3 / MB-210)
// T2.11 (MB-035, MB-212): noteOn writes its noise burst at the note's
// velocity (setNoteVelocity, handed in by DrumVoice before the body is
// configured), and the burst and the exciter's signal both enter the loop
// scaled by kStringLoopHeadroom, so a full-velocity strike keeps the loop
// junction below the waveguide's in-loop soft clip: the loop stays linear and
// the clip is a safety rail only. DrumVoice measures the strike peak and sets
// outputGain_ so the String body peaks at kBodyHeadroom like every modal body
// (MB-175, MB-221).
// ==============================================================================

#include "../exciters/friction_exciter.h"
#include "../voice_common_params.h"
#include "string_mapper.h"

#include <krate/dsp/processors/modal_resonator_bank.h>
#include <krate/dsp/processors/waveguide_string.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Membrum {

struct StringBody
{
    Krate::DSP::WaveguideString string_;

    /// WaveguideString::getControlEnergy() is a one-pole (5 ms) average of the
    /// squared output, i.e. a mean square. -100 dBFS RMS is an amplitude of
    /// 10^(-100/20) = 1e-5, whose square is 1e-10.
    static constexpr float kSilentEnergy = 1.0e-10f;

    /// How long the control energy must stay below kSilentEnergy before the
    /// body counts as silent: longer than the follower's ripple (half a period
    /// of the string, 25 ms at the 20 Hz floor of StringMapper, 6.25 ms at the
    /// 80 Hz a Size of 1 maps to), so a ripple trough never reads as silence.
    static constexpr float kSilentRunMs = 20.0f;

    /// Consecutive samples whose control energy stayed below kSilentEnergy,
    /// capped at silentRunSamples_. Voice retirement reads it once per host
    /// block (MB-106, MB-160, T1.13 / MB-052): counted per sample, the run
    /// starts at the same sample whatever the block size, so the silence
    /// decision is reached at the first block end past one fixed voice time.
    /// (A per-block maximum needed a whole silent block, which put block-64
    /// and block-1024 retirement up to two 1024-sample blocks apart.)
    int quietRun_         = 0;
    int silentRunSamples_ = 960;

    /// T2.23 (MB-025): setHitSeed() value ^ 0x5791 (the waveguide burst seed).
    std::uint32_t hitSeed_    = 0;
    bool          hasHitSeed_ = false;

    /// T2.11 (MB-212): scale of everything fed into the waveguide loop (the
    /// noteOn burst and the external excitation). WaveguideString writes a
    /// burst of RMS velocity x excitationGain_ (about 1.4 at 80 Hz, peaks near
    /// 4) and soft-clips the loop junction at 1.0; at 0.25 that peak sat on
    /// the clip. The loop is linear, so the scale is exact and outputGain_
    /// (the strike normalisation) restores the level. Chosen so a
    /// velocity-1 Impulse strike at Size 1 (80 Hz, the hottest loop) stays
    /// linear within -40 dB ("String body: velocity scales the string and the
    /// loop stays linear"). T9.60: above 44.1 kHz WaveguideString resamples
    /// its 44.1 kHz burst band-limited, which carries the burst's inter-sample
    /// peak that 44.1 kHz's own samples miss (0.25 left about 2 % of room at
    /// 44.1 kHz and clipped the 48 and 88.2 kHz loops); 0.24 leaves room for
    /// that peak at every rate from 44.1 to 192 kHz.
    static constexpr float kStringLoopHeadroom = 0.24f;

    /// Velocity of the next noteOn's burst (DrumVoice sets it, clamped to
    /// [0, 1], before configureForNoteOn).
    float noteVelocity_ = 1.0f;

    /// T4.38: whether the noteOn burst follows the bow's brightness
    /// (setBowBrightness).
    bool bowBrightness_ = false;

    /// Strike-normalisation gain on the body output (DrumVoice: kBodyHeadroom
    /// over the measured strike peak).
    float outputGain_ = 1.0f;

    /// T4.3 (MB-210): pitch the next noteOn starts at, in Hz; 0 = the
    /// mapper's f0 (800 * 0.1^size). DrumVoice sets the pitch envelope's
    /// start here while the envelope is active, so the loop length and the
    /// pick-position comb of the noteOn burst are laid out for the pitch the
    /// note really starts at.
    float noteOnPitchHz_ = 0.0f;

    /// T4.3 (MB-210): pitch of the last retune() that reached the waveguide
    /// (set by configureForNoteOn to the noteOn pitch).
    float lastRetuneHz_ = 0.0f;

    /// Smallest pitch move retune() passes on: 0.1 cent, as a log2 ratio.
    static constexpr float kRetuneMinLog2 = 0.1f / 1200.0f;

    void setNoteVelocity(float velocity) noexcept
    {
        noteVelocity_ = std::clamp(velocity, 0.0f, 1.0f);
    }

    /// Fix plan T4.38 (Q7, user ruling 2026-11-27): on a bowed string
    /// (DrumVoice sets this for the Friction exciter) the noteOn burst takes
    /// the bow's velocity brightness: its lowpass sits at the bow's bandpass
    /// centre (FrictionExciter::brightnessCutoffHz), capped at the burst's
    /// own FR-014 cutoff. The burst is the String's whole audible
    /// excitation (the bow drives the loop about 60 dB below it), so with a
    /// fixed 5 kHz burst the bowed String read the same brightness at every
    /// velocity (centroid ratio v127 / v30 1.000) and the bow's brightness
    /// never reached the output. At velocity >= 0.843 the cap holds and the
    /// burst is the plain one.
    void setBowBrightness(bool on) noexcept { bowBrightness_ = on; }

    /// The burst cutoff a noteOn at `velocity` uses on a bowed string.
    [[nodiscard]] static float bowBurstLowpassHz(float velocity) noexcept
    {
        return std::min(FrictionExciter::brightnessCutoffHz(velocity),
                        Krate::DSP::WaveguideString::kDefaultBurstLowpassHz);
    }

    void setNoteOnPitch(float pitchHz) noexcept
    {
        noteOnPitchHz_ = (pitchHz > 0.0f) ? pitchHz : 0.0f;
    }

    /// T4.3 (MB-210): move the string's pitch while it rings. A waveguide's
    /// pitch is its loop length (J.O. Smith, Physical Audio Signal
    /// Processing, "Extended Karplus-Strong Algorithm": the delay line plus
    /// the tuning allpass), so this goes through WaveguideString::retune,
    /// which resets the loop length from the exact delay budget and keeps the
    /// loop ringing. setFrequency() only re-targets the frequency smoother,
    /// which feeds nothing but the loss gain rho: the loop stayed at its
    /// noteOn pitch and rho, computed for the new pitch, decayed it 6x too
    /// fast on an 800 -> 100 Hz sweep. snapSmoothers() then keeps rho matched
    /// to the real loop period (rho = 0.001^(P T / t60), J.O. Smith,
    /// REALSIMPLE "One-Zero String Damping Filter") instead of gliding toward
    /// it over the smoother's 20 ms; the caller steps on its own control
    /// grid. A move under 0.1 cent is skipped (a retune costs a few
    /// transcendentals).
    void retune(float pitchHz) noexcept
    {
        if (!(pitchHz > 0.0f))
            return;
        if (lastRetuneHz_ > 0.0f
            && std::abs(std::log2(pitchHz / lastRetuneHz_)) < kRetuneMinLog2)
            return;
        string_.retune(pitchHz);
        string_.snapSmoothers();
        lastRetuneHz_ = pitchHz;
    }

    void setOutputGain(float gain) noexcept { outputGain_ = gain; }

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        string_.prepare(sampleRate);
        // T4.2 (MB-208, MB-211): read the loop through the first-order
        // allpass and tune it with the exact budget. The default linear read
        // damped the upper partials by an amount set by the loop length's
        // fraction of a sample (Material 1's 10th harmonic rang 0.11-0.16 s
        // instead of 4 s at most f0 near 800 Hz) and left large Sizes up to
        // +12 cents sharp of 800 * 0.1^size.
        string_.setLoopInterpolation(
            Krate::DSP::WaveguideString::LoopInterpolation::Allpass);
        string_.prepareVoice(voiceId);
        silentRunSamples_ = static_cast<int>(
            std::lround(static_cast<double>(kSilentRunMs) * 0.001 * sampleRate));
        quietRun_ = 0;
    }

    void reset(Krate::DSP::ModalResonatorBank& /*sharedBank*/) noexcept
    {
        string_.silence();
        quietRun_ = 0;
    }

    /// True once the control energy has stayed below kSilentEnergy for
    /// kSilentRunMs.
    [[nodiscard]] bool isSilent() const noexcept
    {
        return quietRun_ >= silentRunSamples_;
    }

    /// Re-arm to the post-prepare state when BodyBank selects this body again
    /// (audio thread, no allocation): silence the loop and re-seed the
    /// waveguide RNG as prepareVoice() did. The smoother configuration and
    /// energy-follower coefficients prepare() set are never changed, and
    /// noteOn() snaps the smoothers.
    void restart(std::uint32_t voiceId) noexcept
    {
        string_.silence();
        string_.prepareVoice(voiceId);
        quietRun_ = 0;
    }

    /// T2.23 (MB-025): this hit's noise seed (hit_seed.h); the next
    /// configureForNoteOn() re-seeds the waveguide's burst RNG from it.
    /// Without one the RNG runs on from the voice seed.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        hitSeed_    = seed ^ 0x5791u;
        hasHitSeed_ = true;
    }

    void configureForNoteOn(Krate::DSP::ModalResonatorBank& /*sharedBank*/,
                            const VoiceCommonParams& params,
                            float pitchHz) noexcept
    {
        const auto r = Bodies::StringMapper::map(params, pitchHz);
        if (hasHitSeed_)
            string_.prepareVoice(hitSeed_);
        // T4.3 (MB-210): with the pitch envelope active the note starts at
        // the envelope's start pitch (setNoteOnPitch), otherwise at the
        // mapper's f0.
        const float startHz = (noteOnPitchHz_ > 0.0f) ? noteOnPitchHz_ : r.frequencyHz;

        string_.setFrequency(startHz);
        string_.setDecay(r.decayTime);
        // T4.4 (MB-209): HF decay in seconds at 4 kHz, the same at every f0
        // and sample rate (replaces the fixed-S setBrightness).
        string_.setHighFrequencyDecay(r.hfDecayTime, Bodies::StringMapper::kHfRefHz);
        string_.setPickPosition(r.pickPosition);

        // T4.38: a bowed string's burst follows the bow's brightness.
        string_.setNoiseBurstLowpass(
            bowBrightness_ ? bowBurstLowpassHz(noteVelocity_)
                           : Krate::DSP::WaveguideString::kDefaultBurstLowpassHz);
        // Initialize delay lines and loop state at the start frequency, with
        // the noise burst at the note's velocity inside the loop headroom;
        // the exciter then drives the waveguide through processSample.
        string_.noteOn(startHz, noteVelocity_ * kStringLoopHeadroom);
        lastRetuneHz_ = startHz;
        quietRun_ = 0;   // a new note is not silent until its own run is
    }

    // IMPORTANT: IGNORES sharedBank (FR-023, shared-bank isolation contract).
    [[nodiscard]] float processSample(
        Krate::DSP::ModalResonatorBank& /*sharedBank*/,
        float excitation) noexcept
    {
        return processTracked(excitation);
    }

    /// String body doesn't use the modal bank, so the no-smooth variant is
    /// just the same per-sample call. Symmetric API for the slow-path caller.
    [[nodiscard]] float processSampleNoSmooth(
        Krate::DSP::ModalResonatorBank& /*sharedBank*/,
        float excitation) noexcept
    {
        return processTracked(excitation);
    }

    // Block-rate entry point (Phase 9 SIMD emergency fallback / plan.md §SIMD).
    // WaveguideString has no SIMD block entry, so we loop per-sample. The
    // real win here is that the outer per-sample chain (unnatural + tone
    // shaper + env) can still be block-free of per-sample type dispatch.
    void processBlock(Krate::DSP::ModalResonatorBank& /*sharedBank*/,
                      const float* excitation,
                      float* out,
                      int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
            out[i] = processTracked(excitation[i]);
    }

private:
    [[nodiscard]] float processTracked(float excitation) noexcept
    {
        const float y = string_.process(excitation * kStringLoopHeadroom);
        quietRun_ = (string_.getControlEnergy() < kSilentEnergy)
                        ? std::min(quietRun_ + 1, silentRunSamples_)
                        : 0;
        return y * outputGain_;
    }
};

} // namespace Membrum
