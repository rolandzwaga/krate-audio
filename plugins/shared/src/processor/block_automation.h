#pragma once

// ==============================================================================
// Krate::Plugins::BlockAutomation - the host block's parameter queues, read per
// point (block-rate design 2.3, specs/block-rate-audit/shared-design.md)
// ==============================================================================
// Replaces the nine private last-point readers, each of which reads
// getPoint(numPoints - 1, ...) and drops sampleOffset (BR-125, BR-144):
//   iterum    processor.cpp:436-447          disrumpo processor_params.cpp:55-90
//   ruinae    processor_params.cpp:135-166, 250-267
//   innexus   processor_params.cpp:20-59     gradus   processor.cpp:622-640
//   membrum   processor.cpp:206-214          seraphis processor.cpp:1883-1941
//   vorago    processor.cpp:668-702          profundum processor.cpp:92-110, 771-807
// and the two sustain-pedal collectors (vorago processor.cpp:710-735,
// profundum processor.cpp:987-1014), whose 128-slot overwrite lost pedal
// transitions in large blocks (BR-111). Each plugin's adoption task deletes its
// copy. The per-ID routing (handleParamChange, the pack dispatch,
// routeParamChange) stays in each plugin and is called per delivered value.
//
// Policies (policyOf(id), asked once per queue per call):
//   Continuous  the host's automation curve, delivered at reference-cell ticks
//   Controller  every point a step, delivered at the fine control tick
//   ContinuousFine  the Continuous curve (rules 2 and 3), delivered at the fine
//               control tick (ruling "T3.20 (3)", 2026-12-05)
//   Discrete    every point a step at its sample offset
//   Trigger     every point visited in order at its offset
//   Pedal       transitions only (down = value >= 0.5), at their offsets
//   BlockStart  migration only: the last point, delivered by deliverAllNow()
//
// The contract (positions are ABSOLUTE: begin(..., total) then end() advances
// the position by total; reset() rewinds it to 0):
//   1. Reading: every point of every queue; a failed getPoint or a non-finite
//      value is skipped (detail::isFinite, never std::isnan), the rest clamped
//      to [0, 1]; offsets clamped into [0, total - 1] (total == 0: 0) and,
//      inside one queue, made non-decreasing.
//   2. The Continuous curve of one ID is the polyline through its points in
//      absolute time: linear between the points of a call, held after the last.
//      Before a call's first point (kConvention):
//        LinearFromPreviousCall (ruling R21, the reading of the SDK helper
//          sampleaccurate.h:262-279): linear from the curve's value at the
//          previous call's last sample S - 1 to the first point; a point at
//          offset 0 is a jump.
//        HoldUntilFirstPoint: the previous value holds until the first point.
//      A value exactly at a point's position is that point's value, by a branch
//      (equal positions: the later point wins). Interpolation in double.
//   3. Episodes: an ID becomes pending when a call carries points for it. Its
//      episode starts at the anchor S - 1 when the ID had one before (a
//      Continuous ID whose last value is known), else at its first point.
//      deliverCurves() evaluates every pending ID of its class whose episode
//      started at or before the tick, delivers ONLY a changed value, and ends
//      the episode once a tick at or after the ID's last point evaluated it.
//      Change-only is per ID between steps, and only for the IDs a step
//      re-targets (the adopter's declaration, retargets(stepId, id); default
//      none, as the VST3 SDK's sampleaccurate.h and JUCE): after a Discrete or
//      Trigger step, such an ID's value at the first evaluation at or after its
//      first point after the step is delivered even when equal (rulings T3.42,
//      T3.43). Every other ID stays change-only across the step.
//   4. Controller: the value at a tick is the last point at or before it.
//   5. Steps: Discrete / Trigger points by popDueSteps(cursor, false,
//      onValue, retargets), Pedal transitions by popDueSteps(cursor, true),
//      every point with offset <= cursor in offset order (equal offsets: queue
//      order, then point order). Only the IDs retargets(stepId, id) names are
//      delivered again when equal after the step (rule 3).
//   6. A zero-length call: the caller pops the steps at once; its curve points
//      stay pending at the next call's start S, exactly as if they arrived at
//      offset 0 of the next call.
//   7. deliverPendingBefore(offset): every pending curve or Controller value
//      as it stood at S + offset - 1 (the slicer calls it before a Discrete or
//      Trigger point is delivered at offset; stepDue() tells it one is). Call
//      order beats sample position (ruling T3.3 (a)): before a step at offset
//      0, a value carried from a zero-length call (rule 6) is delivered as
//      itself, and the later call's own point of that ID at offset 0 follows
//      the step, delivered even when equal (never merged across the step). An
//      episode whose final value is delivered here ends here (ruling T3.42).
//   8. dropPending() (audio thread, a state was loaded after these points):
//      forgets every pending value, anchor and last delivered value; the next
//      point of an ID starts a fresh episode. setState never calls this object.
//   9. readPending (any thread): each pending ID's latest point value is
//      mirrored in one std::atomic<std::uint64_t> (ParamID high, float bits
//      low; kNoParamId = empty), release / acquire, so a reader never sees a
//      torn pair. getState lays the pairs over its own image; it never calls a
//      parameter handler.
//  10. deliverAllNow(): the last point of every BlockStart queue of this call,
//      then the held value of every pending curve ID; nothing is pending after.
//  11. Capacity: IDs persist in a fixed open-addressed table of kMaxQueues
//      entries (at least the plugin's parameter count). An ID that finds the
//      table full has its points delivered as Discrete steps. The point pool
//      guarantees every queue of a call one slot (kMaxPoints >= kMaxQueues); a
//      queue whose further points do not fit overwrites its own last slot, so
//      the last value of every queue survives.
//  12. Cost: O(points) per call; one multiply-add per moving ID per tick; one
//      getParameterCount() when nothing moves.
//
// Delivery order at one position: steps in offset / queue order; curve IDs in
// ascending ParamID order (a pure function of the points, whatever the cut).
// onValue(ParamID id, double normalized, AutomationPolicy policy);
// readPending's onValue(ParamID id, double normalized).
//
// Header-only, fixed std::array storage; no allocation, lock, throw or I/O on
// begin / nextStepOffset / stepDue / popDueSteps / curvePending / deliver* /
// end / reset / dropPending; readPending is wait-free. Memory: about
// kMaxPoints x 40 bytes plus kMaxQueues x 100 bytes (180 KiB at the defaults):
// a member of a heap-allocated Processor, never a stack local.
// ==============================================================================

