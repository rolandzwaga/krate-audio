// ==============================================================================
// Layer 1: DSP Primitive - Noise Oscillator
// ==============================================================================
// Lightweight noise oscillator primitive providing eight noise algorithms
// for oscillator-level composition.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, value semantics)
// - Principle IX: Layer 1 (depends only on Layer 0/1)
// - Principle XII: Test-First Development
//
// Spec: specs/023-noise-oscillator/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/core/noise_color.h>
#include <krate/dsp/core/random.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/biquad.h>
#include <krate/dsp/primitives/pink_noise_filter.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>


namespace Krate::DSP {

/// @brief Lightweight noise oscillator providing eight noise colors.
///
/// Layer 1 primitive for oscillator-level composition. Distinct from
/// Layer 2 NoiseGenerator which provides effects-oriented noise types.
///
/// @par Supported Noise Colors
/// - White: Flat spectrum (0 dB/octave)
/// - Pink: -3 dB/octave (equal energy per octave)
/// - Brown: -6 dB/octave (Brownian motion)
/// - Blue: +3 dB/octave (differentiated pink)
/// - Violet: +6 dB/octave (differentiated white)
/// - Grey: Inverse A-weighting (perceptually flat loudness)
/// - Velvet: Sparse random +/-1 impulse train (smooth, textural)
/// - RadioStatic: White band-limited to ~5 kHz (AM radio character)
///
/// @par Reference rate (block-rate audit BR-043, BR-180)
/// By default every colour is a per-sample law: white of fixed per-sample
/// variance, Kellet's pink with its 44.1 kHz poles, a brown leak of 0.99 per
/// sample, one-sample differentiators. So the level per Hz and the spectrum move
/// with the rate. Membrum's level calibration is built on that law, so it stays
/// the default. setReferenceRate(refFs) opts in: above refFs every colour then
/// sounds below 16 kHz as it does today at refFs (identity at fs <= refFs, by a
/// branch):
/// - each recurrence of the colour runs across one reference period, D = fs /
///   refFs samples (a fractional delay: cubic Lagrange on the feed-forward
///   paths, linear on the feedback paths): Kellet's pink stages, the brown
///   integrator, the blue and violet differentiators and the RadioStatic
///   low-pass with its coefficients at refFs. Their responses are then the
///   refFs discrete-time responses, images included, and today's clamps act
///   on the same per-reference-period values, so they engage about as often
///   as at refFs. Grey's shelves are in Hz already and run at fs;
/// - the coloured signal is scaled by whiteNoiseDensityGain(fs, refFs) (each
///   Velvet impulse by fs / refFs: its area), so the level per Hz equals the
///   reference's, and then low-passed to the reference band (4th-order
///   Butterworth at 21 kHz x refFs / 44.1 kHz), which removes the images.
/// The band-limited output is not clamped again: a second clamp would put
/// clipping distortion into the quiet bands (Violet's 40-51 Hz band read
/// +4.5 to +12.9 dB). Like any band-limited noise of that power it exceeds
/// +-1 now and then (White about 7.5 % of samples, Violet about 1 %).
///
/// @par Thread Safety
/// Single-threaded model. All methods called from audio thread.
///
/// @par Real-Time Safety
/// process() and processBlock() are fully real-time safe:
/// - No memory allocation
/// - No locks or blocking
/// - No exceptions (noexcept)
/// - No I/O
///
/// @par Dependencies
/// Layer 0: random.h (Xorshift32), noise_color.h (NoiseColor)
/// Layer 1: pink_noise_filter.h (PinkNoiseFilter), biquad.h (Biquad)
///
/// @par Usage
/// @code
/// NoiseOscillator osc;
/// osc.prepare(44100.0);
/// osc.setSeed(12345);
/// osc.setColor(NoiseColor::Pink);
///
/// for (size_t i = 0; i < numSamples; ++i) {
///     output[i] = osc.process();
/// }
/// @endcode
class NoiseOscillator {
public:
    // =========================================================================
    // Lifecycle
    // =========================================================================

    /// @brief Default constructor. Must call prepare() before processing.
    NoiseOscillator() noexcept = default;

    /// @brief Destructor.
    ~NoiseOscillator() = default;

