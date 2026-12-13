// ==============================================================================
// Layer 1: DSP Primitive - Hilbert Transform
// ==============================================================================
// Hilbert transform using allpass filter cascade approximation.
// Creates an analytic signal with 90-degree phase-shifted quadrature output.
//
// Primary use case: Single-sideband modulation for frequency shifting.
//
// Implementation uses two parallel cascades of 4 second-order allpass filters
// with coefficients optimized by Olli Niemitalo for wideband 90-degree
// phase accuracy. The second-order allpass uses H(z) = (a² - z⁻²) / (1 - a²z⁻²).
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (RAII, constexpr, value semantics)
// - Principle IX: Layer 1 (depends only on Layer 0 and Layer 1)
// - Principle XII: Test-First Development
//
// Reference: specs/094-hilbert-transform/spec.md
// Coefficients: https://yehar.com/blog/?p=368 (Olli Niemitalo)
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/rate_reference.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>


namespace Krate::DSP {

// =============================================================================
// Olli Niemitalo Hilbert Transform Coefficients
// =============================================================================
// Two parallel cascades of 4 second-order allpass filters.
// Optimized for wideband 90-degree phase accuracy (+/- 0.7 degrees over
// 0.002 to 0.998 of Nyquist frequency).
//
// IMPORTANT: These coefficients require SQUARING before use in the allpass.
// Reference: Olli Niemitalo - https://yehar.com/blog/?p=368
//   Transfer function: H(z) = (a² - z⁻²) / (1 - a²z⁻²)
//   Difference equation: y[n] = a²*(x[n] + y[n-2]) - x[n-2]
//
// Structure per Niemitalo:
// - Path 1 (odd coefficients): input → allpass cascade → 1-sample delay → output I
// - Path 2 (even coefficients): input → allpass cascade → output Q (negated)
//
// The delay on Path 1 aligns the outputs in time. Q is negated to match
// the textbook SSB modulation sign convention:
//   upper_sideband = I*cos(wt) - Q*sin(wt)
//   lower_sideband = I*cos(wt) + Q*sin(wt)
// =============================================================================

namespace {

/// Path 1 (In-phase): Odd-indexed coefficients from Niemitalo table (a1,a3,a5,a7)
/// "The ones with odd index go in one path" - 1-sample delay AFTER this cascade
constexpr float kHilbertPath1Coeffs[4] = {
    0.6923878f,           // a1. NOLINT(modernize-use-std-numbers): an allpass coefficient, not ln 2
    0.9360654322959f,     // a3
    0.9882295226860f,     // a5
    0.9987488452737f      // a7
};

/// Path 2 (Quadrature): Even-indexed coefficients from Niemitalo table (a0,a2,a4,a6)
/// "The ones with even index go in the other" - output is negated for SSB convention
constexpr float kHilbertPath2Coeffs[4] = {
    0.4021921162426f,     // a0
    0.8561710882420f,     // a2
    0.9722909545651f,     // a4
    0.9952884791278f      // a6
};

/// Minimum supported sample rate (Hz)
constexpr double kHilbertMinSampleRate = 22050.0;

/// Latency in samples at 44.1 / 48 kHz (stride 1); x stride above
constexpr int kHilbertLatencySamples = 5;

/// Denormal threshold for flushing tiny values
/// This should be at or below the smallest normal float (~1.175e-38)
/// Using 1e-37 to catch subnormals while preserving small normal values
constexpr float kHilbertDenormalThreshold = 1e-37f;

} // anonymous namespace

// =============================================================================
// Output Structure
// =============================================================================

/// Output structure containing both components of the analytic signal.
///
/// The in-phase (i) and quadrature (q) components can be used for
/// single-sideband modulation:
///   upper_sideband = i * cos(wt) - q * sin(wt)
///   lower_sideband = i * cos(wt) + q * sin(wt)
struct HilbertOutput {
    float i;  ///< In-phase component (original signal, delayed)
    float q;  ///< Quadrature component (90 degrees phase-shifted)
};

// =============================================================================
// HilbertTransform Class
// =============================================================================

/// @brief Hilbert transform using allpass filter cascade approximation.
///
/// Creates an analytic signal by producing a 90-degree phase-shifted
/// quadrature component alongside a delayed version of the input signal.
/// The two outputs can be used for single-sideband modulation (frequency
/// shifting) via:
///   shifted = i * cos(wt) - q * sin(wt)  // upper sideband
///   shifted = i * cos(wt) + q * sin(wt)  // lower sideband
///
/// Implementation uses two parallel cascades of 4 second-order allpass filters
/// with coefficients optimized by Olli Niemitalo for wideband 90-degree
/// phase accuracy. Uses transfer function H(z) = (a² - z⁻²) / (1 - a²z⁻²).
///
/// @par Effective Bandwidth
/// At 44.1kHz: approximately 40Hz to 20kHz with +/- 1 degree accuracy.
/// At every rate the transform behaves as at 44.1 / 48 kHz below 22 kHz:
/// above 48 kHz each section runs on a 44.1 kHz-equivalent stride
/// (H(z) = (a² - z^-2k) / (1 - a²z^-2k), k = rateScaledPow2(1, fs), at most
/// 32), so the 90-degree band is the same in Hz at every rate (BR-235).
///
/// @par Latency
/// 5 samples x stride (about 0.11 ms at every rate): 5 at 44.1 / 48 kHz,
/// 10 at 88.2 / 96 kHz, 20 at 176.4 / 192 kHz.
///
/// @par Constitution Compliance
/// - Real-time safe: noexcept, no allocations, no locks
/// - Layer 1: Depends only on Layer 0 (db_utils.h)
///
/// @par Reference
/// Olli Niemitalo - Hilbert Transform: https://yehar.com/blog/?p=368
class HilbertTransform {
public:
    // =========================================================================
    // Lifecycle
    // =========================================================================

