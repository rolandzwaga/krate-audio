#pragma once

// ==============================================================================
// ClapExciter -- multi-burst broadband noise excitation for a hand clap.
// ==============================================================================
// A hand clap read as "clap" (not "mallet/metal") requires an aperiodic
// multi-impulse excitation: 3-4 rapid broadband noise bursts spaced ~8-12 ms
// apart (the "several hands not quite in sync" flam), followed by a diffuse
// room tail. This exciter models the burst TRAIN (the classic TR-808/909 comb
// re-trigger); the diffuse tail is supplied downstream by the voice's parallel
// NoiseLayer. Signal path per sample:
//   NoiseOscillator (White) -> summed 4-burst raised-cosine/exp envelope
//     -> SVF Lowpass (2200 Hz, Q 1) -> brightness Lowpass (below full velocity)
//
// Burst timing is FIXED (velocity-independent) so the "clap" rhythm is stable
// across dynamics; velocity scales the burst level and opens the brightness
// lowpass for the harder-hit "sharper crack". Onsets carry a mild non-uniform
// jitter (spacings 10/11/12 ms) so the train is aperiodic, not a buzzy comb.
//
// Velocity -> brightness (fix plan T4.33, user ruling on T8.4 2026-11-26,
// Q2 (a)): a Butterworth lowpass (Q 1/sqrt(2)) after the 2200 Hz stage opens
// from 500 Hz at velocity 0 as 500 x 40^v (1.26 kHz at 0.25, 3.16 kHz at
// 0.5, 7.95 kHz at 0.75) and leaves the path at full velocity, so a full clap
// is unchanged. The bare exciter's centroid ratio between velocity 0.23 and
// 1.0 reads 2.20 against SC-004's 2.0 (test_velocity_mapping.cpp; the old
// 1200 + 1000 v cutoff sweep read 1.28). The second stage steepens the
// rolloff above the clap band instead of lowering the clap band itself: a
// single 2-pole lowpass needs about 700 Hz at velocity 0.23 for the same
// ratio, and the voice's NoiseBody then answers the soft bursts with its slow
// low modes, which smears the flam into the tail.
// The stage tilts the burst about kPivotHz (1.4 kHz, inside the 500-2000 Hz
// band where a clap carries its energy, test_clap_acceptance.cpp AC-3): the
// amplitude carries 1 / |H(kPivotHz)| = sqrt(1 + (kPivotHz / fc)^4), so the
// level at the pivot follows strikeLevel() alone at every velocity. The pivot
// is the one that keeps the soft clap's burst heights over its tail on the
// hard clap's (MB-281), measured on the default-kit clap: T4.33 found
// 1.6 kHz on 32-hit means; fix plan T8.7 (user ruling 2026-11-28, Q2 (a))
// re-measured that rule after T4.38 on 64-hit means, where 1.6 kHz left the
// soft clap 5 bursts against the hard clap's 3 and 1.4 kHz reads 3 / 3.
//
// Contract (matches NoiseBurstExciter):
//   - process() returns 0.0 once the last burst has decayed
//   - all state pre-allocated in prepare(); trigger() allocates nothing
//   - trigger() re-seeds the noise from the hit seed (setHitSeed, T2.23 /
//     MB-025) and resets the filters: consecutive hits of a pad differ, and a
//     stolen / choked voice renders what a pristine voice renders for the same
//     pad and hit number. Without a hit seed it re-seeds to the prepare() seed.
// ==============================================================================

#include "dsp/level_calibration.h"

#include <krate/dsp/primitives/noise_oscillator.h>
#include <krate/dsp/primitives/svf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace Membrum {

struct ClapExciter
{
    // 4 bursts: onsets 0/10/21/33 ms (spacings 10,11,12 ms -> aperiodic, in the
    // 8-12 ms target band); relative amplitudes taper ~0/-1/-1.7/-2.5 dB.
    static constexpr int   kNumBursts     = 4;
    static constexpr std::array<float, kNumBursts> kOnsetMs = {0.0f, 10.0f, 21.0f, 33.0f};
    static constexpr std::array<float, kNumBursts> kRelAmp  = {1.0f, 0.90f, 0.82f, 0.75f};
    static constexpr float kBurstDecayMs  = 8.0f;   // per-burst -60 dB span
    static constexpr float kBurstRiseMs   = 0.6f;   // fast attack (<1 ms target)