    // Copyable and movable (value semantics, no heap allocation)
    NoiseOscillator(const NoiseOscillator&) noexcept = default;
    NoiseOscillator& operator=(const NoiseOscillator&) noexcept = default;
    NoiseOscillator(NoiseOscillator&&) noexcept = default;
    NoiseOscillator& operator=(NoiseOscillator&&) noexcept = default;

    // =========================================================================
    // Configuration (FR-003, FR-004, FR-005, FR-006)
    // =========================================================================

    /// @brief Initialize oscillator for given sample rate.
    /// @param sampleRate Sample rate in Hz (44100-192000)
    /// @post Oscillator is ready for processing
    void prepare(double sampleRate) noexcept;

    /// @brief Reset internal state, restart sequence from seed.
    /// @post Filter state cleared, PRNG reset to initial seed state
    /// @note Real-time safe
    void reset() noexcept;

    /// @brief Set noise color/algorithm.
    /// @param color Noise color to generate
    /// @post Filter state reset to zero, PRNG state preserved
    /// @note Real-time safe
    void setColor(NoiseColor color) noexcept;

    /// @brief Set PRNG seed for deterministic sequences.
    /// @param seed Seed value (0 uses default seed)
    /// @post PRNG reseeded, filter state preserved
    /// @note Real-time safe
    void setSeed(uint32_t seed) noexcept;

    /// @brief Voice every colour against a reference rate (block-rate audit
    /// BR-043, BR-180; see the class note "Reference rate").
    /// @param refFs Reference rate in Hz; <= 0 (the default) keeps the
    ///        per-sample law of today bit for bit.
    /// @note Real-time safe (coefficient arithmetic only, no allocation). May be
    ///       called before or after prepare(); prepare() re-derives the terms.
    void setReferenceRate(double refFs) noexcept;

    /// @brief The reference rate set by setReferenceRate() (0 when none).
    [[nodiscard]] double referenceRate() const noexcept { return referenceRate_; }

    // =========================================================================
    // Processing (FR-007, FR-008, FR-015)
    // =========================================================================

    /// @brief Generate single noise sample.
    /// @return Noise sample in range [-1.0, 1.0] (with a reference rate below
    ///         the running rate: band-limited, see the class note)
    /// @pre prepare() has been called
    /// @note Real-time safe, zero allocation
    [[nodiscard]] float process() noexcept;

    /// @brief Generate block of noise samples.
    /// @param output Output buffer to fill
    /// @param numSamples Number of samples to generate
    /// @pre prepare() has been called
    /// @pre output has capacity for numSamples
    /// @note Real-time safe, zero allocation
    void processBlock(float* output, size_t numSamples) noexcept;

    // =========================================================================
    // Queries
    // =========================================================================

    /// @brief Get current noise color.
    /// @return Current color setting
    [[nodiscard]] NoiseColor color() const noexcept { return color_; }

    /// @brief Get current PRNG seed.
    /// @return Current seed value
    [[nodiscard]] uint32_t seed() const noexcept { return seed_; }

    /// @brief Get sample rate.
    /// @return Sample rate in Hz
    [[nodiscard]] double sampleRate() const noexcept { return sampleRate_; }

private:
    // =========================================================================
    // Internal State
    // =========================================================================

    // Sample rate
    double sampleRate_ = 44100.0;

    // Configuration
    NoiseColor color_ = NoiseColor::White;
    uint32_t seed_ = 1;

    // PRNG (Layer 0)
    Xorshift32 rng_{1};

    // Pink noise filter (extracted Layer 1 primitive)
    PinkNoiseFilter pinkFilter_;

    // Brown noise integrator state
    float brown_ = 0.0f;

    // Differentiator states (for blue/violet)
    float prevPink_ = 0.0f;   // Previous pink sample for blue
    float prevWhite_ = 0.0f;  // Previous white sample for violet

    // Grey noise filter state (inverse A-weighting)
    // Low-shelf at 200Hz (+15dB) and high-shelf at 6kHz (+4dB)
    Biquad greyLowShelf_;
    Biquad greyHighShelf_;

    // Velvet impulse density in impulses/second. Fixed by design: this class
    // deliberately exposes no density setter (the Layer 2 NoiseGenerator owns
    // the tunable variant via setVelvetDensity) and adding one is out of scope.
    static constexpr float kVelvetDensityHz = 2000.0f;

    // Radio static band-limiting filter (~5kHz AM radio bandwidth)
    Biquad radioLowPass_;
    static constexpr float kRadioCutoffHz = 5000.0f;
    static constexpr float kRadioQ = 0.707f;

