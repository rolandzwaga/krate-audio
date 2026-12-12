// ==============================================================================
// Layer 1: DSP Primitive - SampleRateReducer
// ==============================================================================
// Sample rate reduction with jitter, interpolation mode, and output smoothing.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20)
// - Principle IX: Layer 1 (no external dependencies except Layer 0)
//
// Reference: specs/021-character-processor/spec.md (FR-015)
// Reference: specs/021-character-processor/research.md Section 5
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/core/window_functions.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>


namespace Krate::DSP {

/// @brief Layer 1 DSP Primitive - Sample rate reduction
///
/// Reduces effective sample rate with configurable interpolation and jitter.
///
/// @par Modes
/// - ZOH (Zero-Order Hold): Classic staircase output
/// - Linear: Linearly interpolates between held samples for smoother transitions
///
/// @par Jitter
/// Randomizes the hold interval for analog-style irregularity.
///
/// @par Smoothing
/// One-pole low-pass on output to soften staircase edges.
///
/// @par Reference rate
/// Without setReferenceRate() the factor counts processing-rate samples. With a
/// reference set, the factor and the smoothing are against the reference rate:
/// factor 4 is refFs / 4 at every processing rate (block-rate audit design 2.18),
/// and a hold that is not a whole number of samples ends on a sub-sample edge.
/// Factor 1 stays the identity, and a reference equal to the rate is today's
/// arithmetic bit for bit.
///
/// @par Reference grid (opt-in, setReferenceGrid)
/// A hold of factor x fs / refFs samples cannot sound like the reference rate's
/// hold: at refFs its images fold at refFs / 2, at fs they do not, and an edge
/// snapped to the fs grid adds low-frequency junk (block-rate audit T9.71: the
/// top octave 1.3-2.2 dB down and the low bands 12 dB up at 48 kHz). On the
/// reference grid the reducer samples its input at the reference instants
/// (a 10-tap Kaiser windowed-sinc), runs the reference rate's hold, jitter,
/// interpolation and smoothing there, and resamples that staircase onto fs with a
/// 12-tap Kaiser windowed-sinc. Each stays within -46 dB of an ideal fractional
/// delay up to 16 kHz at 48 kHz against 44.1 kHz. The cost is latencySamples() of
/// delay at rates above the reference (0.16-0.23 ms against 44.1 kHz); a rate
/// equal to the reference (or below it, or above kMaxGridScale times it) runs as
/// without the grid.
class SampleRateReducer {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr float kMinReductionFactor = 1.0f;
    static constexpr float kMaxReductionFactor = 32.0f;
    static constexpr float kDefaultReductionFactor = 1.0f;

    enum class Mode : std::uint8_t { ZOH = 0, Linear = 1 };

    /// Reference grid: half the output resampling kernel, in reference samples (12 taps)
    static constexpr int kGridHalfTaps = 6;
    /// Reference grid: half the input sampling kernel, in processing-rate samples (10 taps)
    static constexpr int kGridInputHalfTaps = 5;
    /// Reference grid: the highest fs / refFs it runs at; above it the reducer runs as without the grid
    static constexpr double kMaxGridScale = 8.0;
    /// Reference grid: the largest latencySamples() can return
    /// (floor(kGridHalfTaps x kMaxGridScale) + kGridInputHalfTaps)
    static constexpr int kMaxGridLatencySamples = 53;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    SampleRateReducer() noexcept = default;

    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        updateRateScale();
        reset();
    }

    /// @brief Run the factor and the smoothing against a reference rate (block-rate
    /// audit BR-011, BR-117, BR-163, design 2.18): the effective rate is refFs / factor
    /// and the smoothing has its refFs time constant at every processing rate.
    /// refFs <= 0 (the default) means no reference: the factor counts processing-rate
    /// samples, exactly as without this call. Works before or after prepare().
    void setReferenceRate(double refFs) noexcept {
        referenceRate_ = refFs;
        updateRateScale();
    }

    /// @brief Run on the reference grid (block-rate audit T9.71, opt-in; see the class notes): the
    /// reference rate's hold, jitter and smoothing on the reference instants, resampled onto the
    /// processing rate, at latencySamples() of delay. Off (the default) is today's arithmetic.
    /// Takes effect with a reference rate set and above it; restarts the grid. Works before or after prepare().
    void setReferenceGrid(bool enabled) noexcept {
        gridEnabled_ = enabled;
        updateRateScale();
        resetGrid();
    }

