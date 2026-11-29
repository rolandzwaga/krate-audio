#pragma once

// ==============================================================================
// ToneShaper -- Phase 2 post-body chain (data-model.md §6)
// ==============================================================================
// Implements the per-voice post-body chain:
//
//   body_output
//     -> Waveshaper (Drive)
//     -> Wavefolder
//     -> SVF Filter (modulated by ADSR filter envelope)
//     -> output (passed to amp ADSR and Level in DrumVoice)
//
// NOTE: Per research.md §8 (Buchla west-coast flow), the chain order is
// Drive -> Wavefolder -> SVF Filter. This intentionally deviates from the
// literal wording of FR-040; the filter smooths aliasing residues from the
// wavefolder harmonics (west-coast flow).
//
// No DC blocker (T4.27, MB-275): both curves are odd (ReciprocalSqrt with
// asymmetry 0, sine fold), so Drive and Fold add no DC. The 5 Hz blocker that
// ran here turned the body's own sub-audio content (the Friction burst's
// one-signed push) into a recovery tail ~38 dB under the peak that Decay did
// not control. An asymmetric curve added here must remove its own DC.
//
// The Pitch Envelope is a CONTROL-PLANE modulator (not an audio-rate stage).
// It runs in parallel and its output (Hz) is fed to the body's fundamental
// frequency update (ModalResonatorBank::retuneModes / WaveguideString::setFrequency).
//
// Phase 1 regression (FR-045): when all stages are at their bypass values
// (drive=0, fold=0, filterCutoff>=20000, filterEnvAmount=0, pitchEnvTimeMs=0),
// processSample(x) must return x within -120 dBFS RMS.
// ==============================================================================

#include "pitch_segment_envelope.h"

#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/primitives/envelope_utils.h>
#include <krate/dsp/primitives/polyphase_halfband_oversampler.h>
#include <krate/dsp/primitives/svf.h>
#include <krate/dsp/primitives/wavefolder.h>
#include <krate/dsp/primitives/waveshaper.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace Membrum {

// Minimal enum so plugin_ids can reference filter-type values symbolically.
enum class ToneShaperFilterType : std::uint8_t
{
    Lowpass  = 0,
    Highpass = 1,
    Bandpass = 2,
};

// Legacy convenience enum -- pre-Phase-10 callers expressed pitch-env curve as
// a 2-option discrete choice (Exp/Lin). The new primary API is the continuous
// setPitchEnvCurveAmount(float) in [-1, +1], 0 = linear. This enum is kept so
// existing perf/test/tooling code that constructs a ToneShaper directly does
// not need to change; the legacy setPitchEnvCurve(ToneShaperCurve) below maps
// the two discrete options to representative continuous amounts.
enum class ToneShaperCurve : std::uint8_t
{
    Exponential = 0,  // -> curveAmount -0.7 (fast initial drop, slow approach)
    Linear      = 1,  // -> curveAmount  0.0 (straight line)
};

class ToneShaper
{
public:
    // ------------------------------------------------------------------
    // Lifecycle
    // ------------------------------------------------------------------

    /// Fix plan T4.39 (user ruling Q1 (A), 2026-11-27): host rates below this
    /// run Drive, Fold and the SVF at twice the rate (processSample).
    static constexpr double kOversampleBelowRate = 88200.0;

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = sampleRate;
        oversampled_ = sampleRate < kOversampleBelowRate;
        oversampler_.setFactor(2);

        // Filter (T4.39: at the internal rate, twice the host rate below
        // kOversampleBelowRate).
        filter_.prepare(oversampled_ ? 2.0 * sampleRate : sampleRate);
        filter_.setMode(Krate::DSP::SVFMode::Lowpass);
        filter_.setCutoff(filterCutoffHz_);
        filter_.setResonance(Krate::DSP::SVF::kButterworthQ);
        filter_.enableSmoothing(true);

        // Filter envelope
        filterEnv_.prepare(static_cast<float>(sampleRate));
        filterEnv_.setAttack(filterEnvAttackMs_);
        filterEnv_.setDecay(filterEnvDecayMs_);
        filterEnv_.setSustain(filterEnvSustain_);
        filterEnv_.setRelease(filterEnvReleaseMs_);
        filterEnv_.setVelocityScaling(false);

        // Drive waveshaper. Phase 9 perf: switched from Tanh to ReciprocalSqrt
        // (x / sqrt(x^2 + 1)). Same odd-only harmonic character as tanh but
        // ~3x cheaper (rsqrtps vs the Padé tanh approximation). Drive amount 0
        // bypasses the stage entirely (see the if(driveAmount_>0) gate in
        // processSample), so this character change only matters when the user
        // actually engages drive.
        drive_.setType(Krate::DSP::WaveshapeType::ReciprocalSqrt);
        drive_.setDrive(1.0f);
        drive_.setAsymmetry(0.0f);

        // Wavefolder (sine fold). Fold amount 0 means passthrough (handled in
        // bypass check).
        wavefolder_.setType(Krate::DSP::WavefoldType::Sine);
        wavefolder_.setFoldAmount(0.0f);

