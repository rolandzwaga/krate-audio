#pragma once

// ==============================================================================
// ClickLayer -- Always-on attack transient driving the body's modes.
// ==============================================================================
// A perceptual attack tick layered on the selected exciter (Cook "Sines +
// Noise + Transients"; commuted-synthesis principle of putting the complexity
// in the excitation). It is NOT a model of stick or beater contact. Fires at
// every noteOn regardless of selected ExciterType. Shaped filtered-white-noise
// burst with an asymmetric envelope: raised-cosine rise (first 20% of the
// burst), then an exponential decay (remaining 80%). The knob sets 2-5 ms and
// velocity shortens it by up to 30 %, so 1.4 to 5 ms plays (kBurstMinMs,
// kBurstMaxMs); harder strikes are shorter, the same direction as measured
// contact (Wagner 2006, KTH MSc thesis, sec. 4.2.1). Published stick-head
// contacts are 3-6 ms (Wagner 2006) and 5-8 ms for a mezzoforte centre stroke
// (Dahl, Acoustical Science and Technology 32(5), 2011). The contact itself
// is modelled by ImpactExciter (0.5-15 ms), not by this layer.
//
// Per-sample output is summed into the exciter's excitation feed so it
// actually drives the body's modal bank -- matching how real beater impacts
// inject broadband energy into drum heads.
//
// Sample rate (block-rate audit T9.59; ruling R12: Membrum's reference rate
// is 48 kHz, DrumVoice::kLevelReferenceRate): the burst (noise, bandpass,
// envelope) always runs at 48 kHz. At any other host rate, 44.1 kHz
// included, the shared StreamingResampler brings it to the host rate (band-
// limited at half the lower rate, so 44.1 kHz gets the 48 kHz burst cut at
// 22.05 kHz), with its latency taken off at trigger(), so a hit plays the
// same burst below 20 kHz at every rate: the same noise draw (a host-rate
// noise drew a different realisation per rate, and the body it drives rang
// differently at every rate), the same level and spectrum. At 48 kHz it runs
// at the host rate as before (a branch, bit-identical).
// ==============================================================================

#include "dsp/level_calibration.h"

#include <krate/dsp/core/noise_color.h>
#include <krate/dsp/primitives/noise_oscillator.h>
#include <krate/dsp/primitives/streaming_resampler.h>
#include <krate/dsp/primitives/svf.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace Membrum {

/// Normalized parameters for the click layer. All values in [0, 1].
struct ClickLayerParams
{
    float mix        = 0.0f;   // 0 = off, 1 = full-strength click
    float contactMs  = 0.3f;   // norm 0..1 -> 2..5 ms burst duration
    float brightness = 0.6f;   // norm 0..1 -> 200..12000 Hz bandpass center
};

class ClickLayer
{
public:
    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        sampleRate_ = sampleRate;
        // T9.59: the burst's own rate, 48 kHz at every host rate (the
        // host rate itself at 48 kHz, by a branch).
        resampled_ = sampleRate != kBurstReferenceRateHz;
        burstRate_ = resampled_ ? kBurstReferenceRateHz : sampleRate;
        noise_.prepare(burstRate_);
        noise_.setSeed(voiceId * 2u + 17u);
        noise_.setColor(Krate::DSP::NoiseColor::White);

        filter_.prepare(burstRate_);
        filter_.setMode(Krate::DSP::SVFMode::Bandpass);
        filter_.setCutoff(3000.0f);
        filter_.setResonance(0.8f);

        // T2.13 (MB-024): the White burst through the Bandpass (Q 0.8) at the
        // brightness's centre keeps its 48 kHz energy at every rate (T9.59:
        // at the burst's rate).
        rateGain_.build(Krate::DSP::NoiseColor::White, burstRate_, 0.8,
                        Krate::DSP::SVFMode::Bandpass, denormBrightness);
        standaloneGain_ = kStandaloneOutputGain
            * LevelCalibration::rateGain(Krate::DSP::NoiseColor::White, burstRate_, 3000.0,
                                         0.8, Krate::DSP::SVFMode::Bandpass);

        // T9.59: allocates the kernel and history here, never on a trigger.
        if (resampled_)
        {
            resampler_.prepare(burstRate_, sampleRate, 1);
            latencyOutputs_ = static_cast<int>(std::llround(resampler_.latencySamples()));
        }