    /// @brief The reference grid's delay in processing-rate samples: 0 unless it runs (setReferenceGrid
    /// on, a reference set and the rate above it), else floor(kGridHalfTaps x fs / refFs) + kGridInputHalfTaps.
    [[nodiscard]] int latencySamples() const noexcept { return gridActive_ ? gridLatency_ : 0; }

    /// @brief The latencySamples() of a reducer with the grid on, prepared at @p fs against a reference of @p refFs,
    /// without one (an owner that aligns to it before preparing): 0 where the grid does not run.
    [[nodiscard]] static int gridLatencyFor(double fs, double refFs) noexcept {
        const bool runs =
            refFs > 0.0 && fs > refFs && std::abs(fs - refFs) > 1e-9 * refFs && fs <= kMaxGridScale * refFs;
        if (!runs) {
            return 0;
        }
        // The guard keeps fs / refFs computed two ways (44100 x 48000 / 44100 against 48000) on one side of a whole
        // number of samples
        return static_cast<int>(std::floor(kGridHalfTaps * (fs / refFs) + 1e-9)) + kGridInputHalfTaps;
    }

    void reset() noexcept {
        holdValue_ = 0.0f;
        prevHoldValue_ = 0.0f;
        holdCounter_ = effectiveFactor();
        smoothState_ = 0.0f;
        interpPhase_ = 0.0f;
        resetGrid();
    }

    // =========================================================================
    // Processing
    // =========================================================================

    [[nodiscard]] float process(float input) noexcept {
        if (gridActive_) {
            return processReferenceGrid(input);
        }
        return holdStep(input);
    }

private:
    /// One sample of the hold at the rate it runs at: the processing rate, or the reference rate on its grid
    [[nodiscard]] float holdStep(float input) noexcept {
        holdCounter_ += 1.0f;

        // The hold in processing-rate samples: the factor against the reference rate when one is set
        const float effective = effectiveFactor();
        float threshold = effective;

        // Apply jitter: randomize threshold by up to ±jitter * factor
        if (jitter_ > 0.0f) {
            rngState_ ^= rngState_ << 13;
            rngState_ ^= rngState_ >> 17;
            rngState_ ^= rngState_ << 5;
            float rnd = static_cast<float>(rngState_ >> 8) / 16777215.0f - 0.5f;
            threshold += rnd * jitter_ * effective;
            threshold = std::max(threshold, 1.0f);
        }

        float edgeWeight = 1.0f;
        if (holdCounter_ >= threshold) {
            prevHoldValue_ = holdValue_;
            holdValue_ = input;
            holdCounter_ -= threshold;
            interpPhase_ = 0.0f;
            if (rateScaled_ && !gridActive_) {
                // Against a reference the hold is rarely a whole number of samples: the edge fell
                // holdCounter_ samples before this one. Snapped to the sample grid it jitters by up
                // to a sample and fills the hold's spectral nulls (at multiples of refFs / factor:
                // +9 dB in the 9.8-12.5 kHz band for factor 4 at 48 kHz). The edge sample takes the
                // share of an aperture of kEdgeAperture samples that lies after the edge; a whole
                // sample (pure area sampling) would roll the top octave off by sinc(f / fs) instead.
                const float sinceEdge = std::min(holdCounter_, 1.0f);
                edgeWeight = std::clamp((sinceEdge - 0.5f * (1.0f - kEdgeAperture)) / kEdgeAperture, 0.0f, 1.0f);
                interpPhase_ = (sinceEdge - 1.0f) / effective;
            }
        }

        // Advance interpolation phase (0 to 1 over the hold period)
        if (reductionFactor_ > 1.0f) {
            interpPhase_ += 1.0f / effective;
            interpPhase_ = std::min(interpPhase_, 1.0f);
        } else {
            interpPhase_ = 1.0f;
        }

        // Select output based on mode
        float output;
        if (mode_ == Mode::Linear) {
            output = prevHoldValue_ + interpPhase_ * (holdValue_ - prevHoldValue_);
        } else if (edgeWeight < 1.0f) {
            output = prevHoldValue_ + edgeWeight * (holdValue_ - prevHoldValue_);
        } else {
            output = holdValue_;
        }

        // Apply smoothing (one-pole LP)
        if (smoothCoeff_ > 0.0f) {
            smoothState_ += smoothCoeff_ * (output - smoothState_);
            output = smoothState_;
        }

        return output;
    }

