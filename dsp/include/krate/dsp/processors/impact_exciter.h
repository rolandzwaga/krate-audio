// ==============================================================================
// Layer 2: DSP Processor - ImpactExciter
// ==============================================================================
// Physical-modelling impact exciter for struck-object sound design.
//
// Generates a short percussive excitation burst from a MIDI note-on event,
// consisting of an asymmetric deterministic pulse + shaped noise, filtered
// through an SVF lowpass and strike position comb filter.
//
// Spec: 128-impact-exciter
// FRs: FR-001 through FR-024, FR-033, FR-034
//
// Two contact models (setContactModel):
// - Legacy (default): the spec-128 laws, unchanged for its consumers (Innexus).
// - Hertz (opt-in, Membrum audit MB-225 / MB-248 / MB-251): contact time follows
//   Hertz's speed and stiffness exponents, the pulse area (the impulse delivered
//   to the low modes) is proportional to velocity, and the contact noise is pink.
// setContactStiffness (opt-in, default 1.0, Membrum audit MB-249): the struck
// object's relative stiffness shortens the contact as (m / k)^(2/5) in either
// model.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, zero allocations in process)
// - Principle III: Modern C++ (RAII, value semantics)
// - Principle IX: Layer 2 (depends on Layer 0: XorShift32, Layer 1: SVF,
//   DelayLine, PinkNoiseFilter)
// ==============================================================================

#pragma once

#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/xorshift32.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/pink_noise_filter.h>
#include <krate/dsp/primitives/svf.h>

#include <algorithm>
#include <cmath>
#include <cstdint>


namespace Krate::DSP {

/// Which contact laws ImpactExciter::trigger applies.
enum class ImpactContactModel : std::uint8_t {
    /// Spec 128 (FR-005, FR-006, FR-010, FR-020): T from mass times
    /// (1 - v)^0.2, amplitude v^0.6, one-pole high-pass noise tilt.
    Legacy,
    /// Hertz contact time T ~ k^-0.4 u^-0.2 (K. L. Johnson, Contact Mechanics,
    /// CUP 1985, ch. 11; A. He & J. S. Wettlaufer, "Hertz beyond belief",
    /// Soft Matter 10, 2014, eq. (1a)), pulse area proportional to velocity
    /// (impulse = m v (1 + e), Johnson 1985 ch. 11), Kellet pink noise.
    Hertz
};

class ImpactExciter {
public:
    /// Shapes the white contact noise before it rides the pulse envelope.
    struct NoiseShaper {
        /// Legacy -> 1-2 kHz band level match for the Hertz (pink) output at
        /// 48 kHz. Method: the mean power per bin over 1-2 kHz of the legacy
        /// recursion |1 / (1 + 0.9 z^-1)|^2 against PinkNoiseFilter's response
        /// (poles mapped to 48 kHz), computed analytically (-5.532 dB against
        /// -2.146 dB, so sqrt(10^(-3.386/10)) = 0.677) and confirmed by
        /// "ImpactExciter noise shaper: Hertz model noise is pink, not
        /// high-pass (MB-251)", which measures the two shapers' 1-2 kHz band
        /// levels from 64 Hann frames of 1024 samples.
        static constexpr float kPinkTrim = 0.677f;

        /// Hertz model: the rate at which the pink shaper's response is kept
        /// (fix plan T4.28, MB-276).
        static constexpr double kShaperRefRate = 48000.0;
        /// Hertz model: the frequency at which `directTrim` matches the
        /// shaper's response to the 48 kHz one.
        static constexpr double kShaperMatchHz = 4000.0;

        ImpactContactModel model = ImpactContactModel::Legacy;
        float legacyState = 0.0f;
        PinkNoiseFilter pink;
        /// Hertz model, rates other than 48 kHz: added to the pink filter's
        /// direct (white) term. PinkNoiseFilter::prepare keeps each pole's
        /// time constant in seconds, but not its direct terms, and a one-pole
        /// section's response near Nyquist does not follow its analog
        /// prototype, so the response above about 1 kHz depends on the rate:
        /// against 48 kHz it reads -0.20 / -0.43 / -0.55 dB in the octaves
        /// from 2 / 4 / 8 kHz at 96 kHz. The trim makes the magnitude at
        /// kShaperMatchHz equal the 48 kHz one, which leaves every octave from
        /// 62.5 Hz to 16 kHz within 0.1 dB at 44.1 and 96 kHz ("MB-276
        /// exciter: the Hertz noise shaper's response is the same at 44.1 /
        /// 48 / 96 kHz", dsp_processors_tests). 0 at 48 kHz.
        float directTrim = 0.0f;

