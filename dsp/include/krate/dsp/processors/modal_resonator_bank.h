#pragma once

// ==============================================================================
// ModalResonatorBank - Bank of damped coupled-form resonators
// ==============================================================================
// Layer 2 Processor | Namespace: Krate::DSP
//
// Up to 96 parallel modes using the Gordon-Smith coupled-form topology.
// SoA memory layout with 32-byte alignment for SIMD processing.
// Chaigne-Lambourg frequency-dependent damping model.
// ==============================================================================

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/dsp_utils.h>
#include <krate/dsp/primitives/biquad_section_d.h>
#include <krate/dsp/processors/iresonator.h>
#include <krate/dsp/processors/modal_resonator_bank_simd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>


namespace Krate::DSP {

/// Internal bandpass filter for bowed-mode velocity taps (FR-020).
/// Standard biquad BPF: b1 is always 0 for BPF, so only b0, b2 are stored.
struct BowedModeBPF {
    float b0{0.0f};  ///< Feedforward coefficient (= alpha)
    float b2{0.0f};  ///< Feedforward coefficient (= -alpha)
    float a1{0.0f};  ///< Feedback coefficient
    float a2{0.0f};  ///< Feedback coefficient
    float z1{0.0f};  ///< State variable
    float z2{0.0f};  ///< State variable

    /// Compute BPF coefficients for the given center frequency and Q.
    void setCoefficients(float freq, float q, double sampleRate) noexcept
    {
        const float w0 = 2.0f * std::numbers::pi_v<float> * freq
                          / static_cast<float>(sampleRate);
        const float alpha = std::sin(w0) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        b0 = alpha / a0;
        b2 = -alpha / a0;
        a1 = (-2.0f * std::cos(w0)) / a0;
        a2 = (1.0f - alpha) / a0;
    }

    /// Process one sample through the bandpass filter (Direct Form II Transposed).
    [[nodiscard]] float process(float input) noexcept
    {
        float output = b0 * input + z1;
        // float-state-ok: the bank runs a tap below kBowedDoubleBelowFsRatio fs as a double section (T5.73)
        z1 = /* b1 * input = 0 */ -a1 * output + z2;
        z2 = b2 * input - a2 * output;
        return output;
    }

    /// Reset filter state to zero.
    void reset() noexcept
    {
        z1 = 0.0f;
        z2 = 0.0f;
    }
};

// C4324: structure padded due to alignas -- intentional for SIMD arrays
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
class ModalResonatorBank : public IResonator {
public:
    static constexpr int kMaxModes = 96;
    static constexpr int kNumBowedModes = 8;
    /// A bowed-mode tap below this fraction of the sample rate runs as a double section
    /// (block-rate audit T5.73). A float RBJ band-pass at Q 50 leaves the 0.05 dB bar up to
    /// 0.0026 fs (worst of 0.98 to 1.02 fc: 50 Hz at 192 kHz -8.0 dB, 300 Hz -0.29 dB, 500 Hz
    /// -0.053 dB; 90 Hz at 44.1 kHz -0.15 dB) and stays within 0.035 dB from 0.0034 fs up, so
    /// the taps from 132 Hz up at 44.1 kHz keep the float section and render as before.
    static constexpr double kBowedDoubleBelowFsRatio = 3.0e-3;
    /// The weighted bowed loop's output level (user ruling 2026-12-12, "Fix, level-match, re-pin"). The bow force
    /// used to enter as the impulse input gains (6 to 100 times the FR-024 bow weights) plus the bow weights: that
    /// drove the modes into the 0.707 soft clip and the loop into chaos, its pitch wandering -18 to +3.5 cents and
    /// its brightness -7 to +31 % within one render and differing per platform ("RULE-1207-BOW-VOICING bank").
    /// Through the bow weights alone it is stable and 4.43 dB quieter; this restores the level (the test's render,
    /// mean RMS over 1-4 s: 0.6885 before across four builds, 0.4134 after; peak 0.95 after). It scales the bank's
    /// output after the bowed-mode taps have read it.
    static constexpr float kBowedOutputLevel = 1.6655f;

    /// Mode-count granularity handed to the Highway kernel.
    ///
    /// The kernel's SCALAR TAIL (`modal_resonator_bank_simd.cpp`, the
    /// `for (; i < count; ++i)` loop) is pathologically expensive relative to
    /// the vector body: measured on this repo's MSVC/AVX2 Release build,
    /// 512 samples of an 8-mode bank cost 4,328 ns/block while a 9-mode bank
    /// — one single scalar iteration more — cost 50,631 ns/block, and every
    /// count that is a multiple of the lane width came in at 4,300-6,700 ns
    /// while every count that is not came in at 41,000-58,000 ns. Padding the
    /// count up to a whole number of vectors removes the tail entirely and
    /// restores the vector-body figure (11 modes: 51,520 -> 5,582 ns/block,
    /// with an unchanged output sum).
    ///
    /// 16 is the float lane count of AVX-512, so it is a multiple of every
    /// x86 and NEON lane count Highway can dispatch to here; on a wider
    /// scalable vector (SVE/RVV) the tail simply survives, which is the
    /// pre-existing behaviour. `kMaxModes % kSimdModeGranularity == 0`, so the
    /// padded count is always in bounds.
    ///
    /// The padding lanes are NOT free-floating: `computeModeCoefficients`
    /// zeroes epsilon/radius/inputGain AND the oscillator state above
    /// `numModes_`, so each padded lane evaluates
    /// `s_new = 0*(0 + 0*c) + 0*excitation = 0` and contributes exactly 0.0f
    /// to the mode sum. Only the ORDER of the floating-point accumulation
    /// changes (the former scalar-tail additions now land inside the vector
    /// reduction), never the set of non-zero terms.
    static constexpr int kSimdModeGranularity = 16;
    static_assert(kMaxModes % kSimdModeGranularity == 0,
                  "the padded mode count must never index past the state arrays");

    /// Direct per-mode damping-law coefficients.
    /// R_k = exp(-(b1 + b3 * f_k^2 + e_k) / sampleRate), where e_k is the
    /// optional per-mode extra decay rate (s^-1, non-negative) a caller passes
    /// to the `setModes` / `updateModes` overloads that take one (0 otherwise);
    /// an optional per-mode decay-rate scale multiplies that whole rate.
    /// Phase 8: exposed as first-class params so presets can dial in
    /// material character (wood vs metal vs glass vs plastic) independent
    /// of the decayTime/brightness convenience pair.
    struct DampingLaw {
        float b1{0.0f};  ///< Flat damping, s^-1 (legacy: 1 / decayTime)
        float b3{0.0f};  ///< Frequency-squared damping coefficient. Multiplies
                         ///< f^2 with f in **Hz** (not angular freq), so its
                         ///< units are s (decayRate_k = b1 + b3*f^2 is s^-1). A
                         ///< value expressed per rad^2 would be (2*pi)^2 ~= 39.5x
                         ///< too large -- see computeModeCoefficients() which
                         ///< never converts Hz->rad/s.
    };

    /// Legacy b3 ceiling. Matches the (1 - brightness) * kMaxB3 formulation
    /// retained for backward-compat callers.
    static constexpr float kLegacyMaxB3 = 4.0e-5f;

    /// Build a DampingLaw from the legacy (decayTime, brightness) pair.
    /// decayTime is the 1/e amplitude time constant for low-frequency modes
    /// (b1 = 1/decayTime), NOT the T60: T60 = ln(1000) * decayTime ~= 6.9x
    /// decayTime. (Historic comment claimed t60 -- every caller is tuned to
    /// the actual 1/e behaviour, so reconciling the semantics is a separate
    /// audited change; see 06-orchestralKit-fix-plan.md D9.) brightness
    /// rebalances the b3 term so brightness=1.0 removes frequency-squared
    /// damping.
    [[nodiscard]] static DampingLaw dampingLawFromLegacy(float decayTime,
                                                         float brightness) noexcept
    {
        decayTime = std::clamp(decayTime, 0.01f, 5.0f);
        brightness = std::clamp(brightness, 0.0f, 1.0f);
        return DampingLaw{.b1 = 1.0f / decayTime, .b3 = (1.0f - brightness) * kLegacyMaxB3};
    }

    ModalResonatorBank() noexcept = default;
    ~ModalResonatorBank() override = default;

    // -------------------------------------------------------------------------
    // Output-stage configuration (Phase 11 / spec 145)
    //
    // The bank has historically applied a per-sample soft-clip at +/-0.707
    // (`kSoftClipThreshold`) to its summed mode output, plus no
    // mode-count normalisation. This is BIBO-safe but produces "gain-staging
    // masquerading as safety" -- on percussive transients the modal sum sits
    // pinned at the clipper ceiling for the entire ring-out, which silently
    // masks per-mode damping modulation (Material, decay, b1/b3, etc.).
    //
    // The defaults are kept at LEGACY to preserve bit-identity for existing
    // consumers (Innexus' physical_model_mixer expects clipped input). New
    // consumers (Membrum's percussion voices) opt into the transparent
    // path via these setters. Field-standard analogues:
    //   - Faust physmodels.lib `:> /(nModes)` summation normalisation
    //   - STK Modal -- no output clipping
    //   - Bilbao NSS -- stability via energy methods, not output saturation
    // See plugins/membrum spec 145 research notes for full citations.
    // -------------------------------------------------------------------------

    /// Linear gain applied to the summed bank output (before the soft-clip).
    /// Default 1.0 preserves the historical scale. Callers that want the
    /// Faust-style "sum-of-N-modes" headroom apply `1/N` or `1/sqrt(N)`
    /// here; callers with body-specific amplitude profiles (Bessel Membrane,
    /// Bell, etc.) can compute and pass `1 / sum(amplitudes)` for an
    /// amplitude-aware peak ceiling.
    void setOutputGain(float gain) noexcept { outputGain_ = gain; }

    /// Configure the soft-clip threshold applied to the summed bank output.
    /// `threshold > 0` engages the tanh-shaped clipper at that level
    /// (`softClip(x / threshold) * threshold`). `threshold <= 0` disables
    /// the clipper entirely. Default is `kSoftClipThreshold = 0.707f`
    /// (-3 dBFS) -- preserves Innexus' physical_model_mixer bit-identity.
    /// Membrum's non-feedback voices raise this to 1.0 so the clipper only
    /// engages at near-clip levels rather than masking transient damping
    /// modulation throughout the entire ring-out.
    void setOutputSoftClipThreshold(float threshold) noexcept
    {
        outputSoftClipThreshold_ = threshold;
    }

