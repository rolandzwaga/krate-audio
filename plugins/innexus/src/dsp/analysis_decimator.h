// ==============================================================================
// AnalysisDecimator - host rate to the analysis rate (block-rate audit T5.33, BR-063)
// ==============================================================================
// Plugin-local DSP (Innexus). The analysis windows, hops and F0 floors are sized in
// samples at 44.1 / 48 kHz; above that the input is decimated by D = 2 (88.2 / 96 kHz)
// or D = 4 (176.4 / 192 kHz) through the shared polyphase IIR halfband pair, so the
// analysis runs at 44.1 or 48 kHz at every host rate. D = 1 copies through.
//
// Cut-invariant: a partial group of fewer than D input samples is held to the next
// call, so any cut of the input gives the same output samples. Heap-free after
// construction; precondition FTZ / DAZ on (PolyphaseHalfbandOversampler).
// ==============================================================================

#pragma once

#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/polyphase_halfband_oversampler.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>

namespace Innexus {

class AnalysisDecimator {
public:
    static constexpr std::size_t kMaxFactor = Krate::DSP::PolyphaseHalfbandOversampler::kMaxFactor;

    /// D = min(rateScaledPow2(1, hostRate), 4); resets.
    void prepare(double hostRate) noexcept
    {
        hostRate_ = hostRate;
        factor_ = std::min(Krate::DSP::rateScaledPow2(1, hostRate), kMaxFactor);
        if (factor_ > 1)
            halfband_.setFactor(factor_);
        reset();
    }

    /// Filter state and the partial D-sample group.
    void reset() noexcept
    {
        halfband_.reset();
        held_ = 0;
    }

    [[nodiscard]] std::size_t factor() const noexcept { return factor_; }

    [[nodiscard]] double analysisRate() const noexcept { return hostRate_ / static_cast<double>(factor_); }

    /// Host samples held in the partial group (0 .. D - 1).
    [[nodiscard]] std::size_t heldSamples() const noexcept { return held_; }

    /// Consumes n host samples and appends floor((held + n) / D) analysis samples to out (at most outCap); returns
    /// how many it wrote. The caller sizes the input so the output fits (n <= outCap x D - held).
    std::size_t process(const float* in, std::size_t n, float* out, std::size_t outCap) noexcept
    {
        if (factor_ == 1)
        {
            const std::size_t m = std::min(n, outCap);
            std::memcpy(out, in, m * sizeof(float));
            return m;
        }
        std::size_t written = 0;
        for (std::size_t i = 0; i < n && written < outCap; ++i)
        {
            group_[held_++] = in[i];
            if (held_ == factor_)
            {
                out[written++] = halfband_.downsample(group_.data());
                held_ = 0;
            }
        }
        return written;
    }

private:
    Krate::DSP::PolyphaseHalfbandOversampler halfband_;
    std::array<float, kMaxFactor> group_{};
    std::size_t held_ = 0;
    std::size_t factor_ = 1;
    double hostRate_ = 44100.0;
};

} // namespace Innexus