    /// One processing-rate sample on the reference grid: the reference instant whose input stencil this
    /// sample completes is sampled (windowed-sinc) and held at the reference rate (holdStep), and the
    /// reference staircase is read latencySamples() back through the output windowed-sinc kernel
    [[nodiscard]] float processReferenceGrid(float input) noexcept {
        gridInHead_ = (gridInHead_ + 1U) & kGridInMask;
        // A non-finite input is 0 here: the stencil spreads one bad sample over kGridInTaps reference instants, and a
        // hold edge among them would carry it into the smoothing state for good
        gridIn_[gridInHead_] = detail::isFinite(input) ? input : 0.0f;
        gridNextPos_ -= 1.0;
        gridNewestPos_ -= 1.0;
        // At most one reference instant per sample (fs > refFs); it lies in [n - H, n - H + 1),
        // H = kGridInputHalfTaps, the centre of the input stencil x[n - 2H + 1 .. n]
        if (gridNextPos_ < static_cast<double>(1 - kGridInputHalfTaps)) {
            const double frac = gridNextPos_ + static_cast<double>(kGridInputHalfTaps);
            const KernelRow in = kernelRow<kGridInTaps>(kGridInKernel, frac);
            // Tap i is the input x[n - 2H + 1 + i]
            unsigned at = gridInHead_ - static_cast<unsigned>(kGridInTaps - 1);
            float sampled = 0.0f;
            for (std::size_t i = 0; i < kGridInTaps; ++i) {
                sampled += (in.c0[i] + in.w * (in.c0[i + kGridInTaps] - in.c0[i])) * gridIn_[at & kGridInMask];
                ++at;
            }
            gridHead_ = (gridHead_ + 1U) & kGridHistoryMask;
            gridOut_[gridHead_] = holdStep(sampled);
            gridNewestPos_ = gridNextPos_;
            gridNextPos_ += gridStep_;
        }
        // The output instant n - latency, in reference samples before the newest reference sample:
        // in [kGridHalfTaps - 1, kGridHalfTaps + 1) by the latency's choice (updateRateScale)
        const double back = (gridNewestPos_ + static_cast<double>(gridLatency_)) * gridRatio_;
        const double whole = std::floor(back);
        const int q = std::clamp(static_cast<int>(whole), kGridHalfTaps - 1, kGridHalfTaps);
        const KernelRow out = kernelRow<kGridOutTaps>(kGridOutKernel, back - whole);
        // Tap i is the reference sample (q - kGridHalfTaps + 1 + i) before the newest
        unsigned at = gridHead_ - static_cast<unsigned>(q - kGridHalfTaps + 1);
        float sum = 0.0f;
        for (std::size_t i = 0; i < kGridOutTaps; ++i) {
            sum += (out.c0[i] + out.w * (out.c0[i + kGridOutTaps] - out.c0[i])) * gridOut_[at & kGridHistoryMask];
            --at;
        }
        return sum;
    }

    void resetGrid() noexcept {
        gridIn_.fill(0.0f);
        gridOut_.fill(0.0f);
        gridInHead_ = 0;
        gridHead_ = 0;
        // The reference instants are m x gridStep_ samples after the first input; the newest, m = -1, is behind it
        gridNextPos_ = 1.0;
        gridNewestPos_ = 1.0 - gridStep_;
    }

public:
    void process(float* buffer, size_t numSamples) noexcept {
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] = process(buffer[i]);
        }
    }

    // =========================================================================
    // Parameters
    // =========================================================================

    void setReductionFactor(float factor) noexcept {
        reductionFactor_ = std::clamp(factor, kMinReductionFactor, kMaxReductionFactor);
    }

    [[nodiscard]] float getReductionFactor() const noexcept {
        return reductionFactor_;
    }

    /// @brief Set jitter amount [0, 1]
    void setJitter(float amount) noexcept {
        jitter_ = std::clamp(amount, 0.0f, 1.0f);
    }

    /// @brief Set interpolation mode (ZOH or Linear)
    void setMode(Mode mode) noexcept { mode_ = mode; }

    /// @brief Set output smoothing [0, 1]
    /// 0 = no smoothing, 1 = heavy smoothing
    void setSmoothness(float amount) noexcept {
        smoothAmount_ = std::clamp(amount, 0.0f, 1.0f);
        updateSmoothCoeff();
    }