    /// Opt-in (default off: every existing consumer is unchanged): make an
    /// injected excitation ring each mode as a render at the reference rate
    /// (48 kHz by default) does, at every sample rate (fix plan T4.28,
    /// MB-276).
    ///
    /// The kernel s' = R(s + eps c) + g x, c' = R(c - eps s') answers a unit
    /// sample with h[n] = g R^n cos((n + 1/2) phi) / cos(phi / 2), where phi
    /// is the pole angle, sin^2(phi / 2) = R sin^2(pi f / fs) (from its
    /// transfer function g (1 - R z^-1) / (1 - R (2 - R eps^2) z^-1 +
    /// R^2 z^-2), eps = 2 sin(pi f / fs)). So the ring's amplitude and, for a
    /// heavily damped mode, its frequency depend on the rate: a lightly damped
    /// 16 kHz mode rings +1.6 dB at 44.1 kHz and -4.8 dB at 96 kHz against
    /// 48 kHz, and an 18 kHz mode with tau = 0.2 ms sits at 16.3 kHz at
    /// 48 kHz and 17.5 kHz at 96 kHz.
    ///
    /// Enabled, at any rate but the reference (below, 48 kHz is the default
    /// reference):
    /// - A mode below 48 kHz's Nyquist guard (0.49 x 48 kHz = 23.52 kHz) gets
    ///   the input gain that makes its response to a force at its pole
    ///   frequency, per unit force (H / fs: a strike is integrated per
    ///   sample), equal to the 48 kHz mode's. For a lightly damped mode that
    ///   is the ring-amplitude law g cos(pi f / fs) / cos(pi f / 48 kHz); for
    ///   a mode gone within a sample, which passes the strike straight
    ///   through, it is g fs / 48 kHz. Its eps puts the pole at the frequency
    ///   the 48 kHz pole has; that move fades out for a mode gone within about
    ///   a sample (kPoleMatchFull / kPoleMatchNone). Modes whose damping makes
    ///   less than 0.1 % of difference take the lightly damped form with the
    ///   first-order decay term (kLightDampingTier), which costs one sine.
    /// - A direct term kappa x is added to the output. A decaying cosine has
    ///   a mean, so a heavily damped mode passes the strike's low frequencies
    ///   at g (1 - R) / ((1 - R)^2 + R^2 eps^2); sampled at another rate that
    ///   level moves by up to 1 dB while the ring is matched. kappa is the sum
    ///   over the heavily damped modes of the 48 kHz mode's response at 0 Hz
    ///   minus this rate's.
    /// - A mode at or above 23.52 kHz (rates above 48 kHz only) has no 48 kHz
    ///   mode to match and rings as set; its response at 0 Hz, which a 48 kHz
    ///   render does not have, is subtracted through kappa (a heavily damped
    ///   ultrasonic mode otherwise adds a direct path to the audio band).
    /// - Each lightly damped mode well below a third of the reference rate
    ///   adds a g to a second direct term, highpassed above the lowest such mode,
    ///   which gives its skirt (its answer well above its frequency) the
    ///   reference skirt's level up to that third (skirtDirectCoefficient,
    ///   skirtWeight, skirtTerm; block-rate audit T9.70). Not while bow mode
    ///   is on. getDirectGain() does not include it.
    /// All of it is skipped by a branch at the reference rate, so a render
    /// there is unchanged. Takes effect at the next setModes / updateModes /
    /// retuneModes; `getModeFrequency` keeps returning the frequency that was
    /// set.
    /// Sources: J.O. Smith, Physical Audio Signal Processing, "Digital
    /// Sinusoid Generators" (the modified coupled form, eps = 2 sin(pi f T));
    /// the impulse response and |H| at the pole follow from the transfer
    /// function above and are checked by "MB-276 bank: one mode's energy per
    /// unit excitation is the same at 44.1 / 48 / 96 kHz", "MB-276 bank:
    /// heavily damped modes near Nyquist answer a strike as at 48 kHz" and
    /// "MB-276 bank: modes gone within a sample answer a strike as at 48 kHz"
    /// (dsp_processors_tests).
    ///
    /// `refFs` is the reference rate (block-rate audit T5.20, BR-189): 48 kHz
    /// by default (Membrum, ruling R12); Innexus passes 44.1 kHz. Everything
    /// above that reads "48 kHz" reads the reference rate. A non-finite or
    /// non-positive `refFs` keeps the default.
    void setRateInvariantExcitation(bool enabled, double refFs = kExcitationRefRate) noexcept
    {
        rateInvariantExcitation_ = enabled;
        excitationRefRate_ = (detail::isFinite(refFs) && refFs > 0.0)
            ? static_cast<float>(refFs)
            : kExcitationRefRate;
    }
    [[nodiscard]] bool getRateInvariantExcitation() const noexcept
    {
        return rateInvariantExcitation_;
    }
    /// The direct term of setRateInvariantExcitation (kappa of its note), as
    /// of the last setModes / updateModes / retuneModes; 0 at 48 kHz and
    /// without the opt-in.
    [[nodiscard]] float getDirectGain() const noexcept { return directGain_; }

    [[nodiscard]] float getOutputGain() const noexcept { return outputGain_; }
    [[nodiscard]] float getOutputSoftClipThreshold() const noexcept
    {
        return outputSoftClipThreshold_;
    }

    /// Sum of the per-mode input gains stored at the last setModes/updateModes
    /// call. With initially-in-phase impulse excitation the bank's transient
    /// peak amplitude is upper-bounded by this sum, so `1 / inputGainSum()`
    /// is the canonical "unit-peak" output gain that keeps the bank in its
    /// linear region for any body's amplitude profile (Bessel Membrane,
    /// Bell, Plate, etc.). Returns 1.0 if the bank has not yet been
    /// configured (avoids divide-by-zero in callers).
    [[nodiscard]] float getInputGainSum() const noexcept
    {
        return (inputGainSum_ > 1e-6f) ? inputGainSum_ : 1.0f;
    }

    // Non-copyable (large aligned arrays), movable
    ModalResonatorBank(const ModalResonatorBank&) = delete;
    ModalResonatorBank& operator=(const ModalResonatorBank&) = delete;
    ModalResonatorBank(ModalResonatorBank&&) noexcept = default;
    ModalResonatorBank& operator=(ModalResonatorBank&&) noexcept = default;

    /// Prepare for processing at the given sample rate.
    void prepare(double sampleRate) noexcept override
    {
        sampleRate_ = static_cast<float>(sampleRate);
        applyDynamicsCoefficients();
        prepared_ = true;
    }

    /// Switch the bank's dynamics: the 2 ms coefficient smoothing, the 5 ms
    /// envelope attack and the 5 / 30 ms energy followers. On (the default),
    /// `prepare()` computes them for its rate. Off, they stay at the values of
    /// a bank that was never prepared (exactly 0), while the rate still
    /// follows `prepare()`. Takes effect at once and survives later
    /// `prepare()` calls. Block-rate audit ruling R22 (b): Innexus prepares
    /// its per-voice bank for the rate only and switches the dynamics off, so
    /// the 44.1 kHz render its factory presets were voiced with does not move.
    void setDynamicsEnabled(bool on) noexcept
    {
        dynamicsEnabled_ = on;
        applyDynamicsCoefficients();
    }

    /// @return true when the dynamics are on (see setDynamicsEnabled).
    [[nodiscard]] bool getDynamicsEnabled() const noexcept
    {
        return dynamicsEnabled_;
    }

    /// Reset all filter states and envelope state to zero. Ends any release
    /// (`damp` / `raiseReleaseDecayRate`): the snapped radii carry none.
    void reset() noexcept
    {
        std::memset(sinState_, 0, sizeof(sinState_));
        std::memset(cosState_, 0, sizeof(cosState_));
        envelopeState_ = 0.0f;
        previousEnvelope_ = 0.0f;
        skirtHp_.reset();  // T9.70
        if (releaseRate_ != 0.0f) {
            releaseRate_ = 0.0f;
            updateDampingLaw(storedDampingLaw_);
        }
        // Snap smoothed arrays to targets
        std::memcpy(epsilon_, epsilonTarget_, sizeof(epsilon_));
        std::memcpy(radius_, radiusTarget_, sizeof(radius_));
        std::memcpy(decay_, decayTarget_, sizeof(decay_));
        std::memcpy(inputGain_, inputGainTarget_, sizeof(inputGain_));
        decayDitherState_ = kDecayDitherSeed;
        // Reset bowed-mode filters
        for (auto& f : bowedModeFilters_)
            f.reset();
        for (auto& d : bowedModeSectionsD_)
            d.reset();
        bowedModeSumVelocity_ = 0.0f;
    }

    /// Configure all modes from analyzed harmonic data.
    /// Clears filter states (for note-on).
    void setModes(
        const float* frequencies,
        const float* amplitudes,
        int numPartials,
        float decayTime,
        float brightness,
        float stretch,
        float scatter
    ) noexcept
    {
        setModes(frequencies, amplitudes, numPartials,
                 dampingLawFromLegacy(decayTime, brightness),
                 stretch, scatter);
    }

    /// Configure all modes with an explicit per-mode damping law.
    /// Phase 8 (#3): lets presets dial in b1/b3 directly instead of
    /// routing through decayTime/brightness.
    void setModes(
        const float* frequencies,
        const float* amplitudes,
        int numPartials,
        DampingLaw damping,
        float stretch,
        float scatter
    ) noexcept
    {
        setModes(frequencies, amplitudes, numPartials, damping, stretch, scatter,
                 nullptr);
    }

    /// Configure all modes with an explicit damping law plus an optional
    /// per-mode extra decay rate: R_k = exp(-(b1 + b3*f_k^2 + e_k)/sampleRate),
    /// e_k = max(extraDecayRate[k], 0) in s^-1 (a mode-dependent loss the
    /// b1 + b3*f^2 law cannot express, e.g. a membrane's radiation damping).
    /// `extraDecayRate` holds `numPartials` values; nullptr means e_k = 0, the
    /// same law as the overload without it.
    ///
    /// `decayRateScale` (optional, `numPartials` values) multiplies mode k's
    /// WHOLE rate: R_k = exp(-max((b1 + b3*f_k^2 + e_k) * s_k, kMinDecayRate)
    /// / sampleRate), s_k = max(decayRateScale[k], 0), floored at the bank's
    /// b1 floor so every mode still decays (a per-mode decay tilt the
    /// b1 + b3*f^2 law cannot express, e.g. Membrum's Decay Skew, fix plan
    /// T4.8). nullptr means s_k = 1 and evaluates the law without the scale.
    /// Both arrays are kept by `updateDampingLaw` until the next `setModes` /
    /// `updateModes`.
    void setModes(
        const float* frequencies,
        const float* amplitudes,
        int numPartials,
        DampingLaw damping,
        float stretch,
        float scatter,
        const float* extraDecayRate,
        const float* decayRateScale = nullptr
    ) noexcept
    {
        // Clear filter states on note-on (FR-018)
        std::memset(sinState_, 0, sizeof(sinState_));
        std::memset(cosState_, 0, sizeof(cosState_));
        envelopeState_ = 0.0f;
        previousEnvelope_ = 0.0f;
        skirtHp_.reset();  // T9.70
        releaseRate_ = 0.0f;  // a note-on ends any release
        decayDitherState_ = kDecayDitherSeed;  // a note-on renders the same whatever came before
        computeModeCoefficients(frequencies, amplitudes, numPartials,
                                damping.b1, damping.b3, stretch, scatter, true,
                                extraDecayRate, decayRateScale);
    }

    /// Update mode coefficients without clearing filter states.
    /// Used during frame transitions (FR-019).
    void updateModes(
        const float* frequencies,
        const float* amplitudes,
        int numPartials,
        float decayTime,
        float brightness,
        float stretch,
        float scatter
    ) noexcept
    {
        updateModes(frequencies, amplitudes, numPartials,
                    dampingLawFromLegacy(decayTime, brightness),
                    stretch, scatter);
    }

    /// Update mode coefficients with explicit damping law (state-preserving).
    void updateModes(
        const float* frequencies,
        const float* amplitudes,
        int numPartials,
        DampingLaw damping,
        float stretch,
        float scatter
    ) noexcept
    {
        updateModes(frequencies, amplitudes, numPartials, damping, stretch, scatter,
                    nullptr);
    }

    /// State-preserving update with an optional per-mode extra decay rate and
    /// an optional per-mode decay-rate scale (see the `setModes` overload that
    /// takes them; nullptr = none).
    void updateModes(
        const float* frequencies,
        const float* amplitudes,
        int numPartials,
        DampingLaw damping,
        float stretch,
        float scatter,
        const float* extraDecayRate,
        const float* decayRateScale = nullptr
    ) noexcept
    {
        computeModeCoefficients(frequencies, amplitudes, numPartials,
                                damping.b1, damping.b3, stretch, scatter, false,
                                extraDecayRate, decayRateScale);
    }

    /// State-preserving retune that keeps each ringing mode's amplitude:
    /// `updateModes` + `snapCoefficients`, then every mode is put back on an
    /// orbit of the amplitude it had (fix plan T2.21, MB-270). Takes the same
    /// arguments as `updateModes`, including the optional per-mode extra decay
    /// rates and decay-rate scales (nullptr = none).
    ///
    /// The kernel is the magic circle s' = R(s + eps c) + g x,
    /// c' = R(c - eps s'), eps = 2 sin(pi f / fs). With R = 1 it conserves
    /// Q = s^2 + c^2 + eps s c (an ellipse, not a circle), and its output s
    /// peaks at A = sqrt(Q / (1 - eps^2 / 4)). A retune that changes eps and
    /// carries (s, c) over moves the mode onto another ellipse: A jumps by a
    /// phase-dependent amount, and a slow sweep scales A by
    /// cos(pi f / fs)^(-1/2). Both depend on the sample rate. Here s is kept
    /// (the output continues from the same sample) and c is replaced by the
    /// root of c'^2 + eps' s c' + s^2 - A^2 (1 - eps'^2 / 4) = 0 nearest the
    /// old c, so the mode keeps A.
    ///
    /// Sources: M. Vicanek, "A New Recursive Quadrature Oscillator", 2015,
    /// section 4 (a coefficient change moves a free-running recursive
    /// oscillator onto "another ellipse") and Appendix (the magic circle,
    /// k = 2 sin(w/2)); J.O. Smith, Physical Audio Signal Processing,
    /// "Digital Sinusoid Generators" (the modified coupled form,
    /// eps = 2 sin(pi f T)). The invariant is derived in the audit report
    /// (MB-270), not stated in either source.
    ///
    /// Opt-in: `updateModes`, `snapCoefficients`, `smoothCoefficients` and
    /// `setModes` are unchanged, so callers of those stay bit-identical.
    /// Allocation-free, for a control-rate caller (at most kMaxModes modes).
    /// A mode that is inactive after the retune, or was not part of the
    /// previous mode set, keeps its state untouched. On silent state
    /// (s = c = 0, e.g. right after `setModes`) the correction is a no-op.
    void retuneModes(
        const float* frequencies,
        const float* amplitudes,
        int numPartials,
        DampingLaw damping,
        float stretch,
        float scatter,
        const float* extraDecayRate = nullptr,
        const float* decayRateScale = nullptr
    ) noexcept
    {
        // setRateInvariantExcitation at a rate other than 48 kHz (a branch:
        // every other bank runs the code below as before).
        if (rateInvariantExcitation_ && sampleRate_ != excitationRefRate_) {
            retuneModesReferenced(frequencies, amplitudes, numPartials, damping, stretch,
                                  scatter, extraDecayRate, decayRateScale);
            return;
        }

        const int previousModes = numModes_;
        double ampSq[kMaxModes];
        for (int k = 0; k < previousModes; ++k) {
            const double s = sinState_[k];
            const double c = cosState_[k];
            const double e = epsilon_[k];
            ampSq[k] = (s * s + c * c + e * s * c) / std::max(1.0 - 0.25 * e * e, 1.0e-12);
        }

        computeModeCoefficients(frequencies, amplitudes, numPartials,
                                damping.b1, damping.b3, stretch, scatter, false,
                                extraDecayRate, decayRateScale);
        snapCoefficients();

        const int n = std::min(previousModes, numModes_);
        for (int k = 0; k < n; ++k) {
            if (!active_[k]) continue;
            const double s = sinState_[k];
            const double c = cosState_[k];
            const double e = epsilon_[k];
            // Discriminant (4 - e^2)(A^2 - s^2), clamped at its domain edge.
            const double disc = std::max((4.0 - e * e) * (ampSq[k] - s * s), 0.0);
            const double root = std::sqrt(disc);
            const double c1 = 0.5 * (-e * s + root);
            const double c2 = 0.5 * (-e * s - root);
            cosState_[k] = static_cast<float>(
                std::abs(c1 - c) <= std::abs(c2 - c) ? c1 : c2);
        }
    }