        void prepare(double sampleRate) noexcept
        {
            pink.prepare(static_cast<float>(sampleRate));
            directTrim = 0.0f;
            if (sampleRate != kShaperRefRate && sampleRate > 2.0 * kShaperMatchHz)
            {
                // |H_fs + t| = |H_48| at kShaperMatchHz, t real:
                // t = -Re(H_fs) + sqrt(|H_48|^2 - Im(H_fs)^2).
                double re = 0.0;
                double im = 0.0;
                double reRef = 0.0;
                double imRef = 0.0;
                pinkResponse(sampleRate, kShaperMatchHz, re, im);
                pinkResponse(kShaperRefRate, kShaperMatchHz, reRef, imRef);
                const double disc = std::max(reRef * reRef + imRef * imRef - im * im, 0.0);
                directTrim = static_cast<float>(-re + std::sqrt(disc));
            }
        }

        /// The response of PinkNoiseFilter (output scale included) at `hz`
        /// for a filter prepared at `sampleRate`: Kellet's six one-pole
        /// stages, mapped as PinkNoiseFilter::prepare maps them
        /// (a' = sign(a) |a|^(44100 / fs), g' = g (1 - a') / (1 - a)), plus
        /// the direct terms 0.5362 + 0.115926 z^-1, times 0.2. The
        /// coefficients are the published ones PinkNoiseFilter holds
        /// (https://www.firstpr.com.au/dsp/pink-noise/); the test named at
        /// `directTrim` measures the real filter against this.
        static void pinkResponse(double sampleRate, double hz, double& re, double& im) noexcept
        {
            constexpr double kPole[6] = {0.99886, 0.99332, 0.96900, 0.86650, 0.55000, -0.7616};
            constexpr double kGain[6] = {0.0555179, 0.0750759, 0.1538520,
                                         0.3104856, 0.5329522, -0.0168980};
            const double w = 6.283185307179586 * hz / sampleRate;  // 2 pi f / fs
            const double cw = std::cos(w);
            const double sw = std::sin(w);
            re = 0.5362 + 0.115926 * cw;
            im = -0.115926 * sw;
            const double ratio = 44100.0 / sampleRate;
            for (int i = 0; i < 6; ++i)
            {
                const double mag = std::pow(std::fabs(kPole[i]), ratio);
                const double a = (kPole[i] < 0.0) ? -mag : mag;
                const double g = kGain[i] * (1.0 - a) / (1.0 - kPole[i]);
                const double dr = 1.0 - a * cw;
                const double di = a * sw;
                const double d = dr * dr + di * di;
                re += g * dr / d;
                im -= g * di / d;
            }
            re *= 0.2;
            im *= 0.2;
        }

        void reset() noexcept
        {
            legacyState = 0.0f;
            pink.reset();
        }

        [[nodiscard]] float process(float white) noexcept
        {
            if (model == ImpactContactModel::Hertz)
            {
                float shaped = pink.process(white);
                // A branch, so 48 kHz evaluates the expression as before.
                if (directTrim != 0.0f)
                    shaped += directTrim * white;
                return shaped * kPinkTrim;
            }
            // One-pole high-pass tilt (pole at z = -0.9), kept verbatim for
            // spec-128 consumers; not a pinking filter (J. O. Smith,
            // Introduction to Digital Filters, One-Pole section).
            const float y = white - 0.9f * legacyState;
            legacyState = y;
            return y;
        }
    };

    ImpactExciter() noexcept = default;
    ~ImpactExciter() = default;

