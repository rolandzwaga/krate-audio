#pragma once

// ==============================================================================
// NoiseBurstExciter -- Phase 2 (data-model.md §2.3, FR-012) + Phase 7 fix.
// ==============================================================================
// A short broadband noise burst filtered by an SVF:
//   NoiseOscillator (Layer 1, per-sample) → raised-cosine envelope → SVF
//
// Phase 7 fixes:
//   (1) `setContactMs(ms)` now actually plumbs `PadConfig::noiseBurstDuration`
//       through to the exciter (previously stored and never read).
//   (2) Envelope switched from linear decay to asymmetric raised-cosine rise
//       + exponential decay, matching published impact models and the
//       `ClickLayer` sibling component.
//
// Velocity mapping (FR-012):
//   burst duration  = contactMs * (1.2 - 0.4 * velocity)
//                     (harder strikes are slightly shorter)
//   SVF cutoff      = 800 * 12^velocity  (kept for FR-016/SC-004)
//   burst amplitude = 0.2 + 0.8 * velocity
//
// NOTE: Uses Krate::DSP::NoiseOscillator (Layer 1, per-sample) NOT
//       NoiseGenerator (Layer 2, block-oriented) — see research.md §2.
//
// Contract:
//   - process() returns 0.0 when burst is done
//   - All state pre-allocated in prepare()
//   - Retrigger safe (no allocation, resets envelope)
//
// Oversampling (fix plan T4.39, user ruling Q1 (A), 2026-11-27): below
// kOversampleBelowRate (88.2 kHz) the burst (noise, envelope and SVF) runs at
// twice the host rate and a polyphase IIR halfband decimator brings it back
// to the host rate. The SVF's bilinear (TPT) response is pulled toward its
// zero at the host Nyquist, so at 48 kHz the burst lost its top octave
// against a 96 kHz render, and the body it strikes rang that much less there
// (Latin Perc 55 / 56, NoiseBurst into NoiseBody: about 6 dB in 11-22 kHz at
// 96 kHz against 48 kHz, T4.39's stage captures). At twice the rate the burst
// is the one a 96 kHz render plays. At 88.2 kHz and above it runs at the
// host rate, as before.
//
// Resampling (T9.70, RULE-1211-T959-NOISEBURST-EXCITER-RATE): above
// kResampledBurstRate (96 kHz) the burst runs at 96 kHz, the rate a 48 kHz and
// a 96 kHz render run it at, and a StreamingResampler brings it to the host
// rate (as ClickLayer does from 48 kHz, T9.59). Run at 176.4 or 192 kHz, the
// SVF's bilinear response held more of the burst near 12-24 kHz than at
// 96 kHz, and the level calibration, which holds the burst's total power,
// took that from the band that drives the body's modes: the strike read
// -0.5 dB and its body modes up to -0.7 dB against 48 kHz, so the rate-exact
// click and noise layers weighed more (256-hit centroid -1.3 % of the -1.7 %
// left at 192 kHz after the body fix). Up to 96 kHz nothing changes (a branch).
// ==============================================================================

#include "dsp/level_calibration.h"

#include <krate/dsp/core/noise_color.h>
#include <krate/dsp/primitives/noise_oscillator.h>
#include <krate/dsp/primitives/polyphase_halfband_oversampler.h>
#include <krate/dsp/primitives/streaming_resampler.h>
#include <krate/dsp/primitives/svf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace Membrum {