        mix_ = 0.0f;
        sampleIdx_ = 0;
        burstSamples_ = 0;
        hostIdx_ = 0;
        hostBurstSamples_ = 0;
    }

    void reset() noexcept
    {
        noise_.reset();
        filter_.reset();
        sampleIdx_ = 0;
        burstSamples_ = 0;
        if (resampled_)
            resampler_.reset();
        hostIdx_ = 0;
        hostBurstSamples_ = 0;
    }

    /// Apply normalized params. Safe to call between notes.
    void configure(const ClickLayerParams& p) noexcept
    {
        mix_ = std::clamp(p.mix, 0.0f, 1.0f);

        const float cutoffHz = denormBrightness(p.brightness);
        filter_.setCutoff(cutoffHz);
        filter_.setResonance(0.8f);
        // T2.14 (MB-230): a constant-Q bandpass passes white-noise power in
        // proportion to its centre frequency, so the click's level is held at
        // the calibration point (brightness 0.5) by sqrt(fcRef / fc).
        standaloneGain_ = kStandaloneOutputGain * rateGain_.at(p.brightness)
                        * std::sqrt(denormBrightness(0.5f) / cutoffHz);

        contactMsCached_ = denormContactMs(p.contactMs);
    }

    /// T2.23 (MB-025): this hit's noise seed (hit_seed.h); the next trigger()
    /// re-seeds the noise from it.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        hitSeed_    = seed ^ 17u;
        hasHitSeed_ = true;
    }

    /// Fire the click. Re-triggerable (resets the burst counter).
    ///
    /// Re-seeds the internal PRNG from the hit seed (the prepare() seed when
    /// none was set) and resets the bandpass filter state, so the burst
    /// depends only on the seed: consecutive hits of a pad differ, and a
    /// stolen / choked voice renders what a pristine voice renders for the
    /// same pad and hit number (T2.23, MB-025).
    void trigger(float velocity) noexcept
    {
        if (hasHitSeed_)
            noise_.setSeed(hitSeed_);
        noise_.reset();
        filter_.reset();

        velocity_ = std::clamp(velocity, 0.0f, 1.0f);
        burstSamples_ = static_cast<int>(std::lround(burstMs(velocity_) * 1e-3 * burstRate_));
        burstSamples_ = std::max(burstSamples_, 2);
        riseSamples_ = std::max(1, burstSamples_ / 5);  // 20% raised-cosine rise
        decaySamples_ = std::max(1, burstSamples_ - riseSamples_);
        // Decay constant so the envelope falls to ~ -60 dB across decaySamples_.
        decayK_ = 6.9078f / static_cast<float>(decaySamples_); // ln(1000) ≈ 6.9078
        sampleIdx_ = 0;

        // T9.59: the burst at the host rate lasts as long in ms; the
        // resampler's first latencyOutputs_ outputs (its latency) are taken
        // off here, so the host-rate burst starts at the trigger.
        if (resampled_)
        {
            hostBurstSamples_ =
                std::max(static_cast<int>(std::lround(burstMs(velocity_) * 1e-3 * sampleRate_)), 2);
            hostIdx_ = 0;
            resampler_.reset();
            if (mix_ > 0.0f)
            {
                for (int i = 0; i < latencyOutputs_; ++i)
                    (void)nextResampled();
            }
        }
    }

    /// Per-sample click output. Returns 0 after the burst finishes.
    ///
    /// Returns the click's natural amplitude (bandpass'd noise × asymmetric
    /// raised-cosine envelope × velocity × mix). Callers that route the
    /// click directly into the output or excitation bus should multiply by
    /// `standaloneGain()` to calibrate against the ImpactExciter's
    /// impulse peak (~1.0).
    [[nodiscard]] float processSample() noexcept
    {
        // T9.59: at any rate but 48 kHz, the 48 kHz burst resampled.
        if (resampled_)
        {
            if (mix_ <= 0.0f || hostIdx_ >= hostBurstSamples_)
                return 0.0f;
            ++hostIdx_;
            return nextResampled();
        }
        return burstSample();
    }

private:
    /// T9.59: one host-rate output of the resampled burst, feeding the
    /// resampler 48 kHz burst samples until it completes one (each output
    /// needs at most ceil(48 kHz / fs) + 1 of them; the bound only guards
    /// the loop).
    [[nodiscard]] float nextResampled() noexcept
    {
        float y = 0.0f;
        if (resampler_.process(nullptr, 0, &y, 1) == 1)
            return y;
        for (int i = 0; i < kMaxInputsPerOutput; ++i)
        {
            const float x = burstSample();
            if (resampler_.process(&x, 1, &y, 1) == 1)
                return y;
        }
        return 0.0f;
    }
    static constexpr int kMaxInputsPerOutput = 64;  // above 48 kHz / StreamingResampler's 1 kHz floor
    /// T9.59: the burst's rate, Membrum's reference rate (ruling R12; equal
    /// to DrumVoice::kLevelReferenceRate, which includes this header).
    static constexpr double kBurstReferenceRateHz = 48000.0;

    /// One sample of the burst at its own rate (0 past its end).
    [[nodiscard]] float burstSample() noexcept
    {
        if (mix_ <= 0.0f || sampleIdx_ >= burstSamples_) {
            return 0.0f;
        }
        const float n = noise_.process();
        const float f = filter_.process(n);

        float env;
        if (sampleIdx_ < riseSamples_) {
            // Raised-cosine rise: 0.5 * (1 - cos(pi * t / rise))
            const float t = static_cast<float>(sampleIdx_) / static_cast<float>(riseSamples_);
            env = 0.5f * (1.0f - std::cos(kPi * t));
        } else {
            // Exponential decay from peak (env=1 at rise end) over decaySamples_.
            const int k = sampleIdx_ - riseSamples_;
            env = std::exp(-decayK_ * static_cast<float>(k));
        }

        ++sampleIdx_;
        return mix_ * velocity_ * env * f;
    }