    /// Snap the smoothed coefficient arrays (epsilon/radius/inputGain) onto
    /// their targets WITHOUT touching the resonator states.
    ///
    /// This is the state-preserving half of `reset()` (`:199-201` snaps the same
    /// three arrays but also zeroes `sinState_`/`cosState_`), and the same snap
    /// `setModes` performs internally (`computeModeCoefficients(..., true)`).
    ///
    /// Why it exists: `smoothCoefficients()` runs once per `processBlock` call
    /// (`:357`), NOT once per sample, so the smoothing trajectory is a function
    /// of how the caller partitions a buffer -- 16 calls for one 1024-sample
    /// block, 27 for the same 1024 samples delivered as 100+...+24. A caller
    /// that already retunes on its own fixed control grid (Seraphis'
    /// `ContinuousBody`, 64-sample chunks) can call `updateModes()` and then
    /// this, which leaves `target - current == 0` and makes the per-block
    /// smoothing an exact no-op, so the render no longer depends on the host's
    /// block size. Such a caller supplies its own continuity by retuning on a
    /// fine grid behind a dirty gate.
    ///
    /// Strictly additive: no existing call path invokes it, so every current
    /// consumer is bit-identical.
    /// Read-only views of the freshly-computed coefficient TARGETS.
    ///
    /// `setModes`/`updateModes` leave these holding, per mode, exactly the
    /// `2 sin(pi f_w / fs)`, `exp(-(b1 + b3 f_w^2 + e_k)/fs)` (times s_k and
    /// floored when a decay-rate scale was passed) and amplitude the bank
    /// will run - after the stretch and scatter warps, after the amplitude cull
    /// and after the Nyquist cull (a culled mode reads back as three zeros).
    /// A caller that needs to reason about the bank's steady-state gain can
    /// therefore read them instead of re-deriving `f_w` and its transcendentals
    /// from the frequency table, which is both cheaper and guaranteed to
    /// describe the same mode set. Valid until the next `setModes`,
    /// `updateModes` or `updateDampingLaw`. Length is `getNumModes()`.
    [[nodiscard]] const float* getEpsilonTargets() const noexcept { return epsilonTarget_; }
    [[nodiscard]] const float* getRadiusTargets() const noexcept { return radiusTarget_; }
    [[nodiscard]] const float* getInputGainTargets() const noexcept { return inputGainTarget_; }

    void snapCoefficients() noexcept
    {
        // Only the lanes the kernel actually advances. Copying all kMaxModes
        // (96) would be three times as much memory traffic as the mode set
        // needs, on a path a control-grid caller runs every 64 samples.
        const auto bytes = static_cast<std::size_t>(numSimdModes_) * sizeof(float);
        std::memcpy(epsilon_, epsilonTarget_, bytes);
        std::memcpy(radius_, radiusTarget_, bytes);
        std::memcpy(decay_, decayTarget_, bytes);
        std::memcpy(inputGain_, inputGainTarget_, bytes);
    }

    /// Re-compute per-mode radii with a new damping law, preserving
    /// currently-configured frequencies, amplitudes, and stretch/scatter, and
    /// the per-mode extra decay rates and decay-rate scales of the last
    /// `setModes` / `updateModes`.
    /// Phase 8 (#3 + preparation for #7): cheap enough to call block-rate.
    void updateDampingLaw(DampingLaw damping) noexcept
    {
        storedDampingLaw_ = damping;
        const float b1 = damping.b1;
        const float b3 = damping.b3;
        for (int k = 0; k < numModes_; ++k) {
            if (!active_[k]) continue;
            float eps = epsilonTarget_[k];
            if (eps <= 0.0f) continue;
            float f_w = std::asin(eps * 0.5f) * sampleRate_
                        / std::numbers::pi_v<float>;
            // setRateInvariantExcitation moved eps: the law reads the
            // frequency that was set (a branch: a bank without it is
            // unchanged). eps, the input gain and the direct term keep the
            // values the previous radius gave them until the next setModes /
            // updateModes / retuneModes.
            if (rateInvariantExcitation_ && sampleRate_ != excitationRefRate_)
                f_w = referencedModeFrequency(eps, radiusTarget_[k]);
            float decayRate_k = b1 + b3 * f_w * f_w;
            // A branch, not `+ 0`: a bank without extra rates evaluates the
            // same expression as before (see computeModeCoefficients).
            if (hasExtraDecayRate_)
                decayRate_k += extraDecayRate_[k];
            // Same for the per-mode scale (a branch, not `* 1`).
            if (hasDecayRateScale_)
                decayRate_k = std::max(decayRate_k * decayRateScale_[k], kMinDecayRate);
            // A branch, not `+ 0`: a bank that never releases keeps its exact
            // arithmetic under fast-math contraction.
            if (releaseRate_ > 0.0f)
                decayRate_k += releaseRate_;
            const float x = -decayRate_k / sampleRate_;
            radiusTarget_[k] = std::exp(x);
            decayTarget_[k] = -std::expm1(x);
        }
    }

    /// Process a single sample through the resonator bank.
    /// Includes per-sample coefficient smoothing (for single-sample callers).
    [[nodiscard]] float processSample(float excitation) noexcept
    {
        return processSample(excitation, 1.0f);
    }

    /// Block-rate coefficient smoothing -- call once at block start when the
    /// caller is about to drive `processSampleNoSmooth` per sample. Pairs
    /// with the slow-path FeedbackExciter route in DrumVoice that needs
    /// strict per-sample body feedback but cannot use the SIMD `processBlock`
    /// path. Hoists the smoothCoefficients() work out of the per-sample inner
    /// loop (Phase 9 perf fix; without this the FeedbackExciter combos
    /// blew the per-voice CPU budget after the Phase 8B mode-count bump).
    void prepareBlockSmoothing() noexcept
    {
        smoothCoefficients();
    }

    /// Per-sample SIMD-accelerated process with coefficient smoothing already
    /// done block-rate by `prepareBlockSmoothing()`. Falls back to the scalar
    /// path when bowed-mode taps are active (the per-mode bow-weight injection
    /// can't be folded into the SIMD kernel's broadcast `excitation`) or when
    /// `decayScale != 1.0` (the per-mode std::pow on the radius isn't in the
    /// kernel either). Both fallbacks are cold paths -- bow mode is rarely
    /// engaged for the kit voice and decayScale only diverges during mallet
    /// choke. With setBowInjectionThroughInputGains, bow mode stays on the
    /// SIMD kernel (no per-mode bow weights) and only the taps are added.
    [[nodiscard]] float processSampleNoSmooth(float excitation,
                                              float decayScale = 1.0f) noexcept
    {
        if ((bowModeActive_ && !bowInjectViaInputGains_) || decayScale != 1.0f) {
            return processSampleCore(excitation, decayScale);
        }

        const float ex = applyTransientEmphasis(excitation);
        float modeSum = processModalBankSampleSIMD(
            sinState_, cosState_, epsilon_, decay_, inputGain_,
            ex, nextDecayDither(), numSimdModes_);
        // setRateInvariantExcitation's direct term; a branch, so a bank
        // without it evaluates the same expression as before.
        if (directGain_ != 0.0f)
            modeSum += directGain_ * ex;
        // T9.70: its skirt term (a branch, like the direct term); not in a
        // bowed loop, whose velocity taps read this output (the term belongs
        // to a strike; fed back, it moved Innexus's bowed pitch).
        if (skirtGain_ != 0.0f && !bowModeActive_)
            modeSum += skirtTerm(ex);

        const float output = applyOutputStage(modeSum);
        // setBowInjectionThroughInputGains: bow mode on the SIMD path still
        // runs the velocity taps (a branch: false on every other bank here).
        if (bowModeActive_)
            updateBowedModeTaps(output);
        return output;
    }

    /// Process a single sample with optional decay scaling (mallet choke).
    /// @param excitation Input excitation signal
    /// @param decayScale Decay acceleration factor:
    ///   - 1.0f = normal operation (no choke)
    ///   - >1.0f = accelerated decay (choke), applied as R_eff = pow(R, decayScale)
    ///   - Preserves relative damping between modes (material character retained)
    /// @note The pow() per mode is only computed when decayScale != 1.0f
    [[nodiscard]] float processSample(float excitation, float decayScale) noexcept
    {
        smoothCoefficients();
        return processSampleCore(excitation, decayScale);
    }

    /// Process a block of samples.
    /// Smooths coefficients once at block start (block-rate smoothing is
    /// sufficient for coefficient updates and saves ~9 FLOPs/mode/sample).
    /// Uses SIMD-accelerated mode loop via Highway dynamic dispatch.
    void processBlock(const float* input, float* output, int numSamples) noexcept
    {
        smoothCoefficients();
        for (int i = 0; i < numSamples; ++i) {
            float ex = applyTransientEmphasis(input[i]);

            // SIMD-accelerated mode loop (processes all modes for one sample).
            // `numSimdModes_`, not `numModes_`: see the kSimdModeGranularity
            // banner - the kernel's scalar tail costs ~9x the vector body.
            float modeSum = processModalBankSampleSIMD(
                sinState_, cosState_, epsilon_, decay_, inputGain_,
                ex, nextDecayDither(), numSimdModes_);
            // setRateInvariantExcitation's direct term (a branch: see
            // processSampleNoSmooth).
            if (directGain_ != 0.0f)
                modeSum += directGain_ * ex;
            // T9.70: its skirt term (see processSampleNoSmooth).
            if (skirtGain_ != 0.0f && !bowModeActive_)
                modeSum += skirtTerm(ex);

            output[i] = applyOutputStage(modeSum);
        }
        flushSilentModes();
    }

    /// Process a block of samples with decay scaling (mallet choke).
    void processBlock(const float* input, float* output, int numSamples,
                      float decayScale) noexcept
    {
        smoothCoefficients();
        for (int i = 0; i < numSamples; ++i) {
            output[i] = processSampleCore(input[i], decayScale);
        }
        flushSilentModes();
    }

    /// Check mode energy and zero out states below silence threshold (FR-027).
    /// With `setReactivateRingingModes(true)`, a culled mode whose energy is
    /// back at or above the threshold is re-activated (see there).
    void flushSilentModes() noexcept
    {
        for (int k = 0; k < numModes_; ++k) {
            float energy = sinState_[k] * sinState_[k] + cosState_[k] * cosState_[k];
            if (!active_[k]) {
                if (reactivateRingingModes_ && energy >= kSilenceThreshold) {
                    active_[k] = true;
                    ++numActiveModes_;
                }
                continue;
            }
            if (energy < kSilenceThreshold) {
                sinState_[k] = 0.0f;
                cosState_[k] = 0.0f;
                active_[k] = false;
                --numActiveModes_;
            }
        }
    }