    // Per-sample laws of the colours (FR-011 to FR-013)
    static constexpr float kBrownLeak = 0.99f;
    static constexpr float kBrownScale = 5.0f;
    static constexpr float kBlueScale = 0.7f;    // normalization per research.md
    static constexpr float kVioletScale = 0.5f;  // normalization per research.md

    // -------------------------------------------------------------------------
    // Reference rate (setReferenceRate; see the class note)
    // -------------------------------------------------------------------------

    /// A read at a fractional delay: four taps from `first` samples behind the
    /// newest value on, with their weights (cubic Lagrange, or linear with the
    /// last two weights 0), derived once in deriveRateTerms().
    struct PeriodTap {
        unsigned first = 0;
        std::array<float, 4> weight{};
    };

    /// The last kSize values of one signal, read at a fractional delay.
    struct PeriodLine {
        static constexpr unsigned kSize = 16;
        std::array<float, kSize> value{};
        unsigned newest = 0;

        void push(float v) noexcept {
            newest = (newest + 1u) & (kSize - 1u);
            value[newest] = v;
        }
        [[nodiscard]] float read(const PeriodTap& tap) const noexcept {
            float y = 0.0f;
            for (unsigned i = 0; i < 4u; ++i)
                y += tap.weight[i] * value[(newest - tap.first - i) & (kSize - 1u)];
            return y;
        }
        void clear() noexcept {
            value.fill(0.0f);
            newest = 0;
        }
    };

    // The longest reference period a PeriodLine holds: two periods plus the
    // cubic taps stay inside kSize (fs / refFs is 4.35 at 192 kHz / 44.1 kHz).
    static constexpr double kMaxPeriodSamples = 6.0;
    // The reference band at 44.1 kHz; scaled with the reference rate.
    static constexpr double kReferenceBandHzAt44k1 = 21000.0;

    double referenceRate_ = 0.0;  // <= 0: the per-sample law of today
    bool rateScaled_ = false;     // a reference is set and fs > refFs
    float whiteGain_ = 1.0f;      // whiteNoiseDensityGain(fs, refFs)
    float impulseGain_ = 1.0f;    // fs / refFs: a Velvet impulse's area
    PeriodTap ffPeriod_;          // feed-forward, one reference period
    PeriodTap ffTwoPeriods_;      // feed-forward, two reference periods
    PeriodTap fbPeriod_;          // feedback (newest value one sample old), one period
    PeriodTap fbTwoPeriods_;      // feedback, two periods
    BiquadCoefficients radioRef_; // the RadioStatic low-pass at refFs
    Biquad24dB bandLimit_;        // the reference band
    PeriodLine inLine_;           // the white draw (pink, violet, radio)
    PeriodLine outLine_;          // brown, the radio low-pass output
    PeriodLine pinkLine_;         // pink (blue)
    std::array<PeriodLine, PinkNoiseFilter::kNumStages> pinkStages_;

    // =========================================================================
    // Internal Processing
    // =========================================================================

    /// @brief Generate white noise sample from PRNG.
    [[nodiscard]] float processWhite() noexcept;

    /// @brief Generate pink noise via Paul Kellet filter.
    [[nodiscard]] float processPink(float white) noexcept;

    /// @brief Generate brown noise via leaky integrator.
    [[nodiscard]] float processBrown(float white) noexcept;

    /// @brief Generate blue noise via differentiated pink.
    [[nodiscard]] float processBlue(float pink) noexcept;

    /// @brief Generate violet noise via differentiated white.
    [[nodiscard]] float processViolet(float white) noexcept;

    /// @brief Generate grey noise via inverse A-weighting.
    [[nodiscard]] float processGrey(float white) noexcept;

    /// @brief Generate velvet noise as a sparse +/-1 impulse train.
    [[nodiscard]] float processVelvet(float white) noexcept;

    /// @brief Generate radio static via band-limited white noise.
    [[nodiscard]] float processRadioStatic(float white) noexcept;

    /// @brief The colours against the reference rate (rateScaled_ only).
    [[nodiscard]] float processAtReference(float white) noexcept;

    /// @brief Kellet's pink across one reference period, clamped like today's.
    [[nodiscard]] float pinkAtReference(float white) noexcept;

    /// @brief Re-derive the reference-rate terms from sampleRate_ and referenceRate_.
    void deriveRateTerms() noexcept;

