// ==============================================================================
// Layer 1: DSP Primitive - GridDeliveredValue
// ==============================================================================
// A one-pole read on an absolute grid (block-rate audit, design 2.12). The
// consumer calls onTick() at each tick of its control clock (one tick per cell
// of cellSamples samples, counted from an absolute origin) and reads at(phase)
// per sample. The values at cell ends are exactly a one-pole smoother sampled
// every cellSamples samples, so the value seen in cell k depends only on k and
// the targets set before it, never on how the host cut the samples into calls.
//
// The smoothing time means what it means for OnePoleSmoother: the time to 99 %
// of a step (tau = T / 5); the per-cell retention is that smoother's per-sample
// coefficient raised to cellSamples, computed in double and re-derived by every
// configure() (a sample-rate change keeps the time constant in ms).
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations)
// - Principle IX: Layer 1 (depends only on Layer 0 and smoother.h's constants)
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/primitives/smoother.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace Krate::DSP {

class GridDeliveredValue {
public:
    /// @brief Set the smoothing time (ms to 99 %, clamped like OnePoleSmoother's),
    /// the sample rate and the cell length in samples (at least 1).
    void configure(float smoothTimeMs, float sampleRate, std::size_t cellSamples) noexcept {
        cellSamples_ = std::max<std::size_t>(cellSamples, 1);
        const double timeMs = std::clamp(static_cast<double>(smoothTimeMs), static_cast<double>(kMinSmoothingTimeMs),
                                         static_cast<double>(kMaxSmoothingTimeMs));
        const double fs = static_cast<double>(sampleRate);
        retention_ = fs > 0.0 ? std::exp(-5000.0 * static_cast<double>(cellSamples_) / (timeMs * fs)) : 0.0;
        // A retention of 1 (or more) never progresses: the no-progress rule in onTick() lands it.
        ulpScale_ = retention_ < 1.0 ? 1.0 / (1.0 - retention_) : 0.0;
    }

    /// @brief Set the value to approach; it takes effect at the next onTick().
    /// A non-finite target is ignored.
    void setTarget(float target) noexcept {
        if (detail::isFinite(target)) {
            target_ = target;
        }
    }

    /// @brief Advance one whole cell: the previous cell end becomes the cell start.
    /// The cell end lands exactly on the target (by assignment) once the one-pole step is within
    /// max(kCompletionThreshold, ulp(target) / (1 - retention)) of it, or makes no progress in float;
    /// without that it would stall a few ulps short of a non-zero target for good.
    void onTick() noexcept {
        cellStart_ = cellEnd_;
        const double next = static_cast<double>(target_) + retention_ * (end_ - static_cast<double>(target_));
        const float candidate = detail::flushDenormal(static_cast<float>(next));
        const float away = target_ < 0.0f ? std::numeric_limits<float>::lowest() : std::numeric_limits<float>::max();
        const double ulp = std::abs(static_cast<double>(std::nextafter(target_, away)) - static_cast<double>(target_));
        const double landing = std::max(static_cast<double>(kCompletionThreshold), ulp * ulpScale_);
        if (candidate == cellStart_ || std::abs(static_cast<double>(target_) - next) <= landing) {
            cellEnd_ = target_;
            end_ = static_cast<double>(target_);
        } else {
            cellEnd_ = candidate;
            end_ = next;
        }
    }

    [[nodiscard]] float cellStart() const noexcept { return cellStart_; }
    [[nodiscard]] float cellEnd() const noexcept { return cellEnd_; }

    /// @brief The value onTick() approaches.
    [[nodiscard]] float target() const noexcept { return target_; }

    /// @brief True once the whole current cell sits on the target (start and end both landed).
    [[nodiscard]] bool isSettled() const noexcept { return cellStart_ == target_ && cellEnd_ == target_; }

    /// @brief The value at a phase inside the current cell, linear from the cell
    /// start (exactly, at phase 0) to the cell end (at phase cellSamples and beyond).
    [[nodiscard]] float at(std::size_t phaseInCell) const noexcept {
        if (phaseInCell == 0) {
            return cellStart_;
        }
        if (phaseInCell >= cellSamples_) {
            return cellEnd_;
        }
        const float t = static_cast<float>(phaseInCell) / static_cast<float>(cellSamples_);
        return cellStart_ + (cellEnd_ - cellStart_) * t;
    }

    /// @brief Start, end and target all become value. A non-finite value is ignored.
    void snapTo(float value) noexcept {
        if (detail::isFinite(value)) {
            cellStart_ = value;
            cellEnd_ = value;
            end_ = static_cast<double>(value);
            target_ = value;
        }
    }

private:
    double retention_ = 0.0;       ///< Per-cell retention (0 until configured: no smoothing)
    double ulpScale_ = 1.0;        ///< 1 / (1 - retention): how far a float step can stall from the target
    double end_ = 0.0;             ///< The one-pole state in double: cellEnd_ is it rounded once, never re-rounded per tick
    std::size_t cellSamples_ = 1;  ///< Cell length in samples
    float cellStart_ = 0.0f;       ///< Value at the start of the current cell
    float cellEnd_ = 0.0f;         ///< Value at the end of the current cell
    float target_ = 0.0f;          ///< Target the next onTick() approaches
};

}  // namespace Krate::DSP