    /// Opt-in (block-rate audit T4.7, BR-206): a culled mode still runs in the
    /// kernel, so input can ring it again. On, `flushSilentModes` re-activates
    /// such a mode once its energy is at or above the threshold; off (the
    /// default), a mode culled in a call that ended before the strike reached
    /// it (a 1-sample first call) stays out of damp / raiseReleaseDecayRate /
    /// updateDampingLaw and the active-mode count for good, so a caller that
    /// releases the bank or counts its modes renders differently per block
    /// size. Off keeps every other consumer's render exactly as it was.
    /// Survives `prepare()`, `reset()` and `setModes()`.
    void setReactivateRingingModes(bool on) noexcept { reactivateRingingModes_ = on; }

    /// @return Number of active (non-culled) modes
    [[nodiscard]] int getNumActiveModes() const noexcept
    {
        return numActiveModes_;
    }

    /// Sum over modes of the raw coupled-form state `sin^2 + cos^2`. It is
    /// invariant to `outputGain_` and the soft-clip stage (internal state
    /// only), and its mean over a mode's cycle is the mode's amplitude^2, but
    /// it is NOT a smooth envelope: the magic-circle update (processSampleCore
    /// and the SIMD kernel: s' = R(s + eps c) + in, c' = R(c - eps s')) leaves
    /// s and c half a sample off quadrature, so for a mode of amplitude A this
    /// reads A^2 (1 - sin(pi f / fs) sin(2 n w + w / 2)): a ripple at twice the
    /// mode frequency of +/- sin(pi f / fs) around A^2 (14.2 % for 2 kHz at
    /// 44.1 kHz; fix plan T4.14, MB-272). A single read is therefore off by up
    /// to that much; `getModalAmplitudeSq()` is the ripple-free form. Kept
    /// unchanged for its existing consumers. Neither accessor is the membrane
    /// energy of Marogna, Avanzini & Bank (DAFx-10, eq. 19), which weights
    /// each mode by its order.
    [[nodiscard]] float getModalEnergy() const noexcept
    {
        float energy = 0.0f;
        for (int k = 0; k < numModes_; ++k)
            energy += sinState_[k] * sinState_[k] + cosState_[k] * cosState_[k];
        return energy;
    }

    /// Sum over modes of the instantaneous amplitude^2, ripple-free: for the
    /// magic-circle update s' = R(s + eps c) + in, c' = R(c - eps s') with
    /// R = 1 and no input, Q = s^2 + c^2 + eps s c is constant along the
    /// orbit, and Q = A^2 (1 - eps^2 / 4) for a mode of amplitude A. This
    /// returns Sum_k (s_k^2 + c_k^2 + eps_k s_k c_k) / (1 - eps_k^2 / 4) with
    /// the RUNNING coefficient eps_k (the one the update uses), so a ringing
    /// mode reads its amplitude^2 at every sample, decaying with R only.
    /// Source: M. Vicanek, "A New Recursive Quadrature Oscillator", 2015,
    /// appendix "Magic Circle Oscillator" (the two outputs differ by "90
    /// degrees plus half a sample"), https://www.vicanek.de/articles/QuadOsc.pdf.
    /// The audit could not render that PDF's text; the invariant follows from
    /// the update by direct expansion: with u = s + eps c, s' = u and
    /// c' = c - eps u give s'^2 + c'^2 + eps s' c' = s^2 + c^2 + eps s c.
    /// Like getModalEnergy() it is invariant to `outputGain_`. Fix plan T4.14
    /// (MB-272): the tension-modulation and wire-coupling driver.
    [[nodiscard]] float getModalAmplitudeSq() const noexcept
    {
        float ampSq = 0.0f;
        // setRateInvariantExcitation at a rate other than 48 kHz (a branch:
        // every other bank evaluates the loop below as before). Its mapping
        // raises eps toward 2 for a heavily damped mode below 48 kHz, where
        // 1 / (1 - eps^2 / 4) reaches 1000 and no longer describes the mode:
        // a mode of radius R answers with amplitude^2 g^2 / cos^2(phi / 2),
        // cos^2(phi / 2) = 1 - R eps^2 / 4 (the damped pole's half-angle; see
        // the setter). With R = 1 that is the form below, so a ringing mode
        // reads the same. Right after a strike, a set of heavily damped modes
        // up to 20 kHz read +10.8 dB at 44.1 kHz against 48 kHz with the form
        // below and -1.35 dB with this one ("MB-276 bank: the amplitude
        // reading of a struck heavily damped set does not blow up"; fix plan
        // T4.28). The sum drives Membrum's tension modulation and Nonlinear
        // Coupling.
        if (rateInvariantExcitation_ && sampleRate_ != excitationRefRate_)
        {
            for (int k = 0; k < numModes_; ++k)
            {
                const float s = sinState_[k];
                const float c = cosState_[k];
                const float eps = epsilon_[k];
                ampSq += (s * s + c * c + eps * s * c)
                         / std::max(1.0f - 0.25f * radius_[k] * eps * eps, kMinCosSq);
            }
            return ampSq;
        }
        for (int k = 0; k < numModes_; ++k)
        {
            const float s = sinState_[k];
            const float c = cosState_[k];
            const float eps = epsilon_[k];
            ampSq += (s * s + c * c + eps * s * c) / (1.0f - 0.25f * eps * eps);
        }
        return ampSq;
    }

    /// Scale all mode radii toward a faster decay. Mirrors STK's Modal::damp()
    /// note-off idiom: multiply every active mode's radius (both smoothed and
    /// target) by `scale`, so the voice finishes through its own damping law
    /// instead of through an externally-applied amp-envelope release.
    /// The scale is also stored as an added decay rate (`-ln(scale) * fs`,
    /// s^-1), so the release survives later `updateModes` /
    /// `updateDampingLaw` calls until the next `setModes` or `reset`.
    /// Each call compounds, and the rate is per SAMPLE, so the same scale
    /// releases faster at a higher sample rate: a caller that wants a release
    /// time in seconds uses `raiseReleaseDecayRate` instead.
    /// @param scale in (0, 1]. 1.0 is a no-op; 0.97 shortens the effective
    /// T60 by a factor of ~30x for a nominal 500-sample release.
    void damp(float scale) noexcept
    {
        scale = std::clamp(scale, 0.0f, 1.0f);
        for (int k = 0; k < numModes_; ++k) {
            if (!active_[k])
                continue;
            radiusTarget_[k] *= scale;
            radius_[k] *= scale;
            // 1 - R scale = (1 - scale) + scale (1 - R), at full precision (T5.82)
            decayTarget_[k] = (1.0f - scale) + scale * decayTarget_[k];
            decay_[k] = (1.0f - scale) + scale * decay_[k];
        }
        // Domain clamp: damp(0) is reachable and log(0) is not finite.
        const float added = -std::log(std::max(scale, 1.0e-6f)) * sampleRate_;
        releaseRate_ = std::min(releaseRate_ + added, kMaxReleaseRate);
    }

    /// Raise the bank's added release decay rate to `ratePerSecond` (s^-1,
    /// applied to every mode on top of its damping law). The rate is in
    /// seconds, so the release time does not depend on the sample rate, and
    /// it is part of the law every retune applies, so `updateModes`,
    /// `updateDampingLaw` and `snapCoefficients` keep it. Idempotent: a call
    /// with a rate at or below the current one changes nothing, so a caller
    /// may repeat it without compounding. `setModes` and `reset` end it.
    void raiseReleaseDecayRate(float ratePerSecond) noexcept
    {
        const float r = std::clamp(ratePerSecond, 0.0f, kMaxReleaseRate);
        if (r <= releaseRate_)
            return;
        const float x = -(r - releaseRate_) / sampleRate_;
        const float f = std::exp(x);
        const float e = -std::expm1(x);  // 1 - f at full precision (T5.82)
        for (int k = 0; k < numModes_; ++k) {
            if (!active_[k])
                continue;
            radiusTarget_[k] *= f;
            radius_[k] *= f;
            // 1 - R f = (1 - f) + f (1 - R)
            decayTarget_[k] = e + f * decayTarget_[k];
            decay_[k] = e + f * decay_[k];
        }
        releaseRate_ = r;
    }

    /// @return the added release decay rate in s^-1 (0 when not releasing).
    [[nodiscard]] float getReleaseDecayRate() const noexcept
    {
        return releaseRate_;
    }

    /// @return true if prepare() has been called
    [[nodiscard]] bool isPrepared() const noexcept
    {
        return prepared_;
    }

    /// Get the frequency of mode k (Hz). Returns 0 if k is out of range.
    /// Recovers Hz from stored epsilon: f = asin(eps * 0.5) * sr / pi
    [[nodiscard]] float getModeFrequency(int k) const noexcept
    {
        if (k < 0 || k >= numModes_) return 0.0f;
        float eps = epsilonTarget_[k];
        if (eps <= 0.0f) return 0.0f;
        // setRateInvariantExcitation moved eps: undo it (a branch, so a bank
        // without it evaluates the expression below as before).
        if (rateInvariantExcitation_ && sampleRate_ != excitationRefRate_)
            return referencedModeFrequency(eps, radiusTarget_[k]);
        return std::asin(eps * 0.5f) * sampleRate_
               / std::numbers::pi_v<float>;
    }

    /// Get the frequency (Hz) mode k is RUNNING at: the same formula as
    /// `getModeFrequency`, applied to the smoothed coefficient instead of the
    /// target. The two differ while a retune is still being smoothed in, and
    /// agree after `snapCoefficients()`. Returns 0 if k is out of range.
    [[nodiscard]] float getLiveModeFrequency(int k) const noexcept
    {
        if (k < 0 || k >= numModes_) return 0.0f;
        float eps = epsilon_[k];
        if (eps <= 0.0f) return 0.0f;
        // As in getModeFrequency, with the running radius.
        if (rateInvariantExcitation_ && sampleRate_ != excitationRefRate_)
            return referencedModeFrequency(eps, radius_[k]);
        return std::asin(eps * 0.5f) * sampleRate_
               / std::numbers::pi_v<float>;
    }

    /// Get the number of configured modes.
    [[nodiscard]] int getNumModes() const noexcept { return numModes_; }

    /// Get the last applied damping law (for diagnostics / tests).
    [[nodiscard]] DampingLaw getDampingLaw() const noexcept
    {
        return storedDampingLaw_;
    }

    // =========================================================================
    // IResonator interface adapter methods (FR-020, FR-023, FR-024, FR-025)
    // =========================================================================

    /// Store frequency for use by the voice engine via IResonator.
    /// ModalResonatorBank receives frequencies via setModes()/updateModes(),
    /// so this stores the value for future setModes calls from the voice engine.
    void setFrequency(float f0) noexcept override
    {
        storedFrequency_ = f0;
    }

    /// Store decay time for use via IResonator interface.
    void setDecay(float t60) noexcept override
    {
        storedDecayTime_ = t60;
    }

    /// Store brightness for use via IResonator interface.
    void setBrightness(float brightness) noexcept override
    {
        storedBrightness_ = brightness;
    }

    /// Process one sample through the resonator bank (IResonator interface).
    /// Delegates to processSample() and updates energy followers.
    [[nodiscard]] float process(float excitation) noexcept override
    {
        float output = processSample(excitation);
        // Update dual energy followers (FR-023, FR-024)
        float squaredOutput = output * output;
        controlEnergy_ = controlAlpha_ * controlEnergy_
                       + (1.0f - controlAlpha_) * squaredOutput;
        perceptualEnergy_ = perceptualAlpha_ * perceptualEnergy_
                          + (1.0f - perceptualAlpha_) * squaredOutput;
        return output;
    }

    /// Get fast energy follower (tau ~5ms) (FR-023).
    [[nodiscard]] float getControlEnergy() const noexcept override
    {
        return controlEnergy_;
    }

    /// Get slow energy follower (tau ~30ms) (FR-023).
    [[nodiscard]] float getPerceptualEnergy() const noexcept override
    {
        return perceptualEnergy_;
    }

    /// Clear all internal state including energy followers (FR-025).
    void silence() noexcept override
    {
        reset();
        controlEnergy_ = 0.0f;
        perceptualEnergy_ = 0.0f;
        // bowedModeSumVelocity_ already cleared by reset()
    }

    /// Return bowed-mode summed velocity when active, else 0.0f.
    [[nodiscard]] float getFeedbackVelocity() const noexcept override
    {
        if (bowModeActive_)
            return bowedModeSumVelocity_;
        return 0.0f;
    }

    // =========================================================================
    // Bowed-mode coupling (FR-020, FR-024)
    // =========================================================================

    /// Enable/disable bowed-mode velocity taps.
    /// When active, getFeedbackVelocity() returns summed bandpass outputs.
    void setBowModeActive(bool active) noexcept
    {
        bool wasActive = bowModeActive_;
        bowModeActive_ = active;
        if (active && !wasActive) {
            // Initialize BPF coefficients from current mode frequencies
            initBowedModeFilters();
            recomputeBowWeights();
        }
        if (!active)
            bowedModeSumVelocity_ = 0.0f;
    }