    // T4.33: the brightness law (file comment).
    static constexpr float kCutoffHz       = 2200.0f;   // the first lowpass (Q 1)
    static constexpr float kSoftCutoffHz   = 500.0f;    // brightness stage at v 0
    static constexpr float kOpenCutoffHz   = 20000.0f;  // its v -> 1 limit
    static constexpr float kBrightQ        = 0.70710678f;
    static constexpr float kPivotHz        = 1400.0f;

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        sampleRate_ = sampleRate;
        noise_.prepare(sampleRate);
        // White noise: warm TR-808 flavour (NOT the +6 dB/oct Violet the hi-hat
        // NoiseBurst uses, which would read as too hissy for a clap).
        noise_.setColor(Krate::DSP::NoiseColor::White);
        noise_.setSeed(0xC1A9u ^ voiceId);
        filter_.prepare(sampleRate);
        // Lowpass at Q 1: the response this exciter has always shipped with. It
        // used to request Bandpass, but the shared SVF's snapToTarget()
        // restored the prepare-time Lowpass mix on every trigger (MB-273), so
        // every hit ran through this Lowpass. Kept so the factory kits stay
        // bit-identical (user ruling T1.26, option A).
        filter_.setMode(Krate::DSP::SVFMode::Lowpass);
        filter_.setResonance(1.0f);   // gentle, no ringing peak (Q~1)
        filter_.setCutoff(kCutoffHz);
        filter_.snapToTarget();
        brightFilter_.prepare(sampleRate);
        brightFilter_.setMode(Krate::DSP::SVFMode::Lowpass);
        brightFilter_.setResonance(kBrightQ);
        brightFilter_.setCutoff(kSoftCutoffHz);
        brightFilter_.snapToTarget();
        // T2.13 (MB-024): the White bursts through the 2200 Hz Lowpass (Q 1)
        // keep their 48 kHz energy at every rate. The brightness stage only
        // removes the band above it; its own rate dependence is left out.
        rateGain_ = LevelCalibration::rateGain(Krate::DSP::NoiseColor::White, sampleRate,
                                               kCutoffHz, 1.0, Krate::DSP::SVFMode::Lowpass);
        reset();
    }

    void reset() noexcept
    {
        noise_.reset();
        filter_.reset();
        brightFilter_.reset();
        brightActive_ = false;
        sampleIdx_    = 0;
        totalSamples_ = 0;
        riseSamples_  = 1;
        decaySamples_ = 1;
        decayK_       = 1.0f;
        amplitude_    = 0.0f;
        for (int k = 0; k < kNumBursts; ++k)
            onsetSamples_[static_cast<std::size_t>(k)] = 0;
        active_ = false;
    }

    /// T2.23 (MB-025): this hit's noise seed (hit_seed.h); the next trigger()
    /// re-seeds the noise from it.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        hitSeed_    = seed ^ 0xC1A9u;
        hasHitSeed_ = true;
    }

    void trigger(float velocity) noexcept
    {
        // Re-seed + reset: the hit seed when one is set, else the prepare() seed.
        if (hasHitSeed_)
            noise_.setSeed(hitSeed_);
        noise_.reset();
        filter_.reset();
        brightFilter_.reset();

        velocity = std::clamp(velocity, 0.0f, 1.0f);
        const float sr = static_cast<float>(sampleRate_);

        riseSamples_  = std::max(1, static_cast<int>(std::lround(kBurstRiseMs  * 1.0e-3f * sr)));
        decaySamples_ = std::max(1, static_cast<int>(std::lround(kBurstDecayMs * 1.0e-3f * sr)));
        decayK_       = 6.9078f / static_cast<float>(decaySamples_);  // ~-60 dB
        const int burstSpan = riseSamples_ + decaySamples_;

        int lastEnd = 0;
        for (int k = 0; k < kNumBursts; ++k)
        {
            onsetSamples_[static_cast<std::size_t>(k)] =
                static_cast<int>(std::lround(kOnsetMs[static_cast<std::size_t>(k)] * 1.0e-3f * sr));
            lastEnd = std::max(lastEnd, onsetSamples_[static_cast<std::size_t>(k)] + burstSpan);
        }
        totalSamples_ = lastEnd;

        // Velocity: overall level 0.2 (soft) -> 1.0 (hard) at the brightness
        // pivot (tiltGain, T4.33), held at its 48 kHz energy at every sample
        // rate (T2.13, MB-024).
        amplitude_ = strikeLevel(velocity) * tiltGain(velocity) * rateGain_;

        // The first stage keeps its cutoff (real 909 / hand-clap spectra peak
        // ~1.5-2.5 kHz; a darker band reads as a muffled thud); brightness
        // rises with velocity through the second stage (T4.33).
        filter_.setCutoff(kCutoffHz);
        filter_.snapToTarget();
        brightActive_ = velocity < 1.0f;
        if (brightActive_)
        {
            brightFilter_.setCutoff(brightCutoffForVelocity(velocity));
            brightFilter_.snapToTarget();
        }

        sampleIdx_ = 0;
        active_    = true;
    }

    /// T4.13 (MB-229): the level a strike at `velocity` delivers, relative to
    /// a full-velocity strike: the burst train's level law, 0.2 + 0.8 v (at
    /// the brightness pivot since T4.33). DrumVoice scales the parallel noise
    /// layer and a NoiseBody's wash by it.
    [[nodiscard]] static float strikeLevel(float velocity) noexcept
    {
        return 0.2f + 0.8f * std::clamp(velocity, 0.0f, 1.0f);
    }

    /// T4.33: the brightness stage's cutoff at `velocity` (below 1; at 1 the
    /// stage is out of the path).
    [[nodiscard]] static float brightCutoffForVelocity(float velocity) noexcept
    {
        return kSoftCutoffHz * std::pow(kOpenCutoffHz / kSoftCutoffHz, velocity);
    }

    /// T4.33: 1 / |H(kPivotHz)| of the brightness stage (a Butterworth
    /// lowpass: |H(f)|^2 = 1 / (1 + (f / fc)^4)). Exactly 1 at full velocity,
    /// by a branch.
    [[nodiscard]] static float tiltGain(float velocity) noexcept
    {
        if (velocity >= 1.0f)
            return 1.0f;
        const float r  = kPivotHz / brightCutoffForVelocity(velocity);
        const float r2 = r * r;
        return std::sqrt(1.0f + r2 * r2);
    }

    void release() noexcept
    {
        // One-shot burst train; release is a no-op (the train finishes on its own).
    }

    [[nodiscard]] float process(float /*bodyFeedback*/) noexcept
    {
        if (sampleIdx_ >= totalSamples_)
        {
            active_ = false;
            return 0.0f;
        }

        // Summed multi-burst envelope: each burst contributes a raised-cosine
        // rise then an exponential decay, gated to its own [onset, onset+span).
        float env = 0.0f;
        for (int k = 0; k < kNumBursts; ++k)
        {
            const int n = sampleIdx_ - onsetSamples_[static_cast<std::size_t>(k)];
            if (n < 0 || n >= riseSamples_ + decaySamples_)
                continue;
            float e;
            if (n < riseSamples_)
            {
                const float t = static_cast<float>(n) / static_cast<float>(riseSamples_);
                e = 0.5f * (1.0f - std::cos(kPi * t));
            }
            else
            {
                e = std::exp(-decayK_ * static_cast<float>(n - riseSamples_));
            }
            env += kRelAmp[static_cast<std::size_t>(k)] * e;
        }

        const float raw = noise_.process() * amplitude_ * env;
        float out = filter_.process(raw);
        if (brightActive_)
            out = brightFilter_.process(out);
        ++sampleIdx_;
        return out;
    }

    [[nodiscard]] bool isActive() const noexcept
    {
        return active_ && sampleIdx_ < totalSamples_;
    }

private:
    static constexpr float kPi = std::numbers::pi_v<float>;

    Krate::DSP::NoiseOscillator noise_{};
    Krate::DSP::SVF             filter_{};
    Krate::DSP::SVF             brightFilter_{};
    double sampleRate_   = 44100.0;
    float  rateGain_     = 1.0f;
    int    sampleIdx_    = 0;
    int    totalSamples_ = 0;
    int    riseSamples_  = 1;
    int    decaySamples_ = 1;
    float  decayK_       = 1.0f;
    float  amplitude_    = 0.0f;
    std::array<int, kNumBursts> onsetSamples_{};
    bool   active_       = false;
    bool   brightActive_ = false;
    std::uint32_t hitSeed_    = 0;      // T2.23: setHitSeed() value ^ 0xC1A9
    bool          hasHitSeed_ = false;
};

} // namespace Membrum
