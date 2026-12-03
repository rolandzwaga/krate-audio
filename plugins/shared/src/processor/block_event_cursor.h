#pragma once

// ==============================================================================
// Krate::Plugins::BlockEventCursor - the host block's event list as a cursor
// (block-rate design 2.2, specs/block-rate-audit/shared-design.md)
// ==============================================================================
// Profundum's clampOffset, buildEventOrder and pending / overflow reader
// (plugins/profundum/src/processor/processor.cpp), moved unchanged, plus one bit
// per event: does the event cut the render.
//
// begin(): offsets are clamped into [0, total - 1] (negative -> 0, past the end
// -> the last sample; total == 0 -> 0). The first min(count, kMaxSorted)
// readable events are placed by a STABLE insertion sort on the clamped offset
// (strict `>` shift: equal offsets keep list order, so a same-offset note-off ->
// note-on pair keeps its meaning; O(n) for a VST3-conformant list).
//
// Overflow: events past kMaxSorted are NOT stored. Once the sorted queue is
// exhausted they are read straight from the list in list order, each at
// max(clamped offset, previous effective offset) seeded with the last sorted
// offset: non-decreasing, never rewinding, nothing dropped, nothing allocated.
// No event moves to the block start (BR-037: Ruinae's 1024-entry queue flushed
// everything queued so far at sample 0 when it filled).
//
// The cut bit: cutsOf(event) is asked once per sorted event in begin().
// Controller data must not cut the render (design section 1 point 6): Ruinae's
// R-006 rule keeps the engine call count following the notes and the block
// length, not the density of bend, expression and pressure data (500
// expression events, one engine call). nextCutOffset() walks a second index
// over the cutting entries, so a dense controller stream costs O(events) per
// call, never per slice. An overflow event always cuts. With the default
// cutsOf (always true) nextCutOffset() == nextOffset() whenever an event is
// pending: the cursor is Profundum's, bit for bit.
//
// Order of use per host block (the slice loop):
//   begin(list, numSamples[, cutsOf]);
//   while (pos < numSamples) {
//       popDue(pos, onEvent);                        // every event at offset <= pos
//       end = hasPending() ? nextCutOffset() : numSamples;   // or nextOffset()
//       render [pos, end); pos = end;
//   }
// A zero-length call: begin(list, 0) then applyAllNow(onEvent) (list order).
//
// Header-only, fixed std::array storage; no allocation, lock, throw or I/O.
// Memory: kMaxSorted x (offset, listIndex, cuts) plus the cut index, about
// 16 KiB at 1024.
// ==============================================================================

#include "pluginterfaces/vst/ivstevents.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace Krate::Plugins {

namespace detail {

/// The default cut rule: every event cuts the render.
struct BlockEventCursorAlwaysCuts {
    constexpr bool operator()(const Steinberg::Vst::Event& /*event*/) const noexcept { return true; }
};

}  // namespace detail