public:
    /// Block-rate output (writes, does not add).
    void processBlock(float* out, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i) {
            out[i] = processSample();
        }
    }

    /// The burst length (ms) a trigger at `velocity` plays with the configured
    /// contact: velocity shortens the burst slightly (harder strikes have
    /// faster initial contact).
    [[nodiscard]] float burstMs(float velocity) const noexcept
    {
        const float vScale = 1.0f - 0.3f * std::clamp(velocity, 0.0f, 1.0f);
        return std::max(0.5f, contactMsCached_ * vScale);
    }

    [[nodiscard]] bool isActive() const noexcept
    {
        return resampled_ ? hostIdx_ < hostBurstSamples_ : sampleIdx_ < burstSamples_;
    }
    [[nodiscard]] float mix() const noexcept { return mix_; }

    /// Gain for the standalone (direct-to-output and excitation) path:
    /// kStandaloneOutputGain, the 48 kHz calibration at brightness 0.5, times
    /// the brightness compensation sqrt(fcRef / fc) (T2.14, MB-230) and the
    /// factor that holds the click's energy at the current sample rate for the
    /// configured brightness (T2.13, MB-024). kStandaloneOutputGain at 48 kHz
    /// and brightness 0.5.
    [[nodiscard]] float standaloneGain() const noexcept { return standaloneGain_; }

    /// Range of burst lengths that plays (ms): the contact knob's 2..5 ms,
    /// shortened by up to 30 % at full velocity (MB-226).
    static constexpr float kBurstMinMs = 1.4f;  // 2 ms x (1 - 0.3)
    static constexpr float kBurstMaxMs = 5.0f;

private:
    static constexpr float kPi = std::numbers::pi_v<float>;

public:
    // Amplitude calibration for the standalone path in DrumVoice. Gain-staging
    // Step 4 (H-2): the click is a transient ACCENT sitting ~6 dB under the
    // body's strike-peak budget (kBodyHeadroom = -6 dBFS), i.e. a ~-18 dBFS
    // click peak at mix=1.0, vel=1.0 (brightness 0.5; standaloneGain() holds
    // that level at every brightness). The -18 dBFS target is a gain-staging
    // design choice of the prior audit (H-2), not a physical ratio between a
    // stick contact and the body (MB-230). The previous 2.0 was calibrated
    // against the pre-Phase-11 un-attenuated body and let the beater
    // transient mask the modal body. Verified by gain_staging_balance_test.cpp.
    static constexpr float kStandaloneOutputGain = 0.445f;  // raw peak ~0.283 -> ~-18 dBFS
private:

    static float denormContactMs(float norm) noexcept
    {
        const float clamped = std::clamp(norm, 0.0f, 1.0f);
        return 2.0f + clamped * 3.0f;  // [2, 5] ms
    }

    static float denormBrightness(float norm) noexcept
    {
        const float clamped = std::clamp(norm, 0.0f, 1.0f);
        // Log sweep 200..12000 Hz.
        const float lo = std::log(200.0f);
        const float hi = std::log(12000.0f);
        return std::exp(lo + clamped * (hi - lo));
    }

    double                       sampleRate_ = 44100.0;
    Krate::DSP::NoiseOscillator  noise_;
    Krate::DSP::SVF              filter_;
    LevelCalibration::RateGainCurve<17> rateGain_{};  // over brightness norm (T2.13)
    float mix_              = 0.0f;
    float standaloneGain_   = kStandaloneOutputGain;
    float velocity_         = 1.0f;
    float contactMsCached_  = 3.0f;
    int   burstSamples_     = 0;
    int   riseSamples_      = 0;
    int   decaySamples_     = 0;
    float decayK_           = 1.0f;
    int   sampleIdx_        = 0;
    std::uint32_t hitSeed_    = 0;      // T2.23: setHitSeed() value ^ 17
    bool          hasHitSeed_ = false;
    // T9.59: the burst's rate (48 kHz) and its resampling to the host rate.
    Krate::DSP::StreamingResampler resampler_;
    double burstRate_        = 48000.0;
    bool   resampled_        = false;   // host rate other than 48 kHz
    int    latencyOutputs_   = 0;       // resampler latency, host samples
    int    hostBurstSamples_ = 0;       // burst length at the host rate
    int    hostIdx_          = 0;       // host samples of the burst played
};

} // namespace Membrum