    // Non-copyable, movable
    ImpactExciter(const ImpactExciter&) = delete;
    ImpactExciter& operator=(const ImpactExciter&) = delete;
    ImpactExciter(ImpactExciter&&) noexcept = default;
    ImpactExciter& operator=(ImpactExciter&&) noexcept = default;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    /// Allocate internal buffers for the given sample rate.
    /// Must be called before trigger() or process().
    /// @param sampleRate Sample rate in Hz
    /// @param voiceId Unique voice identifier for RNG seeding
    void prepare(double sampleRate, uint32_t voiceId) noexcept
    {
        sampleRate_ = sampleRate;

        // Seed per-voice RNG
        rng_.seed(voiceId);

        // Prepare SVF in lowpass mode
        svf_.prepare(sampleRate);
        svf_.setMode(SVFMode::Lowpass);
        svf_.setCutoff(1000.0f);
        svf_.snapToTarget();

        // Prepare comb filter delay line (55ms max at given sample rate)
        combDelay_.prepare(sampleRate, 0.055f);

        // Compute energy decay coefficient: decay = exp(-1 / (tau * sampleRate))
        // tau = 5ms = 0.005s
        constexpr float kEnergyTau = 0.005f;
        energyDecay_ = std::exp(-1.0f / (kEnergyTau * static_cast<float>(sampleRate)));

        // Compute energy threshold: ~4x single-strike energy at default params
        // amplitude_max = pow(0.5, 0.6) ~ 0.6598
        // T_samples ~ 0.5ms + 14.5ms * pow(0.3, 0.4) at 44.1kHz
        // Approximate: threshold = 4 * amp^2 * T_samples / 2
        float ampDefault = std::pow(0.5f, 0.6f);
        float tDefault = 0.0005f + 0.0145f * std::pow(0.3f, 0.4f); // seconds
        float tSamples = tDefault * static_cast<float>(sampleRate);
        energyThreshold_ = 4.0f * ampDefault * ampDefault * tSamples / 2.0f;

        // Compute attack ramp samples: 0.3ms
        attackRampSamples_ = static_cast<int>(0.0003f * static_cast<float>(sampleRate));
        attackRampSamples_ = std::max(attackRampSamples_, 1);

        noiseShaper_.prepare(sampleRate);

        // Hertz model: the pulse area of a full-velocity strike at effective
        // hardness 0.9 and mass 0.3 (the Impulse exciter at v = 1), with no
        // jitter and its nominal bounce fraction 0.125 (= 0.2 - 0.1 * 0.3 / 0.4,
        // the micro-bounce law at hardness 0.9). trigger() scales every pulse to
        // velocity * areaRef_, so that strike keeps amplitude 1.0.
        {
            constexpr float kRefHardness = 0.9f;
            constexpr float kRefBounceFraction = 0.125f;
            const float tMass = kTMin + (kTMax - kTMin) * std::pow(0.3f, 0.4f);
            const float tRef = hertzContactTime(tMass, 1.0f, kRefHardness);
            areaRef_ = tRef * static_cast<float>(sampleRate) *
                       meanPulseShape(1.0f + 3.0f * kRefHardness, 0.3f * kRefHardness) *
                       (1.0f + 0.5f * kRefBounceFraction);
        }

        prepared_ = true;
    }

    /// Select the contact laws (default Legacy). Real-time safe; takes effect
    /// at the next trigger() and, for the noise shaper, the next sample.
    void setContactModel(ImpactContactModel model) noexcept
    {
        contactModel_ = model;
        noiseShaper_.model = model;
    }

    /// Relative stiffness of the struck object at the contact point (default
    /// 1.0, clamped to [0.25, 16]). Hertz: the contact time scales as
    /// (m / k)^(2/5) (F. Avanzini & D. Rocchesso, "Physical modeling of
    /// impacts", SMC 2004; K. L. Johnson, Contact Mechanics, CUP 1985, ch. 11),
    /// so trigger() scales the FR-005 mass term by k^-0.4 in both contact
    /// models. At 1.0 trigger() takes the unscaled arithmetic path, so a
    /// consumer that never calls this (Innexus) renders bit-identically.
    /// Real-time safe; takes effect at the next trigger(). (Membrum audit MB-249)
    void setContactStiffness(float kRel) noexcept
    {
        contactStiffness_ = std::clamp(kRel, kMinContactStiffness, kMaxContactStiffness);
    }