template <std::size_t kMaxSorted = 1024>
class BlockEventCursor {
    static_assert(kMaxSorted > 0 && kMaxSorted <= 0x7FFFFFFFu, "kMaxSorted must fit an int32 list index");

public:
    /// Reads the block's list. cutsOf: bool(const Event&), asked once per sorted event.
    template <class CutsOf = detail::BlockEventCursorAlwaysCuts>
    void begin(Steinberg::Vst::IEventList* events, std::size_t total, CutsOf&& cutsOf = CutsOf{}) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per event
        events_ = events;
        total_ = total;
        count_ = 0;
        numSorted_ = 0;
        next_ = 0;
        numCuts_ = 0;
        cutNext_ = 0;
        overflowNext_ = kMaxSorted;
        overflowEnd_ = kMaxSorted;
        overflowMax_ = 0;
        havePending_ = false;
        pendingIsOverflow_ = false;
        pendingOffset_ = 0;
        if (events == nullptr) {
            return;
        }
        const Steinberg::int32 count = events->getEventCount();
        if (count <= 0) {
            return;
        }
        count_ = count;
        const std::size_t n = std::min(static_cast<std::size_t>(count), kMaxSorted);
        for (std::size_t i = 0; i < n; ++i) {
            Steinberg::Vst::Event e{};
            if (events->getEvent(static_cast<Steinberg::int32>(i), e) != Steinberg::kResultOk) {
                continue;
            }
            const Entry entry{.offset = clampOffset(e.sampleOffset, total),
                              .listIndex = static_cast<std::int32_t>(i),
                              .cuts = static_cast<bool>(cutsOf(std::as_const(e)))};
            std::size_t j = numSorted_;
            while (j > 0 && order_[j - 1u].offset > entry.offset) {
                order_[j] = order_[j - 1u];
                --j;
            }
            order_[j] = entry;
            ++numSorted_;
        }
        overflowEnd_ = std::max(static_cast<std::size_t>(count), kMaxSorted);
        overflowMax_ = (numSorted_ > 0) ? order_[numSorted_ - 1u].offset : 0;
        for (std::size_t k = 0; k < numSorted_; ++k) {
            if (order_[k].cuts) {
                cutIndex_[numCuts_++] = static_cast<std::uint32_t>(k);
            }
        }
    }

    /// Loads the next pending event (sorted queue first, then the overflow queue) and reports whether one exists.
    [[nodiscard]] bool hasPending() noexcept {
        loadPending();
        return havePending_;
    }

    /// The effective offset of the next event of any kind; valid while hasPending().
    [[nodiscard]] std::size_t nextOffset() const noexcept { return static_cast<std::size_t>(pendingOffset_); }

    /// The offset of the next event that cuts the render, at or after the read position; total when none.
    /// Valid after hasPending() was called since the last popDue().
    [[nodiscard]] std::size_t nextCutOffset() const noexcept {
        if (cutNext_ < numCuts_) {
            return static_cast<std::size_t>(order_[cutIndex_[cutNext_]].offset);
        }
        if (havePending_ && pendingIsOverflow_) {
            return static_cast<std::size_t>(pendingOffset_);
        }
        // An overflow event not yet read always cuts: the first readable one, at its effective offset.
        if (events_ != nullptr) {
            for (std::size_t i = overflowNext_; i < overflowEnd_; ++i) {
                Steinberg::Vst::Event e{};
                if (events_->getEvent(static_cast<Steinberg::int32>(i), e) == Steinberg::kResultOk) {
                    return static_cast<std::size_t>(std::max(clampOffset(e.sampleOffset, total_), overflowMax_));
                }
            }
        }
        return total_;
    }

    /// onEvent(const Event&) for every pending event whose effective offset is <= cursor, in cursor order
    /// (equal offsets in list order); stops at the first later one.
    template <class F>
    void popDue(std::size_t cursor, F&& onEvent) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per due event
        loadPending();
        while (havePending_ && std::cmp_less_equal(pendingOffset_, cursor)) {
            onEvent(std::as_const(pending_));
            havePending_ = false;
            loadPending();
        }
    }

    /// A zero-length call: onEvent(const Event&) for every readable event in LIST order (sorted and overflow
    /// alike, no render), then the cursor is empty. Call it instead of popDue(), after begin().
    template <class F>
    void applyAllNow(F&& onEvent) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per event
        if (events_ != nullptr) {
            for (Steinberg::int32 i = 0; i < count_; ++i) {
                Steinberg::Vst::Event e{};
                if (events_->getEvent(i, e) == Steinberg::kResultOk) {
                    onEvent(std::as_const(e));
                }
            }
        }
        havePending_ = false;
        next_ = numSorted_;
        overflowNext_ = overflowEnd_;
        cutNext_ = numCuts_;
    }

private:
    struct Entry {
        std::int32_t offset;     // clamped to [0, total - 1]
        std::int32_t listIndex;  // index into the event list
        bool cuts;               // cutsOf(event)
    };

    /// Profundum's clampOffset; total == 0 clamps every offset to 0.
    [[nodiscard]] static std::int32_t clampOffset(Steinberg::int32 o, std::size_t total) noexcept {
        if (o < 0 || total == 0) {
            return 0;
        }
        const auto last = static_cast<std::int32_t>(total - 1u);
        return (o > last) ? last : static_cast<std::int32_t>(o);
    }

    /// Profundum's loadPending: sorted queue first, then the overflow queue; then the cut index skips every
    /// cutting entry before the first unconsumed sorted entry.
    void loadPending() noexcept {
        while (!havePending_) {
            if (next_ < numSorted_) {
                if (events_->getEvent(order_[next_].listIndex, pending_) == Steinberg::kResultOk) {
                    pendingOffset_ = order_[next_].offset;
                    havePending_ = true;
                    pendingIsOverflow_ = false;
                }
                ++next_;
            } else if (overflowNext_ < overflowEnd_) {
                if (events_->getEvent(static_cast<Steinberg::int32>(overflowNext_), pending_) ==
                    Steinberg::kResultOk) {
                    overflowMax_ = std::max(clampOffset(pending_.sampleOffset, total_), overflowMax_);
                    pendingOffset_ = overflowMax_;
                    havePending_ = true;
                    pendingIsOverflow_ = true;
                }
                ++overflowNext_;
            } else {
                break;
            }
        }
        const std::size_t firstUnconsumed = (havePending_ && !pendingIsOverflow_) ? next_ - 1u : next_;
        while (cutNext_ < numCuts_ && cutIndex_[cutNext_] < firstUnconsumed) {
            ++cutNext_;
        }
    }

    std::array<Entry, kMaxSorted> order_{};
    std::array<std::uint32_t, kMaxSorted> cutIndex_{};  // positions in order_ whose cuts bit is set
    Steinberg::Vst::IEventList* events_ = nullptr;
    Steinberg::Vst::Event pending_{};
    std::size_t total_ = 0;
    Steinberg::int32 count_ = 0;
    std::size_t numSorted_ = 0;
    std::size_t next_ = 0;  // sorted-queue read index
    std::size_t numCuts_ = 0;
    std::size_t cutNext_ = 0;                // cut-index read position
    std::size_t overflowNext_ = kMaxSorted;  // overflow-queue list index
    std::size_t overflowEnd_ = kMaxSorted;
    std::int32_t overflowMax_ = 0;  // the previous effective offset, seeded with the last sorted one
    std::int32_t pendingOffset_ = 0;
    bool havePending_ = false;
    bool pendingIsOverflow_ = false;
};

}  // namespace Krate::Plugins
