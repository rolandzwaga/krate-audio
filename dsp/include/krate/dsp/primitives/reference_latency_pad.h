// ==============================================================================
// Layer 1: DSP Primitive - ReferenceLatencyPad
// ==============================================================================
// Pads a stage whose latency was scaled with the rate (an FFT of
// rateScaledPow2(size, fs) samples) to the latency it has at the 44.1 kHz
// voicing reference, in milliseconds: the stage's total latency becomes
// referenceScaledSamples(latencyAt44k1, fs) samples at every rate (block-rate
// audit bar B2, specs/block-rate-audit/shared-design.md section 2.17).
//
// Contract:
// - padSamples() = max(0, referenceScaledSamples(latencyAt44k1, fs) - stage);
//   exactly 0 at 44.1 kHz (by the helper's branch), never negative.
// - process() delays both channels in place by padSamples(), one sample at a
//   time (write, then read at padSamples()), so the output does not depend on
//   how a buffer is cut into calls. A pad of 0 leaves the buffers untouched.
// - Only prepare() allocates.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, allocation in prepare() only)
// - Principle III: Modern C++ (RAII, value semantics, C++20)
// - Principle IX: Layer 1 (depends on Layer 0 rate_reference.h and Layer 1 DelayLine)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/delay_line.h>

#include <cassert>
#include <cstddef>
#include <cstdint>

namespace Krate::DSP {

/// @brief Delays a stereo signal so a rate-scaled stage keeps its 44.1 kHz latency in ms.
class ReferenceLatencyPad {
public:
    /// Allocates (NOT real-time safe). padSamples() = max(0, referenceScaledSamples(latencyAt44k1Samples, fs)
    /// - stageLatencySamples); exactly 0 at 44.1 kHz.
    void prepare(double fs, std::size_t stageLatencySamples, std::size_t latencyAt44k1Samples) noexcept
    {
        stageLatency_ = stageLatencySamples;
        const std::int64_t reference = referenceScaledSamples(static_cast<double>(latencyAt44k1Samples), fs);
        const auto stage = static_cast<std::int64_t>(stageLatencySamples);
        pad_ = reference > stage ? static_cast<std::size_t>(reference - stage) : std::size_t{0};
        // A 1 Hz "rate" sizes the delay line in samples: exact for every pad below 2^24.
        delayL_.prepare(1.0, static_cast<float>(pad_));
        delayR_.prepare(1.0, static_cast<float>(pad_));
        assert(delayL_.maxDelaySamples() >= pad_ && delayR_.maxDelaySamples() >= pad_);
    }

    /// Delays both channels in place by padSamples(); a no-op when it is 0. Real-time safe.
    void process(float* left, float* right, std::size_t n) noexcept
    {
        if (pad_ == 0)
            return;
        for (std::size_t i = 0; i < n; ++i) {
            delayL_.write(left[i]);
            left[i] = delayL_.read(pad_);
            delayR_.write(right[i]);
            right[i] = delayR_.read(pad_);
        }
    }

    /// Delays one channel in place by padSamples() (the left delay line); a no-op when it is 0. Real-time safe.
    /// For a mono stage: use either process() or processMono() on one instance, never both.
    void processMono(float* samples, std::size_t n) noexcept
    {
        if (pad_ == 0)
            return;
        for (std::size_t i = 0; i < n; ++i) {
            delayL_.write(samples[i]);
            samples[i] = delayL_.read(pad_);
        }
    }

    [[nodiscard]] std::size_t padSamples() const noexcept { return pad_; }

    /// stageLatencySamples + padSamples().
    [[nodiscard]] std::size_t totalLatencySamples() const noexcept { return stageLatency_ + pad_; }

    /// Zero the delay, no reallocation.
    void reset() noexcept
    {
        delayL_.reset();
        delayR_.reset();
    }

private:
    DelayLine delayL_;
    DelayLine delayR_;
    std::size_t stageLatency_ = 0;
    std::size_t pad_ = 0;
};

} // namespace Krate::DSP
