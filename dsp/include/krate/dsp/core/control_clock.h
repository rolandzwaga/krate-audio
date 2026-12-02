// ==============================================================================
// Layer 0: Core Utility - Control Clock
// ==============================================================================
// An absolute control grid: a phase counter carried across host blocks, with
// control-rate work at phase 0. The ticks fall at the same absolute sample
// positions whatever lengths the samples arrive in (block-rate audit bar B1,
// specs/block-rate-audit/shared-design.md section 2.8).
//
// Rate policy (ruling R2): engine grids stay fixed in samples
// (ControlClock::fixedSamples); clocks that processors and effects own are
// defined in time (ControlClock::referenceTime). Per-tick increments are derived
// from secondsPerTick(), never fixed per tick.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations)
// - Principle III: Modern C++ (constexpr, [[nodiscard]], C++20)
// - Principle IX: Layer 0 (stdlib and core/rate_reference.h)
// ==============================================================================

#pragma once

#include <krate/dsp/core/rate_reference.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Krate::DSP {

class ControlClock {
public:
    /// @brief The fixed policy: an interval of n samples at every rate (0 -> 1).
    [[nodiscard]] static constexpr std::size_t fixedSamples(std::size_t n) noexcept {
        return n > 0 ? n : std::size_t{1};
    }

    /// @brief The time policy: an interval of samplesAtRef samples at refFs,
    /// in samples at fs: llround(n x fs / refFs). Exactly n at fs == refFs (a
    /// branch), never 0. fs and refFs are floored at 1 Hz.
    [[nodiscard]] static std::size_t referenceTime(std::size_t samplesAtRef, double fs,
                                                   double refFs = kVoicingReferenceRateHz) noexcept {
        fs = detail::flooredRateHz(fs);
        refFs = detail::flooredRateHz(refFs);
        if (fs == refFs)
            return fixedSamples(samplesAtRef);
        const long long n =
            std::llround(static_cast<double>(samplesAtRef) * fs / refFs);
        return n > 0 ? static_cast<std::size_t>(n) : std::size_t{1};
    }

    /// @brief Set the interval (floored at 1) and rewind: phase 0, position 0.
    void prepare(std::size_t intervalSamples) noexcept {
        interval_ = fixedSamples(intervalSamples);
        reset();
    }

    /// @brief Rewind: phase 0, position 0.
    void reset() noexcept {
        phase_ = 0;
        position_ = 0;
    }

    [[nodiscard]] std::size_t interval() const noexcept { return interval_; }
    [[nodiscard]] std::size_t phase() const noexcept { return phase_; }
    [[nodiscard]] bool atTick() const noexcept { return phase_ == 0; }

    /// @brief 0 at a tick, else interval - phase.
    [[nodiscard]] std::size_t samplesToNextTick() const noexcept {
        return phase_ == 0 ? std::size_t{0} : interval_ - phase_;
    }

    /// @brief Samples advanced since prepare() / reset().
    [[nodiscard]] std::int64_t position() const noexcept { return position_; }

    /// @brief interval / fs, fs floored at 1 Hz.
    [[nodiscard]] double secondsPerTick(double fs) const noexcept {
        return static_cast<double>(interval_) / detail::flooredRateHz(fs);
    }

    /// @brief Advance by n samples: position += n, phase = (phase + n) % interval.
    void advance(std::size_t n) noexcept {
        position_ += static_cast<std::int64_t>(n);
        phase_ = (phase_ + n % interval_) % interval_;
    }

    /// @brief Cut n samples at every tick and advance through them.
    ///
    /// Calls f(offsetInCall, length, startsOnTick) for each piece, in order;
    /// a piece is min(n - done, interval - phase) long and startsOnTick is
    /// phase == 0 at its start. The clock advances by the piece after f returns.
    template <class F>
    void forEachPiece(std::size_t n, F&& f) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): f runs once per piece
        std::size_t done = 0;
        while (done < n) {
            const std::size_t len = std::min(n - done, interval_ - phase_);
            f(done, len, phase_ == 0);
            position_ += static_cast<std::int64_t>(len);
            phase_ += len;
            if (phase_ == interval_)
                phase_ = 0;
            done += len;
        }
    }

private:
    std::size_t interval_ = 1;
    std::size_t phase_ = 0;
    std::int64_t position_ = 0;
};

} // namespace Krate::DSP