    /// Default constructor - creates uninitialized transform.
    /// Call prepare() before processing.
    HilbertTransform() noexcept = default;

    // =========================================================================
    // Configuration
    // =========================================================================

    /// Initialize for given sample rate.
    ///
    /// Sample rates below 22050 Hz are raised to it; any higher rate is
    /// kept and sets the section stride (BR-235).
    ///
    /// @param sampleRate Sample rate in Hz (floored at 22050)
    /// @note FR-001, FR-003
    void prepare(double sampleRate) noexcept {
        // Floor the sample rate (FR-003); no upper clamp (BR-235)
        sampleRate_ = std::max(sampleRate, kHilbertMinSampleRate);
        stride_ = static_cast<int>(
            std::min(rateScaledPow2(1, sampleRate_), static_cast<std::size_t>(kMaxStride)));

        // Reset all filter states
        reset();
    }

    /// Clear all internal filter states.
    ///
    /// After reset(), 5 samples of settling time are required before
    /// the phase accuracy specification is met.
    ///
    /// @note FR-002
    void reset() noexcept {
        // Clear all second-order allpass filter states
        // Each stage needs x[n-1], x[n-2], y[n-1], y[n-2]
        for (int i = 0; i < 4; ++i) {
            ap1_x1_[i] = 0.0f;
            ap1_x2_[i] = 0.0f;
            ap1_y1_[i] = 0.0f;
            ap1_y2_[i] = 0.0f;
            ap2_x1_[i] = 0.0f;
            ap2_x2_[i] = 0.0f;
            ap2_y1_[i] = 0.0f;
            ap2_y2_[i] = 0.0f;
        }

        // Clear the delay element (applied AFTER Filter 1 allpass cascade)
        delay_ = 0.0f;

        // Clear the strided histories, the strided delay line and their indices
        for (int i = 0; i < 4; ++i) {
            sx1_[i].fill(0.0f);
            sy1_[i].fill(0.0f);
            sx2_[i].fill(0.0f);
            sy2_[i].fill(0.0f);
        }
        delayLine_.fill(0.0f);
        ringPos_ = 0;
        delayPos_ = 0;
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// Process a single sample.
    ///
    /// @param input Input sample
    /// @return HilbertOutput with in-phase (i) and quadrature (q) components
    /// @note FR-004, FR-006, FR-007
    /// @note Real-time safe: noexcept, no allocations
    [[nodiscard]] HilbertOutput process(float input) noexcept {
        // FR-019: NaN/Inf check
        if (detail::isNaN(input) || detail::isInf(input)) {
            reset();
            return HilbertOutput{.i = 0.0f, .q = 0.0f};
        }

        // Above 48 kHz the sections run on a 44.1 kHz-equivalent stride (BR-235)
        if (stride_ != 1) {
            return processStrided(input);
        }

        // Niemitalo Hilbert transform structure:
        // - Filter 1: input → allpass cascade → 1-sample delay → output I
        // - Filter 2: input → allpass cascade → output Q
        //
        // Second-order allpass transfer function: H(z) = (a² - z⁻²) / (1 - a²z⁻²)
        // Difference equation: y[n] = a²*(x[n] + y[n-2]) - x[n-2]
        //
        // Coefficients are SQUARED before use (a → a²).

        // Filter 1 (kHilbertPath1Coeffs): input → allpass cascade → delay → I
        float path1 = input;
        for (int i = 0; i < 4; ++i) {
            // Second-order allpass: y[n] = a²*(x[n] + y[n-2]) - x[n-2]
            const float a = kHilbertPath1Coeffs[i];
            const float a2 = a * a;  // Square the coefficient
            const float out = a2 * (path1 + ap1_y2_[i]) - ap1_x2_[i];

            // Shift state registers: [n-2] <- [n-1] <- [n]
            ap1_x2_[i] = ap1_x1_[i];
            ap1_x1_[i] = path1;
            ap1_y2_[i] = ap1_y1_[i];
            ap1_y1_[i] = out;

            // Denormal flushing (FR-018)
            if (std::abs(ap1_x1_[i]) < kHilbertDenormalThreshold) ap1_x1_[i] = 0.0f;
            if (std::abs(ap1_x2_[i]) < kHilbertDenormalThreshold) ap1_x2_[i] = 0.0f;
            if (std::abs(ap1_y1_[i]) < kHilbertDenormalThreshold) ap1_y1_[i] = 0.0f;
            if (std::abs(ap1_y2_[i]) < kHilbertDenormalThreshold) ap1_y2_[i] = 0.0f;

            path1 = out;
        }

        // Filter 2 (kHilbertPath2Coeffs): input → allpass cascade → Q
        float path2 = input;
        for (int i = 0; i < 4; ++i) {
            // Second-order allpass: y[n] = a²*(x[n] + y[n-2]) - x[n-2]
            const float a = kHilbertPath2Coeffs[i];
            const float a2 = a * a;  // Square the coefficient
            const float out = a2 * (path2 + ap2_y2_[i]) - ap2_x2_[i];

            // Shift state registers: [n-2] <- [n-1] <- [n]
            ap2_x2_[i] = ap2_x1_[i];
            ap2_x1_[i] = path2;
            ap2_y2_[i] = ap2_y1_[i];
            ap2_y1_[i] = out;

            // Denormal flushing (FR-018)
            if (std::abs(ap2_x1_[i]) < kHilbertDenormalThreshold) ap2_x1_[i] = 0.0f;
            if (std::abs(ap2_x2_[i]) < kHilbertDenormalThreshold) ap2_x2_[i] = 0.0f;
            if (std::abs(ap2_y1_[i]) < kHilbertDenormalThreshold) ap2_y1_[i] = 0.0f;
            if (std::abs(ap2_y2_[i]) < kHilbertDenormalThreshold) ap2_y2_[i] = 0.0f;

            path2 = out;
        }

        // Apply 1-sample delay AFTER Path 1's allpass cascade
        // This compensates for the group delay difference between the two paths.
        // Note: Q is negated to match the textbook SSB modulation convention where
        // Q leads I by 90 degrees. This ensures the standard formulas work correctly:
        //   upper_sideband = I*cos(wt) - Q*sin(wt)
        //   lower_sideband = I*cos(wt) + Q*sin(wt)
        float outI = delay_;
        delay_ = path1;
        float outQ = -path2;  // Negate for correct SSB convention

        // Denormal flushing for outputs and delay state (FR-018)
        if (std::abs(outI) < kHilbertDenormalThreshold) outI = 0.0f;
        if (std::abs(outQ) < kHilbertDenormalThreshold) outQ = 0.0f;
        if (std::abs(delay_) < kHilbertDenormalThreshold) delay_ = 0.0f;

        return HilbertOutput{.i = outI, .q = outQ};
    }

    /// Process a block of samples.
    ///
    /// Produces identical results to calling process() for each sample.
    ///
    /// @param input Input buffer (numSamples elements)
    /// @param outI Output buffer for in-phase component (numSamples elements)
    /// @param outQ Output buffer for quadrature component (numSamples elements)
    /// @param numSamples Number of samples to process
    /// @note FR-005
    /// @note Real-time safe: noexcept, no allocations
    void processBlock(const float* input, float* outI, float* outQ,
                      int numSamples) noexcept {
        if (input == nullptr || outI == nullptr || outQ == nullptr || numSamples <= 0) {
            return;
        }

        for (int i = 0; i < numSamples; ++i) {
            const HilbertOutput result = process(input[i]);
            outI[i] = result.i;
            outQ[i] = result.q;
        }
    }

    // =========================================================================
    // State Query
    // =========================================================================

    /// Get the configured sample rate.
    ///
    /// @return Sample rate in Hz (at least 22050)
    /// @note FR-015
    [[nodiscard]] double getSampleRate() const noexcept {
        return sampleRate_;
    }

    /// Get the latency in samples (group delay).
    ///
    /// The Hilbert transform introduces a latency of 5 samples x stride
    /// (about 0.11 ms at every rate) that should be compensated for in
    /// latency-sensitive applications.
    ///
    /// @return 5 at 44.1 / 48 kHz, 10 at 88.2 / 96 kHz, 20 at 176.4 / 192 kHz
    /// @note FR-016
    [[nodiscard]] int getLatencySamples() const noexcept {
        return kHilbertLatencySamples * stride_;
    }

    /// Largest section stride (a 44.1 kHz-equivalent clock up to 1.536 MHz)
    static constexpr int kMaxStride = 32;

private:
    /// The strided form (stride_ > 1): each second-order section is
    /// y[n] = a²*(x[n] + y[n-2k]) - x[n-2k] with k = stride_, the same
    /// squared coefficients, and a k-sample delay after Path 1.
    [[nodiscard]] HilbertOutput processStrided(float input) noexcept {
        const int p = ringPos_;

        float path1 = input;
        for (int i = 0; i < 4; ++i) {
            const float a = kHilbertPath1Coeffs[i];
            const float a2 = a * a;
            float& xOld = sx1_[i][p];  // x[n-2k], replaced by x[n]
            float& yOld = sy1_[i][p];  // y[n-2k], replaced by y[n]
            const float out = a2 * (path1 + yOld) - xOld;
            xOld = (std::abs(path1) < kHilbertDenormalThreshold) ? 0.0f : path1;
            yOld = (std::abs(out) < kHilbertDenormalThreshold) ? 0.0f : out;
            path1 = out;
        }

        float path2 = input;
        for (int i = 0; i < 4; ++i) {
            const float a = kHilbertPath2Coeffs[i];
            const float a2 = a * a;
            float& xOld = sx2_[i][p];
            float& yOld = sy2_[i][p];
            const float out = a2 * (path2 + yOld) - xOld;
            xOld = (std::abs(path2) < kHilbertDenormalThreshold) ? 0.0f : path2;
            yOld = (std::abs(out) < kHilbertDenormalThreshold) ? 0.0f : out;
            path2 = out;
        }

        ringPos_ = (p + 1 == 2 * stride_) ? 0 : p + 1;

        // stride_-sample delay AFTER Path 1's cascade; Q negated (SSB convention)
        float outI = delayLine_[delayPos_];
        delayLine_[delayPos_] = (std::abs(path1) < kHilbertDenormalThreshold) ? 0.0f : path1;
        delayPos_ = (delayPos_ + 1 == stride_) ? 0 : delayPos_ + 1;
        float outQ = -path2;

        if (std::abs(outI) < kHilbertDenormalThreshold) outI = 0.0f;
        if (std::abs(outQ) < kHilbertDenormalThreshold) outQ = 0.0f;

        return HilbertOutput{.i = outI, .q = outQ};
    }

    // =========================================================================
    // Internal State
    // =========================================================================

    // Filter 1 second-order allpass filter states (4 stages)
    // Each stage needs x[n-1], x[n-2], y[n-1], y[n-2] for proper second-order operation
    float ap1_x1_[4] = {0.0f, 0.0f, 0.0f, 0.0f};  ///< x[n-1] for each stage
    float ap1_x2_[4] = {0.0f, 0.0f, 0.0f, 0.0f};  ///< x[n-2] for each stage
    float ap1_y1_[4] = {0.0f, 0.0f, 0.0f, 0.0f};  ///< y[n-1] for each stage
    float ap1_y2_[4] = {0.0f, 0.0f, 0.0f, 0.0f};  ///< y[n-2] for each stage

    // Filter 2 second-order allpass filter states (4 stages)
    float ap2_x1_[4] = {0.0f, 0.0f, 0.0f, 0.0f};  ///< x[n-1] for each stage
    float ap2_x2_[4] = {0.0f, 0.0f, 0.0f, 0.0f};  ///< x[n-2] for each stage
    float ap2_y1_[4] = {0.0f, 0.0f, 0.0f, 0.0f};  ///< y[n-1] for each stage
    float ap2_y2_[4] = {0.0f, 0.0f, 0.0f, 0.0f};  ///< y[n-2] for each stage

    /// One-sample delay applied AFTER Path 1 allpass cascade
    float delay_ = 0.0f;

    // Strided form (stride_ > 1): per-section rings of 2 * stride_ x and y
    // values for each path, and a stride_-sample delay line after Path 1
    using StridedRing = std::array<float, static_cast<std::size_t>(2 * kMaxStride)>;
    std::array<StridedRing, 4> sx1_{};  ///< Path 1 x history per stage
    std::array<StridedRing, 4> sy1_{};  ///< Path 1 y history per stage
    std::array<StridedRing, 4> sx2_{};  ///< Path 2 x history per stage
    std::array<StridedRing, 4> sy2_{};  ///< Path 2 y history per stage
    std::array<float, static_cast<std::size_t>(kMaxStride)> delayLine_{};  ///< Path 1 delay
    int ringPos_ = 0;   ///< Ring index, in [0, 2 * stride_)
    int delayPos_ = 0;  ///< Delay-line index, in [0, stride_)

    /// Section stride: rateScaledPow2(1, sampleRate_), at most kMaxStride
    int stride_ = 1;

    /// Configured sample rate
    double sampleRate_ = 44100.0;
};

} // namespace Krate::DSP