private:
    /// Aperture (in samples) of a sub-sample edge, with a reference set: the trade between the edge
    /// jitter of point sampling and the top-octave roll-off of a whole-sample area (block-rate audit T5.13)
    static constexpr float kEdgeAperture = 0.75f;

    /// The hold in processing-rate samples. Factor 1 stays the identity at every rate
    /// (a hold of rateScale_ samples would add one the reference does not have).
    /// On the reference grid the hold runs at the reference rate: the factor as it is.
    [[nodiscard]] float effectiveFactor() const noexcept {
        if (!rateScaled_ || gridActive_ || reductionFactor_ <= kMinReductionFactor) {
            return reductionFactor_;
        }
        return std::max(reductionFactor_ * rateScale_, 1.0f);
    }

    /// rateScale_ = fs / refFs. No reference, or a rate equal to it, is the identity by a
    /// branch (fast-math: never arithmetic that happens to cancel); a relative tolerance
    /// catches a reference computed as 44100 x (rate / hostRate).
    void updateRateScale() noexcept {
        rateScaled_ = referenceRate_ > 0.0 && sampleRate_ > 0.0 &&
                      std::abs(sampleRate_ - referenceRate_) > 1e-9 * referenceRate_;
        rateScale_ = rateScaled_ ? static_cast<float>(sampleRate_ / referenceRate_) : 1.0f;
        // The reference grid runs above the reference rate, up to kMaxGridScale times it. The output
        // instant then lies at least kGridHalfTaps - 1 reference samples behind the newest reference
        // sample: that sample is produced H - 1 to H samples late (H = kGridInputHalfTaps, its stencil)
        // and the next one comes fs / refFs samples on, so the latency must reach
        // kGridHalfTaps x fs / refFs + H - 1 samples
        gridActive_ = gridEnabled_ && rateScaled_ && sampleRate_ > referenceRate_ &&
                      sampleRate_ <= kMaxGridScale * referenceRate_;
        gridStep_ = gridActive_ ? sampleRate_ / referenceRate_ : 1.0;
        gridRatio_ = 1.0 / gridStep_;
        gridLatency_ = gridActive_ ? gridLatencyFor(sampleRate_, referenceRate_) : 0;
        updateSmoothCoeff();
    }

    void updateSmoothCoeff() noexcept {
        const float amount = smoothAmount_;
        // Map [0,1] to coefficient: 0 = bypass, 1 = very smooth (low coeff)
        // coeff near 1.0 = no filtering, coeff near 0 = heavy filtering
        if (amount <= 0.0f) {
            smoothCoeff_ = 0.0f; // bypass
        } else {
            // Exponential mapping: small amount = gentle, large = heavy
            // coeff = 1 - amount^2 * 0.99 gives range [1.0, 0.01]
            // But we want higher amount = more smoothing = lower coeff
            smoothCoeff_ = 1.0f - amount * amount * 0.99f;
            // On the reference grid the smoothing runs at the reference rate: its coefficient as it is
            if (rateScaled_ && !gridActive_) {
                // The coefficient is the reference rate's: the same time constant at fs
                smoothCoeff_ = static_cast<float>(onePoleCoeffAtRate(
                    static_cast<double>(smoothCoeff_), sampleRate_ * kVoicingReferenceRateHz / referenceRate_));
            }
        }
    }

    // =========================================================================
    // Private Data
    // =========================================================================

    float reductionFactor_ = kDefaultReductionFactor;
    float holdValue_ = 0.0f;
    float prevHoldValue_ = 0.0f;
    float holdCounter_ = 1.0f;
    float interpPhase_ = 0.0f;

    // Jitter
    float jitter_ = 0.0f;
    uint32_t rngState_ = 0x5A3E7B91u;

    // Mode
    Mode mode_ = Mode::ZOH;

    // Smoothing
    float smoothAmount_ = 0.0f;
    float smoothCoeff_ = 0.0f; // 0 = bypass
    float smoothState_ = 0.0f;

    // Reference rate (setReferenceRate): the factor and the smoothing against it
    double sampleRate_ = kVoicingReferenceRateHz;
    double referenceRate_ = 0.0;  // <= 0: no reference
    float rateScale_ = 1.0f;      // sampleRate_ / referenceRate_, exactly 1 without a reference
    bool rateScaled_ = false;

    // Reference grid (setReferenceGrid, block-rate audit T9.71)
    static constexpr std::size_t kGridOutTaps = 2 * static_cast<std::size_t>(kGridHalfTaps);
    static constexpr std::size_t kGridInTaps = 2 * static_cast<std::size_t>(kGridInputHalfTaps);
    static constexpr int kGridPhases = 256;
    static constexpr float kGridOutBeta = 5.0f;
    static constexpr float kGridInBeta = 5.0f;
    static constexpr unsigned kGridHistoryMask = 31U;  // the output kernel reads at most 2 x kGridHalfTaps back
    static constexpr unsigned kGridInMask = 15U;       // the input stencil: kGridInTaps samples
    static_assert(2 * kGridHalfTaps < static_cast<int>(kGridHistoryMask));
    static_assert(kGridInTaps <= kGridInMask + 1U);
    static_assert(kMaxGridLatencySamples ==
                  static_cast<int>(kGridHalfTaps * kMaxGridScale) + kGridInputHalfTaps);

    /// A windowed-sinc kernel of Taps taps, row r (r = 0..kGridPhases) the taps for a phase of
    /// r / kGridPhases: tap i is h(phase + Taps / 2 - 1 - i), h(x) = sinc(x) x Kaiser(x / (Taps / 2)),
    /// each row scaled to a DC gain of 1. Built once, at static initialisation (below the class).
    template <std::size_t Taps>
    using GridKernel = std::array<float, (kGridPhases + 1) * Taps>;
    static const GridKernel<kGridOutTaps> kGridOutKernel;
    static const GridKernel<kGridInTaps> kGridInKernel;

    template <std::size_t Taps>
    [[nodiscard]] static GridKernel<Taps> makeGridKernel(float beta) noexcept {
        GridKernel<Taps> t{};
        constexpr double half = static_cast<double>(Taps) / 2.0;
        const double i0Beta = static_cast<double>(Window::besselI0(beta));
        for (std::size_t r = 0; r <= static_cast<std::size_t>(kGridPhases); ++r) {
            const double phase = static_cast<double>(r) / kGridPhases;
            std::array<double, Taps> h{};
            double sum = 0.0;
            for (std::size_t i = 0; i < Taps; ++i) {
                const double x = phase + (half - 1.0) - static_cast<double>(i);
                const double u = x / half;
                if (std::abs(u) < 1.0) {
                    const double sinc =
                        std::abs(x) < 1e-12 ? 1.0 : std::sin(std::numbers::pi * x) / (std::numbers::pi * x);
                    const auto arg = static_cast<float>(static_cast<double>(beta) * std::sqrt(1.0 - u * u));
                    h[i] = sinc * static_cast<double>(Window::besselI0(arg)) / i0Beta;
                }
                sum += h[i];
            }
            for (std::size_t i = 0; i < Taps; ++i) {
                t[r * Taps + i] = static_cast<float>(h[i] / sum);
            }
        }
        return t;
    }

    /// The kernel row below a phase in [0, 1] and the blend weight towards the next row (the next row's
    /// taps start Taps floats on)
    struct KernelRow {
        const float* c0;
        float w;
    };
    template <std::size_t Taps>
    [[nodiscard]] static KernelRow kernelRow(const GridKernel<Taps>& kernel, double phase01) noexcept {
        const float phase = std::clamp(static_cast<float>(phase01), 0.0f, 1.0f) * static_cast<float>(kGridPhases);
        const int row = std::min(static_cast<int>(phase), kGridPhases - 1);
        return {kernel.data() + static_cast<std::size_t>(row) * Taps, phase - static_cast<float>(row)};
    }

    bool gridEnabled_ = false;   // setReferenceGrid
    bool gridActive_ = false;    // enabled, a reference set, and refFs < fs <= kMaxGridScale x refFs
    int gridLatency_ = 0;        // processing-rate samples
    double gridStep_ = 1.0;      // fs / refFs: processing samples per reference sample
    double gridRatio_ = 1.0;     // refFs / fs
    double gridNextPos_ = 1.0;   // the next reference instant, in samples from the current one
    double gridNewestPos_ = 0.0; // the newest reference sample's instant, in samples from the current one
    unsigned gridInHead_ = 0;    // gridIn_ index of the newest input
    unsigned gridHead_ = 0;      // gridOut_ index of the newest reference sample
    std::array<float, kGridInMask + 1> gridIn_{};           // the input stencil
    std::array<float, kGridHistoryMask + 1> gridOut_{};     // the reference staircase
};

inline const SampleRateReducer::GridKernel<SampleRateReducer::kGridOutTaps> SampleRateReducer::kGridOutKernel =
    SampleRateReducer::makeGridKernel<SampleRateReducer::kGridOutTaps>(SampleRateReducer::kGridOutBeta);
inline const SampleRateReducer::GridKernel<SampleRateReducer::kGridInTaps> SampleRateReducer::kGridInKernel =
    SampleRateReducer::makeGridKernel<SampleRateReducer::kGridInTaps>(SampleRateReducer::kGridInBeta);

} // namespace Krate::DSP