    /// Hertz model only: the contact noise is a fixed fraction of the pulse
    /// amplitude, FR-011's lerp(0.25, 0.08, h) at this effective hardness
    /// (hardness + 0.1 x velocity, FR-018) whatever the hit's own hardness.
    /// Pass the effective hardness of the caller's full-velocity hit, so that
    /// hit keeps its noise level exactly. Default
    /// kDefaultContactNoiseHardness. The Legacy model keeps FR-011's
    /// per-hit hardness law and ignores this. Real-time safe; takes effect at
    /// the next trigger(). (Membrum audit T4.38)
    void setContactNoiseHardness(float effectiveHardness) noexcept
    {
        contactNoiseHardness_ = std::clamp(effectiveHardness, 0.0f, 1.0f);
    }

    /// Hertz model: the default contact-noise hardness, the effective
    /// hardness of a full-velocity Membrum Impulse strike (hardness 0.8 plus
    /// FR-018's 0.1 x velocity), written as trigger() forms it so that hit's
    /// branch is exact. A value of the original FR-011 design, not a
    /// published constant. (Membrum audit T4.38)
    static constexpr float kDefaultContactNoiseHardness = 0.8f + 1.0f * 0.1f;

    [[nodiscard]] ImpactContactModel getContactModel() const noexcept { return contactModel_; }
    /// Contact time T of the last trigger() in seconds, before the +-5 % jitter.
    [[nodiscard]] float getNominalContactTime() const noexcept { return nominalContactTime_; }

    /// The noise shaper process() uses (test access; MB-251).
    [[nodiscard]] NoiseShaper& noiseShaperForTest() noexcept { return noiseShaper_; }

    /// Clear all internal state (pulse, noise, SVF, comb).
    void reset() noexcept
    {
        pulseActive_ = false;
        bounceActive_ = false;
        pulseSampleCounter_ = 0;
        pulseSamplesTotal_ = 0;
        bounceSampleCounter_ = 0;
        bounceSamplesTotal_ = 0;
        bounceDelayCounter_ = 0;
        energy_ = 0.0f;
        noiseShaper_.reset();
        attackRampCounter_ = 0;
        ringing_ = false;
        quietSamples_ = 0;

        svf_.reset();
        combDelay_.reset();
    }

    /// Return to the state prepare() leaves: re-seed the RNG for @p voiceId and
    /// clear all internal state. Sizes no buffer and allocates nothing, so it
    /// is real-time safe once prepare() has run. reset() alone keeps the RNG
    /// position; trigger() sets every per-hit value (cutoff, comb delay, pulse
    /// shape), so the next hit renders like a freshly prepared instance's.
    void restart(uint32_t voiceId) noexcept
    {
        rng_.seed(voiceId);
        reset();
    }

    /// Re-seed only the RNG (the hardness / bounce jitter and the pulse
    /// noise), keeping every other state. Opt-in: a caller that never calls it
    /// keeps the stream prepare() seeded. Real-time safe.
    void reseed(uint32_t seed) noexcept { rng_.seed(seed); }

    // =========================================================================
    // Triggering
    // =========================================================================

