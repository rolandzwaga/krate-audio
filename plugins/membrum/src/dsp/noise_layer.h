#pragma once

// ==============================================================================
// NoiseLayer -- Always-on parallel filtered-noise layer for every voice.
// ==============================================================================
// Research-backed realism ingredient (Serra/Smith SMS deterministic+stochastic,
// Cook "Sines + Noise + Transients", Chromaphone/Microtonic always-on noise
// partner). Sits alongside the modal body and sums into the signal chain
// post-body / pre-ModeInject inside DrumVoice. Independent of body choice.
//
// Signal path:
//   NoiseOscillator -> SVF (Bandpass after prepare(); DrumVoice sets Lowpass)
//   -> ADSR envelope -> mix x strike level (trigger())
//
// Oversampling (fix plan T4.39, user ruling Q1 (A), 2026-11-27): below
// kOversampleBelowRate (88.2 kHz) the noise source and the SVF run at twice
// the host rate and a polyphase IIR halfband decimator brings the layer back
// to the host rate. The SVF's bilinear (TPT) response is pulled toward its
// zero at the host Nyquist, so at 48 kHz a Lowpass or Bandpass layer lost its
// top octave against a 96 kHz render (Acoustic Studio Kit 38's noise layer
// about 1.9 dB, Latin Perc 55 / 56's NoiseBody wash, a 5.75 kHz Bandpass,
// about 6 dB in 11-22 kHz, T4.39's stage captures). At twice the rate the
// layer is the one a 96 kHz render plays. The envelope and the bloom sweep
// run at the host rate; the level table and the gains are read at the
// internal rate.
//
// Resampling (T9.70): above kResampledAboveRate (96 kHz) the noise source and
// the SVF run at 96 kHz, the rate a 48 kHz and a 96 kHz render run them at,
// and a StreamingResampler brings the layer to the host rate (as ClickLayer
// does from 48 kHz, T9.59). Run at 176.4 or 192 kHz, the SVF's bilinear
// response held more of the layer near the top of the band (the Hi Bongo
// layer alone read +0.7 dB at 12.5-16 kHz at 192 kHz against 48 kHz). The
// envelope and the bloom still run at the host rate. Up to 96 kHz nothing
// changes (a branch).
// ==============================================================================

#include "dsp/level_calibration.h"

#include <krate/dsp/core/noise_color.h>
#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/primitives/noise_oscillator.h>
#include <krate/dsp/primitives/polyphase_halfband_oversampler.h>
#include <krate/dsp/primitives/streaming_resampler.h>
#include <krate/dsp/primitives/svf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Membrum {

/// Normalized parameters controlling the noise layer. All values in [0, 1].
struct NoiseLayerParams
{
    float mix        = 0.0f;   // 0 = fully off, 1 = full noise into mix bus
    float cutoff     = 0.5f;   // log 40..18000 Hz
    float resonance  = 0.2f;   // 0.3..5.0
    float decay      = 0.3f;   // exp 20..2000 ms
    float color      = 0.5f;   // 0 = Brown, < 0.25 Brown, < 0.55 Pink, < 0.80 White, else Violet
};

class NoiseLayer
{
public:
    /// T4.39: host rates below this run the noise and the SVF at twice the rate.
    static constexpr double kOversampleBelowRate = 88200.0;
    /// T9.70: host rates above this run the noise and the SVF at this rate
    /// (the rate a 48 kHz and a 96 kHz render run them at) and resample.
    static constexpr double kResampledAboveRate = 2.0 * kLevelCalibrationSampleRate;

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        sampleRate_ = sampleRate;
        oversampled_ = sampleRate < kOversampleBelowRate;
        internalRate_ = oversampled_ ? 2.0 * sampleRate : sampleRate;
        // T9.70: above kResampledAboveRate the noise and the SVF run at that
        // rate and are resampled to the host rate (see the banner).
        resampled_ = sampleRate > kResampledAboveRate;
        if (resampled_)
        {
            internalRate_ = kResampledAboveRate;
            // Allocates the kernel and history here, never on a trigger.
            resampler_.prepare(internalRate_, sampleRate, 1);
            latencyOutputs_ = static_cast<int>(std::llround(resampler_.latencySamples()));
        }
        decimator_.setFactor(2);
        noise_.prepare(internalRate_);
        noise_.setSeed(voiceId + 1u);
        noise_.setColor(Krate::DSP::NoiseColor::White);
        colour_ = Krate::DSP::NoiseColor::White;