    /// Set bow position for harmonic weighting of excitation input.
    /// Weight per mode k: sin((k+1) * pi * bowPosition)
    void setBowPosition(float position) noexcept
    {
        bowPosition_ = std::clamp(position, 0.0f, 1.0f);
        if (bowModeActive_)
            recomputeBowWeights();
    }

    /// Opt-in (default off; Membrum fix plan T6.11): in bow mode, the
    /// excitation enters every mode through its input gain alone, as outside
    /// bow mode, instead of adding the string-harmonic bow weights
    /// sin((k + 1) pi bowPosition) (FR-024), on every process path, and
    /// processSampleNoSmooth keeps the SIMD kernel; the bowed-mode velocity
    /// taps (getFeedbackVelocity) still run. For a bank whose modes are not a
    /// string's harmonic series (a drum head's modes: their input gains
    /// already hold the mode shapes at the contact point). Off, nothing
    /// changes.
    void setBowInjectionThroughInputGains(bool on) noexcept
    {
        bowInjectViaInputGains_ = on;
    }

private:
    /// The four dynamics coefficients for sampleRate_: computed when the
    /// dynamics are on, assigned exactly 0 (the unprepared values) when off.
    void applyDynamicsCoefficients() noexcept
    {
        if (dynamicsEnabled_)
        {
            smoothCoeff_ = std::exp(-1.0f / (kSmoothingTimeMs * 0.001f * sampleRate_));
            envelopeAttackCoeff_ = std::exp(-1.0f / (kEnvelopeAttackMs * 0.001f * sampleRate_));
            // Energy follower EMA coefficients (FR-023)
            controlAlpha_ = std::exp(-1.0f / (kControlEnergyTauMs * 0.001f * sampleRate_));
            perceptualAlpha_ = std::exp(-1.0f / (kPerceptualEnergyTauMs * 0.001f * sampleRate_));
        }
        else
        {
            smoothCoeff_ = 0.0f;
            envelopeAttackCoeff_ = 0.0f;
            controlAlpha_ = 0.0f;
            perceptualAlpha_ = 0.0f;
        }
    }

    // Voicing constants (may be promoted to parameters in future phases)
    // kTransientEmphasisGain may be promoted to a user-facing parameter in a future phase
    static constexpr float kTransientEmphasisGain = 4.0f;
    static constexpr float kMaxB3 = 4.0e-5f;
    static constexpr float kSilenceThreshold = 1e-12f;
    static constexpr float kNyquistGuard = 0.49f;
    /// Reference rate of setRateInvariantExcitation (fix plan T4.28).
    static constexpr float kExcitationRefRate = 48000.0f;
    /// setRateInvariantExcitation: sin(pi kNyquistGuard), the ceiling of
    /// eps / 2 (the largest value the unreferenced kernel is given).
    static constexpr float kMaxSinHalfAngle = 0.99950656f;
    /// 1 - kMaxSinHalfAngle^2: the floor of the squared cosines below.
    static constexpr float kMinCosSq = 9.866e-4f;
    /// setRateInvariantExcitation: a mode whose 48 kHz decay per sample x
    /// satisfies x <= kLightDampingMax and x tan^2(pi f / rate) <=
    /// kLightDampingTier at both rates takes the light-damping form; the two
    /// forms differ there by at most 0.05 % in gain and 0.015 % in frequency.
    static constexpr float kLightDampingMax = 0.01f;
    static constexpr float kLightDampingTier = 1.0e-3f;
    /// setRateInvariantExcitation: the 48 kHz radii between which the match
    /// of the pole frequency fades out (a mode that keeps 70 % of its
    /// amplitude per 48 kHz sample is matched in full, one that keeps 40 %
    /// or less not at all).
    static constexpr float kPoleMatchFull = 0.7f;
    static constexpr float kPoleMatchNone = 0.4f;
    /// setRateInvariantExcitation: the frequency, as a fraction of the
    /// reference rate, where the skirt term matches the reference skirt
    /// (16 kHz at 48 kHz, the top of the block-rate probe's bands; T9.70).
    static constexpr float kSkirtAnchorFraction = 1.0f / 3.0f;
    /// setRateInvariantExcitation: the decay per reference sample up to which
    /// a mode takes its whole part of the skirt term (48 /s, tau 21 ms at
    /// 48 kHz); none from twice it (T9.70, skirtWeight).
    static constexpr float kSkirtDampingFull = 0.001f;
    /// setRateInvariantExcitation: the skirt term's highpass sits this many
    /// times above the lowest mode that takes part (T9.70, updateSkirtTerm).
    static constexpr double kSkirtHighpassOverLowestMode = 2.0;
    /// setRateInvariantExcitation: `retuneModes` keeps the amplitude of a mode
    /// whose radius is at least this; below it the mode is gone within one
    /// retune interval (0.9^32 = 0.03).
    static constexpr float kRetuneRingRadius = 0.9f;
    static constexpr float kAmplitudeThresholdLinear = 0.0001f; // -80 dB
    static constexpr float kSmoothingTimeMs = 2.0f;
    static constexpr float kEnvelopeAttackMs = 5.0f;
    static constexpr float kSoftClipThreshold = 0.707f; // -3 dBFS
    static constexpr float kControlEnergyTauMs = 5.0f;     // FR-023: fast energy follower
    static constexpr float kPerceptualEnergyTauMs = 30.0f;  // FR-023: slow energy follower
    static constexpr float kBowInjectionGain = 0.01f;      // FR-020: bow force injection scaling
    /// Ceiling of the added release rate (s^-1): keeps it finite under
    /// repeated `damp` calls; at any audio rate it already zeroes a radius.
    static constexpr float kMaxReleaseRate = 1.0e6f;
    /// Floor of a mode's decay rate (s^-1): the b1 floor (the legacy
    /// decayTime clamp of 5.0 s), and the floor of a rate scaled by a per-mode
    /// decay-rate scale, so the longest T60 stays ln(1000) / 0.2 = 34.5 s and
    /// a voice keeps retiring.
    static constexpr float kMinDecayRate = 1.0f / 5.0f;
    /// Seed of the 1 - R dither (reset and setModes restart it).
    static constexpr std::uint32_t kDecayDitherSeed = 0x9E3779B9u;
    /// 2^-55: a signed 32-bit draw times this is uniform in [-2^-24, 2^-24).
    static constexpr float kDecayDitherScale = 0x1.0p-55f;

    // Golden-ratio-derived scatter displacement constant
    static constexpr float kScatterD =
        std::numbers::pi_v<float> * (std::numbers::phi_v<float> - 1.0f);

    // SoA state arrays (32-byte aligned for SIMD)
    alignas(32) float sinState_[kMaxModes]{};
    alignas(32) float cosState_[kMaxModes]{};
    alignas(32) float epsilon_[kMaxModes]{};
    alignas(32) float epsilonTarget_[kMaxModes]{};
    alignas(32) float radius_[kMaxModes]{};
    alignas(32) float radiusTarget_[kMaxModes]{};
    alignas(32) float inputGain_[kMaxModes]{};
    alignas(32) float inputGainTarget_[kMaxModes]{};
    /// Per-mode extra decay rate e_k (s^-1, >= 0) of the last setModes /
    /// updateModes that passed one; all zero, and hasExtraDecayRate_ false,
    /// after a call without one.
    alignas(32) float extraDecayRate_[kMaxModes]{};
    bool hasExtraDecayRate_ = false;
    /// Per-mode decay-rate scale s_k (>= 0) of the last setModes / updateModes
    /// that passed one. After a call without one hasDecayRateScale_ is false
    /// and the array is not read (s_k = 1 by a branch, so the law is the
    /// unscaled expression, not a multiplication by 1).
    alignas(32) float decayRateScale_[kMaxModes]{};
    bool hasDecayRateScale_ = false;
    /// setRateInvariantExcitation (fix plan T4.28); off by default.
    bool rateInvariantExcitation_ = false;
    /// setReactivateRingingModes (block-rate audit T4.7); off by default.
    bool reactivateRingingModes_ = false;
    bool active_[kMaxModes]{};

    int numActiveModes_ = 0;
    int numModes_ = 0;
    /// `numModes_` rounded up to `kSimdModeGranularity` (see its banner). Only
    /// the SIMD kernel sees this; every scalar loop still stops at `numModes_`.
    int numSimdModes_ = 0;
    float sampleRate_ = 44100.0f;
    float smoothCoeff_ = 0.0f;
    float envelopeState_ = 0.0f;
    float previousEnvelope_ = 0.0f;
    float envelopeAttackCoeff_ = 0.0f;
    bool prepared_ = false;
    /// setDynamicsEnabled (ruling R22 (b)); on by default.
    bool dynamicsEnabled_ = true;

    // Output-stage configuration (Phase 11 / spec 145). Defaults preserve the
    // historical "softClip-only at 0.707, no extra gain" behaviour so
    // existing consumers (Innexus physical_model_mixer) are bit-identical.
    // Membrum opts into the transparent path via the setters above.
    float outputGain_               = 1.0f;
    float outputSoftClipThreshold_  = kSoftClipThreshold;  // 0.707 default
    float inputGainSum_             = 0.0f;  // updated by computeModeCoefficients

    // IResonator energy followers (FR-023)
    float controlEnergy_ = 0.0f;
    float perceptualEnergy_ = 0.0f;
    float controlAlpha_ = 0.0f;
    float perceptualAlpha_ = 0.0f;

    // IResonator stored parameters (adapter state)
    float storedFrequency_ = 440.0f;
    float storedDecayTime_ = 0.5f;
    float storedBrightness_ = 0.5f;
    DampingLaw storedDampingLaw_{.b1 = 2.0f, .b3 = 2.0e-5f};
    /// Added release decay rate (s^-1) applied to every mode on top of the
    /// damping law; set by `damp` / `raiseReleaseDecayRate`, cleared by
    /// `setModes` and `reset`. 0 for a bank that never releases.
    float releaseRate_ = 0.0f;
    /// setRateInvariantExcitation: the direct term added to the mode sum
    /// (kappa x); 0 at 48 kHz and without the opt-in.
    float directGain_ = 0.0f;

    // Bowed-mode coupling state (FR-020)
    std::array<BowedModeBPF, kNumBowedModes> bowedModeFilters_{};
    float bowWeights_[kMaxModes]{};  ///< Harmonic weights for bow excitation
    float bowedModeSumVelocity_{0.0f};
    float bowPosition_{0.13f};
    bool bowModeActive_{false};
    bool bowInjectViaInputGains_{false};  ///< setBowInjectionThroughInputGains
    /// setRateInvariantExcitation's reference rate (block-rate audit T5.20);
    /// kExcitationRefRate by default. Last, in the tail padding (T5.54,
    /// RULE-1207-BOW-VOICING): declared beside rateInvariantExcitation_ it
    /// moved every member below it by 8 bytes, and the bowed loop (BowExciter
    /// on the velocity taps) follows the rounding of the code the compiler
    /// emits for that layout: Innexus's pm-bow-modal sat 30 cents sharp at
    /// 44.1 kHz. Here the bank keeps the layout it was voiced with ("RULE-1207-
    /// BOW-VOICING bank" in test_modal_bank_rate_invariance.cpp).
    float excitationRefRate_ = kExcitationRefRate;
    /// The double sections of the bowed-mode taps below kBowedDoubleBelowFsRatio fs
    /// (block-rate audit T5.73). Here, after excitationRefRate_, for the reason
    /// above: grown inside BowedModeBPF (24 to 88 B) they moved Innexus's bowed
    /// voice at 44.1 kHz by 8.9 cents with every tap still on its float section.
    std::array<BiquadSectionD, kNumBowedModes> bowedModeSectionsD_{};
    std::array<bool, kNumBowedModes> bowedModeUsesDouble_{};
    bool anyBowedModeDouble_ = false;
    /// 1 - radius_ and 1 - radiusTarget_ at full float precision; the recursion
    /// runs on these (x - d x). Near R = 1 a float radius holds 1 - R only in
    /// steps of 6e-8, which quantized a long decay's t60 (+0.60 % at 10 s at
    /// 192 kHz, -0.46 % at 40 s at 44.1 kHz; block-rate audit T5.82). The radius
    /// arrays stay for every other reader (getRadiusTargets, the amplitude and
    /// frequency readings, the retune, the decayScale choke). These three sit
    /// here, at the end, for the reason at excitationRefRate_ (the layout the
    /// bowed loop was voiced with).
    alignas(32) float decay_[kMaxModes]{};
    alignas(32) float decayTarget_[kMaxModes]{};
    /// State of the per-sample dither on 1 - R (nextDecayDither).
    std::uint32_t decayDitherState_ = kDecayDitherSeed;
    /// T9.70: setRateInvariantExcitation's skirt term (skirtTerm): its gain
    /// and its highpass. Last, for the reason at excitationRefRate_.
    float skirtGain_ = 0.0f;
    BiquadSectionD skirtHp_{};