    /// Trigger a new impact excitation burst.
    /// Called on note-on. Does NOT reset resonator state.
    void trigger(float velocity, float hardness, float mass,
                 float brightness, float position, float f0) noexcept
    {
        if (!prepared_)
            return;

        // FR-018: Effective hardness with velocity cross-modulation
        float effectiveHardness = std::clamp(hardness + velocity * 0.1f, 0.0f, 1.0f);

        // FR-004: Peakiness gamma = 1.0 + 3.0 * effectiveHardness
        gamma_ = 1.0f + 3.0f * effectiveHardness;

        // FR-003: Asymmetry skew = 0.3 * effectiveHardness
        skew_ = 0.3f * effectiveHardness;

        // FR-005: Pulse duration from mass, T ~ m^0.4 (the Hertz mass exponent),
        // with a 0.5 ms floor. Both models use this mass term. MB-249: the
        // struck object's stiffness enters it as Hertz's (m / k)^(2/5); at
        // k = 1 the unscaled path runs, so default consumers are bit-identical.
        const float massTerm = (contactStiffness_ == 1.0f)
            ? std::pow(mass, 0.4f)
            : std::pow(mass / contactStiffness_, 0.4f);
        float T = kTMin + (kTMax - kTMin) * massTerm;

        if (contactModel_ == ImpactContactModel::Hertz) {
            // Hertz: T ~ k^-0.4 u^-0.2; the amplitude is set after the
            // micro-bounce block so the pulse area follows velocity.
            T = hertzContactTime(T, velocity, effectiveHardness);
        } else {
            // FR-006: Amplitude from velocity (nonlinear power curve)
            amplitude_ = std::pow(velocity, 0.6f);

            // FR-020: Velocity duration shortening (not the Hertz speed law:
            // it applies the 1/5 exponent to 1 - v, MB-248)
            // Clamp (1-v) to avoid pow(0, 0.2) = 0 at full velocity
            float velDurationFactor = std::pow(std::max(1.0f - velocity, 0.01f), 0.2f);
            T *= velDurationFactor;
        }
        nominalContactTime_ = T;

        // FR-014: Micro-variation on gamma and T
        gamma_ *= (1.0f + rng_.nextFloatSigned() * 0.02f);
        T *= (1.0f + rng_.nextFloatSigned() * 0.05f);

        // Convert T to samples
        pulseSamplesTotal_ = std::max(1, static_cast<int>(T * static_cast<float>(sampleRate_)));
        pulseSampleCounter_ = 0;
        pulseActive_ = true;

        // A new hit ends the ring-out of the previous one (MB-022).
        ringing_ = false;
        quietSamples_ = 0;

        // FR-033: Attack ramp resets from zero on every trigger
        attackRampCounter_ = 0;

        // Store effective hardness for noise computation
        effectiveHardness_ = effectiveHardness;

        // FR-011: Noise level from hardness
        noiseLevel_ = 0.25f + (0.08f - 0.25f) * effectiveHardness; // lerp(0.25, 0.08, h)

        // Reset the noise shaper state for a clean trigger
        noiseShaper_.reset();

        // -- SVF cutoff --
        // FR-015: Exponential mapping from hardness: 500 Hz at 0.0, 12000 Hz at 1.0
        // Using: cutoff = 500 * (12000/500)^hardness = 500 * 24^hardness
        float baseCutoff = 500.0f * std::pow(24.0f, effectiveHardness);

        // FR-016: Brightness trim offset (+-12 semitones = +-1 octave)
        float effectiveCutoff = baseCutoff * std::exp2(brightness);

        // FR-019: Velocity exponential modulation
        effectiveCutoff *= std::exp2(velocity * 1.5f);

        // Clamp to valid range
        float nyquist = static_cast<float>(sampleRate_) * 0.495f;
        effectiveCutoff = std::clamp(effectiveCutoff, 20.0f, nyquist);

        svf_.setCutoff(effectiveCutoff);
        svf_.snapToTarget();

        // -- Strike position comb filter --
        // FR-022: combDelay = floor(position * sampleRate / f0)
        if (f0 > 0.0f && position > 0.0f) {
            float periodSamples = static_cast<float>(sampleRate_) / f0;
            combDelaySamples_ = static_cast<int>(std::floor(position * periodSamples));
            // Clamp to delay line maximum
            int maxDelay = static_cast<int>(0.055f * static_cast<float>(sampleRate_)) - 1;
            combDelaySamples_ = std::clamp(combDelaySamples_, 0, maxDelay);
        } else {
            combDelaySamples_ = 0;
        }
        combWet_ = 0.7f; // FR-023: 70% wet blend

        // -- Micro-bounce (FR-007, FR-008) --
        float bounceFraction = 0.0f;
        if (effectiveHardness > 0.6f) {
            // FR-007: Bounce delay 0.5-2ms (shorter for harder)
            float bounceDelayMs = 2.0f - 1.5f * (effectiveHardness - 0.6f) / 0.4f;
            // FR-008: Randomize delay
            bounceDelayMs *= (1.0f + rng_.nextFloatSigned() * 0.15f);
            bounceDelay_ = std::max(1, static_cast<int>(bounceDelayMs * 0.001f * static_cast<float>(sampleRate_)));

            // FR-007: Bounce amplitude 10-20% of primary (less for harder)
            float bounceAmpFraction = 0.2f - 0.1f * (effectiveHardness - 0.6f) / 0.4f;
            // FR-008: Randomize amplitude
            bounceAmpFraction *= (1.0f + rng_.nextFloatSigned() * 0.10f);
            bounceAmplitude_ = amplitude_ * bounceAmpFraction;
            bounceFraction = bounceAmpFraction;

            // Bounce duration same as primary (but shorter perceptually)
            bounceSamplesTotal_ = pulseSamplesTotal_ / 2;
            bounceSamplesTotal_ = std::max(bounceSamplesTotal_, 1);
            bounceGamma_ = gamma_;

            bounceDelayCounter_ = bounceDelay_;
            bounceSampleCounter_ = 0;
            bounceActive_ = true;
        } else {
            bounceActive_ = false;
        }

        if (contactModel_ == ImpactContactModel::Hertz) {
            // Momentum: the area under the pulse (primary + bounce, which is
            // half as long with the same shape) is velocity * areaRef_, so the
            // impulse delivered to the low modes is proportional to velocity
            // (impulse = m v (1 + e), Johnson 1985 ch. 11). Peak force then
            // rises by itself as the contact shortens. The area uses the
            // nominal (pre-jitter) contact time: as in the Legacy model, the
            // +-5 % T jitter varies the duration at a fixed peak, so a hit's
            // peak does not depend on where the voice's RNG stands (the
            // impulse is proportional to velocity on average over hits).
            const float v = std::clamp(velocity, 0.0f, 1.0f);
            const float area = nominalContactTime_ * static_cast<float>(sampleRate_) *
                               meanPulseShape(gamma_, skew_) * (1.0f + 0.5f * bounceFraction);
            amplitude_ = v * areaRef_ / area;
            bounceAmplitude_ = amplitude_ * bounceFraction;

            // The contact noise is a fraction of the contact force, so it
            // scales with the pulse amplitude (a full-velocity Impulse strike
            // keeps amplitude 1.0 and its noise level). Without it a soft hit
            // is noise-dominated and brighter than a hard one (SC-004,
            // Membrum audit T4.12). The fraction is fixed: FR-011's level at
            // the contact-noise hardness (setContactNoiseHardness), not at
            // this hit's hardness: the caller's hardness rises with velocity,
            // so lerp(0.25, 0.08, h) gave a soft hit up to 5 dB more noise per
            // unit of pulse and the soft hit of a small head read brighter
            // than the hard one (Membrum audit T4.38, user ruling 2026-11-27,
            // Q1). A hit at that hardness keeps the FR-011 value computed
            // above, by a branch.
            if (effectiveHardness != contactNoiseHardness_)
                noiseLevel_ = 0.25f + (0.08f - 0.25f) * contactNoiseHardness_;
            noiseLevel_ *= amplitude_;

            // The pulse is a force the resonator integrates per sample, so its
            // band energy grows with the sample count (fs), while white noise
            // of a fixed per-sample level grows with its square root: the
            // noise's share of the strike fell 3 dB per doubling of the rate
            // (-3.4 to -3.6 dB in the 2-16 kHz octaves at 96 kHz against
            // 48 kHz; fix plan T4.28, MB-276). sqrt(fs / 48 kHz) keeps the
            // 48 kHz balance at every rate; a branch keeps 48 kHz exact.
            if (sampleRate_ != kContactNoiseRefRate)
                noiseLevel_ *= static_cast<float>(std::sqrt(sampleRate_ / kContactNoiseRefRate));
        }
    }