        filter_.prepare(internalRate_);
        filter_.setMode(Krate::DSP::SVFMode::Bandpass);
        filter_.setCutoff(2000.0f);
        filter_.setResonance(0.7f);
        filterMode_ = Krate::DSP::SVFMode::Bandpass;
        buildLevelTable();
        rateGain_ = 1.0f;

        envelope_.prepare(static_cast<float>(sampleRate));
        envelope_.setAttack(0.5f);
        envelope_.setDecay(120.0f);
        envelope_.setSustain(0.0f);
        envelope_.setRelease(60.0f);
    }

    void reset() noexcept
    {
        noise_.reset();
        filter_.reset();
        decimator_.reset();
        if (resampled_)
            resampler_.reset();  // T9.70
        envelope_.reset();
        mix_    = 0.0f;
        outMix_ = 0.0f;
    }

    /// Override the filter mode. Default after prepare() is Bandpass; the
    /// parallel layer in DrumVoice switches to Lowpass, where a BP+white-noise
    /// output reads as a pitched tone at the cutoff. The Lowpass is not
    /// peak-free: above Q 0.707 (resonance norm above about 0.087) it peaks at
    /// the cutoff (about +2.7 dB at the default 0.2, +14 dB at 1.0), a broad
    /// hump used on purpose (the clap formant, the Tonal "wah" buzz; prior
    /// audit L-6, MB-155). Its level is calibrated to stay constant across Q
    /// (standaloneGain()).
    ///
    /// Not real-time when the mode changes: it rebuilds the level table for
    /// the new filter shape (T2.13, T2.14). Call it from prepare paths.
    void setFilterMode(Krate::DSP::SVFMode mode) noexcept
    {
        filter_.setMode(mode);
        if (mode != filterMode_)
        {
            filterMode_ = mode;
            buildLevelTable();
        }
    }

    /// Apply normalized params to the component. Safe to call between notes.
    void configure(const NoiseLayerParams& p) noexcept
    {
        mix_    = std::clamp(p.mix, 0.0f, 1.0f);
        outMix_ = mix_;

        colour_ = denormColor(p.color);
        noise_.setColor(colour_);

        const float cutoffHz = denormCutoff(p.cutoff);
        const float reso     = denormResonance(p.resonance);
        filter_.setCutoff(cutoffHz);
        filter_.setResonance(reso);
        updateGains(p.cutoff, p.resonance);
        bloomActive_    = false;  // configure() disables bloom (bit-identical)

        const float decayMs = denormDecayMs(p.decay);
        envelope_.setAttack(0.5f);
        envelope_.setDecay(decayMs);
        envelope_.setSustain(0.0f);
        envelope_.setRelease(decayMs * 0.5f);
    }

    /// Apply already-denormalized values directly. Used by consumers that
    /// produce raw Hz / ms values (e.g., NoiseBody's mapper path). Leaves
    /// the noise color at whatever setColor() was last called with; the
    /// gains (rateGain(), standaloneGain()) are read for the colour of the
    /// last configure() (White after prepare(), which is what NoiseBody
    /// plays), at the Hz and Q converted back to the knob norms.
    void configureRaw(float cutoffHz,
                      float resonance,
                      float attackMs,
                      float decayMs,
                      float mix) noexcept
    {
        mix_    = std::clamp(mix, 0.0f, 1.0f);
        outMix_ = mix_;
        filter_.setCutoff(cutoffHz);
        filter_.setResonance(resonance);
        updateGains(cutoffNormFromHz(cutoffHz), resonanceNormFromQ(resonance));
        bloomActive_    = false;  // configureRaw() disables bloom (bit-identical)
        envelope_.setAttack(attackMs);
        envelope_.setDecay(decayMs);
        envelope_.setSustain(0.0f);
        envelope_.setRelease(decayMs * 0.5f);
    }

    /// Optional cutoff-envelope "bloom" (CRASH-REDESIGN-PLAN.md Phase 3).
    /// The lowpass cutoff starts dark at `startHz`, rises toward `peakHz` with
    /// time-constant `riseMs`, then falls toward `endHz` with `fallMs`. This
    /// emulates the cymbal wave-turbulence energy cascade at filter level: the
    /// early wash is DARK, brightness BUILDS over the first tens of ms (delayed
    /// HF onset), then the tail darkens again. Call AFTER configure()/
    /// configureRaw() (which disable bloom). trigger() re-arms it from startHz.
    /// The gains (standaloneGain(), rateGain()) stay the ones of the base
    /// cutoff set by configure() / configureRaw(); the sweep does not move
    /// them (T2.14).
    void configureBloom(float startHz, float peakHz, float endHz,
                        float riseMs, float fallMs) noexcept
    {
        bloomActive_  = true;
        bloomStartHz_ = startHz;
        bloomPeakHz_  = peakHz;
        bloomEndHz_   = endHz;
        // One-pole step coefficients evaluated once per kBloomUpdateInterval
        // samples. tau in samples = ms * sr / 1000; coef = 1 - exp(-hop/tau).
        bloomRiseCoef_ = bloomCoef(riseMs);
        bloomFallCoef_ = bloomCoef(fallMs);
        bloomFcCur_   = startHz;
        bloomPhase_   = 0;       // 0 = rising, 1 = falling
        bloomCounter_ = 0;
        filter_.setCutoff(startHz);
    }

    /// Denormalize a [0,1] cutoff value to Hz using the layer's own log map.
    /// Exposed so consumers (DrumVoice) can compute bloom bounds relative to
    /// the same cutoff the layer will use.
    [[nodiscard]] static float cutoffHzFromNorm(float norm) noexcept
    {
        return denormCutoff(norm);
    }

    /// Direct access to the underlying noise oscillator for consumers that
    /// need to override color at a finer granularity than configure() allows.
    [[nodiscard]] Krate::DSP::NoiseOscillator& oscillator() noexcept { return noise_; }

    /// T2.23 (MB-025): this hit's noise seed (hit_seed.h); the next trigger()
    /// re-seeds the noise from it.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        hitSeed_    = seed ^ 1u;
        hasHitSeed_ = true;
    }

    /// Gate the envelope. Called once at noteOn after configure().
    ///
    /// `levelGain` (clamped to [0, 1]) scales the layer for this hit: DrumVoice
    /// passes the selected exciter's strike level (ExciterBank::strikeLevel),
    /// so the layer follows the same velocity law as the body it partners
    /// (fix plan T4.13, MB-229, MB-178: the layer used to drop velocity and
    /// grew against the body on soft hits). NoiseBody plays the layer as part
    /// of its own body and passes 1.
    ///
    /// Also re-seeds the internal PRNG from the hit seed (the prepare() seed
    /// when none was set) and resets the filter, so the layer depends only on
    /// the seed: consecutive hits of a pad differ, and a reused voice (after
    /// steal / choke) renders what a pristine voice renders for the same pad
    /// and hit number (T2.23, MB-025).
    void trigger(float levelGain) noexcept
    {
        levelGain_ = std::clamp(levelGain, 0.0f, 1.0f);
        if (hasHitSeed_)
            noise_.setSeed(hitSeed_);
        noise_.reset();
        filter_.reset();
        decimator_.reset();  // T4.39
        envelope_.reset();
        envelope_.gate(true);
        if (bloomActive_) {
            bloomFcCur_   = bloomStartHz_;
            bloomPhase_   = 0;
            bloomCounter_ = 0;
            filter_.setCutoff(bloomStartHz_);
        }
        // T9.70: the resampler's first latencyOutputs_ outputs (its latency)
        // are taken off here, so the host-rate noise starts at the trigger
        // from the reset filter, as at 96 kHz. A silent layer skips it.
        if (resampled_ && mix_ > 0.0f)
        {
            resampler_.reset();
            for (int i = 0; i < latencyOutputs_; ++i)
                (void)nextResampled();
        }
    }

    /// Per-sample output. Returns the layer's natural amplitude (filtered
    /// noise of the configured colour shaped by the ADSR, times mix and the
    /// trigger's level gain). Consumers that mix the layer directly into the
    /// output bus (e.g. DrumVoice's parallel noise path) multiply by
    /// standaloneGain() to calibrate the layer against the modal body's
    /// peak. NoiseBody's hybrid body retains its original balance by calling
    /// processSample() unscaled.
    [[nodiscard]] float processSample() noexcept
    {
        // Mix 0 is silent and mix_ only changes in configure*() before the
        // next trigger(), which resets noise, filter and envelope and re-arms
        // bloom: skipping them here is output-identical (MB-048).
        if (mix_ <= 0.0f)
            return 0.0f;
        if (bloomActive_) stepBloom();
        const float f   = filteredNoise();
        const float env = envelope_.process();
        return outMix_ * levelGain_ * env * f;
    }

    /// Block-rate output into `out`. Additive behavior is the caller's
    /// responsibility -- this writes (not adds). Natural amplitude; apply
    /// `kStandaloneOutputGain` at the caller side for direct-to-output paths.
    void processBlock(float* out, int numSamples) noexcept
    {
        if (mix_ <= 0.0f) {
            // Silent: nothing advances (see processSample(), MB-048).
            std::fill(out, out + numSamples, 0.0f);
            return;
        }
        // T6.11 cost follow-up: below kOversampleBelowRate the layer runs
        // stage by stage over up to kStageBlock samples (noise and SVF in
        // sample order with the bloom, then the decimator, then the
        // envelope): the same values as processSample() per sample, since
        // the decimator and the envelope keep their own state.
        if (oversampled_) {
            for (int start = 0; start < numSamples; start += kStageBlock) {
                const std::ptrdiff_t m = std::min(kStageBlock, numSamples - start);
                float* const twoX = stageScratch_.data();
                for (std::ptrdiff_t i = 0; i < m; ++i) {
                    if (bloomActive_) stepBloom();
                    twoX[2 * i]     = filter_.process(noise_.process());
                    twoX[2 * i + 1] = filter_.process(noise_.process());
                }
                float* const y = out + start;
                for (std::ptrdiff_t i = 0; i < m; ++i)
                    y[i] = decimator_.downsample(twoX + 2 * i);
                for (std::ptrdiff_t i = 0; i < m; ++i) {
                    const float env = envelope_.process();
                    y[i] = outMix_ * levelGain_ * env * y[i];
                }
            }
            return;
        }
        for (int i = 0; i < numSamples; ++i) {
            if (bloomActive_) stepBloom();
            const float f   = filteredNoise();
            const float env = envelope_.process();
            out[i] = outMix_ * levelGain_ * env * f;
        }
    }

    /// Fix plan T5.5 (MB-076): a live Mix edit on a sounding hit. It scales
    /// the output only, so riding the mix to 0 and back keeps the envelope's
    /// time. The layer runs (and so can be heard) only when its configured
    /// mix was above 0 at the trigger: a layer that was off at the strike
    /// stays off until the next configure() and trigger().
    void setLiveMix(float mix) noexcept
    {
        outMix_ = mix_ > 0.0f ? std::clamp(mix, 0.0f, 1.0f) : 0.0f;
    }

    [[nodiscard]] float mix() const noexcept { return mix_; }
    [[nodiscard]] bool  isActive() const noexcept { return mix_ > 0.0f && envelope_.isActive(); }

    /// Standalone gain for the direct-to-output path in DrumVoice: holds the
    /// layer's energy at the calibration point's level (Pink, cutoff norm
    /// 0.5, resonance norm 0.3, Lowpass, 48 kHz: kStandaloneOutputGain,
    /// ~-18 dBFS peak) for every colour, cutoff, resonance and sample rate
    /// (T2.14: MB-046, MB-230; it replaces the white-noise sqrt(fcRef / fc)
    /// law, which held only for White, and T2.13's separate rate factor).
    /// It is kStandaloneOutputGain * sqrt(E_ref / E), with E the output
    /// energy of the layer's own colour through its own filter at the internal
    /// rate (T4.39: twice the host rate below kOversampleBelowRate), read from
    /// the level table. Computed once per configure() /
    /// configureRaw() (control rate); the audio loop reads the cached value.
    [[nodiscard]] float standaloneGain() const noexcept { return standaloneGain_; }

    /// Factor that holds the layer's energy at its 48 kHz level at the
    /// internal rate, for the colour, cutoff and resonance of the last
    /// configure() / configureRaw() and the current filter mode (T2.13,
    /// MB-172; exactly 1 where the internal rate is 48 kHz, which since T4.39
    /// is no host rate: 48 kHz runs at 96 kHz inside, as a 96 kHz host does,
    /// so both play the same factor). Already part of standaloneGain();
    /// NoiseBody, which plays the layer at its natural amplitude, applies it
    /// on its own. A bloom sweep keeps the factor of the base cutoff.
    [[nodiscard]] float rateGain() const noexcept { return rateGain_; }

    /// T4.39: true when the noise and the SVF run at twice the host rate.
    [[nodiscard]] bool isOversampled() const noexcept { return oversampled_; }