    /// Recompute harmonic weights for bowed-mode excitation (FR-024).
    /// Weight per mode k: sin((k+1) * pi * bowPosition_)
    void recomputeBowWeights() noexcept
    {
        for (int k = 0; k < numModes_; ++k) {
            float weight = std::sin(static_cast<float>(k + 1)
                                    * std::numbers::pi_v<float> * bowPosition_);
            // Apply bow weight on top of existing gain
            // Note: inputGainTarget_ already has the base amplitude-derived gain.
            // The bow weight is applied multiplicatively in processSampleCore
            // when bowModeActive_ is true, via the bowWeights_ array.
            bowWeights_[k] = weight;
        }
    }

    /// Initialize bowed-mode BPF coefficients from current mode frequencies.
    void initBowedModeFilters() noexcept
    {
        // Configure the first kNumBowedModes filters from stored mode data.
        // Mode frequencies are derived from epsilonTarget_:
        //   epsilon = 2 * sin(pi * f / sampleRate)
        //   f = asin(epsilon / 2) * sampleRate / pi
        int numBowed = std::min(numModes_, kNumBowedModes);
        for (int k = 0; k < numBowed; ++k) {
            float eps = epsilonTarget_[k];
            if (eps <= 0.0f) continue;
            float freq = std::asin(eps * 0.5f) * sampleRate_
                         / std::numbers::pi_v<float>;
            if (freq > 0.0f && freq < sampleRate_ * 0.49f) {
                bowedModeFilters_[static_cast<size_t>(k)].setCoefficients(
                    freq, 50.0f, static_cast<double>(sampleRate_));
                setBowedModeSectionD(static_cast<size_t>(k), freq);
            }
        }
        anyBowedModeDouble_ = false;
        for (int k = 0; k < numBowed; ++k)
            anyBowedModeDouble_ = anyBowedModeDouble_ || bowedModeUsesDouble_[static_cast<size_t>(k)];
    }

    /// T5.73: the double section of bowed-mode tap k, when its corner is below
    /// kBowedDoubleBelowFsRatio fs (the same RBJ band-pass at Q 50 as BowedModeBPF).
    /// Both are TDF2: a tap that crosses over carries its state.
    void setBowedModeSectionD(size_t k, float freq) noexcept
    {
        const auto fs = static_cast<double>(sampleRate_);
        const bool useDouble = static_cast<double>(freq) < kBowedDoubleBelowFsRatio * fs;
        BowedModeBPF& f = bowedModeFilters_[k];
        BiquadSectionD& d = bowedModeSectionsD_[k];
        if (useDouble) {
            const double w0 = 2.0 * std::numbers::pi * static_cast<double>(freq) / fs;
            const double alpha = std::sin(w0) / (2.0 * 50.0);
            const double a0 = 1.0 + alpha;
            d.setCoefficients(BiquadSectionD{.b0 = alpha / a0, .b1 = 0.0, .b2 = -alpha / a0,
                                             .a1 = (-2.0 * std::cos(w0)) / a0, .a2 = (1.0 - alpha) / a0});
            if (!bowedModeUsesDouble_[k]) {
                d.z1 = static_cast<double>(f.z1);
                d.z2 = static_cast<double>(f.z2);
            }
        } else if (bowedModeUsesDouble_[k]) {
            f.z1 = static_cast<float>(d.z1);
            f.z2 = static_cast<float>(d.z2);
        }
        bowedModeUsesDouble_[k] = useDouble;
    }

    /// setRateInvariantExcitation's skirt term (block-rate audit T9.70): the
    /// direct gain per unit input gain of a ringing mode, at a rate other than
    /// the reference. Well above its frequency a lightly damped mode answers
    /// like the integrator g / (1 - z^-1), |H| = g / (2 sin(pi f / fs)), whose
    /// shape near Nyquist depends on the rate: against the reference mode
    /// (scaled by fs / ref) it reads (fs / ref) sin(pi f / fs) /
    /// sin(pi f / ref) too low, -1.25 dB at 16 kHz at 96 kHz (a membrane whose
    /// modes sit below 2.5 kHz had its 7.6-16 kHz output 0.3-1.2 dB weak at
    /// 88.2-192 kHz). That skirt is H = (g / 2)(1 - j cot(pi f / fs)), so a
    /// direct term a g gives it the magnitude g sqrt((1/2 + a)^2 +
    /// cot^2(pi f / fs) / 4), which matches the reference skirt's at
    /// f_a = ref / 3 (16 kHz at 48 kHz) when (1/2 + a)^2 = r^2 / (4 sin^2(pi / 3))
    /// - 1 / (4 sin^2(pi f_a / fs)) + 1/4, r = fs / ref; below f_a it is
    /// within 0.1 dB of the reference shape at 96 and 192 kHz. Near a mode's
    /// own frequency the term is negligible against the ring. Below a mode,
    /// where the reference and this rate agree, it does not belong: the term
    /// runs through a second-order highpass an octave above the lowest ringing
    /// mode (skirtTerm), so it does not lift the bands under the body's modes,
    /// where the bank answers weakly (a membrane's 40-200 Hz bands read
    /// +1.5 dB at 192 kHz without it). Second order: there the bank answers
    /// as j g f fs / (2 pi f_k^2), and a one-pole's j f / f_c is in phase with
    /// it (a 2 kHz heavy set read +0.56 dB at 250-500 Hz at 96 kHz), while a
    /// second-order section's -(f / f_c)^2 is in quadrature (and is the sign of
    /// the reference's own real part there). 0 at the reference rate (r = 1).
    [[nodiscard]] float skirtDirectCoefficient() const noexcept
    {
        const float r = sampleRate_ / excitationRefRate_;
        const float sinA = std::sin(std::numbers::pi_v<float> * kSkirtAnchorFraction * excitationRefRate_
                                    / sampleRate_);
        const float sinRef = std::sin(std::numbers::pi_v<float> * kSkirtAnchorFraction);
        const float sq = r * r / (4.0f * sinRef * sinRef) - 1.0f / (4.0f * sinA * sinA) + 0.25f;
        return std::sqrt(std::max(sq, 0.0f)) - 0.5f;
    }

    /// T9.70: how much of a mode's gain the skirt term takes. The flat term
    /// holds for a mode answering well above its frequency, and a ringing
    /// mode's answer between and below its neighbours is not that skirt: in
    /// full up to kSkirtDampingFull per reference sample, fading to none at
    /// twice it, and by 1 - (f / f_a)^2 in frequency, none at the anchor f_a
    /// (a mode near it has no skirt below f_a to correct, and its term would
    /// only reach the bands under it). The damping bound keeps the term off
    /// sets whose modes are short and crowd the bands the term reaches: with
    /// it at the light-damping tier (0.01) a 2 to 20 kHz set of 1 to 12 ms
    /// modes read +0.89 dB at 2-4 kHz under a pitch sweep at 96 kHz ("MB-276
    /// bank: a pitch sweep", bar 0.5; +0.39 without the term), +0.41 here.
    [[nodiscard]] float skirtWeight(float f, float decayRate) const noexcept
    {
        const float x = decayRate / excitationRefRate_;
        const float damping = std::clamp(2.0f - x / kSkirtDampingFull, 0.0f, 1.0f);
        const float u = f / (kSkirtAnchorFraction * excitationRefRate_);
        return damping * std::max(1.0f - u * u, 0.0f);
    }

    /// T9.70: skirtGain_ and skirtHp_ for the modes computeModeCoefficients
    /// has just set (at a rate other than the reference): the skirt-weighted
    /// sum of their input gains below the reference rate's Nyquist guard, and
    /// the highpass an octave above the lowest mode with a weight (the
    /// section's phase above its corner adds to the skirt's own, so it sits as
    /// low as the bands under the modes allow). A pass of its own, after
    /// that loop, which recomputes f_w and the decay rate with the loop's
    /// expressions: under MSVC /fp:fast any change to the loop moves the code
    /// emitted for it, and the sum inside the loop moved Innexus's bowed voice
    /// at 44.1 kHz by +3.79 cents (centroid +11 %, "RULE-1207-BOW-VOICING
    /// bank"), a rate where the term is not even used.
    void updateSkirtTerm(const float* frequencies, int numPartials, float b1, float b3, float B,
                         float C) noexcept
    {
        float skirtSum = 0.0f;
        float skirtLowHz = kNyquistGuard * excitationRefRate_;
        for (int k = 0; k < numPartials; ++k) {
            if (!active_[k])
                continue;
            const float n_k = static_cast<float>(k + 1);
            float f_w = frequencies[k] * std::sqrt(1.0f + B * n_k * n_k);
            f_w *= (1.0f + C * std::sin(static_cast<float>(k) * kScatterD));
            if (f_w >= kNyquistGuard * excitationRefRate_)
                continue;
            float decayRate = b1 + b3 * f_w * f_w;
            if (hasExtraDecayRate_)
                decayRate += extraDecayRate_[k];
            if (hasDecayRateScale_)
                decayRate = std::max(decayRate * decayRateScale_[k], kMinDecayRate);
            if (releaseRate_ > 0.0f)
                decayRate += releaseRate_;
            const float w = skirtWeight(f_w, decayRate);
            skirtSum += w * inputGainTarget_[k];
            if (w > 0.0f)
                skirtLowHz = std::min(skirtLowHz, f_w);
        }
        skirtGain_ = skirtDirectCoefficient() * skirtSum;
        skirtHp_.setCoefficients(highpassSectionD(kSkirtHighpassOverLowestMode * static_cast<double>(skirtLowHz),
                                                  std::numbers::sqrt2 / 2.0, static_cast<double>(sampleRate_)));
    }

    /// T9.70: the skirt term for one excitation sample: skirtGain_ x the
    /// excitation through a Butterworth highpass above the lowest ringing mode.
    [[nodiscard]] float skirtTerm(float ex) noexcept
    {
        return skirtGain_ * static_cast<float>(skirtHp_.process(static_cast<double>(ex)));
    }