    /// @brief A feed-forward read at `delay` (>= 1) samples behind the newest value.
    [[nodiscard]] static PeriodTap cubicTap(double delay) noexcept;

    /// @brief A read at `delay` (>= 0) samples behind the newest value, linear.
    [[nodiscard]] static PeriodTap linearTap(double delay) noexcept;

    /// @brief Reset filter state (called on color change).
    void resetFilterState() noexcept;
};

// =============================================================================
// Inline Implementation
// =============================================================================

inline void NoiseOscillator::prepare(double sampleRate) noexcept {
    sampleRate_ = sampleRate;

    // Configure grey noise filters (inverse A-weighting approximation)
    // Low-shelf at 200Hz with +15dB boost (compensates for A-weighting rolloff)
    // High-shelf at 6kHz with +4dB boost (compensates for HF rolloff)
    greyLowShelf_.configure(FilterType::LowShelf, 200.0f, 0.707f, 15.0f,
                            static_cast<float>(sampleRate));
    greyHighShelf_.configure(FilterType::HighShelf, 6000.0f, 0.707f, 4.0f,
                             static_cast<float>(sampleRate));

    // Configure radio static low-pass filter (~5kHz cutoff for AM radio bandwidth)
    radioLowPass_.configure(FilterType::Lowpass, kRadioCutoffHz, kRadioQ, 0.0f,
                            static_cast<float>(sampleRate));

    deriveRateTerms();
}

inline void NoiseOscillator::setReferenceRate(double refFs) noexcept {
    referenceRate_ = refFs;
    deriveRateTerms();
}

inline NoiseOscillator::PeriodTap NoiseOscillator::cubicTap(double delay) noexcept {
    // Lagrange through the values `first` .. `first` + 3 behind the newest,
    // evaluated at t = delay - first, t in [1, 2).
    const double k = std::floor(delay);
    const double t = delay - k + 1.0;
    PeriodTap tap;
    tap.first = static_cast<unsigned>(k) - 1u;
    tap.weight = {static_cast<float>(-(t - 1.0) * (t - 2.0) * (t - 3.0) / 6.0),
                  static_cast<float>(t * (t - 2.0) * (t - 3.0) / 2.0),
                  static_cast<float>(-t * (t - 1.0) * (t - 3.0) / 2.0),
                  static_cast<float>(t * (t - 1.0) * (t - 2.0) / 6.0)};
    return tap;
}

inline NoiseOscillator::PeriodTap NoiseOscillator::linearTap(double delay) noexcept {
    const double k = std::floor(delay);
    const double mu = delay - k;
    PeriodTap tap;
    tap.first = static_cast<unsigned>(k);
    tap.weight = {static_cast<float>(1.0 - mu), static_cast<float>(mu), 0.0f, 0.0f};
    return tap;
}

inline void NoiseOscillator::deriveRateTerms() noexcept {
    const double fs = sampleRate_;
    const double refFs = referenceRate_;

    // Today's law without a reference and at or below it, by this branch (never
    // by sqrt(1) or a one-sample period: the macOS fast-math rule).
    rateScaled_ = refFs > 0.0 && fs > refFs;
    if (!rateScaled_) {
        return;
    }

    const double period = std::min(fs / refFs, kMaxPeriodSamples);
    whiteGain_ = static_cast<float>(whiteNoiseDensityGain(fs, refFs));
    impulseGain_ = static_cast<float>(fs / refFs);

    ffPeriod_ = cubicTap(period);
    ffTwoPeriods_ = cubicTap(2.0 * period);
    // A feedback read happens before the current value is pushed: the newest
    // value is one sample old.
    fbPeriod_ = linearTap(period - 1.0);
    fbTwoPeriods_ = linearTap(2.0 * period - 1.0);

    radioRef_ = BiquadCoefficients::calculate(FilterType::Lowpass, kRadioCutoffHz, kRadioQ,
                                              0.0f, static_cast<float>(refFs));
    bandLimit_.setButterworth(FilterType::Lowpass,
                              static_cast<float>(kReferenceBandHzAt44k1 *
                                                 (refFs / kVoicingReferenceRateHz)),
                              static_cast<float>(fs));
}

inline void NoiseOscillator::reset() noexcept {
    // Reset PRNG to initial seed
    rng_.seed(seed_);

    // Reset all filter state
    resetFilterState();
}

inline void NoiseOscillator::setColor(NoiseColor color) noexcept {
    color_ = color;
    // Reset filter state to ensure correct spectral characteristics immediately
    // PRNG state is preserved (per spec clarification)
    resetFilterState();
}

inline void NoiseOscillator::setSeed(uint32_t seed) noexcept {
    seed_ = seed;
    rng_.seed(seed);  // Xorshift32 handles seed=0 by using default
}

inline float NoiseOscillator::process() noexcept {
    // Generate white noise as base
    float white = processWhite();

    if (rateScaled_) {
        return processAtReference(white);
    }

    switch (color_) {
        case NoiseColor::White:
            return white;

        case NoiseColor::Pink:
            return processPink(white);

        case NoiseColor::Brown:
            return processBrown(white);

        case NoiseColor::Blue: {
            // Blue noise requires pink as intermediate
            float pink = processPink(white);
            return processBlue(pink);
        }

        case NoiseColor::Violet:
            return processViolet(white);

        case NoiseColor::Grey:
            return processGrey(white);

        case NoiseColor::Velvet:
            return processVelvet(white);

        case NoiseColor::RadioStatic:
            return processRadioStatic(white);

        default:
            // Unknown color - return white noise as fallback
            return white;
    }
}

inline float NoiseOscillator::processAtReference(float white) noexcept {
    float coloured = white;
    switch (color_) {
        case NoiseColor::Pink:
            coloured = pinkAtReference(white);
            break;

        case NoiseColor::Brown:
            // The leaky integrator across one reference period.
            brown_ = kBrownLeak * outLine_.read(fbPeriod_) + (1.0f - kBrownLeak) * white;
            outLine_.push(brown_);
            coloured = std::clamp(brown_ * kBrownScale, -1.0f, 1.0f);
            break;

        case NoiseColor::Blue: {
            const float pink = pinkAtReference(white);
            pinkLine_.push(pink);
            coloured = std::clamp((pink - pinkLine_.read(ffPeriod_)) * kBlueScale, -1.0f, 1.0f);
            break;
        }

        case NoiseColor::Violet:
            inLine_.push(white);
            coloured = std::clamp((white - inLine_.read(ffPeriod_)) * kVioletScale, -1.0f, 1.0f);
            break;

        case NoiseColor::Grey:
            coloured = processGrey(white);
            break;

        case NoiseColor::Velvet:
            // An impulse of the reference's area: its level per Hz is the
            // reference's once band-limited.
            return bandLimit_.process(processVelvet(white) * impulseGain_);

        case NoiseColor::RadioStatic: {
            // The low-pass with its coefficients at refFs, across reference periods.
            inLine_.push(white);
            const float radio = radioRef_.b0 * white + radioRef_.b1 * inLine_.read(ffPeriod_) +
                                radioRef_.b2 * inLine_.read(ffTwoPeriods_) -
                                radioRef_.a1 * outLine_.read(fbPeriod_) -
                                radioRef_.a2 * outLine_.read(fbTwoPeriods_);
            outLine_.push(radio);
            coloured = std::clamp(radio, -1.0f, 1.0f);
            break;
        }

        case NoiseColor::White:
        default:
            break;
    }
    return bandLimit_.process(coloured * whiteGain_);
}

inline float NoiseOscillator::pinkAtReference(float white) noexcept {
    inLine_.push(white);
    float pink = 0.0f;
    for (std::size_t i = 0; i < pinkStages_.size(); ++i) {
        const float stage = PinkNoiseFilter::kReferencePole[i] * pinkStages_[i].read(fbPeriod_) +
                            PinkNoiseFilter::kReferenceGain[i] * white;
        pinkStages_[i].push(stage);
        pink += stage;
    }
    pink += inLine_.read(ffPeriod_) * PinkNoiseFilter::kDelayedGain + white * PinkNoiseFilter::kDirectGain;
    return std::clamp(pink * PinkNoiseFilter::kOutputScale, -1.0f, 1.0f);
}

inline void NoiseOscillator::processBlock(float* output, size_t numSamples) noexcept {
    // Delegate to process() to guarantee bit-identical output regardless of
    // compiler FMA contraction differences between loop and scalar contexts.
    // Branch prediction handles the per-sample switch trivially since color
    // never changes mid-block.
    for (size_t i = 0; i < numSamples; ++i) {
        output[i] = process();
    }
}

inline float NoiseOscillator::processWhite() noexcept {
    // FR-009, FR-017: Use Xorshift32 for white noise
    // nextFloat() already returns [-1, 1]
    return rng_.nextFloat();
}

inline float NoiseOscillator::processPink(float white) noexcept {
    // FR-010: Use PinkNoiseFilter (Paul Kellet algorithm)
    return pinkFilter_.process(white);
}

inline float NoiseOscillator::processBrown(float white) noexcept {
    // FR-011: Leaky integrator with leak coefficient 0.99
    brown_ = kBrownLeak * brown_ + (1.0f - kBrownLeak) * white;

    // Scale output to usable level and clamp to [-1, 1]
    float output = brown_ * kBrownScale;
    output = std::min(output, 1.0f);
    output = std::max(output, -1.0f);
    return output;
}

inline float NoiseOscillator::processBlue(float pink) noexcept {
    // FR-012: Differentiate pink noise for +3dB/octave
    // y[n] = x[n] - x[n-1]
    float blue = (pink - prevPink_) * kBlueScale;
    prevPink_ = pink;

    // Clamp to [-1, 1]
    blue = std::min(blue, 1.0f);
    blue = std::max(blue, -1.0f);
    return blue;
}

inline float NoiseOscillator::processViolet(float white) noexcept {
    // FR-013: Differentiate white noise for +6dB/octave
    // y[n] = x[n] - x[n-1]
    float violet = (white - prevWhite_) * kVioletScale;
    prevWhite_ = white;

    // Clamp to [-1, 1]
    violet = std::min(violet, 1.0f);
    violet = std::max(violet, -1.0f);
    return violet;
}

inline float NoiseOscillator::processGrey(float white) noexcept {
    // FR-019: Inverse A-weighting via dual biquad shelf cascade
    // Low-shelf (+15dB @ 200Hz) then high-shelf (+4dB @ 6kHz)
    float grey = greyLowShelf_.process(white);
    grey = greyHighShelf_.process(grey);

    // Clamp to [-1, 1]
    grey = std::min(grey, 1.0f);
    grey = std::max(grey, -1.0f);
    return grey;
}

inline float NoiseOscillator::processVelvet(float white) noexcept {
    // FR-098: Sparse random impulse train. Mirrors the Layer 2 NoiseGenerator
    // velvet law (processors/noise_generator.h:521-534): an impulse fires with
    // probability density/sampleRate, otherwise the output is exactly zero.
    //
    // Reuse the draw already made: processWhite() returns rng_.nextFloat(),
    // i.e. next() * kToFloat * 2 - 1, so (white + 1) * 0.5 reproduces that same
    // unipolar [0, 1] draw without consuming a second RNG value.
    const float impulseProb = kVelvetDensityHz / static_cast<float>(sampleRate_);
    const float randVal = (white + 1.0f) * 0.5f;

    if (randVal < impulseProb) {
        // Impulse with random polarity (+1 or -1); the extra draw is consumed
        // only on impulse samples, exactly as in noise_generator.h.
        return (rng_.nextUnipolar() < 0.5f) ? 1.0f : -1.0f;
    }
    return 0.0f;
}

inline float NoiseOscillator::processRadioStatic(float white) noexcept {
    // FR-098: White noise band-limited to ~5kHz (AM radio bandwidth), using the
    // same filter configuration as the Layer 2 NoiseGenerator
    // (processors/noise_generator.h:180).
    float radio = radioLowPass_.process(white);

    // Clamp to [-1, 1]
    radio = std::min(radio, 1.0f);
    radio = std::max(radio, -1.0f);
    return radio;
}

inline void NoiseOscillator::resetFilterState() noexcept {
    // Reset pink noise filter
    pinkFilter_.reset();

    // Reset brown noise integrator
    brown_ = 0.0f;

    // Reset differentiator states
    prevPink_ = 0.0f;
    prevWhite_ = 0.0f;

    // Reset grey noise filters
    greyLowShelf_.reset();
    greyHighShelf_.reset();

    // Reset radio static band-limiting filter
    radioLowPass_.reset();

    // Reset the reference-rate emulation
    bandLimit_.reset();
    inLine_.clear();
    outLine_.clear();
    pinkLine_.clear();
    for (PeriodLine& line : pinkStages_) {
        line.clear();
    }
}

} // namespace Krate::DSP