#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <krate/dsp/core/db_utils.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace Krate::Plugins {

enum class AutomationPolicy : std::uint8_t {
    Continuous,  // the host's automation curve; delivered at reference-cell ticks
    Controller,  // every point a step, as its MIDI message was; delivered at the fine control tick
    ContinuousFine,  // the host's automation curve, as Continuous; delivered at the fine control tick (ruling T3.20 (3))
    Discrete,    // every point is a step at its sample offset (stepCount > 0)
    Trigger,     // every point visited in order at its offset; the plugin fires on value >= 0.5
    Pedal,       // transitions only, at their offsets, after the notes at the same offset
    BlockStart   // migration only: the last point, delivered before the first slice (today's behaviour)
};

/// The default re-target declaration of popDueSteps (ruling T3.43): a step re-targets no ID, so every ID keeps
/// change-only delivery across it (the VST3 SDK's sampleaccurate.h:236-260, JUCE).
struct RetargetsNothing {
    [[nodiscard]] constexpr bool operator()(Steinberg::Vst::ParamID /*stepId*/,
                                            Steinberg::Vst::ParamID /*id*/) const noexcept {
        return false;
    }
};

enum class CurveConvention : std::uint8_t { LinearFromPreviousCall, HoldUntilFirstPoint };
inline constexpr CurveConvention kCurveConvention = CurveConvention::LinearFromPreviousCall;  // ruling R21

/// Profundum's FR-010 reader (plugins/profundum/src/processor/processor.cpp), moved: the LAST point of a queue,
/// finite (bit-pattern test, fast-math immune) and clamped to [0, 1]. False (nothing to apply) for a null or empty
/// queue, a failed read or a non-finite value.
[[nodiscard]] inline bool lastPointOf(Steinberg::Vst::IParamValueQueue* queue,
                                      Steinberg::Vst::ParamValue& value) noexcept {
    if (queue == nullptr) {
        return false;
    }
    const Steinberg::int32 count = queue->getPointCount();
    if (count <= 0) {
        return false;
    }
    Steinberg::int32 offset = 0;
    Steinberg::Vst::ParamValue v = 0.0;
    if (queue->getPoint(count - 1, offset, v) != Steinberg::kResultTrue) {
        return false;
    }
    if (!Krate::DSP::detail::isFinite(v)) {  // db_utils.h (double)
        return false;
    }
    value = std::clamp(v, 0.0, 1.0);
    return true;
}