    /// setRateInvariantExcitation, one mode below the reference rate's Nyquist
    /// guard at a rate other than the reference: replaces `eps` (in:
    /// 2 sin(pi f / fs)) and `gain` so the mode answers as the reference-rate
    /// mode does, and returns the mode's part of the direct term (see the
    /// setter). "48" below names the reference rate (48 kHz by default).
    /// Pure: reads only the sample rate and the reference rate.
    [[nodiscard]] float referenceModeTo48k(float f_w, float decayRate, float amp,
                                           float& eps, float& gain) const noexcept
    {
        const float x = decayRate / excitationRefRate_;  // 48 kHz decay per sample
        const float s48 = std::sin(std::numbers::pi_v<float> * f_w / excitationRefRate_);
        const float sFs = 0.5f * eps;
        // Both squared cosines are positive: f_w is below both Nyquist guards.
        const float c48Sq = std::max(1.0f - s48 * s48, kMinCosSq);
        const float cFsSq = std::max(1.0f - sFs * sFs, kMinCosSq);
        if (x <= kLightDampingMax
            && x * std::max(s48 * s48 / c48Sq, sFs * sFs / cFsSq) <= kLightDampingTier) {
            // Light damping: phi = 2 pi f / fs to within the tier, and
            // sqrt(R48 / R) = exp(u) to second order (|u| <= 0.006 down to
            // 22.05 kHz, so the third-order term is under 4e-8).
            const float u = 0.5f * decayRate * (1.0f / sampleRate_ - 1.0f / excitationRefRate_);
            const float h = 0.5f * u * u;
            eps = std::min(eps * (1.0f + u + h), 2.0f * kMaxSinHalfAngle);
            gain = amp * (1.0f - u + h) * std::sqrt(cFsSq / c48Sq);
            return 0.0f;
        }
        // 1 - R at both rates, from expm1 so a slow decay keeps its digits.
        const float om48 = -std::expm1(-x);
        const float omFs = -std::expm1(-decayRate / sampleRate_);
        const float r48 = 1.0f - om48;
        const float rFs = 1.0f - omFs;
        // sin(phi48 / 2), the 48 kHz pole half-angle.
        const float sinHalf48 = std::min(std::sqrt(r48) * s48, kMaxSinHalfAngle);
        // The eps whose pole sits at the 48 kHz pole's frequency
        // (sin^2(phi / 2) = R sin^2(theta / 2)), capped where the unreferenced
        // kernel's is: below 48 kHz a heavily damped pole cannot reach the
        // 48 kHz one near Nyquist. A mode that is gone within about a sample
        // at 48 kHz has no pole frequency worth matching (it passes the strike
        // straight through), so the move fades out between R48 =
        // kPoleMatchFull and kPoleMatchNone.
        const float match = std::clamp((r48 - kPoleMatchNone) / (kPoleMatchFull - kPoleMatchNone),
                                       0.0f, 1.0f);
        if (match > 0.0f) {
            const float halfFs = std::asin(sinHalf48) * (excitationRefRate_ / sampleRate_);
            const float matched = 2.0f * std::min(std::sin(halfFs) / std::sqrt(rFs),
                                                  kMaxSinHalfAngle);
            eps += match * (matched - eps);
        }
        // The gain that gives this rate's mode the 48 kHz mode's response to
        // a force at its pole frequency. With c = cos(phi), the kernel's
        // |H(e^{j phi})| is g sqrt(N) / ((1 - R) sqrt(D)), N = (1 - R)^2 +
        // 4 R sin^2(phi / 2), D = (1 - R)^2 + 4 R sin^2(phi); a force is
        // integrated per sample, so H / fs is what must agree. For a lightly
        // damped mode this is the ring-amplitude law cos(phi / 2) /
        // cos(phi48 / 2); for a mode gone within a sample it tends to
        // fs / 48 kHz (the mode is a direct path).
        const float sinHalfFs = std::sqrt(rFs) * 0.5f * eps;
        const float sq48 = sinHalf48 * sinHalf48;
        const float sqFs = sinHalfFs * sinHalfFs;
        const float n48 = om48 * om48 + 4.0f * r48 * sq48;
        const float d48 = om48 * om48 + 16.0f * r48 * sq48 * (1.0f - sq48);
        const float nFs = omFs * omFs + 4.0f * rFs * sqFs;
        const float dFs = omFs * omFs + 16.0f * rFs * sqFs * (1.0f - sqFs);
        const float rateRatio = sampleRate_ / excitationRefRate_;
        gain = amp * rateRatio * (omFs / om48)
               * std::sqrt(std::max((n48 * dFs) / (nFs * d48), 0.0f));
        // Response at 0 Hz per unit input, g (1 - R) / ((1 - R)^2 + R^2 eps^2),
        // of the 48 kHz mode (scaled to this rate's sample count) and of this
        // one.
        const float e48 = 2.0f * s48;
        const float dc48 = amp * om48 / (om48 * om48 + r48 * r48 * e48 * e48);
        const float dcFs = gain * omFs / (omFs * omFs + rFs * rFs * eps * eps);
        return rateRatio * dc48 - dcFs;
    }

    /// `retuneModes` with setRateInvariantExcitation on at a rate other than
    /// 48 kHz. Two differences from the plain retune, both for the heavily
    /// damped modes whose eps that mapping moves toward 2:
    /// - The amplitude a mode holds is read with the damped pole's half-angle,
    ///   A^2 = Q / (1 - R eps^2 / 4) (see the setter), which is the plain
    ///   1 - eps^2 / 4 for a ringing mode (R = 1). At eps = 1.999 the plain
    ///   form is 0.001 and a step of eps rescales the state tenfold.
    /// - A mode that loses more than a tenth of its amplitude per sample
    ///   (kRetuneRingRadius) is gone within one retune interval: it has no
    ///   ring to keep, and its state, which is the last few samples of the
    ///   strike, is left alone.
    /// Without these a pitch sweep through such modes put a click on every
    /// retune (Experimental FX 50 at 44.1 kHz: +12 dB in the 8-16 kHz octave
    /// against 48 kHz, fix plan T4.28).
    void retuneModesReferenced(
        const float* frequencies,
        const float* amplitudes,
        int numPartials,
        DampingLaw damping,
        float stretch,
        float scatter,
        const float* extraDecayRate,
        const float* decayRateScale
    ) noexcept
    {
        const int previousModes = numModes_;
        double ampSq[kMaxModes];
        for (int k = 0; k < previousModes; ++k) {
            const double s = sinState_[k];
            const double c = cosState_[k];
            const double e = epsilon_[k];
            const double r = radius_[k];
            ampSq[k] = (s * s + c * c + e * s * c)
                       / std::max(1.0 - 0.25 * r * e * e, static_cast<double>(kMinCosSq));
        }

        computeModeCoefficients(frequencies, amplitudes, numPartials,
                                damping.b1, damping.b3, stretch, scatter, false,
                                extraDecayRate, decayRateScale);
        snapCoefficients();

        const int n = std::min(previousModes, numModes_);
        for (int k = 0; k < n; ++k) {
            if (!active_[k] || radius_[k] < kRetuneRingRadius) continue;
            const double s = sinState_[k];
            const double c = cosState_[k];
            const double e = epsilon_[k];
            const double w = std::max(1.0 - 0.25 * static_cast<double>(radius_[k]) * e * e,
                                      static_cast<double>(kMinCosSq));
            // c'^2 + e s c' + s^2 - A^2 w = 0; discriminant clamped at its
            // domain edge.
            const double disc = std::max(e * e * s * s - 4.0 * (s * s - ampSq[k] * w), 0.0);
            const double root = std::sqrt(disc);
            const double c1 = 0.5 * (-e * s + root);
            const double c2 = 0.5 * (-e * s - root);
            cosState_[k] = static_cast<float>(
                std::abs(c1 - c) <= std::abs(c2 - c) ? c1 : c2);
        }
    }

    /// The frequency a mode was set to, from its coefficient and radius, when
    /// setRateInvariantExcitation is on at a rate other than 48 kHz: the
    /// frequency `referenceModeTo48k` maps to this eps (bisection over the
    /// mapping itself; eps rises with the frequency). A mode at or above
    /// 48 kHz's Nyquist guard keeps asin(eps / 2) fs / pi. A radius that
    /// `damp` / `raiseReleaseDecayRate` / `updateDampingLaw` changed after the
    /// coefficient was computed shifts the result by the change in the
    /// damping's part of the mapping (under 0.1 % unless the mode is gone
    /// within a millisecond). Not for the audio path: about 30 evaluations of
    /// the mapping.
    [[nodiscard]] float referencedModeFrequency(float eps, float radius) const noexcept
    {
        const float native = std::asin(std::min(eps * 0.5f, 1.0f)) * sampleRate_
                             / std::numbers::pi_v<float>;
        if (!(radius > 0.0f) || radius >= 1.0f)
            return native;
        const float decayRate = -std::log(radius) * sampleRate_;
        const auto mapped = [this, decayRate](float f) noexcept {
            float e = 2.0f * std::sin(std::numbers::pi_v<float> * f / sampleRate_);
            float g = 1.0f;
            (void)referenceModeTo48k(f, decayRate, 1.0f, e, g);
            return e;
        };
        float lo = 0.0f;
        float hi = kNyquistGuard * std::min(sampleRate_, excitationRefRate_);
        // Above what the mapping gives just under the guard: a mode with no
        // 48 kHz counterpart, left as set.
        if (eps > mapped(hi * (1.0f - 1.0e-6f)) * (1.0f + 1.0e-6f))
            return native;
        for (int i = 0; i < 32; ++i) {
            const float mid = 0.5f * (lo + hi);
            if (mapped(mid) < eps)
                lo = mid;
            else
                hi = mid;
        }
        return 0.5f * (lo + hi);
    }

    /// Compute mode coefficients from partial data.
    void computeModeCoefficients(
        const float* frequencies,
        const float* amplitudes,
        int numPartials,
        float b1In,
        float b3In,
        float stretch,
        float scatter,
        bool snapSmoothing,
        const float* extraDecayRate,
        const float* decayRateScale
    ) noexcept
    {
        // Clamp parameters to valid ranges
        numPartials = std::clamp(numPartials, 0, kMaxModes);
        stretch = std::clamp(stretch, 0.0f, 1.0f);
        scatter = std::clamp(scatter, 0.0f, 1.0f);

        // Per-mode extra decay rates (optional). Without them the array is
        // zeroed (it is already zero unless the previous call had rates), so a
        // later updateDampingLaw cannot reuse a stale one.
        if (extraDecayRate != nullptr) {
            for (int k = 0; k < numPartials; ++k)
                extraDecayRate_[k] = std::max(extraDecayRate[k], 0.0f);
            for (int k = numPartials; k < kMaxModes; ++k)
                extraDecayRate_[k] = 0.0f;
        } else if (hasExtraDecayRate_) {
            std::memset(extraDecayRate_, 0, sizeof(extraDecayRate_));
        }
        hasExtraDecayRate_ = (extraDecayRate != nullptr);

        // Per-mode decay-rate scales (optional; fix plan T4.8). Without them
        // the flag is false and the array is not read.
        if (decayRateScale != nullptr) {
            for (int k = 0; k < numPartials; ++k)
                decayRateScale_[k] = std::max(decayRateScale[k], 0.0f);
            for (int k = numPartials; k < kMaxModes; ++k)
                decayRateScale_[k] = 1.0f;
        }
        hasDecayRateScale_ = (decayRateScale != nullptr);

        numModes_ = numPartials;
        numActiveModes_ = 0;
        inputGainSum_ = 0.0f;

        // Chaigne-Lambourg damping coefficients (FR-006).
        // b1 floor mirrors the legacy decayTime clamp of 5.0 s -> 0.2 s^-1;
        // allow slightly below that since b3 now contributes separately.
        const float b1 = std::max(b1In, kMinDecayRate);
        const float b3 = std::max(b3In, 0.0f);
        storedDampingLaw_ = DampingLaw{.b1 = b1, .b3 = b3};

        // Inharmonicity parameters. `scatter` is bank-wide across every
        // consumer; Phase 8C widens the per-mode dither ceiling from 2 %
        // to 10 % so Membrum's mode-scatter knob produces a musically
        // useful sweep. Callers that never populate scatter (Innexus)
        // are unaffected because scatter stays at 0.
        //
        // `B` is the stiff-string inharmonicity coefficient in
        // f_n = n*f0 * sqrt(1 + B*n^2) (Fletcher & Rossing; Young 1952). The
        // ceiling was 0.001 — orders of magnitude below real piano/bar values
        // (~5e-5 bass to >1e-2 treble) — so the Stretch knob barely moved the
        // partials. Widened to 0.01 so full Stretch reaches a clearly metallic,
        // inharmonic spectrum (audit §3-B). Callers with stretch==0 (Innexus
        // default, Membrum default-off) get B==0 and are bit-identical.
        const float B = stretch * stretch * 0.01f;
        const float C = scatter * 0.10f;

        // setRateInvariantExcitation: only at a rate other than 48 kHz.
        const bool rateReferenced = rateInvariantExcitation_ && sampleRate_ != excitationRefRate_;
        float directSum = 0.0f;

        for (int k = 0; k < numPartials; ++k) {
            float f_k = frequencies[k];
            float amp = amplitudes[k];

            // Amplitude culling (FR-016)
            if (amp < kAmplitudeThresholdLinear) {
                active_[k] = false;
                epsilonTarget_[k] = 0.0f;
                radiusTarget_[k] = 0.0f;
                decayTarget_[k] = 1.0f;
                inputGainTarget_[k] = 0.0f;
                continue;
            }

            // Apply Stretch warping (FR-011): stiff-string inharmonicity
            // f_n = n*f0 * sqrt(1 + B*n^2). Partial number n is 1-based, so the
            // array index k maps to n = k+1: the fundamental (k=0) gets
            // sqrt(1+B) and the dispersion grows with the true partial number.
            // (Previously used k directly, which left the fundamental unstretched
            // and gave every partial the dispersion of the partial below it —
            // audit §3-B. The bow-weight code below already uses k+1.)
            const float n_k = static_cast<float>(k + 1);
            float f_w = f_k * std::sqrt(1.0f + B * n_k * n_k);

            // Apply Scatter warping (FR-012): deterministic sinusoidal displacement
            f_w *= (1.0f + C * std::sin(static_cast<float>(k) * kScatterD));

            // Nyquist culling (FR-015)
            if (f_w >= kNyquistGuard * sampleRate_) {
                active_[k] = false;
                epsilonTarget_[k] = 0.0f;
                radiusTarget_[k] = 0.0f;
                decayTarget_[k] = 1.0f;
                inputGainTarget_[k] = 0.0f;
                continue;
            }

            // Frequency-dependent damping (FR-006, FR-014). f_w is in Hz, so b3
            // is in s (Hz convention), not the s/rad^2 of the angular form.
            float decayRate_k = b1 + b3 * f_w * f_w;
            // Optional per-mode extra rate e_k; a branch, not `+ 0`, so a
            // caller that passes none evaluates the same expression as before.
            // (Under MSVC /fp:fast the compiled code can still differ in the
            // last bit, as any change to this inlined path can: fix plan T4.7
            // measured it on Membrum's self-oscillating Feedback pads.)
            if (hasExtraDecayRate_)
                decayRate_k += extraDecayRate_[k];
            // Optional per-mode scale s_k on the whole rate, floored so the
            // mode still decays (a branch, not `* 1`, like e_k above).
            if (hasDecayRateScale_)
                decayRate_k = std::max(decayRate_k * decayRateScale_[k], kMinDecayRate);
            // The release (damp / raiseReleaseDecayRate) is part of the law,
            // so a retune keeps it (MB-269). A branch, not `+ 0`: a bank that
            // never releases keeps its exact arithmetic under fast-math.
            if (releaseRate_ > 0.0f)
                decayRate_k += releaseRate_;
            const float x_k = -decayRate_k / sampleRate_;
            float R_k = std::exp(x_k);

            // Coupled-form frequency coefficient
            float eps_k = 2.0f * std::sin(std::numbers::pi_v<float> * f_w / sampleRate_);

            // Input gain: amplitude-weighted excitation (FR-009)
            // Note: the coupled-form oscillator's amplitude is naturally bounded
            // by R_k (decay radius), so no (1-R_k) normalization is needed.
            // That normalization was appropriate for leaky integrators with
            // continuous driving but kills transient response (~-84 dB at
            // typical decay settings), making the physical model inaudible.
            float gain_k = amp;
            // Opt-in 48 kHz reference (setRateInvariantExcitation, fix plan
            // T4.28): a branch, so 48 kHz and every caller that leaves it off
            // evaluate exactly the expressions above.
            if (rateReferenced) {
                if (f_w < kNyquistGuard * excitationRefRate_)
                    directSum += referenceModeTo48k(f_w, decayRate_k, amp, eps_k, gain_k);
                else
                    // No 48 kHz mode to match: the mode rings as set, and
                    // its response at 0 Hz, which a 48 kHz render does not
                    // have, is taken out through the direct term.
                    directSum -= amp * (1.0f - R_k)
                                 / ((1.0f - R_k) * (1.0f - R_k) + R_k * R_k * eps_k * eps_k);
            }

            epsilonTarget_[k] = eps_k;
            radiusTarget_[k] = R_k;
            decayTarget_[k] = -std::expm1(x_k);  // 1 - R_k at full precision (T5.82)
            inputGainTarget_[k] = gain_k;
            active_[k] = true;
            ++numActiveModes_;
            inputGainSum_ += std::abs(gain_k);
        }

        // The direct term of setRateInvariantExcitation; 0 without it.
        directGain_ = directSum;
        // T9.70: its skirt term; 0 without it (and at the reference rate).
        skirtGain_ = 0.0f;
        if (rateReferenced)
            updateSkirtTerm(frequencies, numPartials, b1, b3, B, C);

        // Deactivate and zero coefficient TARGETS for modes beyond numPartials.
        for (int k = numPartials; k < kMaxModes; ++k) {
            active_[k] = false;
            epsilonTarget_[k] = 0.0f;
            radiusTarget_[k] = 0.0f;
            decayTarget_[k] = 1.0f;
            inputGainTarget_[k] = 0.0f;
        }

        // Round the count the SIMD kernel is handed up to a whole number of
        // vectors (see the `kSimdModeGranularity` banner). Safe for every ISA
        // whose lane count divides it, and kMaxModes is a multiple of it so the
        // rounded count can never index past the arrays.
        numSimdModes_ = std::min(
            ((numPartials + kSimdModeGranularity - 1) / kSimdModeGranularity)
                * kSimdModeGranularity,
            kMaxModes);

        // The PADDING lanes - the ones the SIMD kernel advances but the mode
        // set does not use - must be genuinely silent, in the CURRENT arrays
        // and in the oscillator state, not merely in the targets:
        // `smoothCoefficients()` only walks `k < numModes_`, so a mode set that
        // shrank would otherwise leave a stale non-zero radius up there and
        // ring a dead mode back into the sum. Everything at or above
        // `numSimdModes_` is never read by anything and is left alone.
        for (int k = numPartials; k < numSimdModes_; ++k) {
            epsilon_[k] = 0.0f;
            radius_[k] = 0.0f;
            decay_[k] = 1.0f;
            inputGain_[k] = 0.0f;
            sinState_[k] = 0.0f;
            cosState_[k] = 0.0f;
        }

        if (snapSmoothing) {
            std::memcpy(epsilon_, epsilonTarget_, sizeof(epsilon_));
            std::memcpy(radius_, radiusTarget_, sizeof(radius_));
            std::memcpy(decay_, decayTarget_, sizeof(decay_));
            std::memcpy(inputGain_, inputGainTarget_, sizeof(inputGain_));
        }

        // Reinitialize bowed-mode filters when modes change
        if (bowModeActive_) {
            initBowedModeFilters();
            recomputeBowWeights();
        }
    }

