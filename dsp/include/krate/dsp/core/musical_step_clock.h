// ==============================================================================
// Layer 0: Core Utility - Musical Step Clock
// ==============================================================================
// Step edges from host musical time at the same absolute sample however the host
// cuts its blocks (block-rate audit bar B1, specs/block-rate-audit/shared-design.md
// section 2.11). Position and step length are doubles; an edge is std::llround of
// its exact position, never truncated and never rounded from a difference of
// accumulated values (tools/lint-musical-time-truncation.js). A sync from the host
// moves the clock only on a jump, a drift above 2 samples or a tempo change, so a
// sync at every block start of a locked clock changes nothing, and the clock never
// snaps a consumer's smoother: it reports edges, the consumer decides.
//
// Edges from a host sync are those of samplesToNextBoundary (transport_sync.h):
// boundary k at llround(k x quartersPerStep x 60 / tempo x fs) from ppq 0.
//
// Future adopters (each in its own task, none in this one): ArpeggiatorCore
// (BR-038, BR-075, BR-140, BR-172), TranceGate (BR-173), PatternFreezeMode (BR-158).
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocation)
// - Principle III: Modern C++ (header-only, [[nodiscard]], C++20)
// - Principle IX: Layer 0 (stdlib, core/db_utils.h, core/transport_sync.h)
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/transport_sync.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace Krate::DSP {

class MusicalStepClock {
public:
    /// @brief A host position within this many samples of the clock's is the same position (no re-anchor).
    static constexpr double kMaxDriftSamples = 2.0;

    /// @brief Store the sample rate and reset. The step length is cleared: no edges until one is set.
    void prepare(double fs) noexcept {
        fs_ = fs;
        stepSamples_ = 0.0;
        reset();
    }

    /// @brief Elapsed 0, step index 0, anchor (step 0 at sample 0), not synced. The step length is kept, so a
    /// clock with a length has edge 0 at elapsed 0.
    void reset() noexcept {
        elapsed_ = 0;
        index_ = 0;
        anchorStep_ = 0;
        anchorBase_ = 0;
        anchorOffset_ = 0.0;
        synced_ = false;
        locate();
    }

    /// @brief Set the exact (fractional) step length in samples, floored at 1. A value equal to the current one
    /// (within 1e-12 relative) changes nothing. Otherwise the anchor moves to the current step's exact start and
    /// later edges are spaced by the new length, so a call at the same absolute sample in every partition (at a
    /// step edge: swing) gives the same edges in every partition. Not finite or <= 0: ignored.
    void setStepSamples(double exactSamples) noexcept {
        if (!detail::isFinite(exactSamples) || exactSamples <= 0.0) return;
        const double length = std::max(exactSamples, 1.0);
        if (sameLength(length)) return;
        anchorOffset_ += static_cast<double>(index_ - anchorStep_) * stepSamples_;
        anchorStep_ = index_;
        stepSamples_ = length;
        locate();
    }

    /// @brief Follow the host at a block start: step position ppq / quartersPerStep, step length
    /// quartersPerStep x 60 / tempo x fs. Re-anchors when the clock is not synced yet, the step length differs (a
    /// tempo or rate change, which the host cuts at), or the clock's exact position differs from the host's by
    /// more than kMaxDriftSamples (a jump or a loop). A re-anchor puts edge k at llround(k x length) from the
    /// host's ppq 0, as samplesToNextBoundary does. Otherwise nothing changes. Invalid input is ignored.
    void syncToPpq(double ppq, double quartersPerStep, double tempoBpm) noexcept {
        if (!detail::isFinite(ppq) || !detail::isFinite(quartersPerStep) || !detail::isFinite(tempoBpm) ||
            !detail::isFinite(fs_) || quartersPerStep <= 0.0 || tempoBpm <= 0.0 || fs_ <= 0.0) {
            return;
        }
        const double length = std::max(quartersPerStep * (60.0 / tempoBpm) * fs_, 1.0);
        const double hostStep = ppq / quartersPerStep;
        if (synced_ && sameLength(length)) {
            // Clock and host position, both in samples from the clock's anchor step.
            const double clockSamples = static_cast<double>(elapsed_ - anchorBase_) - anchorOffset_;
            const double hostSamples = (hostStep - static_cast<double>(anchorStep_)) * stepSamples_;
            if (std::abs(clockSamples - hostSamples) <= kMaxDriftSamples + kDriftSlackSamples) return;
        }
        // Anchor step 0 at the host's ppq 0: the block start is sample ppqToSamples(ppq) of the host's timeline.
        anchorBase_ = elapsed_ - ppqToSamples(ppq, tempoBpm, fs_);
        anchorOffset_ = 0.0;
        anchorStep_ = 0;
        stepSamples_ = length;
        index_ = static_cast<std::int64_t>(std::floor(hostStep));  // a step INDEX estimate; locate() settles it
        synced_ = true;
        locate();
    }

    /// @brief 0 when elapsed is exactly an edge, else the distance to the next edge. No step length yet: the
    /// largest size_t (no edge ahead).
    [[nodiscard]] std::size_t samplesToNextStep() const noexcept {
        if (nextEdge_ == kNoEdge) return std::numeric_limits<std::size_t>::max();
        return elapsed_ == edge_ ? std::size_t{0} : static_cast<std::size_t>(nextEdge_ - elapsed_);
    }

    /// @brief elapsed += n, crossing every edge it passes (one compare when none). Any n, 0 included.
    void advance(std::size_t n) noexcept {
        elapsed_ += static_cast<std::int64_t>(n);
        while (elapsed_ >= nextEdge_) {
            ++index_;
            edge_ = nextEdge_;
            nextEdge_ = edgeAt(index_ + 1);
        }
    }

    /// @brief The index of the latest edge at or before elapsed (host step index after a sync; 0 in pre-roll).
    [[nodiscard]] std::uint64_t stepIndex() const noexcept {
        return index_ < 0 ? std::uint64_t{0} : static_cast<std::uint64_t>(index_);
    }

    /// @brief edge(index + 1) - edge(index): the integer length of the step that contains elapsed, for a consumer
    /// standing on an edge (where samplesToNextStep() is 0). 0 with no step length.
    [[nodiscard]] std::size_t currentStepSamples() const noexcept {
        return nextEdge_ == kNoEdge ? std::size_t{0} : static_cast<std::size_t>(nextEdge_ - edge_);
    }

    /// @brief The exact position of the latest edge minus its sample, in [-0.5, 0.5]: what llround took from it. For a
    /// consumer standing on an edge that times something from the edge's exact position.
    [[nodiscard]] double edgeRest() const noexcept {
        return anchorOffset_ + static_cast<double>(index_ - anchorStep_) * stepSamples_ -
               static_cast<double>(edge_ - anchorBase_);
    }

private:
    static constexpr std::int64_t kNoEdge = std::numeric_limits<std::int64_t>::max();
    /// Room for the double arithmetic of the drift compare: a host exactly 2 samples off is still locked.
    static constexpr double kDriftSlackSamples = 1e-6;

    [[nodiscard]] bool sameLength(double length) const noexcept {
        return stepSamples_ > 0.0 && std::abs(length - stepSamples_) <= 1e-12 * stepSamples_;
    }

    /// Edge k: llround of its exact position from the anchor.
    [[nodiscard]] std::int64_t edgeAt(std::int64_t k) const noexcept {
        return anchorBase_ + static_cast<std::int64_t>(std::llround(
                                 anchorOffset_ + static_cast<double>(k - anchorStep_) * stepSamples_));
    }

    /// Put index_ on the latest edge at or before elapsed_, starting from its current value.
    void locate() noexcept {
        if (stepSamples_ <= 0.0) {
            edge_ = 0;
            nextEdge_ = kNoEdge;
            return;
        }
        edge_ = edgeAt(index_);
        while (edge_ > elapsed_) {
            --index_;
            edge_ = edgeAt(index_);
        }
        nextEdge_ = edgeAt(index_ + 1);
        while (nextEdge_ <= elapsed_) {
            ++index_;
            edge_ = nextEdge_;
            nextEdge_ = edgeAt(index_ + 1);
        }
    }

    double fs_ = 0.0;
    double stepSamples_ = 0.0;       ///< exact step length L; 0 = none yet
    std::int64_t anchorStep_ = 0;    ///< a: the step whose exact start is the anchor
    std::int64_t anchorBase_ = 0;    ///< integer part of the anchor's sample position (elapsed timeline)
    double anchorOffset_ = 0.0;      ///< the rest of it, so edge k = base + llround(offset + (k - a) x L)
    std::int64_t elapsed_ = 0;       ///< samples advanced since reset()
    std::int64_t index_ = 0;         ///< latest edge at or before elapsed_
    std::int64_t edge_ = 0;          ///< edge(index_)
    std::int64_t nextEdge_ = kNoEdge;  ///< edge(index_ + 1); kNoEdge with no step length
    bool synced_ = false;
};

} // namespace Krate::DSP