private:
    /// T4.39: one host-rate sample of filtered noise: the noise through the
    /// SVF at the internal rate, decimated when that is twice the host rate.
    [[nodiscard]] float filteredNoise() noexcept
    {
        if (resampled_)  // T9.70
            return nextResampled();
        if (!oversampled_)
            return filter_.process(noise_.process());
        // The decimator runs at factor 2 (two samples used); the buffer is sized for
        // kMaxFactor because downsample()'s factor-4 branch, which never runs here, reads 4
        // (GCC -Warray-bounds).
        std::array<float, Krate::DSP::PolyphaseHalfbandOversampler::kMaxFactor> twoX{};
        twoX[0] = filter_.process(noise_.process());
        twoX[1] = filter_.process(noise_.process());
        return decimator_.downsample(twoX.data());
    }

    /// T9.70: one host-rate sample of the resampled layer, feeding the
    /// resampler noise through the SVF at the internal rate until it completes
    /// one (each output needs at most two inputs above kResampledAboveRate;
    /// the bound only guards the loop).
    [[nodiscard]] float nextResampled() noexcept
    {
        float y = 0.0f;
        if (resampler_.process(nullptr, 0, &y, 1) == 1)
            return y;
        for (int i = 0; i < kMaxInputsPerOutput; ++i)
        {
            const float x = filter_.process(noise_.process());
            if (resampler_.process(&x, 1, &y, 1) == 1)
                return y;
        }
        return 0.0f;
    }
    static constexpr int kMaxInputsPerOutput = 8;

    /// Samples between bloom cutoff updates. Control-rate (0.33 ms @ 48 kHz),
    /// far below audibility for a 30+ ms sweep, so the audio hot loop only
    /// touches the SVF cutoff once per 16 samples.
    static constexpr int kBloomUpdateInterval = 16;

    /// One-pole step coefficient for a `ms` time-constant, evaluated once per
    /// kBloomUpdateInterval-sample hop. Clamped to (0, 1].
    [[nodiscard]] float bloomCoef(float ms) const noexcept
    {
        const float tauSamples = std::max(1.0f,
            ms * 1e-3f * static_cast<float>(sampleRate_));
        const float hop = static_cast<float>(kBloomUpdateInterval);
        return std::clamp(1.0f - std::exp(-hop / tauSamples), 1e-4f, 1.0f);
    }

    /// Advance the bloom cutoff one sample. Every kBloomUpdateInterval samples
    /// it one-poles the cutoff toward the phase target (peak while rising, end
    /// while falling) and writes the SVF cutoff. Switches rise->fall once the
    /// cutoff is within 2 % of the peak.
    void stepBloom() noexcept
    {
        if (--bloomCounter_ > 0) return;
        bloomCounter_ = kBloomUpdateInterval;
        if (bloomPhase_ == 0) {
            bloomFcCur_ += (bloomPeakHz_ - bloomFcCur_) * bloomRiseCoef_;
            if (bloomFcCur_ >= bloomPeakHz_ * 0.98f)
                bloomPhase_ = 1;
        } else {
            bloomFcCur_ += (bloomEndHz_ - bloomFcCur_) * bloomFallCoef_;
        }
        filter_.setCutoff(bloomFcCur_);
    }

    // Level table (T2.14: MB-046, MB-230; T2.13: MB-172). For each colour
    // (Brown, Pink, White, Violet) on a grid of cutoff norm x resonance norm
    // (each 0..1 in equal steps), the log output amplitude 0.5 ln(E) of the
    // layer's own noise colour through its own filter (current mode) at the
    // current sample rate, E from LevelCalibration::svfNoisePower (the colour
    // spectra as NoiseOscillator codes them through the TPT SVF response; see
    // level_calibration.h). Built in prepare() / setFilterMode(), read
    // bilinearly in log energy at configure() (O(1), no allocation).
    static constexpr int kLevelCutoffPoints    = 33;
    static constexpr int kLevelResonancePoints = 9;
    static constexpr std::size_t kLevelTableSize =
        static_cast<std::size_t>(LevelCalibration::kNumColours)
        * static_cast<std::size_t>(kLevelCutoffPoints) * static_cast<std::size_t>(kLevelResonancePoints);
    using LevelTable = std::array<float, kLevelTableSize>;

    // Floor on the table's energy (no log of ~0) and cap on the gain over
    // kStandaloneOutputGain. The cap is +100 dB (1e5): Violet through the
    // lowest cutoff (40 Hz) at resonance 0 needs +95.7 dB at 192 kHz (+70 dB
    // at 48 kHz; Violet at cutoff norm 0.1 needs +62 dB at 48 kHz), so every
    // knob setting at every rate up to 192 kHz reaches the calibrated level;
    // the cap only guards a degenerate (near-zero) energy.
    static constexpr double kLevelEnergyFloor = 1.0e-30;
    static constexpr float  kMaxLogGainOverCalibration = 11.512925f;  // ln(1e5)

    [[nodiscard]] static constexpr std::size_t levelIndex(int colour, int cut, int res) noexcept
    {
        const auto cutRow = static_cast<std::size_t>(colour) * static_cast<std::size_t>(kLevelCutoffPoints)
                          + static_cast<std::size_t>(cut);
        return cutRow * static_cast<std::size_t>(kLevelResonancePoints) + static_cast<std::size_t>(res);
    }

    static void fillLevelTable(LevelTable& t, double sampleRate, Krate::DSP::SVFMode mode) noexcept
    {
        for (int j = 0; j < kLevelCutoffPoints; ++j)
        {
            const double fc = static_cast<double>(denormCutoff(
                static_cast<float>(j) / static_cast<float>(kLevelCutoffPoints - 1)));
            for (int r = 0; r < kLevelResonancePoints; ++r)
            {
                const double q = static_cast<double>(denormResonance(
                    static_cast<float>(r) / static_cast<float>(kLevelResonancePoints - 1)));
                const auto p = LevelCalibration::svfNoisePower(sampleRate, fc, q, mode);
                for (int c = 0; c < LevelCalibration::kNumColours; ++c)
                    t[levelIndex(c, j, r)] = static_cast<float>(
                        0.5 * std::log(std::max(p[static_cast<std::size_t>(c)], kLevelEnergyFloor)));
            }
        }
    }

    /// The 48 kHz level table of a filter mode (Lowpass, or Bandpass; any
    /// other mode as Lowpass, as svfNoisePower treats it), built once per
    /// process on first use (from prepare()).
    [[nodiscard]] static const LevelTable& calibrationLevelTable(Krate::DSP::SVFMode mode) noexcept
    {
        static const LevelTable lowpass = [] {
            LevelTable t{};
            fillLevelTable(t, kLevelCalibrationSampleRate, Krate::DSP::SVFMode::Lowpass);
            return t;
        }();
        static const LevelTable bandpass = [] {
            LevelTable t{};
            fillLevelTable(t, kLevelCalibrationSampleRate, Krate::DSP::SVFMode::Bandpass);
            return t;
        }();
        return mode == Krate::DSP::SVFMode::Bandpass ? bandpass : lowpass;
    }

    /// 0.5 ln(E_ref): the calibration point's log amplitude (Pink, cutoff norm
    /// 0.5, resonance norm 0.3, Lowpass, 48 kHz), where kStandaloneOutputGain
    /// was measured (gain_staging_balance_test.cpp). Evaluated exactly, not
    /// interpolated.
    [[nodiscard]] static float calibrationLogAmplitude() noexcept
    {
        static const float logAmp = [] {
            const auto p = LevelCalibration::svfNoisePower(
                kLevelCalibrationSampleRate, static_cast<double>(denormCutoff(0.5f)),
                static_cast<double>(denormResonance(0.3f)), Krate::DSP::SVFMode::Lowpass);
            return static_cast<float>(0.5 * std::log(p[static_cast<std::size_t>(
                LevelCalibration::colourIndex(Krate::DSP::NoiseColor::Pink))]));
        }();
        return logAmp;
    }

    /// T4.39: the level table of a filter mode at 96 kHz, the internal rate of
    /// a 48 kHz and of a 96 kHz host, built once per process on first use.
    [[nodiscard]] static const LevelTable& twiceCalibrationLevelTable(Krate::DSP::SVFMode mode) noexcept
    {
        static const LevelTable lowpass = [] {
            LevelTable t{};
            fillLevelTable(t, 2.0 * kLevelCalibrationSampleRate, Krate::DSP::SVFMode::Lowpass);
            return t;
        }();
        static const LevelTable bandpass = [] {
            LevelTable t{};
            fillLevelTable(t, 2.0 * kLevelCalibrationSampleRate, Krate::DSP::SVFMode::Bandpass);
            return t;
        }();
        return mode == Krate::DSP::SVFMode::Bandpass ? bandpass : lowpass;
    }

    void buildLevelTable() noexcept
    {
        // T4.39: the table of the internal rate.
        rateUnity_ = internalRate_ == kLevelCalibrationSampleRate;
        const LevelTable& calibration = calibrationLevelTable(filterMode_);
        (void)calibrationLogAmplitude();  // first use here, not at note-on
        if (rateUnity_)
            levelTable_ = calibration;
        else if (internalRate_ == 2.0 * kLevelCalibrationSampleRate)
            levelTable_ = twiceCalibrationLevelTable(filterMode_);
        else
            fillLevelTable(levelTable_, internalRate_, filterMode_);
    }

    /// Bilinear interpolation of a level table for the stored colour.
    [[nodiscard]] float interpolateLevel(const LevelTable& t, float cutoffNorm,
                                         float resonanceNorm) const noexcept
    {
        const int   c  = LevelCalibration::colourIndex(colour_);
        const float x  = std::clamp(cutoffNorm, 0.0f, 1.0f) * static_cast<float>(kLevelCutoffPoints - 1);
        const float y  = std::clamp(resonanceNorm, 0.0f, 1.0f) * static_cast<float>(kLevelResonancePoints - 1);
        const int   j0 = std::min(static_cast<int>(x), kLevelCutoffPoints - 2);
        const int   r0 = std::min(static_cast<int>(y), kLevelResonancePoints - 2);
        const float fx = x - static_cast<float>(j0);
        const float fy = y - static_cast<float>(r0);
        const float l00 = t[levelIndex(c, j0, r0)];
        const float l01 = t[levelIndex(c, j0, r0 + 1)];
        const float l10 = t[levelIndex(c, j0 + 1, r0)];
        const float l11 = t[levelIndex(c, j0 + 1, r0 + 1)];
        const float l0  = l00 + fy * (l01 - l00);
        const float l1  = l10 + fy * (l11 - l10);
        return l0 + fx * (l1 - l0);
    }

    /// Sets standaloneGain_ = kStandaloneOutputGain * sqrt(E_ref / E) (capped)
    /// and rateGain_ = sqrt(E_48k / E) (exactly 1 at a 48 kHz internal rate by
    /// the branch) for the stored colour at these knob norms.
    void updateGains(float cutoffNorm, float resonanceNorm) noexcept
    {
        const float logAmp = interpolateLevel(levelTable_, cutoffNorm, resonanceNorm);
        const float logGain = std::min(calibrationLogAmplitude() - logAmp,
                                       kMaxLogGainOverCalibration);
        standaloneGain_ = kStandaloneOutputGain * std::exp(logGain);
        rateGain_ = rateUnity_
            ? 1.0f
            : std::exp(interpolateLevel(calibrationLevelTable(filterMode_), cutoffNorm, resonanceNorm)
                       - logAmp);
    }

    /// Inverse of denormCutoff() (configureRaw() takes Hz).
    static float cutoffNormFromHz(float hz) noexcept
    {
        constexpr float kMinHz = 40.0f;
        constexpr float kMaxHz = 18000.0f;
        return std::log(std::max(hz, kMinHz) / kMinHz) / std::log(kMaxHz / kMinHz);
    }

    /// Inverse of denormResonance() (configureRaw() takes Q).
    static float resonanceNormFromQ(float q) noexcept
    {
        return (q - 0.3f) / (5.0f - 0.3f);
    }

    static float denormCutoff(float norm) noexcept
    {
        const float clamped = std::clamp(norm, 0.0f, 1.0f);
        constexpr float kMinHz = 40.0f;
        constexpr float kMaxHz = 18000.0f;
        const float logMin = std::log(kMinHz);
        const float logMax = std::log(kMaxHz);
        return std::exp(logMin + clamped * (logMax - logMin));
    }

    static float denormResonance(float norm) noexcept
    {
        return 0.3f + std::clamp(norm, 0.0f, 1.0f) * (5.0f - 0.3f);
    }

    static float denormDecayMs(float norm) noexcept
    {
        const float clamped = std::clamp(norm, 0.0f, 1.0f);
        constexpr float kMinMs = 20.0f;
        constexpr float kMaxMs = 2000.0f;
        const float logMin = std::log(kMinMs);
        const float logMax = std::log(kMaxMs);
        return std::exp(logMin + clamped * (logMax - logMin));
    }

    static Krate::DSP::NoiseColor denormColor(float norm) noexcept
    {
        const float c = std::clamp(norm, 0.0f, 1.0f);
        if (c < 0.25f) return Krate::DSP::NoiseColor::Brown;
        if (c < 0.55f) return Krate::DSP::NoiseColor::Pink;
        if (c < 0.80f) return Krate::DSP::NoiseColor::White;
        return Krate::DSP::NoiseColor::Violet;
    }

    // Amplitude calibration for the standalone-layer path in DrumVoice (not
    // used by NoiseBody's hybrid-body delegation, which keeps the primitive's
    // natural amplitude). Gain-staging Step 4 (H-2): the layer is a transient
    // ACCENT and must sit ~6 dB UNDER the modal body's strike-peak budget
    // (kBodyHeadroom = -6 dBFS), i.e. a ~-18 dBFS layer peak at mix=1.0 at the
    // calibration point (Pink, cutoff norm 0.5, resonance norm 0.3). The
    // -18 dBFS target is a gain-staging design choice of the prior audit
    // (H-2), not a physical body-to-noise ratio (MB-230); per-pad
    // noiseLayerGain sets each pad's balance. This constant is the
    // calibration point's gain; standaloneGain() holds that level at every
    // colour, cutoff, resonance and rate (T2.14). Verified by
    // gain_staging_balance_test.cpp.