    // =========================================================================
    // Processing (FR-001)
    // =========================================================================

    /// Generate one sample of excitation signal.
    /// After the pulse (and any bounce) ends, the SVF and the comb ring out
    /// with zero input until the output stays below 1e-6 (-120 dBFS) for 64
    /// samples plus the comb delay; only then does it return 0 and report
    /// inactive (MB-022). The ring-out draws no RNG values.
    /// @param feedbackVelocity Resonator feedback velocity (unused by impact model,
    ///        accepted for unified exciter interface FR-016).
    [[nodiscard]] float process(float /*feedbackVelocity*/) noexcept
    {
        if (!pulseActive_ && !bounceActive_ && !ringing_)
            return 0.0f;

        float output = 0.0f;

        // -- Primary pulse --
        float pulseEnvelope = 0.0f;
        if (pulseActive_) {
            float t = static_cast<float>(pulseSampleCounter_) / static_cast<float>(pulseSamplesTotal_);

            // FR-003: Skewed raised half-sine
            float skewedX = std::pow(t, 1.0f - skew_);
            float pulseSample = amplitude_ * std::pow(std::sin(kPi * skewedX), gamma_);
            pulseEnvelope = std::pow(std::sin(kPi * skewedX), gamma_);

            // FR-009, FR-010, FR-011: Noise component follows pulse envelope.
            // Legacy: one-pole high-pass tilt; Hertz: Kellet pink (NoiseShaper).
            float white = rng_.nextFloatSigned();
            float shaped = noiseShaper_.process(white);

            float noiseComponent = shaped * pulseEnvelope * noiseLevel_;

            // FR-002: Combined pulse + noise
            output = pulseSample + noiseComponent;

            // Advance counter
            ++pulseSampleCounter_;
            if (pulseSampleCounter_ >= pulseSamplesTotal_) {
                pulseActive_ = false;
                if (!bounceActive_)
                    ringing_ = true;
            }
        }

        // -- Micro-bounce --
        if (bounceActive_) {
            if (bounceDelayCounter_ > 0) {
                --bounceDelayCounter_;
            } else {
                float bt = static_cast<float>(bounceSampleCounter_) / static_cast<float>(bounceSamplesTotal_);
                float bounceSkewedX = std::pow(bt, 1.0f - skew_);
                float bounceSample = bounceAmplitude_ * std::pow(std::sin(kPi * bounceSkewedX), bounceGamma_);
                output += bounceSample;

                ++bounceSampleCounter_;
                if (bounceSampleCounter_ >= bounceSamplesTotal_) {
                    bounceActive_ = false;
                    if (!pulseActive_)
                        ringing_ = true;
                }
            }
        }

        // FR-033: Attack ramp (applied every trigger)
        if (attackRampCounter_ < attackRampSamples_) {
            float rampGain = static_cast<float>(attackRampCounter_) / static_cast<float>(attackRampSamples_);
            output *= rampGain;
            ++attackRampCounter_;
        }

        // FR-013, FR-015: SVF lowpass filter
        output = svf_.process(output);

        // FR-022, FR-023: Strike position comb filter
        if (combDelaySamples_ > 0) {
            combDelay_.write(output);
            float delayed = combDelay_.read(combDelaySamples_);
            float combOut = output - delayed; // H(z) = 1 - z^(-D)
            // FR-023: 70/30 blend
            output = output + (combOut - output) * combWet_; // lerp(dry, combOut, wet)
        }

        // FR-034: Energy capping
        energy_ = energy_ * energyDecay_ + output * output;
        if (energy_ > energyThreshold_ && energyThreshold_ > 0.0f) {
            float gain = energyThreshold_ / energy_;
            output *= gain;
        }

        // MB-022: ring-out ends once the output (comb's delayed copy included)
        // has stayed below 1e-6 for 64 + combDelaySamples_ samples.
        if (ringing_) {
            if (std::abs(output) < 1e-6f) {
                ++quietSamples_;
                if (quietSamples_ >= 64 + combDelaySamples_) {
                    ringing_ = false;
                    return 0.0f;
                }
            } else {
                quietSamples_ = 0;
            }
        }

        return output;
    }