template <std::size_t kMaxQueues, std::size_t kMaxPoints = 4096, CurveConvention kConvention = kCurveConvention>
class BlockAutomation {
    static_assert(kMaxQueues > 0 && kMaxQueues <= 0xFFFFu, "kMaxQueues must fit the table index");
    static_assert(kMaxPoints >= kMaxQueues, "every queue of a call is guaranteed one slot of the point pool");
    static_assert(kMaxPoints <= 0x7FFFFFFFu, "kMaxPoints must fit an int32");
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "readPending must be wait-free");

    using ParamID = Steinberg::Vst::ParamID;

public:
    BlockAutomation() noexcept { reset(); }
    ~BlockAutomation() = default;
    BlockAutomation(const BlockAutomation&) = delete;
    BlockAutomation& operator=(const BlockAutomation&) = delete;
    BlockAutomation(BlockAutomation&&) = delete;
    BlockAutomation& operator=(BlockAutomation&&) = delete;

    /// Reads every point of every queue of one host call of `total` samples. policyOf: AutomationPolicy(ParamID).
    template <class PolicyOf>
    void begin(Steinberg::Vst::IParameterChanges* changes, std::size_t total, PolicyOf&& policyOf) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per queue
        total_ = total;
        numPool_ = 0;
        numSteps_ = 0;
        stepNext_ = 0;
        numPedal_ = 0;
        pedalNext_ = 0;
        numBlockStart_ = 0;
        numTouched_ = 0;
        // Points of a zero-length call become this call's first point, at its start S.
        for (std::size_t k = 0; k < numPending_; ++k) {
            Entry& e = entries_[pendingList_[k]];
            if (e.carried) {
                e.carried = false;
                e.callCarried = true;
                touch(pendingList_[k]);
            }
        }
        if (changes == nullptr) {
            return;
        }
        const Steinberg::int32 numQueues = changes->getParameterCount();
        for (Steinberg::int32 q = 0; q < numQueues; ++q) {
            Steinberg::Vst::IParamValueQueue* queue = changes->getParameterData(q);
            if (queue == nullptr || queue->getPointCount() <= 0) {
                continue;
            }
            const ParamID id = queue->getParameterId();
            AutomationPolicy policy = policyOf(id);
            if (policy == AutomationPolicy::BlockStart) {
                Steinberg::Vst::ParamValue v = 0.0;
                if (!lastPointOf(queue, v)) {
                    continue;
                }
                if (numBlockStart_ < kMaxQueues) {
                    blockStart_[numBlockStart_++] = {id, v};
                    continue;
                }
                // More queues than the table holds: the rest go out as steps (they keep every point).
                policy = AutomationPolicy::Discrete;
            }
            std::uint32_t entryIndex = kNoEntry;
            if (policy == AutomationPolicy::Continuous || policy == AutomationPolicy::Controller ||
                policy == AutomationPolicy::ContinuousFine || policy == AutomationPolicy::Pedal) {
                entryIndex = findOrInsert(id);
                if (entryIndex == kNoEntry) {
                    policy = AutomationPolicy::Discrete;  // the table is full (rule 11)
                }
            }
            const auto later = static_cast<std::size_t>(numQueues - q - 1);
            const std::size_t limit = later < kMaxPoints ? kMaxPoints - later : 0;
            const std::uint32_t first = numPool_;
            const std::uint32_t stored = readQueue(*queue, policy, entryIndex, limit);
            if (stored == 0) {
                continue;
            }
            if (policy == AutomationPolicy::Continuous || policy == AutomationPolicy::Controller ||
                policy == AutomationPolicy::ContinuousFine) {
                addCurvePoints(entryIndex, policy, first, stored);
            } else {
                addSteps(id, policy, first, stored);
            }
        }
    }

    /// The smallest undelivered Discrete / Trigger / Pedal offset >= from; total when none.
    [[nodiscard]] std::size_t nextStepOffset(std::size_t from) const noexcept {
        std::size_t best = total_;
        for (std::uint32_t k = stepNext_; k < numSteps_; ++k) {
            const auto off = static_cast<std::size_t>(pool_[steps_[k].point].offset);
            if (off >= from) {
                best = std::min(best, off);
                break;
            }
        }
        for (std::uint32_t k = pedalNext_; k < numPedal_; ++k) {
            const auto off = static_cast<std::size_t>(pool_[pedal_[k].point].offset);
            if (off >= from) {
                best = std::min(best, off);
                break;
            }
        }
        return best;
    }

    /// True when an undelivered Discrete or Trigger point has offset <= cursor: the slicer then calls
    /// deliverPendingBefore(cursor) before popDueSteps(cursor, false). Also answers for a zero-length call, where
    /// nextStepOffset() cannot tell offset 0 from "none".
    [[nodiscard]] bool stepDue(std::size_t cursor) const noexcept {
        return stepNext_ < numSteps_ && static_cast<std::size_t>(pool_[steps_[stepNext_].point].offset) <= cursor;
    }

    /// onValue(id, value, policy) for every undelivered step with offset <= cursor: Discrete and Trigger points
    /// (pedalPass false) or Pedal transitions (pedalPass true). A Discrete or Trigger step may change what a curve
    /// value means (the target it addresses: Profundum's Edit Target). The adopter declares which: for each entry ID
    /// with retargets(stepId, id) true, the ID's first value from a host point at or after the step is delivered even
    /// when it equals the last one (rulings T3.42, T3.43); every other ID stays change-only (default RetargetsNothing,
    /// as the VST3 SDK and JUCE). The force is anchored at that point's absolute position (forceFrom), never at the
    /// next evaluation: an evaluation between the step and the point exists only in some cuts of the host block, so
    /// forcing there would break the cut invariance (B1). retargets: bool(ParamID stepId, ParamID id), no allocation.
    template <class F, class Retargets = RetargetsNothing>
    void popDueSteps(std::size_t cursor, bool pedalPass,
                     F&& onValue,  // NOLINT(cppcoreguidelines-missing-std-forward): called once per due step
                     Retargets&& retargets = Retargets{}) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per step and entry
        const std::array<StepRef, kMaxPoints>& list = pedalPass ? pedal_ : steps_;
        const std::uint32_t count = pedalPass ? numPedal_ : numSteps_;
        std::uint32_t& next = pedalPass ? pedalNext_ : stepNext_;
        while (next < count && static_cast<std::size_t>(pool_[list[next].point].offset) <= cursor) {
            const StepRef& s = list[next];
            ++next;
            onValue(s.id, pool_[s.point].value, s.policy);
            if (pedalPass) {
                continue;
            }
            const std::int64_t stepPos = start_ + pool_[s.point].offset;
            for (std::size_t i = 0; i < numEntries_; ++i) {
                Entry& e = entries_[i];
                if (!static_cast<bool>(retargets(s.id, e.id))) {
                    continue;  // not re-targeted by this step: change-only memory kept (ruling T3.43)
                }
                e.stepSince = true;  // a later call's first own point sets forceFrom (addCurvePoints)
                e.forceFrom = firstOwnPointAtOrAfter(e, stepPos);
            }
        }
    }

    /// True while a curve value of this clock class has not reached its tick.
    [[nodiscard]] bool curvePending(AutomationPolicy clockClass) const noexcept {
        for (std::size_t k = 0; k < numPending_; ++k) {
            if (entries_[pendingList_[k]].policy == clockClass) {
                return true;
            }
        }
        return false;
    }

    /// A tick of `clockClass` (Continuous: the reference cell; Controller, ContinuousFine: the fine control tick) at
    /// tickOffset.
    template <class F>
    void deliverCurves(AutomationPolicy clockClass, std::size_t tickOffset, F&& onValue) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per curve value
        const std::int64_t x = start_ + static_cast<std::int64_t>(tickOffset);
        std::size_t k = 0;
        while (k < numPending_) {
            const std::uint32_t index = pendingList_[k];
            Entry& e = entries_[index];
            double v = 0.0;
            if (e.policy != clockClass || x < e.episodeStart || !valueAt(e, x, v)) {
                ++k;
                continue;
            }
            deliverAt(e, x, v, onValue);
            if (x >= lastPos(e)) {
                endPending(k);  // the episode is complete; the next entry moved into slot k
                continue;
            }
            ++k;
        }
    }

    /// Every pending Continuous and Controller value as it stood at S + offset - 1, change-only. Rule 7a (call order
    /// beats sample position, ruling T3.3 (a)): before a step at offset 0, a value a zero-length call carried to S is
    /// delivered as itself, though it sits at S; this call's own point at S then follows the step and is delivered
    /// even when equal (both are delivered, in call order: never merged across the step). An episode whose final value
    /// is delivered here (a carried value with no own point, or a position at or after its last point) ends here
    /// (ruling T3.42): it is neither pending for readPending nor delivered again after the step.
    template <class F>
    void deliverPendingBefore(std::size_t offset, F&& onValue) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per pending value
        const std::int64_t x = start_ + static_cast<std::int64_t>(offset) - 1;
        std::size_t k = 0;
        while (k < numPending_) {
            Entry& e = entries_[pendingList_[k]];
            if (e.callCarried && x < start_) {
                deliverAt(e, start_, e.carriedVal, onValue);  // the carried point's own position is S
                if (e.count == 0) {
                    endPending(k);  // delivered in full before the step; the next entry moved into slot k
                    continue;
                }
                if (pool_[e.first].offset == 0) {
                    e.delivered = false;  // the own point at S comes after the step
                }
                ++k;
                continue;
            }
            double v = 0.0;
            if (x < e.episodeStart || !valueAt(e, x, v)) {
                ++k;
                continue;
            }
            deliverAt(e, x, v, onValue);
            if (x >= lastPos(e)) {
                endPending(k);  // delivered in full before the step; the next entry moved into slot k
                continue;
            }
            ++k;
        }
    }

    /// The last point of every BlockStart queue of this call (queue order), then the held value of every pending
    /// Continuous and Controller ID (change-only); afterwards nothing is pending.
    template <class F>
    void deliverAllNow(F&& onValue) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per delivered value
        for (std::size_t k = 0; k < numBlockStart_; ++k) {
            onValue(blockStart_[k].id, blockStart_[k].value, AutomationPolicy::BlockStart);
        }
        numBlockStart_ = 0;
        while (numPending_ > 0) {
            Entry& e = entries_[pendingList_[0]];
            if (e.carried) {
                // A zero-length call's point, still waiting for the next call's start (rule 6): it is the value,
                // and the anchor of the next curve (it was never in the pool, so lastValue would read the stale
                // hold)
                e.carried = false;
                e.holdKnown = true;
                e.holdPos = start_ - 1;
                e.holdVal = e.carriedVal;
            }
            deliverAt(e, kNoForce, lastValue(e), onValue);  // now: after every point
            endPending(0);
        }
    }

    /// Migration only (block_slicer.h): the last point of every BlockStart queue of this call (queue order), and
    /// nothing else; pending curve values stay pending. Returns the number of values delivered.
    template <class F>
    std::size_t deliverBlockStart(F&& onValue) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per block-start value
        const std::size_t n = numBlockStart_;
        for (std::size_t k = 0; k < n; ++k) {
            onValue(blockStart_[k].id, blockStart_[k].value, AutomationPolicy::BlockStart);
        }
        numBlockStart_ = 0;
        return n;
    }

    /// Keeps undelivered curve values pending and advances the absolute position by this call's total.
    void end() noexcept {
        const auto s = static_cast<std::int64_t>(total_);
        for (std::size_t k = 0; k < numTouched_; ++k) {
            Entry& e = entries_[touched_[k]];
            if (total_ == 0 && !e.pending) {
                // Its episode ended before a step of this zero-length call (deliverPendingBefore): the value it was
                // delivered at is the anchor of the next curve, never a value carried to the next call
                e.holdKnown = true;
                e.holdPos = start_ - 1;
                e.holdVal = lastValue(e);
                e.carried = false;
            } else if (total_ == 0) {
                e.carried = true;  // still at the next call's start: rule 6
                e.carriedVal = lastValue(e);
            } else {
                e.holdKnown = true;
                e.holdPos = lastPos(e);
                e.holdVal = lastValue(e);
            }
            e.callCarried = false;
            e.touchedCall = false;
            e.count = 0;
            e.seg = 0;
        }
        numTouched_ = 0;
        start_ += s;
        total_ = 0;
    }

    /// Back to construction: no ID, nothing pending, position 0.
    void reset() noexcept {
        slots_.fill(0);
        for (auto& e : entries_) {
            e = Entry{};
        }
        numEntries_ = 0;
        numPending_ = 0;
        numTouched_ = 0;
        numPool_ = 0;
        numSteps_ = 0;
        stepNext_ = 0;
        numPedal_ = 0;
        pedalNext_ = 0;
        numBlockStart_ = 0;
        start_ = 0;
        total_ = 0;
        clearMirrors();
    }

    /// Audio thread, after a state load: forgets every pending value, anchor and last delivered value (the steps of
    /// the current call and the pedal's last state stay).
    void dropPending() noexcept {
        for (std::size_t i = 0; i < numEntries_; ++i) {
            Entry& e = entries_[i];
            e.pending = false;
            e.holdKnown = false;
            e.carried = false;
            e.callCarried = false;
            e.delivered = false;
            e.stepSince = false;
            e.forceFrom = kNoForce;
            e.touchedCall = false;
            e.count = 0;
            e.seg = 0;
        }
        numPending_ = 0;
        numTouched_ = 0;
        clearMirrors();
    }

    /// Any thread: onValue(id, normalized) for each pending curve value (its latest point).
    template <class F>
    void readPending(F&& onValue) const noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per touched value
        for (const auto& m : mirrors_) {
            const std::uint64_t bits = m.load(std::memory_order_acquire);
            const auto id = static_cast<ParamID>(bits >> 32u);
            if (id == Steinberg::Vst::kNoParamId) {
                continue;
            }
            onValue(id, static_cast<double>(std::bit_cast<float>(static_cast<std::uint32_t>(bits & 0xFFFFFFFFu))));
        }
    }