    /// Apply the configured output stage (linear gain + optional soft-clip)
    /// to a raw mode sum. Inlined hot-path: with default settings
    /// (gain=1.0, threshold=0.707) this reduces to the historical
    /// `softClip(x / 0.707) * 0.707` expression bit-identically.
    [[nodiscard]] float applyOutputStage(float modeSum) const noexcept
    {
        modeSum *= outputGain_;
        const float t = outputSoftClipThreshold_;
        if (t > 0.0f)
            modeSum = softClip(modeSum / t) * t;
        return modeSum;
    }

    /// The per-sample dither on 1 - R, uniform in [-2^-24, 2^-24) (an LCG,
    /// advanced once per sample, so it does not depend on the block cut).
    /// x - d x rounds to the float grid, and with d x only some ulps of x the
    /// rounding error, averaged over the ringing values, is not zero: it moved
    /// a decay's t60 by up to -0.18 % (40 s at 192 kHz) with d exact. The
    /// dither spreads d x over the grid and takes that bias out (block-rate
    /// audit T5.82); it moves the amplitude by about 1e-8 per sample.
    [[nodiscard]] float nextDecayDither() noexcept
    {
        decayDitherState_ = decayDitherState_ * 1664525u + 1013904223u;
        return static_cast<float>(static_cast<std::int32_t>(decayDitherState_)) * kDecayDitherScale;
    }

    /// Smooth coefficients toward targets (one-pole per coefficient).
    /// Called once per block (in processBlock) or once per sample (in processSample).
    /// Branchless: inactive modes have zero targets and converge to zero.
    void smoothCoefficients() noexcept
    {
        const float oneMinusCoeff = 1.0f - smoothCoeff_;
        for (int k = 0; k < numModes_; ++k) {
            epsilon_[k] += oneMinusCoeff * (epsilonTarget_[k] - epsilon_[k]);
            // Near R = 1 the step drops under half an ulp while the radius is still
            // 0.5 ulp / (1 - c) short of the target (1.15e-5 at 192 kHz: a retuned decay
            // rang 20 % off); a step that no longer moves the radius lands on the target
            // (block-rate audit T5.73).
            const float radius = radius_[k] + oneMinusCoeff * (radiusTarget_[k] - radius_[k]);
            // float-state-ok: a stalled step snaps to the target, so the radius converges (T5.73)
            radius_[k] = (radius == radius_[k]) ? radiusTarget_[k] : radius;
            // 1 - R follows the radius, so the smoothing keeps its timing; at the
            // target it takes the full-precision 1 - R (block-rate audit T5.82).
            decay_[k] = (radius_[k] == radiusTarget_[k]) ? decayTarget_[k] : 1.0f - radius_[k];
            inputGain_[k] += oneMinusCoeff * (inputGainTarget_[k] - inputGain_[k]);
        }
    }

    /// Core per-sample resonator processing (no coefficient smoothing).
    /// Branchless inner loop: inactive modes have zero coefficients and
    /// contribute nothing to output.
    [[nodiscard]] float processSampleCore(float excitation, float decayScale = 1.0f) noexcept
    {
        float ex = applyTransientEmphasis(excitation);
        float output = 0.0f;
        // Advanced once per sample on every path, so the sequence does not
        // depend on which path ran.
        const float dither = nextDecayDither();

        if (decayScale != 1.0f) {
            for (int k = 0; k < numModes_; ++k) {
                float s = sinState_[k];
                float c = cosState_[k];
                float eps = epsilon_[k];
                float R = std::pow(radius_[k], decayScale);
                float gain = inputGain_[k];

                // FR-024: When bowed, the bow force enters through the harmonic
                // bow weights alone (not the impulse input gains: see kBowedOutputLevel)
                float injection = (bowModeActive_ && !bowInjectViaInputGains_)
                    ? bowWeights_[k] * excitation * kBowInjectionGain
                    : gain * ex;

                float s_new = R * (s + eps * c) + injection;
                float c_new = R * (c - eps * s_new);

                sinState_[k] = s_new;
                cosState_[k] = c_new;
                output += s_new;
            }
        } else if (bowModeActive_ && !bowInjectViaInputGains_) {
            // The bowed loop (Innexus) keeps the float radius. Ruled 2026-12-10
            // (T5.82, option A): bowed long decays keep the old quantization
            // (t60 34.5 s: +0.116 % at 44.1 kHz, +2.63 % at 192 kHz).
            for (int k = 0; k < numModes_; ++k) {
                float s = sinState_[k];
                float c = cosState_[k];
                float eps = epsilon_[k];
                float R = radius_[k];

                // FR-024: the bow force enters through the harmonic bow weights
                // alone (see kBowedOutputLevel)
                const float injection = bowWeights_[k] * excitation * kBowInjectionGain;

                // Gordon-Smith coupled-form resonator (FR-003)
                float s_new = R * (s + eps * c) + injection;
                float c_new = R * (c - eps * s_new);

                sinState_[k] = s_new;
                cosState_[k] = c_new;
                output += s_new;
            }
        } else {
            for (int k = 0; k < numModes_; ++k) {
                float s = sinState_[k];
                float c = cosState_[k];
                float eps = epsilon_[k];
                float dk = decay_[k] + dither;
                float gain = inputGain_[k];

                // Gordon-Smith coupled-form resonator (FR-003), R = 1 - dk as
                // x - dk x like the SIMD kernel (T5.82)
                const float u = s + eps * c;
                float s_new = (u + gain * ex) - dk * u;
                const float v = c - eps * s_new;
                float c_new = v - dk * v;

                sinState_[k] = s_new;
                cosState_[k] = c_new;
                output += s_new;
            }
        }

        // setRateInvariantExcitation's direct term (a branch: see
        // processSampleNoSmooth).
        if (directGain_ != 0.0f)
            output += directGain_ * ex;
        // T9.70: its skirt term (see processSampleNoSmooth).
        if (skirtGain_ != 0.0f && !bowModeActive_)
            output += skirtTerm(ex);

        output = applyOutputStage(output);

        // FR-020: Feed output through bowed-mode bandpass velocity taps
        if (bowModeActive_)
            updateBowedModeTaps(output);

        // The weighted bowed loop's level, after the taps read the loop's own output
        if (bowModeActive_ && !bowInjectViaInputGains_)
            output *= kBowedOutputLevel;

        return output;
    }

    /// FR-020: run the bank output through the bowed-mode bandpass velocity
    /// taps and store their sum (getFeedbackVelocity).
    void updateBowedModeTaps(float output) noexcept
    {
        float sum = 0.0f;
        int numBowed = std::min(numModes_, kNumBowedModes);
        if (!anyBowedModeDouble_) {
            for (int k = 0; k < numBowed; ++k) {
                sum += bowedModeFilters_[static_cast<size_t>(k)].process(output);
            }
        } else {
            for (int k = 0; k < numBowed; ++k) {
                const auto i = static_cast<size_t>(k);
                sum += bowedModeUsesDouble_[i]
                           ? static_cast<float>(bowedModeSectionsD_[i].process(static_cast<double>(output)))
                           : bowedModeFilters_[i].process(output);
            }
        }
        bowedModeSumVelocity_ = sum;
    }

    /// Transient emphasis: continuous proportional boost (FR-022).
    float applyTransientEmphasis(float sample) noexcept
    {
        // One-pole envelope follower (~5ms attack)
        envelopeState_ = envelopeAttackCoeff_ * envelopeState_
                       + (1.0f - envelopeAttackCoeff_) * std::abs(sample);

        // Compute derivative
        float derivative = envelopeState_ - previousEnvelope_;

        // Continuous proportional boost (NOT binary on/off)
        // kTransientEmphasisGain may be promoted to a user-facing parameter in a future phase
        float emphasis = 1.0f + kTransientEmphasisGain * std::max(0.0f, derivative);

        previousEnvelope_ = envelopeState_;

        return sample * emphasis;
    }
};
#ifdef _MSC_VER
#pragma warning(pop)
#endif

} // namespace Krate::DSP