public:
    static constexpr float kStandaloneOutputGain = 0.243f;  // raw peak ~0.518 -> ~-18 dBFS @ fcRef
private:

    double                       sampleRate_ = 44100.0;
    // T4.39: the rate the noise and the SVF run at (twice the host rate below
    // kOversampleBelowRate) and the halfband decimator back to the host rate.
    double                       internalRate_ = 44100.0;
    bool                         oversampled_  = false;
    Krate::DSP::PolyphaseHalfbandOversampler decimator_{};
    // T9.70: the layer at kResampledAboveRate resampled to the host rate.
    Krate::DSP::StreamingResampler resampler_;
    bool resampled_      = false;  // host rate above kResampledAboveRate
    int  latencyOutputs_ = 0;      // resampler latency, host samples
    // processBlock(): host samples per stage pass, and their noise at the
    // internal rate.
    static constexpr int         kStageBlock = 64;
    std::array<float, std::size_t{2} * kStageBlock> stageScratch_{};
    Krate::DSP::NoiseOscillator  noise_;
    Krate::DSP::SVF              filter_;
    Krate::DSP::ADSREnvelope     envelope_;
    float                        mix_ = 0.0f;
    // T5.5: the mix the output plays: mix_ after configure*(), moved by
    // setLiveMix() while the hit sounds.
    float                        outMix_ = 0.0f;
    float                        levelGain_ = 1.0f;  // this hit's strike level (trigger())
    // Level-calibrated standalone gain, refreshed by configure()/configureRaw().
    float                        standaloneGain_ = kStandaloneOutputGain;

    // Level calibration (T2.13, T2.14): the decoded colour of the last
    // configure() (White after prepare()), the filter mode the table was built
    // for, the table at the current rate and the rate factor of the last
    // configure*().
    Krate::DSP::NoiseColor       colour_     = Krate::DSP::NoiseColor::White;
    Krate::DSP::SVFMode          filterMode_ = Krate::DSP::SVFMode::Bandpass;
    bool                         rateUnity_  = true;
    float                        rateGain_   = 1.0f;
    LevelTable                   levelTable_{};

    // Bloom (cutoff-envelope) state. Inactive by default -> bit-identical.
    bool  bloomActive_   = false;
    int   bloomPhase_    = 0;      // 0 = rising to peak, 1 = falling to end
    int   bloomCounter_  = 0;
    float bloomFcCur_    = 0.0f;
    float bloomStartHz_  = 0.0f;
    float bloomPeakHz_   = 0.0f;
    float bloomEndHz_    = 0.0f;
    float bloomRiseCoef_ = 0.0f;
    float bloomFallCoef_ = 0.0f;

    std::uint32_t hitSeed_    = 0;      // T2.23: setHitSeed() value ^ 1
    bool          hasHitSeed_ = false;
};

} // namespace Membrum