struct NoiseBurstExciter
{
    /// T4.39: host rates below this run the burst at twice the rate.
    static constexpr double kOversampleBelowRate = 88200.0;
    /// T9.70: host rates above this run the burst at this rate (the rate a
    /// 48 kHz and a 96 kHz render run it at) and resample it to the host rate.
    static constexpr double kResampledBurstRate = 2.0 * kLevelCalibrationSampleRate;

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        // T4.39: the burst runs at the internal rate (twice the host rate
        // below kOversampleBelowRate); sampleRate_ is that rate.
        oversampled_ = sampleRate < kOversampleBelowRate;
        sampleRate_ = oversampled_ ? 2.0 * sampleRate : sampleRate;
        // T9.70: above kResampledBurstRate the burst runs at that rate and is
        // resampled to the host rate (see the banner).
        resampled_ = sampleRate > kResampledBurstRate;
        if (resampled_)
            sampleRate_ = kResampledBurstRate;
        hostRate_ = sampleRate;
        decimator_.setFactor(2);
        noise_.prepare(sampleRate_);
        // Violet noise (+6 dB/oct) has the highest spectral centroid of all
        // colors — chosen to guarantee NoiseBurst dominates the upper spectrum
        // compared to ImpactExciter transients (US1-3).
        noise_.setColor(Krate::DSP::NoiseColor::Violet);
        noise_.setSeed(0xB357u ^ voiceId);
        filter_.prepare(sampleRate_);
        // Lowpass (Q 2, a mild resonant peak at the cutoff): the response this
        // exciter has always shipped with. It used to request Bandpass, but the
        // shared SVF's snapToTarget() restored the prepare-time Lowpass mix on
        // every trigger (MB-273), so every hit ran through this Lowpass. Kept
        // so the factory kits stay bit-identical (user ruling T1.26, option A);
        // the velocity-driven cutoff still moves the centroid (FR-016/SC-004).
        filter_.setMode(Krate::DSP::SVFMode::Lowpass);
        filter_.setResonance(2.0f);
        filter_.setCutoff(2000.0f);
        filter_.snapToTarget();
        // T2.13 (MB-024): the Violet burst through this Lowpass (Q 2) at the
        // velocity's cutoff keeps its 48 kHz energy at every rate (T4.39: at
        // the internal rate).
        rateGain_.build(Krate::DSP::NoiseColor::Violet, sampleRate_, 2.0,
                        Krate::DSP::SVFMode::Lowpass, cutoffForVelocity);
        // T9.70: allocates the kernel and history here, never on a trigger.
        if (resampled_)
        {
            resampler_.prepare(sampleRate_, sampleRate, 1);
            latencyOutputs_ = static_cast<int>(std::llround(resampler_.latencySamples()));
        }
        reset();
    }

    void reset() noexcept
    {
        noise_.reset();
        filter_.reset();
        decimator_.reset();
        sampleIdx_   = 0;
        burstTotal_  = 0;
        riseSamples_ = 0;
        decayK_      = 1.0f;
        amplitude_   = 0.0f;
        active_      = false;
        hostIdx_        = 0;  // T9.70
        hostBurstTotal_ = 0;
        if (resampled_)
            resampler_.reset();
    }

    /// Phase 7: plumb PadConfig::noiseBurstDuration (normalized 0..1) into
    /// the burst length. Values are denormalized to [2, 15] ms per the UI
    /// labelling. Called by the Processor before each noteOn; velocity then
    /// modulates the cached contact time downwards for harder strikes.
    void setContactMs(float normalized) noexcept
    {
        const float clamped = std::clamp(normalized, 0.0f, 1.0f);
        contactMsCached_ = 2.0f + clamped * 13.0f;  // [2, 15] ms
    }

    /// T2.23 (MB-025): this hit's noise seed (hit_seed.h); the next trigger()
    /// re-seeds the noise from it. Without one the noise runs on across hits.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        hitSeed_    = seed ^ 0xB357u;
        hasHitSeed_ = true;
    }

    void trigger(float velocity) noexcept
    {
        if (hasHitSeed_)
        {
            noise_.setSeed(hitSeed_);
            noise_.reset();
        }

        velocity = std::clamp(velocity, 0.0f, 1.0f);

        // Phase 7: honor the configured contact time and shorten slightly for
        // harder strikes (factor 1.2 -> 0.8 across velocity).
        const float durationMs = std::max(0.5f, contactMsCached_ * (1.2f - 0.4f * velocity));
        const float samplesF   = durationMs * 1e-3f * static_cast<float>(sampleRate_);
        burstTotal_  = std::max(2, static_cast<int>(std::lround(samplesF)));
        riseSamples_ = std::max(1, burstTotal_ / 5);  // 20% raised-cosine rise
        const int decaySamples = std::max(1, burstTotal_ - riseSamples_);
        // ~ -60 dB over the decay span.
        decayK_ = 6.9078f / static_cast<float>(decaySamples);
        sampleIdx_ = 0;

        // Lowpass cutoff: velocity 0.23 → ~1400 Hz, velocity 1.0 → 9600 Hz.
        // Wide range ensures the centroid ratio clears the SC-004 threshold
        // (≥ 2.0) and the overall centroid beats an Impulse transient.
        const float cutoff = cutoffForVelocity(velocity); // 800 → 9600
        filter_.setCutoff(cutoff);
        filter_.snapToTarget();

        // Amplitude: 0.2 (soft) → 1.0 (hard), held at its 48 kHz energy at
        // every sample rate (T2.13, MB-024).
        amplitude_ = (0.2f + 0.8f * velocity) * rateGain_.at(velocity);

        active_ = true;

        // T9.70: the burst at the host rate lasts as long in ms; the
        // resampler's first latencyOutputs_ outputs (its latency) are taken
        // off here, so the host-rate burst starts at the trigger (as
        // ClickLayer does, T9.59).
        if (resampled_)
        {
            hostBurstTotal_ = std::max(2, static_cast<int>(std::lround(
                                              durationMs * 1e-3f * static_cast<float>(hostRate_))));
            hostIdx_ = 0;
            resampler_.reset();
            for (int i = 0; i < latencyOutputs_; ++i)
                (void)nextResampled();
        }
    }

    /// T4.13 (MB-229): the level a strike at `velocity` delivers, relative to
    /// a full-velocity strike: the burst amplitude law above, 0.2 + 0.8 v.
    /// DrumVoice scales the parallel noise layer by it.
    [[nodiscard]] static float strikeLevel(float velocity) noexcept
    {
        return 0.2f + 0.8f * std::clamp(velocity, 0.0f, 1.0f);
    }

    void release() noexcept
    {
        // Burst has no sustain phase; release is a no-op.
    }

    [[nodiscard]] float process(float /*bodyFeedback*/) noexcept
    {
        // T9.70: above kResampledBurstRate, the burst resampled.
        if (resampled_)
        {
            if (hostIdx_ >= hostBurstTotal_)
            {
                active_ = false;
                return 0.0f;
            }
            ++hostIdx_;
            return nextResampled();
        }
        if (sampleIdx_ >= burstTotal_)
        {
            active_ = false;
            return 0.0f;
        }
        if (!oversampled_)
            return step();
        // T4.39: two steps at twice the host rate, decimated. Sized for the decimator's
        // kMaxFactor: its factor-4 branch, which never runs here, reads 4 (GCC -Warray-bounds).
        std::array<float, Krate::DSP::PolyphaseHalfbandOversampler::kMaxFactor> twoX{};
        twoX[0] = step();
        twoX[1] = step();
        return decimator_.downsample(twoX.data());
    }

    [[nodiscard]] bool isActive() const noexcept
    {
        if (resampled_)  // T9.70
            return active_ && hostIdx_ < hostBurstTotal_;
        return active_ && sampleIdx_ < burstTotal_;
    }

    /// T4.39: true when the burst runs at twice the host rate.
    [[nodiscard]] bool isOversampled() const noexcept { return oversampled_; }

