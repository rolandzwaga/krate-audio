#pragma once

// ==============================================================================
// CouplingEnergyLimiter -- caps Membrum's cross-pad coupling return at -20 dBFS
// (FR-014, SC-007). Fix plan T7.2 (MB-138, MB-150): the one limiter the
// Processor runs and the tests measure, so no test keeps a copy that can drift.
// ==============================================================================
// An envelope-follower gain with a peak-hold attack (T2.26, MB-015: the
// envelope never sits below |x|, so the cap holds from the first sample at any
// rate) and a release of kReleaseSec. The coupling return is stereo (T4.1: each
// receiving pad at its own pan); one envelope follows the larger channel and
// the same gain caps both, so the image is kept. Below the threshold the
// limiter is transparent. Real-time safe: no allocation, no locks.
// ==============================================================================

#include <algorithm>
#include <cmath>

namespace Membrum {

class CouplingEnergyLimiter
{
public:
    /// The cap: -20 dBFS.
    static constexpr float kThreshold = 0.1f;
    /// Release time constant. T2.26 (MB-015): a time in seconds, so it is the
    /// same at every host rate; 0.2267 s is the former fixed 10,000-sample
    /// constant at 44.1 kHz.
    static constexpr float kReleaseSec = 0.2267f;

    /// Sets the release coefficient for `sampleRate` and clears the envelope.
    void prepare(double sampleRate) noexcept
    {
        releaseCoeff_ = std::exp(-1.0f / (kReleaseSec * static_cast<float>(sampleRate)));
        reset();
    }

    void reset() noexcept { envelope_ = 0.0f; }

    /// Limits one stereo sample pair in place.
    void processStereo(float& l, float& r) noexcept
    {
        const float absVal = std::max(std::abs(l), std::abs(r));
        if (absVal > envelope_)
            envelope_ = absVal;
        else
            envelope_ += (1.0f - releaseCoeff_) * (absVal - envelope_);
        if (envelope_ > kThreshold)
        {
            // The clamp removes the one-ulp overshoot of the gain's rounding,
            // so the cap is exact.
            const float g = kThreshold / envelope_;
            l = std::clamp(l * g, -kThreshold, kThreshold);
            r = std::clamp(r * g, -kThreshold, kThreshold);
        }
    }

    /// Limits one mono sample.
    [[nodiscard]] float process(float sample) noexcept
    {
        float r = 0.0f;
        processStereo(sample, r);
        return sample;
    }

    [[nodiscard]] float envelope() const noexcept { return envelope_; }

private:
    float envelope_ = 0.0f;
    /// Per-sample release coefficient at the prepared rate.
    float releaseCoeff_ = 0.9999f;
};

} // namespace Membrum