    /// Generate a block of excitation samples.
    /// Convenience wrapper that loops over process().
    void processBlock(float* output, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i) {
            output[i] = process(0.0f);
        }
    }

    // =========================================================================
    // Queries
    // =========================================================================

    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }
    [[nodiscard]] bool isActive() const noexcept { return pulseActive_ || bounceActive_ || ringing_; }

private:
    // FR-005 mass term bounds
    static constexpr float kTMin = 0.0005f; // 0.5ms
    static constexpr float kTMax = 0.015f;  // 15ms

    // setContactStiffness range: k^-0.4 spans 1.74 (0.25) to 0.33 (16).
    static constexpr float kMinContactStiffness = 0.25f;
    static constexpr float kMaxContactStiffness = 16.0f;

    /// Hertz model anchor: keeps today's full-velocity Impulse contact. At
    /// v = 1 and effective hardness 0.9 the legacy factor was 0.01^0.2 =
    /// 0.3981, and kRel^-0.4 = 2^-0.32 = 0.8011 there, so 0.3981 / 0.8011 =
    /// 0.4970.
    static constexpr float kHertzAnchor = 0.4970f;

    /// Hertz model: the rate at which the contact noise keeps its level; at
    /// other rates it is scaled by sqrt(fs / kContactNoiseRefRate) (T4.28).
    static constexpr double kContactNoiseRefRate = 48000.0;

    /// Hertz contact time T = Tmass * kHertzAnchor * kRel^-0.4 * u^-0.2.
    /// The exponents are Hertz's: -0.4 on stiffness and -0.2 on impact speed
    /// (K. L. Johnson, Contact Mechanics, CUP 1985, ch. 11; A. He and J. S.
    /// Wettlaufer, "Hertz beyond belief", Soft Matter 10, 2014, eq. (1a):
    /// T_e = 2.8683 (M^2 / (R V E*^2))^(1/5)).
    /// u = 0.1 + 0.9 v maps MIDI velocity to impact speed (never 0).
    /// kRel = 2^(2 (h - 0.5)) maps effective hardness to relative stiffness:
    /// a perceptual map with no published value.
    [[nodiscard]] static float hertzContactTime(float tMass, float velocity,
                                                float effectiveHardness) noexcept
    {
        const float u = 0.1f + 0.9f * std::clamp(velocity, 0.0f, 1.0f);
        const float kRel = std::exp2(2.0f * (effectiveHardness - 0.5f));
        return tMass * kHertzAnchor * std::pow(kRel, -0.4f) * std::pow(u, -0.2f);
    }

    /// Mean of the pulse shape sin(pi t^(1 - skew))^gamma over t in [0, 1]:
    /// a 64-point midpoint sum (bounded, allocation-free note-on work).
    [[nodiscard]] static float meanPulseShape(float gamma, float skew) noexcept
    {
        constexpr int kPoints = 64;
        float sum = 0.0f;
        for (int i = 0; i < kPoints; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(kPoints);
            sum += std::pow(std::sin(kPi * std::pow(t, 1.0f - skew)), gamma);
        }
        return sum / static_cast<float>(kPoints);
    }

    // -- Configuration --
    double sampleRate_ = 0.0;
    bool prepared_ = false;
    ImpactContactModel contactModel_ = ImpactContactModel::Legacy;
    float nominalContactTime_ = 0.0f;
    float areaRef_ = 0.0f;
    float contactStiffness_ = 1.0f;

    // -- Pulse state --
    int pulseSamplesTotal_ = 0;
    int pulseSampleCounter_ = 0;
    bool pulseActive_ = false;

    // -- Pulse shape parameters --
    float gamma_ = 1.0f;
    float skew_ = 0.0f;
    float amplitude_ = 0.0f;
    float effectiveHardness_ = 0.5f;

    // -- Micro-bounce state --
    bool bounceActive_ = false;
    int bounceSamplesTotal_ = 0;
    int bounceSampleCounter_ = 0;
    int bounceDelay_ = 0;
    int bounceDelayCounter_ = 0;
    float bounceAmplitude_ = 0.0f;
    float bounceGamma_ = 1.0f;

    // -- Noise state --
    XorShift32 rng_;
    NoiseShaper noiseShaper_;
    float noiseLevel_ = 0.15f;
    float contactNoiseHardness_ = kDefaultContactNoiseHardness;  // Hertz only (T4.38)

    // -- SVF filter --
    SVF svf_;

    // -- Strike position comb filter --
    DelayLine combDelay_;
    int combDelaySamples_ = 0;
    float combWet_ = 0.7f;

    // -- Energy capping (FR-034) --
    float energy_ = 0.0f;
    float energyDecay_ = 0.0f;
    float energyThreshold_ = 0.0f;

    // -- Attack ramp (FR-033) --
    int attackRampSamples_ = 1;
    int attackRampCounter_ = 0;

    // -- Filter ring-out after the pulse (MB-022) --
    bool ringing_ = false;
    int quietSamples_ = 0;
};

} // namespace Krate::DSP