private:
    static constexpr float kPi = std::numbers::pi_v<float>;

    /// One sample of the burst at the internal rate (0 past its end).
    [[nodiscard]] float step() noexcept
    {
        if (sampleIdx_ >= burstTotal_)
            return 0.0f;
        float env;
        if (sampleIdx_ < riseSamples_)
        {
            const float t = static_cast<float>(sampleIdx_) / static_cast<float>(riseSamples_);
            env = 0.5f * (1.0f - std::cos(kPi * t));
        }
        else
        {
            const int k = sampleIdx_ - riseSamples_;
            env = std::exp(-decayK_ * static_cast<float>(k));
        }
        const float raw = noise_.process() * amplitude_ * env;
        const float out = filter_.process(raw);

        ++sampleIdx_;
        return out;
    }

    [[nodiscard]] static float cutoffForVelocity(float velocity) noexcept
    {
        return 800.0f * std::pow(12.0f, velocity);
    }

    /// T9.70: one host-rate output of the resampled burst, feeding the
    /// resampler burst samples until it completes one (each output needs at
    /// most two of them above kResampledBurstRate; the bound only guards the
    /// loop).
    [[nodiscard]] float nextResampled() noexcept
    {
        float y = 0.0f;
        if (resampler_.process(nullptr, 0, &y, 1) == 1)
            return y;
        for (int i = 0; i < kMaxInputsPerOutput; ++i)
        {
            const float x = step();
            if (resampler_.process(&x, 1, &y, 1) == 1)
                return y;
        }
        return 0.0f;
    }
    static constexpr int kMaxInputsPerOutput = 8;

    Krate::DSP::NoiseOscillator noise_{};
    Krate::DSP::SVF             filter_{};
    LevelCalibration::RateGainCurve<17> rateGain_{};
    // T4.39: the halfband decimator of the oversampled burst.
    Krate::DSP::PolyphaseHalfbandOversampler decimator_{};
    bool   oversampled_      = false;
    double sampleRate_       = 44100.0;  // the internal rate (T4.39)
    int    sampleIdx_        = 0;
    int    burstTotal_       = 0;
    int    riseSamples_      = 0;
    float  decayK_           = 1.0f;
    float  amplitude_        = 0.0f;
    float  contactMsCached_  = 8.5f;  // centre of [2, 15] ms range
    bool   active_           = false;
    std::uint32_t hitSeed_    = 0;      // T2.23: setHitSeed() value ^ 0xB357
    bool          hasHitSeed_ = false;
    // T9.70: the burst at kResampledBurstRate resampled to the host rate.
    Krate::DSP::StreamingResampler resampler_;
    bool   resampled_       = false;    // host rate above kResampledBurstRate
    double hostRate_        = 44100.0;
    int    latencyOutputs_  = 0;        // resampler latency, host samples
    int    hostBurstTotal_  = 0;        // burst length at the host rate
    int    hostIdx_         = 0;        // host samples of the burst played
};

} // namespace Membrum