private:
    static constexpr std::uint32_t kNoEntry = 0xFFFFFFFFu;
    static constexpr std::size_t kHashSize = std::bit_ceil(kMaxQueues * 2u);
    static constexpr std::uint64_t kEmptyMirror = static_cast<std::uint64_t>(Steinberg::Vst::kNoParamId) << 32u;
    static constexpr std::int64_t kNoForce = std::numeric_limits<std::int64_t>::max();  // forceFrom: no point yet

    struct Point {
        std::int32_t offset = 0;  // inside the call, clamped
        double value = 0.0;
    };
    struct StepRef {
        std::uint32_t point = 0;  // pool index
        ParamID id = 0;
        AutomationPolicy policy = AutomationPolicy::Discrete;
    };
    struct BlockStartValue {
        ParamID id = 0;
        double value = 0.0;
    };
    struct Entry {
        ParamID id = Steinberg::Vst::kNoParamId;
        AutomationPolicy policy = AutomationPolicy::Continuous;
        bool pending = false;
        bool holdKnown = false;    // the last point before this call is known (holdPos, holdVal)
        bool carried = false;      // a zero-length call left a point at the next call's start
        bool callCarried = false;  // this call's first point is that carried point, at S
        bool delivered = false;
        bool stepSince = false;  // a Discrete / Trigger step came after the last forced value (ruling T3.42)
        bool touchedCall = false;  // listed in touched_ for this call
        bool pedalKnown = false;
        bool pedalDown = false;
        std::int64_t holdPos = 0;
        double holdVal = 0.0;
        double carriedVal = 0.0;
        double deliveredVal = 0.0;
        std::int64_t forceFrom = kNoForce;  // the first own point after that step: its value is delivered even if equal
        std::int64_t episodeStart = 0;
        std::uint32_t first = 0;  // this call's points in the pool
        std::uint32_t count = 0;
        std::uint32_t seg = 0;  // search hint: the last point found at or before an evaluated position
    };

    // ---- Reading ----

    /// Reads one queue into the pool (rule 1, the pool rule of 11, the pedal rule); returns the points stored.
    std::uint32_t readQueue(Steinberg::Vst::IParamValueQueue& queue, AutomationPolicy policy, std::uint32_t entryIndex,
                            std::size_t limit) noexcept {
        const Steinberg::int32 count = queue.getPointCount();
        std::int32_t prevOffset = 0;
        std::uint32_t stored = 0;
        const std::uint32_t first = numPool_;
        for (Steinberg::int32 k = 0; k < count; ++k) {
            Steinberg::int32 offset = 0;
            Steinberg::Vst::ParamValue value = 0.0;
            if (queue.getPoint(k, offset, value) != Steinberg::kResultTrue) {
                continue;
            }
            if (!Krate::DSP::detail::isFinite(value)) {  // db_utils.h (double)
                continue;
            }
            value = std::clamp(value, 0.0, 1.0);
            const std::int32_t off = std::max(clampOffset(offset), prevOffset);
            prevOffset = off;
            if (policy == AutomationPolicy::Pedal) {
                Entry& e = entries_[entryIndex];
                const bool down = value >= 0.5;
                if (e.pedalKnown && down == e.pedalDown) {
                    continue;  // not a transition (rule: Pedal keeps transitions only)
                }
                e.pedalKnown = true;
                e.pedalDown = down;
            }
            if (numPool_ < limit || (stored == 0 && numPool_ < kMaxPoints)) {
                pool_[numPool_++] = {off, value};
                ++stored;
            } else if (stored > 0) {
                pool_[first + stored - 1u] = {off, value};  // the pool is full: this queue's last slot
            }
        }
        return stored;
    }

    [[nodiscard]] std::int32_t clampOffset(Steinberg::int32 o) const noexcept {
        if (o < 0 || total_ == 0) {
            return 0;
        }
        const auto last = static_cast<std::int64_t>(total_) - 1;
        return static_cast<std::int32_t>(std::min<std::int64_t>(o, last));
    }

    void addCurvePoints(std::uint32_t index, AutomationPolicy policy, std::uint32_t first, std::uint32_t stored) noexcept {
        Entry& e = entries_[index];
        e.policy = policy;
        e.first = first;  // a second queue for one ID in one call replaces the first's points
        e.count = stored;
        e.seg = 0;
        touch(index);
        if (e.stepSince && e.forceFrom == kNoForce) {
            e.forceFrom = start_ + pool_[first].offset;  // the first own point after a step of an earlier call
        }
        if (!e.pending) {
            const bool curve = policy == AutomationPolicy::Continuous || policy == AutomationPolicy::ContinuousFine;
            e.episodeStart = (curve && e.holdKnown) ? start_ - 1 : pointPos(e, 0);
            addPending(index);
        }
        mirrors_[index].store((static_cast<std::uint64_t>(e.id) << 32u) |
                                  std::bit_cast<std::uint32_t>(static_cast<float>(lastValue(e))),
                              std::memory_order_release);
    }

    /// Stable insertion by offset: equal offsets keep queue order, then point order.
    void addSteps(ParamID id, AutomationPolicy policy, std::uint32_t first, std::uint32_t stored) noexcept {
        const bool pedal = policy == AutomationPolicy::Pedal;
        std::array<StepRef, kMaxPoints>& list = pedal ? pedal_ : steps_;
        std::uint32_t& count = pedal ? numPedal_ : numSteps_;
        for (std::uint32_t i = 0; i < stored; ++i) {
            const StepRef ref{first + i, id, policy};
            const std::int32_t off = pool_[ref.point].offset;
            std::uint32_t j = count;
            while (j > 0 && pool_[list[j - 1u].point].offset > off) {
                list[j] = list[j - 1u];
                --j;
            }
            list[j] = ref;
            ++count;
        }
    }

    // ---- The ID table (open addressing) ----

    [[nodiscard]] std::uint32_t findOrInsert(ParamID id) noexcept {
        std::size_t h = (static_cast<std::size_t>(id) * 2654435761u) & (kHashSize - 1u);
        while (slots_[h] != 0) {
            const std::uint32_t index = slots_[h] - 1u;
            if (entries_[index].id == id) {
                return index;
            }
            h = (h + 1u) & (kHashSize - 1u);
        }
        if (numEntries_ >= kMaxQueues) {
            return kNoEntry;
        }
        const auto index = static_cast<std::uint32_t>(numEntries_++);
        entries_[index] = Entry{};
        entries_[index].id = id;
        slots_[h] = index + 1u;
        return index;
    }

    void touch(std::uint32_t index) noexcept {
        Entry& e = entries_[index];
        if (!e.touchedCall) {
            e.touchedCall = true;
            touched_[numTouched_++] = index;
        }
    }

    /// The pending list stays sorted by ParamID: the delivery order at one position is a function of the IDs alone.
    void addPending(std::uint32_t index) noexcept {
        Entry& e = entries_[index];
        e.pending = true;
        std::size_t j = numPending_;
        while (j > 0 && entries_[pendingList_[j - 1u]].id > e.id) {
            pendingList_[j] = pendingList_[j - 1u];
            --j;
        }
        pendingList_[j] = index;
        ++numPending_;
    }

    void endPending(std::size_t k) noexcept {
        const std::uint32_t index = pendingList_[k];
        entries_[index].pending = false;
        mirrors_[index].store(kEmptyMirror, std::memory_order_release);
        for (std::size_t j = k + 1u; j < numPending_; ++j) {
            pendingList_[j - 1u] = pendingList_[j];
        }
        --numPending_;
    }

    void clearMirrors() noexcept {
        for (auto& m : mirrors_) {
            m.store(kEmptyMirror, std::memory_order_release);
        }
    }

    // ---- The curve ----

    /// This call's points of an entry: the carried point (at S) first, then the pool range.
    [[nodiscard]] std::uint32_t numPoints(const Entry& e) const noexcept { return e.count + (e.callCarried ? 1u : 0u); }

    [[nodiscard]] std::int64_t pointPos(const Entry& e, std::uint32_t i) const noexcept {
        if (e.callCarried) {
            if (i == 0) {
                return start_;
            }
            --i;
        }
        return start_ + pool_[e.first + i].offset;
    }

    [[nodiscard]] double pointVal(const Entry& e, std::uint32_t i) const noexcept {
        if (e.callCarried) {
            if (i == 0) {
                return e.carriedVal;
            }
            --i;
        }
        return pool_[e.first + i].value;
    }

    [[nodiscard]] std::int64_t lastPos(const Entry& e) const noexcept {
        const std::uint32_t n = numPoints(e);
        return n > 0 ? pointPos(e, n - 1u) : e.holdPos;
    }

    [[nodiscard]] double lastValue(const Entry& e) const noexcept {
        const std::uint32_t n = numPoints(e);
        return n > 0 ? pointVal(e, n - 1u) : e.holdVal;
    }

    [[nodiscard]] static double lerp(std::int64_t x0, double v0, std::int64_t x1, double v1, std::int64_t x) noexcept {
        return v0 + (v1 - v0) * (static_cast<double>(x - x0) / static_cast<double>(x1 - x0));
    }

    /// The curve's value at absolute x (false: nothing defines it yet).
    bool valueAt(Entry& e, std::int64_t x, double& out) const noexcept {
        const std::uint32_t n = numPoints(e);
        if (n == 0) {
            if (!e.holdKnown) {
                return false;
            }
            out = e.holdVal;
            return true;
        }
        if (e.seg >= n || pointPos(e, e.seg) > x) {
            e.seg = 0;
        }
        if (pointPos(e, e.seg) > x) {  // before this call's first point
            if (!e.holdKnown) {
                return false;
            }
            const std::int64_t anchor = start_ - 1;
            if (e.policy == AutomationPolicy::Controller || x <= anchor) {
                out = e.holdVal;
                return true;
            }
            if constexpr (kConvention == CurveConvention::HoldUntilFirstPoint) {
                out = e.holdVal;
            } else {
                out = lerp(anchor, e.holdVal, pointPos(e, 0), pointVal(e, 0), x);
            }
            return true;
        }
        std::uint32_t i = e.seg;
        while (i + 1u < n && pointPos(e, i + 1u) <= x) {
            ++i;
        }
        e.seg = i;
        if (pointPos(e, i) == x || i + 1u == n || e.policy == AutomationPolicy::Controller) {
            out = pointVal(e, i);  // exactly at a point (the later of equal positions), held, or a step
            return true;
        }
        out = lerp(pointPos(e, i), pointVal(e, i), pointPos(e, i + 1u), pointVal(e, i + 1u), x);
        return true;
    }

    template <class F>
    static void deliverIfChanged(Entry& e, double v, F& onValue) noexcept {
        if (!e.delivered || v != e.deliveredVal) {
            e.delivered = true;
            e.deliveredVal = v;
            onValue(e.id, v, e.policy);
        }
    }

    /// The value of an entry evaluated at absolute x: change-only, except the first evaluation at or after the first
    /// own point that followed a step, which is delivered even when equal (ruling T3.42).
    template <class F>
    static void deliverAt(Entry& e, std::int64_t x, double v, F& onValue) noexcept {
        if (e.forceFrom != kNoForce && x >= e.forceFrom) {
            e.delivered = false;
            e.forceFrom = kNoForce;
            e.stepSince = false;
        }
        deliverIfChanged(e, v, onValue);
    }

    /// The absolute position of this call's first own point at or after absolute position p; kNoForce when none (the
    /// pool range of one queue is non-decreasing in offset: rule 1).
    [[nodiscard]] std::int64_t firstOwnPointAtOrAfter(const Entry& e, std::int64_t p) const noexcept {
        if (e.count == 0) {
            return kNoForce;
        }
        const auto* const begin = pool_.data() + e.first;
        const auto* const end = begin + e.count;
        const auto* const it = std::partition_point(begin, end, [this, p](const Point& pt) noexcept {
            return start_ + pt.offset < p;
        });
        return it == end ? kNoForce : start_ + it->offset;
    }

    std::array<Entry, kMaxQueues> entries_{};
    std::array<std::uint32_t, kHashSize> slots_{};  // entry index + 1; 0 = empty
    std::array<std::atomic<std::uint64_t>, kMaxQueues> mirrors_{};
    std::array<std::uint32_t, kMaxQueues> pendingList_{};
    std::array<std::uint32_t, kMaxQueues> touched_{};
    std::array<Point, kMaxPoints> pool_{};
    std::array<StepRef, kMaxPoints> steps_{};
    std::array<StepRef, kMaxPoints> pedal_{};
    std::array<BlockStartValue, kMaxQueues> blockStart_{};
    std::size_t numEntries_ = 0;
    std::size_t numPending_ = 0;
    std::size_t numTouched_ = 0;
    std::size_t numBlockStart_ = 0;
    std::uint32_t numPool_ = 0;
    std::uint32_t numSteps_ = 0;
    std::uint32_t stepNext_ = 0;
    std::uint32_t numPedal_ = 0;
    std::uint32_t pedalNext_ = 0;
    std::int64_t start_ = 0;  // absolute position S of the current call
    std::size_t total_ = 0;
};

}  // namespace Krate::Plugins