        // Pitch envelope (Phase 10): 1- or 2-segment Hz trajectory driven by
        // PitchSegmentEnvelope. Initial config rebuilt here from current
        // state; subsequent setter calls mark it dirty and the next noteOn()
        // or processPitchEnvelope() rebuilds it (ensurePitchEnvBuilt_()).
        pitchEnv_.prepare(static_cast<float>(sampleRate));
        rebuildPitchEnv_();
        pitchEnvDirty_ = false;

        prepared_ = true;
    }

    void reset() noexcept
    {
        filter_.reset();
        oversampler_.reset();
        filterEnv_.reset();
        pitchEnv_.reset();
        pitchEnvEnabled_ = false;
        cutoffUpdateCounter_ = kCutoffUpdateInterval; // force update on next sample
    }

    // ------------------------------------------------------------------
    // Filter setters
    // ------------------------------------------------------------------

    void setFilterType(ToneShaperFilterType type) noexcept
    {
        filterType_ = type;
        switch (type)
        {
        case ToneShaperFilterType::Lowpass:
            filter_.setMode(Krate::DSP::SVFMode::Lowpass);
            break;
        case ToneShaperFilterType::Highpass:
            filter_.setMode(Krate::DSP::SVFMode::Highpass);
            break;
        case ToneShaperFilterType::Bandpass:
            filter_.setMode(Krate::DSP::SVFMode::Bandpass);
            break;
        }
    }

    void setFilterCutoff(float hz) noexcept
    {
        filterCutoffHz_ = hz;
        // Base cutoff stored; env modulation applied per-sample in processSample().
        filter_.setCutoff(filterCutoffHz_);
    }

    void setFilterResonance(float q) noexcept
    {
        filterResonance_ = q;
        // Map [0, 1] to a useful Q range [Butterworth, 10.0].
        const float qMapped = Krate::DSP::SVF::kButterworthQ
                              + std::clamp(q, 0.0f, 1.0f) * (10.0f - Krate::DSP::SVF::kButterworthQ);
        filter_.setResonance(qMapped);
    }

    void setFilterEnvAmount(float amount) noexcept
    {
        filterEnvAmount_ = std::clamp(amount, -1.0f, 1.0f);
    }

    void setFilterEnvAttackMs(float ms) noexcept
    {
        filterEnvAttackMs_ = ms;
        filterEnv_.setAttack(ms);
    }

    void setFilterEnvDecayMs(float ms) noexcept
    {
        filterEnvDecayMs_ = ms;
        filterEnv_.setDecay(ms);
    }

    void setFilterEnvSustain(float level) noexcept
    {
        filterEnvSustain_ = level;
        filterEnv_.setSustain(level);
    }

    void setFilterEnvReleaseMs(float ms) noexcept
    {
        filterEnvReleaseMs_ = ms;
        filterEnv_.setRelease(ms);
    }

    // ------------------------------------------------------------------
    // Drive / fold setters
    // ------------------------------------------------------------------

    void setDriveAmount(float amount) noexcept
    {
        driveAmount_ = std::clamp(amount, 0.0f, 1.0f);
        // Map [0, 1] to internal drive scaling [1.0, 10.0].
        const float internalDrive = 1.0f + driveAmount_ * 9.0f;
        drive_.setDrive(internalDrive);
        // M-2 (AUDIT-signal-path): post-shaper makeup = 1 / slope-at-zero.
        // recipSqrt(g*x) = g*x / sqrt((g*x)^2 + 1) has small-signal slope g
        // (== internalDrive), so without compensation the Drive stage boosts
        // low-level content by up to ~10x while peaks pin to +/-1 -- a hidden
        // compressor/limiter. Dividing the shaped signal by g restores
        // ~unity gain in the linear region, so Drive changes TIMBRE (adds
        // harmonics) rather than LEVEL, and stays a flavour saturator. The
        // harmonic *ratio* (THD) is unchanged by this uniform scaling.
        driveMakeup_ = 1.0f / internalDrive;
    }

    void setFoldAmount(float amount) noexcept
    {
        foldAmount_ = std::clamp(amount, 0.0f, 1.0f);
        // Map [0, 1] to wavefolder fold intensity [0, pi] (Serge-typical).
        wavefolder_.setFoldAmount(foldAmount_ * std::numbers::pi_v<float>);
    }

    // ------------------------------------------------------------------
    // Pitch envelope setters
    // ------------------------------------------------------------------

    // Each pitch-envelope setter only stores its input and marks the LUTs
    // dirty when the value actually changed; the rebuild runs lazily in
    // ensurePitchEnvBuilt_() (MB-047). An unchanged pad applied at every
    // note-on therefore costs no table fill.

    void setPitchEnvStartHz(float hz) noexcept
    {
        setPitchEnvInput_(pitchEnvStartHz_, std::clamp(hz, 20.0f, 2000.0f));
    }

    void setPitchEnvEndHz(float hz) noexcept
    {
        setPitchEnvInput_(pitchEnvEndHz_, std::clamp(hz, 20.0f, 2000.0f));
    }

    void setPitchEnvTimeMs(float ms) noexcept
    {
        setPitchEnvInput_(pitchEnvTimeMs_, std::max(0.0f, ms));
    }

    /// Continuous curve amount in [-1, +1]. 0 = linear; negative = fast initial
    /// drop / slow approach (classic 808-style exponential decay); positive =
    /// slow start / fast end. When knee is enabled this drives segment 1.
    void setPitchEnvCurveAmount(float amount) noexcept
    {
        setPitchEnvInput_(pitchEnvCurve1Amount_, std::clamp(amount, -1.0f, 1.0f));
    }

    /// Alias for callers that conceptually mean "curve of segment 1".
    void setPitchEnvCurve1Amount(float amount) noexcept
    {
        setPitchEnvCurveAmount(amount);
    }

    void setPitchEnvCurve2Amount(float amount) noexcept
    {
        setPitchEnvInput_(pitchEnvCurve2Amount_, std::clamp(amount, -1.0f, 1.0f));
    }

    void setPitchEnvKneeEnabled(bool enabled) noexcept
    {
        if (enabled == pitchEnvKneeEnabled_)
            return;
        pitchEnvKneeEnabled_ = enabled;
        pitchEnvDirty_       = true;
    }

    void setPitchEnvMidHz(float hz) noexcept
    {
        setPitchEnvInput_(pitchEnvMidHz_, std::clamp(hz, 20.0f, 2000.0f));
    }

    void setPitchEnvMidFraction(float fraction) noexcept
    {
        setPitchEnvInput_(pitchEnvMidFraction_, std::clamp(fraction, 0.0f, 1.0f));
    }

    /// Legacy 2-option setter: kept for pre-existing test/perf/tooling code.
    /// Maps Exponential -> -0.7 (fast initial drop, matches the old
    /// EnvCurve::Logarithmic shape), Linear -> 0.0. New code should call
    /// setPitchEnvCurveAmount(float) directly.
    void setPitchEnvCurve(ToneShaperCurve curve) noexcept
    {
        setPitchEnvCurveAmount(curve == ToneShaperCurve::Exponential
                                   ? -0.7f
                                   :  0.0f);
    }

    // ------------------------------------------------------------------
    // Natural fundamental (stored by DrumVoice from the body's size-derived f0)
    // ------------------------------------------------------------------

    void setNaturalFundamentalHz(float hz) noexcept
    {
        naturalFundamentalHz_ = hz;
    }

    [[nodiscard]] float getNaturalFundamentalHz() const noexcept
    {
        return naturalFundamentalHz_;
    }

    [[nodiscard]] bool isPitchEnvActive() const noexcept
    {
        return pitchEnvTimeMs_ > 0.0f;
    }

    // ------------------------------------------------------------------
    // Lifecycle
    // ------------------------------------------------------------------

    void noteOn(float velocity) noexcept
    {
        ensurePitchEnvBuilt_();
        // Wipe per-note state from any previous voice that was on this
        // slot (voice steal or polyphony rotation), so a hit sounds the
        // same whatever played on the slot before. Three things to clear:
        //   (1) The SVF -- reset() zeroes the integrators (ic1eq/ic2eq),
        //       so the previous note's resonant energy cannot bleed into
        //       the new hit as a residual tone, AND snaps g, k and the
        //       mode mix to this pad's cutoff, type and resonance (set
        //       just before by applyPadConfigToVoice). Without the snap
        //       the note started from the coefficients the slot's last
        //       note left (a 20 kHz lowpass on a fresh slot) and the
        //       one-pole smoother on g = tan(pi fc / fs) took 20-55 ms to
        //       close, so the attack passed unfiltered (MB-042, MB-265).
        //       Smoothing stays enabled within the note for the filter
        //       envelope.
        //   (2) Filter envelope output -- ADSR's Hard retrigger calls
        //       enterAttack() but ramps from the current output_, not
        //       from 0. If the previous voice left the env in Sustain at
        //       a non-zero level (e.g. Jazz Brushes snare uses
        //       filterEnvSustain = 0.30), the new attack starts partway
        //       up and the filter modulation is wrong.
        //   (3) Pitch envelope output -- same issue. A previous voice
        //       that swept to the END pitch (e.g. an 808 boom that ended
        //       at 50 Hz) would leave pitchEnv at 0; gate(true) ramps
        //       from there, so the new note's pitch glide starts at the
        //       wrong frequency.
        filter_.reset();
        oversampler_.reset();  // T4.39
        filterEnv_.reset();
        pitchEnv_.reset();
        cutoffUpdateCounter_ = kCutoffUpdateInterval; // force update on first sample
        filterEnv_.setVelocity(velocity);
        filterEnv_.gate(true);
        if (pitchEnvTimeMs_ > 0.0f)
        {
            pitchEnv_.noteOn();
            pitchEnvEnabled_ = true;
        }
        else
        {
            pitchEnvEnabled_ = false;
        }
    }

    /// Fix plan T4.43: this note's pitch-envelope depth in [0, 1]
    /// (PitchSegmentEnvelope::setDepth); noteOn() resets it to 1.
    void setPitchEnvDepth(float depth) noexcept { pitchEnv_.setDepth(depth); }

    void noteOff() noexcept
    {
        filterEnv_.gate(false);
        pitchEnv_.noteOff();
    }

    /// Fix plan T4.37: gate the filter envelope off alone (its release
    /// segment starts); the pitch envelope keeps running. A MIDI note-off on a
    /// sustaining exciter calls it (DrumVoice::releaseExciter).
    void releaseFilterEnvelope() noexcept { filterEnv_.gate(false); }

    // ------------------------------------------------------------------
    // Audio-rate and control-plane processing
    // ------------------------------------------------------------------

    /// Control-plane: returns the current body fundamental in Hz.
    /// When pitch env is disabled (pitchEnvTimeMs_ == 0), returns the
    /// Size-derived natural fundamental stored via setNaturalFundamentalHz().
    /// When enabled, interpolates from pitchEnvStartHz_ to pitchEnvEndHz_
    /// via the MultiStageEnvelope output (1.0 -> 0.0 envelope).
    [[nodiscard]] float processPitchEnvelope() noexcept
    {
        ensurePitchEnvBuilt_();
        if (pitchEnvTimeMs_ == 0.0f)
        {
            return naturalFundamentalHz_;
        }
        // PitchSegmentEnvelope encodes Hz values directly in its LUTs, so the
        // process() output IS the body's f0 target -- no further interpolation
        // needed. Returns endHz once the envelope has fully elapsed.
        return pitchEnv_.process();
    }

    /// Audio-rate process (body_output -> filtered/driven/folded output).
    /// Chain order per research.md §8 (Buchla west-coast flow):
    ///   Drive -> Wavefolder -> SVF Filter
    ///
    /// Fix plan T4.39 (user ruling Q1 (A), 2026-11-27): below
    /// kOversampleBelowRate the chain runs at twice the host rate between a
    /// polyphase IIR halfband interpolator and decimator. Drive and Fold make
    /// harmonics far above 24 kHz that folded back into the audio band at
    /// 44.1 / 48 kHz, and the SVF's bilinear (TPT) response is pulled toward
    /// its zero at the host Nyquist (Acoustic Studio Kit 38 and Rock Big Room
    /// 38 read about 2 dB more in 8-16 kHz at 96 kHz than at 48 kHz from this
    /// stage, T4.39's stage captures). At twice the rate both match a 96 kHz
    /// render. The filter envelope and the control-rate cutoff run at the
    /// host rate as before.
    [[nodiscard]] float processSample(float bodyOutput) noexcept
    {
        if (oversampled_)
            return processOversampled_(bodyOutput);
        float x = driveFold_(bodyOutput, driveAmount_, driveMakeup_, foldAmount_,
                             drive_, wavefolder_);

        // ----- SVF Filter -----
        if (!isFilterBypassed_())
        {
            // Phase 9 perf: control-rate cutoff modulation. The naive form
            // recomputed `cutoffHz * 8^(envAmt * envVal)` and called
            // SVF::setCutoff (which itself triggers std::tan inside
            // SVF::computeG and a per-sample divide inside the SVF
            // smoother's advanceSmoother) on every audio sample. With the
            // filter env active, that turned the per-voice slow path into
            // ~30+ cycles of transcendentals + divides per sample. The
            // filter envelope itself is slow (>=1 ms attack typical), so
            // updating the cutoff target every kCutoffUpdateInterval
            // samples (~167 us at 48 kHz) is well below audible artefacts.
            // The SVF's own per-sample one-pole smoother interpolates
            // between targets so the audio path stays click-free.
            //
            // The envelope itself advances every sample so its internal
            // counters stay synchronised with the audio clock; the
            // expensive modCutoff/setCutoff path is gated.
            const float envValue = filterEnv_.process();
            ++cutoffUpdateCounter_;
            if (cutoffUpdateCounter_ >= kCutoffUpdateInterval)
            {
                cutoffUpdateCounter_ = 0;
                // 8^x == exp2(3x); exp2 is ~5x cheaper than pow.
                const float modCutoff =
                    filterCutoffHz_ * std::exp2(3.0f * filterEnvAmount_ * envValue);
                filter_.setCutoff(modCutoff);
            }
            // T3.4 (MB-262): the note's resonance make-up (1 = none).
            x = filter_.process(x) * resonanceMakeup_;
        }

        return x;
    }

    /// `n` samples of processSample() in place: buf[i] = processSample(buf[i])
    /// for i = 0 .. n-1, the same arithmetic in the same order for every
    /// stateful stage (T6.11 cost follow-up). Below kOversampleBelowRate the
    /// chain runs stage by stage over up to kStageBlock host samples at a
    /// time (interpolate all, Drive and Fold on all, the filter envelope,
    /// cutoff schedule and SVF in sample order, decimate all): the
    /// interpolator, the SVF and the decimator keep separate state and
    /// Drive / Fold have none, so only the order between the stages changes.
    /// The interpolated chain of one host sample is long and serial; staged,
    /// consecutive host samples overlap instead of waiting on each other.
    void processBlock(float* buf, int n) noexcept
    {
        if (!oversampled_)
        {
            for (int i = 0; i < n; ++i)
                buf[i] = processSample(buf[i]);
            return;
        }
        const bool filterOn = !isFilterBypassed_();
        const bool shapeOn  = (driveAmount_ > 0.0f) || (foldAmount_ > 0.0f);
        if (!filterOn && !shapeOn)
            return;  // processOversampled_ passes the input through
        float* const up = stageScratch_.data();
        for (int start = 0; start < n; start += kStageBlock)
        {
            const std::ptrdiff_t m = std::min(kStageBlock, n - start);
            float* const x = buf + start;
            for (std::ptrdiff_t i = 0; i < m; ++i)
                oversampler_.upsample(x[i], up + 2 * i);
            if (shapeOn)
            {
                for (std::ptrdiff_t j = 0; j < 2 * m; ++j)
                    up[j] = driveFold_(up[j], driveAmount_, driveMakeup_, foldAmount_, drive_,
                                       wavefolder_);
            }
            if (filterOn)
            {
                for (std::ptrdiff_t i = 0; i < m; ++i)
                {
                    const float envValue = filterEnv_.process();
                    ++cutoffUpdateCounter_;
                    if (cutoffUpdateCounter_ >= kCutoffUpdateInterval)
                    {
                        cutoffUpdateCounter_ = 0;
                        const float modCutoff =
                            filterCutoffHz_ * std::exp2(3.0f * filterEnvAmount_ * envValue);
                        filter_.setCutoff(modCutoff);
                    }
                    up[2 * i]     = filter_.process(up[2 * i]) * resonanceMakeup_;
                    up[2 * i + 1] = filter_.process(up[2 * i + 1]) * resonanceMakeup_;
                }
            }
            for (std::ptrdiff_t i = 0; i < m; ++i)
                x[i] = oversampler_.downsample(up + 2 * i);
        }
    }

    /// T4.39: true when Drive, Fold and the SVF run at twice the host rate.
    [[nodiscard]] bool isOversampled() const noexcept { return oversampled_; }

    /// Fix plan T3.4 (MB-262, user ruling (A) 2026-11-26): one gain after the
    /// SVF that removes the peak the filter's resonance adds on the strike
    /// over a Butterworth response at the same cutoff, the M-2 make-up
    /// principle: resonance changes the timbre of the strike, not its peak
    /// level. DrumVoice measures it per pad with ResonanceProbe and sets it
    /// at every note-on; 1 (the default) leaves the filter output as it is.
    void setResonanceMakeup(float gain) noexcept { resonanceMakeup_ = gain; }

    // ------------------------------------------------------------------
    // Resonance strike probe (fix plan T3.4, MB-262)
    // ------------------------------------------------------------------

    /// Measures how much peak the filter's resonance adds on a strike over a
    /// Butterworth response at the same cutoff. Resonance changes the timbre
    /// of the strike, not its peak level (the M-2 principle of the Drive
    /// make-up), so DrumVoice sets a make-up gain after the SVF
    /// (setResonanceMakeup, peakButterworth / peakAtQ) that brings the strike
    /// back to its Butterworth peak. The cutoff and the filter type keep
    /// their level effect (a darker filter is quieter): only the excess over
    /// Butterworth is removed.
    /// It is fed what processSample() receives (body + noise layer + click
    /// layer; ruling (B), 2026-11-25), runs the same Drive / Fold stage, then
    /// two copies of the configured filter (one at the pad's Q, one at
    /// kButterworthQ) on the same control-rate cutoff schedule driven by a
    /// copy of the filter envelope. A value type: no heap memory, safe to
    /// create and run on the audio thread.
    class ResonanceProbe
    {
    public:
        /// False when the filter is bypassed or the resonance is 0; then
        /// process() does nothing and both peaks stay 0.
        [[nodiscard]] bool isActive() const noexcept { return active_; }

        /// Feed one strike sample (the signal the tone shaper receives).
        /// `outputGain` is the gain the voice applies after the tone shaper
        /// at this sample (its amp envelope): the strike's first samples sit
        /// inside the attack ramp, so the peaks are compared as heard.
        void process(float input, float outputGain) noexcept
        {
            if (!active_)
                return;
            const float envValue = env_.process();
            ++cutoffUpdateCounter_;
            if (cutoffUpdateCounter_ >= kCutoffUpdateInterval)
            {
                cutoffUpdateCounter_ = 0;
                const float modCutoff = cutoffHz_ * std::exp2(3.0f * envAmount_ * envValue);
                atQ_.setCutoff(modCutoff);
                butterworth_.setCutoff(modCutoff);
            }
            float yQ = 0.0f;
            float yB = 0.0f;
            if (!oversampled_)
            {
                const float x = driveFold_(input, driveAmount_, driveMakeup_, foldAmount_,
                                           drive_, wavefolder_);
                yQ = atQ_.process(x);
                yB = butterworth_.process(x);
            }
            else
            {
                // T4.39: the oversampled chain of processSample(). The oversamplers run at
                // factor 2 (two samples used); the buffers are sized for kMaxFactor because
                // the factor-4 branch, which never runs here, touches 4 (GCC -Warray-bounds).
                constexpr std::size_t kBuf = Krate::DSP::PolyphaseHalfbandOversampler::kMaxFactor;
                std::array<float, kBuf> up{};
                interpolator_.upsample(input, up.data());
                std::array<float, kBuf> q{};
                std::array<float, kBuf> b{};
                for (std::size_t j = 0; j < 2; ++j)
                {
                    const float x = driveFold_(up[j], driveAmount_, driveMakeup_, foldAmount_,
                                               drive_, wavefolder_);
                    q[j] = atQ_.process(x);
                    b[j] = butterworth_.process(x);
                }
                yQ = decimatorQ_.downsample(q.data());
                yB = decimatorB_.downsample(b.data());
            }
            peakQ_ = std::max(peakQ_, std::abs(yQ * outputGain));
            peakButterworth_ = std::max(peakButterworth_, std::abs(yB * outputGain));
        }

        /// Peak of the strike through the pad's filter, and through the same
        /// filter at Butterworth Q (resonance 0), after the output gain.
        [[nodiscard]] float peakAtQ() const noexcept { return peakQ_; }
        [[nodiscard]] float peakButterworth() const noexcept { return peakButterworth_; }

    private:
        friend class ToneShaper;
        Krate::DSP::SVF          atQ_{};
        Krate::DSP::SVF          butterworth_{};
        Krate::DSP::ADSREnvelope env_{};
        Krate::DSP::Waveshaper   drive_{};
        Krate::DSP::Wavefolder   wavefolder_{};
        // T4.39: the oversampled chain (interpolator, one decimator per filter).
        Krate::DSP::PolyphaseHalfbandOversampler interpolator_{};
        Krate::DSP::PolyphaseHalfbandOversampler decimatorQ_{};
        Krate::DSP::PolyphaseHalfbandOversampler decimatorB_{};
        bool  oversampled_         = false;
        float cutoffHz_            = 0.0f;
        float envAmount_           = 0.0f;
        float driveAmount_         = 0.0f;
        float driveMakeup_         = 1.0f;
        float foldAmount_          = 0.0f;
        float peakQ_               = 0.0f;
        float peakButterworth_     = 0.0f;
        int   cutoffUpdateCounter_ = kCutoffUpdateInterval;
        bool  active_              = false;
    };

    /// A probe for the configured tone shaper, started as noteOn() starts a
    /// note (filter states cleared, filter envelope gated on from 0).
    [[nodiscard]] ResonanceProbe makeResonanceProbe() const noexcept
    {
        ResonanceProbe p;
        if (isFilterBypassed_() || !(filterResonance_ > 0.0f))
            return p;
        p.atQ_ = filter_;
        p.atQ_.reset();
        p.butterworth_ = filter_;
        p.butterworth_.setResonance(Krate::DSP::SVF::kButterworthQ);
        p.butterworth_.reset();
        p.env_ = filterEnv_;
        p.env_.reset();
        p.env_.gate(true);
        p.drive_       = drive_;
        p.wavefolder_  = wavefolder_;
        p.cutoffHz_    = filterCutoffHz_;
        p.envAmount_   = filterEnvAmount_;
        p.driveAmount_ = driveAmount_;
        p.driveMakeup_ = driveMakeup_;
        p.foldAmount_  = foldAmount_;
        p.oversampled_ = oversampled_;
        p.interpolator_.setFactor(2);
        p.decimatorQ_.setFactor(2);
        p.decimatorB_.setFactor(2);
        p.active_      = true;
        return p;
    }

    // ------------------------------------------------------------------
    // Bypass query
    // ------------------------------------------------------------------

    [[nodiscard]] bool isBypassed() const noexcept
    {
        return driveAmount_ == 0.0f
               && foldAmount_ == 0.0f
               && filterType_ == ToneShaperFilterType::Lowpass
               && filterCutoffHz_ >= 20000.0f
               && filterEnvAmount_ == 0.0f
               && pitchEnvTimeMs_ == 0.0f;
    }

    // Getters used by tests
    [[nodiscard]] float getFilterCutoff() const noexcept { return filterCutoffHz_; }
    /// A copy of the pitch envelope in its current state (the T3.4 strike
    /// probe runs the note's pitch sweep on it without moving the live one).
    [[nodiscard]] PitchSegmentEnvelope pitchEnvelopeState() const noexcept { return pitchEnv_; }
    // Strike-normalisation cache key inputs (DrumVoice::StrikeNormKey, T3.4).
    [[nodiscard]] ToneShaperFilterType getFilterType() const noexcept { return filterType_; }
    [[nodiscard]] float getFilterResonance() const noexcept { return filterResonance_; }
    [[nodiscard]] float getFilterEnvAmount() const noexcept { return filterEnvAmount_; }
    [[nodiscard]] float getFilterEnvAttackMs() const noexcept { return filterEnvAttackMs_; }
    [[nodiscard]] float getFilterEnvDecayMs() const noexcept { return filterEnvDecayMs_; }
    [[nodiscard]] float getFilterEnvSustain() const noexcept { return filterEnvSustain_; }
    [[nodiscard]] float getDriveAmount() const noexcept { return driveAmount_; }
    [[nodiscard]] float getFoldAmount() const noexcept { return foldAmount_; }
    [[nodiscard]] float getPitchEnvStartHz() const noexcept { return pitchEnvStartHz_; }
    [[nodiscard]] float getPitchEnvEndHz() const noexcept { return pitchEnvEndHz_; }
    [[nodiscard]] float getPitchEnvTimeMs() const noexcept { return pitchEnvTimeMs_; }

    /// Number of pitch-envelope LUT rebuilds since construction (MB-047 test hook).
    [[nodiscard]] std::uint32_t pitchEnvRebuildCountForTest() const noexcept
    {
        return pitchEnvRebuildCount_;
    }

private:
    double sampleRate_ = 44100.0;
    // T4.39: Drive, Fold and the SVF at twice the host rate (prepare()).
    bool oversampled_ = false;
    Krate::DSP::PolyphaseHalfbandOversampler oversampler_{};
    // processBlock(): host samples per stage pass, and the interpolated
    // samples of one pass.
    static constexpr int kStageBlock = 64;
    std::array<float, std::size_t{2} * kStageBlock> stageScratch_{};

    // Filter state
    ToneShaperFilterType filterType_     = ToneShaperFilterType::Lowpass;
    float filterCutoffHz_                = 20000.0f;
    float filterResonance_               = 0.0f;
    float filterEnvAmount_               = 0.0f;
    float filterEnvAttackMs_             = 1.0f;
    float filterEnvDecayMs_              = 100.0f;
    float filterEnvSustain_              = 0.0f;
    float filterEnvReleaseMs_            = 100.0f;

    // Drive / fold state
    float driveAmount_ = 0.0f;
    float driveMakeup_ = 1.0f;  // 1 / internalDrive (M-2 unity-region makeup)
    float foldAmount_  = 0.0f;

    // T3.4 (MB-262): the note's resonance make-up after the SVF (1 = none).
    float resonanceMakeup_ = 1.0f;

    // Pitch envelope state (Phase 10: 1-segment or 3-point with knee).
    float pitchEnvStartHz_        = 160.0f;
    float pitchEnvEndHz_          = 50.0f;
    float pitchEnvTimeMs_         = 0.0f;     // 0 = disabled
    bool  pitchEnvKneeEnabled_    = false;
    float pitchEnvMidHz_          = 105.0f;   // (160+50)/2 -- musically neutral default
    float pitchEnvMidFraction_    = 0.5f;
    // Per-segment continuous curve amounts in [-1, +1]; 0 = linear,
    // negative = fast initial drop (classic 808-style decay), positive =
    // slow start / fast end.
    float pitchEnvCurve1Amount_   = -0.7f;    // matches old default (Exp -> Log shape)
    float pitchEnvCurve2Amount_   =  0.0f;    // linear, unused when knee disabled
    bool  pitchEnvEnabled_        = false;

    // Stored body natural fundamental (set by DrumVoice from size-derived f0).
    float naturalFundamentalHz_ = 0.0f;

    // Phase 9 perf: control-rate cutoff modulation counter. Incremented every
    // call to processSample(); when it hits kCutoffUpdateInterval the heavy
    // exp2 + setCutoff path runs and the counter resets. The SVF's own
    // per-sample smoother interpolates between coarse targets so the audio
    // stays click-free.
    static constexpr int kCutoffUpdateInterval = 8;  // ~167 us at 48 kHz
    int cutoffUpdateCounter_ = kCutoffUpdateInterval; // first sample updates immediately

    // Member DSP objects
    Krate::DSP::SVF                 filter_{};
    Krate::DSP::ADSREnvelope        filterEnv_{};
    Krate::DSP::Waveshaper          drive_{};
    Krate::DSP::Wavefolder          wavefolder_{};
    PitchSegmentEnvelope            pitchEnv_{};

    bool prepared_ = false;
    bool pitchEnvDirty_ = false;  // a pitch-env input changed since the last rebuild
    std::uint32_t pitchEnvRebuildCount_ = 0;

    // Bypass is the FR-045 identity of the Lowpass at its maximum cutoff
    // (>= 20 kHz) with filter env amount 0. Highpass and Bandpass always run
    // the SVF, so their cutoff knob stays continuous (MB-044).
    [[nodiscard]] bool isFilterBypassed_() const noexcept
    {
        return (filterType_ == ToneShaperFilterType::Lowpass)
               && (filterCutoffHz_ >= 20000.0f)
               && (filterEnvAmount_ == 0.0f);
    }

    // T4.39: processSample() below kOversampleBelowRate. The filter envelope
    // and the cutoff schedule advance once per host sample; Drive, Fold and
    // the SVF (prepared at twice the rate) run on both interpolated samples.
    // With nothing active the input passes, as on the host-rate path.
    [[nodiscard]] float processOversampled_(float bodyOutput) noexcept
    {
        const bool filterOn = !isFilterBypassed_();
        if (!filterOn && !(driveAmount_ > 0.0f) && !(foldAmount_ > 0.0f))
            return bodyOutput;
        if (filterOn)
        {
            const float envValue = filterEnv_.process();
            ++cutoffUpdateCounter_;
            if (cutoffUpdateCounter_ >= kCutoffUpdateInterval)
            {
                cutoffUpdateCounter_ = 0;
                const float modCutoff =
                    filterCutoffHz_ * std::exp2(3.0f * filterEnvAmount_ * envValue);
                filter_.setCutoff(modCutoff);
            }
        }
        // Sized for kMaxFactor: upsample()'s factor-4 branch, which never runs here, writes 4.
        std::array<float, Krate::DSP::PolyphaseHalfbandOversampler::kMaxFactor> up{};
        oversampler_.upsample(bodyOutput, up.data());
        for (float& s : up)
        {
            s = driveFold_(s, driveAmount_, driveMakeup_, foldAmount_, drive_, wavefolder_);
            if (filterOn)
                s = filter_.process(s) * resonanceMakeup_;
        }
        return oversampler_.downsample(up.data());
    }

    // Drive -> Wavefolder, the stage before the filter. Shared by
    // processSample() and ResonanceProbe (T3.4) so both run the same chain.
    [[nodiscard]] static float driveFold_(float x, float driveAmount, float driveMakeup,
                                          float foldAmount,
                                          const Krate::DSP::Waveshaper& drive,
                                          const Krate::DSP::Wavefolder& wavefolder) noexcept
    {
        // ----- Drive (Waveshaper) -----
        // Bypass when amount == 0 (FR-045).
        if (driveAmount > 0.0f)
        {
            // Blend shaped vs dry so amount=0 is exactly dry. driveMakeup
            // (M-2) keeps the unity region at ~unity gain so Drive is a
            // flavour saturator, not a hidden makeup compressor.
            const float shaped = drive.process(x) * driveMakeup;
            x = x + driveAmount * (shaped - x);
        }

        // ----- Wavefolder -----
        if (foldAmount > 0.0f)
        {
            const float folded = wavefolder.process(x);
            x = x + foldAmount * (folded - x);
        }
        return x;
    }

    // Store one pitch-envelope input; mark the LUTs dirty only on a change.
    void setPitchEnvInput_(float& member, float value) noexcept
    {
        if (value == member)
            return;
        member         = value;
        pitchEnvDirty_ = true;
    }

    // Rebuild the LUTs if an input changed and the envelope is enabled. A
    // disabled envelope (time 0) is never read (processPitchEnvelope() returns
    // the natural fundamental, noteOn() does not start it), so it stays dirty
    // until it is enabled.
    void ensurePitchEnvBuilt_() noexcept
    {
        if (pitchEnvDirty_ && prepared_ && pitchEnvTimeMs_ > 0.0f)
        {
            rebuildPitchEnv_();
            pitchEnvDirty_ = false;
        }
    }

    // Rebuild the PitchSegmentEnvelope LUTs from the current parameter state.
    // Runs O(256) powf per segment for the power-curve table fill. Called at
    // prepare time and from ensurePitchEnvBuilt_(), which runs on the audio
    // thread at note-on (VoicePool applies the pad config inside noteOn) and
    // in processPitchEnvelope(), but only when an input changed.
    void rebuildPitchEnv_() noexcept
    {
        ++pitchEnvRebuildCount_;
        // Use sample-time of at least 1 ms when the env is "enabled" so a stage
        // of exactly 0 samples doesn't produce a divide-by-zero in the LUT
        // phase calculation. When the user-set time is 0, we still call
        // configureSingle with zero-length tables -- process() short-circuits
        // on totalSamples_ == 0.
        const float effectiveMs = std::max(pitchEnvTimeMs_, 0.0f);
        if (!pitchEnvKneeEnabled_)
        {
            pitchEnv_.configureSingle(
                pitchEnvStartHz_, pitchEnvEndHz_, effectiveMs,
                pitchEnvCurve1Amount_);
        }
        else
        {
            pitchEnv_.configureThreePoint(
                pitchEnvStartHz_, pitchEnvMidHz_, pitchEnvEndHz_,
                effectiveMs, pitchEnvMidFraction_,
                pitchEnvCurve1Amount_, pitchEnvCurve2Amount_);
        }
    }
};

} // namespace Membrum
