#pragma once

// ==============================================================================
// Krate::Plugins block slicer - renderSliced, renderAtItems and HostBlockSlicer
// (block-rate design 2.4, specs/block-rate-audit/shared-design.md)
// ==============================================================================
// The slice loop every plugin calls once per process(). A host block is cut
// only at positions that are functions of absolute sample time: event offsets,
// parameter step points, ticks of the plugin's absolute clocks, absolute
// multiples of the plugin's constant slice cap and the plugin's own cut source.
// The end of a host block is a cut only because rendering stops there; nothing
// below is triggered by it.
//
// It replaces (line numbers of commit e020ff96; each adoption task deletes its
// plugin's copy):
//   the hand-written slice loops   profundum processor.cpp:460-507,
//                                  vorago processor.cpp:439-466 (its cap
//                                  cursor + kMaxBlockSamples is measured from the
//                                  block start, :454; this one cuts on absolute
//                                  multiples), seraphis processor.cpp:1575-1662,
//                                  membrum processor.cpp:568-594,
//                                  ruinae processor_midi.cpp:135-197, 232-267
//   the missing loops              innexus processor.cpp:1318,
//                                  gradus processor.cpp:181-221, 396-447,
//                                  iterum processor.cpp:164-315,
//                                  disrumpo processor.cpp:674-791
//                                  (chunkStart = 0 per call)
//   the zero-length early returns  profundum processor.cpp:353-368,
//                                  vorago :334-349, seraphis :1237-1253 (BR-126:
//                                  their events were dropped; here they apply)
//   the force-push flag            vorago processor.cpp:378 -> requestStateLoaded
//
// MIGRATION ONLY: AutomationPolicy::BlockStart, SliceOptions::eventsAtCallStart
// and the handler's onCallStart exist for the first adoption step (fix plan,
// "The three adoption steps") and are deleted by the closing task.
//
// ---- The handler (the plugin's Processor) ------------------------------------
//   AutomationPolicy policyOf(ParamID) const;
//   void onParam(ParamID, double normalized, AutomationPolicy);   // a value delivered at this position
//   void onParamsDelivered(std::size_t offset);                   // once per position with deliveries, and once after a request
//   void onEvent(const Steinberg::Vst::Event&);
//   void render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctxAtOffset);
//   optional: void onCell(std::size_t offset);  bool wantsCell() const;
//   optional: void onControlTick(std::size_t offset);  bool wantsControlTick() const;
//   optional: bool cutsRender(const Steinberg::Vst::Event&) const;   // default true
//   optional: bool ignoresEvent(const Steinberg::Vst::Event&) const; // default false: an ignored event is never
//             placed (no cut, no step-8 tick cut, never handed to onEvent; T3.44)
//   optional: std::size_t nextCut(std::size_t from) const;  void onCut(std::size_t offset);
//   optional: void snapToParameters();                            // first slice after reset(); opt-in
//   optional: bool retargets(ParamID stepId, ParamID id) const;   // a Discrete / Trigger step of stepId re-targets
//             id: id's next equal curve value is delivered again (ruling T3.43); default: no ID
//   migration only: void onCallStart(std::size_t total, const Krate::DSP::BlockContext& ctxAtStart);
// Optional members are detected with concepts (as midi_event_dispatcher.h's
// HasPitchBend is). onCell without wantsCell wants every cell tick; likewise
// onControlTick without wantsControlTick.
//
// ---- The slice order (renderSliced), at the start p of each slice ------------
//   0. non-cutting events with offset < p not handed over yet (controller data
//      the previous slice ran over), in cursor order;
//   1. if a Discrete or Trigger point is due at p: every pending curve value as
//      it stood one sample before p (BlockAutomation::deliverPendingBefore);
//   2. Discrete and Trigger points with offset <= p, in queue order;
//   3. at a cell tick: the Continuous curve values at p, then onCell(p) (if
//      wanted); at a controller tick: the Controller values, then the
//      ContinuousFine curve values at p, then
//      onControlTick(p) (if wanted). The state-load request is read before
//      every curve delivery (steps 1 and 3): raised mid-call, pending values are
//      dropped first and one push follows;
//   4. onParamsDelivered(p) if 1 to 3 delivered anything, and once at the first
//      slice of a call that took a request; on the first slice after reset(),
//      snapToParameters() if the handler has it;
//   5. events with offset <= p, in list order (cutting and non-cutting);
//   6. Pedal points with offset <= p (after the notes at the same offset, R16);
//   7. onCut(p) if the handler's own cut source is due (nextCut(p) == p);
//   8. the slice ends at the nearest of: the next event that cuts, the next step
//      point, the next tick of a clock that has a pending curve value or whose
//      handler wants it, the first controller tick after a pending non-cutting
//      event (when the handler has onControlTick), the next absolute multiple of
//      maxSlice, nextCut(p + 1), the end of the call. render(p, n,
//      transport.at(p, n)); the clocks with slicerAdvances move by n; a clock
//      with slicerAdvances = false is read only (the engine advances it inside
//      render).
//   After the last slice, the non-cutting events left are handed over.
//
// Events that do not cut (cutsRender false: controller data, Ruinae's R-006
// rule, processor_midi.cpp:144-172) are handed over at the first slice start at
// or after their offset (step 0 or 5), or after the last slice. A handler stores
// them and applies them in onControlTick. Step 0 and the tick cut of step 8 make
// the tick where such an event takes effect a function of absolute time: the
// first controller tick strictly after its offset, whatever the host block. It
// costs at most one extra cut per controller tick, none when the handler has no
// onControlTick; nothing is flushed at a block end.
//
// Events the handler ignores (ignoresEvent true: a type the plugin does nothing
// with) cost nothing: the cursor never places them (block_event_cursor.h), so
// they are not pending, never cut, never feed step 8's tick cut and never reach
// onEvent, in a rendering call and a zero-length call alike.
//
// A call with no samples, or with no usable output when the plugin needs one
// (SliceOptions::needsAudioOut and resolveMainOut invalid; with
// SliceOptions::acceptsMonoOut, resolveMainOutAnyWidth invalid, so a 1-channel
// main out renders), is a zero-length
// call for the timeline: steps 1, 2, 4, 5 and 6 for every point and event (list
// order), no render, no clock advance; its curve values stay pending and reach
// the next rendering call exactly as points at its offset 0 would.
//
// The cap: SliceClocks::maxSlice is a constexpr of the plugin and a multiple of
// 512, never a value from ProcessSetup (prepare() takes no host maximum), so the
// cuts are the same whatever maximum the host declared and the 512 reference
// render is never cut by it.
//
// Header-only, fixed storage; no allocation, lock, throw or I/O on run,
// renderSliced or renderAtItems. requestStateLoaded, requestParamPush and
// readPending are safe from any thread (atomics, never a lock); flushPending is
// called only while no process() runs. HostBlockSlicer holds a BlockAutomation
// (about 180 KiB at the defaults): a member of a heap-allocated Processor, never
// a stack local.
// ==============================================================================

#include "block_automation.h"
#include "block_event_cursor.h"
#include "host_transport.h"
#include "process_bus.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>

#include <algorithm>
#include <atomic>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>

namespace Krate::Plugins {

/// One clock the slicer reads; slicerAdvances false: the engine advances it inside render().
struct SliceClock {
    Krate::DSP::ControlClock* clock = nullptr;
    bool slicerAdvances = true;
};

struct SliceClocks {
    SliceClock cell;           // reference cell: Continuous delivery and onCell
    SliceClock controller;     // fine tick: Controller and ContinuousFine delivery and onControlTick
    std::size_t maxSlice = 0;  // cap in samples, cut on the absolute position (0: none); a constexpr multiple of 512
};

struct SliceOptions {
    bool needsAudioOut = true;       // no usable main output: a zero-length call for the timeline
    bool eventsAtCallStart = false;  // migration only: every event handed over before the first slice
    // With needsAudioOut: a 1-channel main out is usable too (resolveMainOutAnyWidth instead of the stereo guard
    // resolveMainOut), for a plugin with a mono render path (Innexus FR-013). False keeps the stereo guard.
    bool acceptsMonoOut = false;
};

/// The call frame renderSliced runs in (HostBlockSlicer fills it).
struct SliceCall {
    std::int64_t absoluteStart = 0;                 // samples rendered since reset(): the grid of maxSlice
    bool pushAtFirstSlice = false;                  // a request was taken at the top of the call
    bool snapAtFirstSlice = false;                  // the first rendering call after reset()
    std::atomic<bool>* stateLoadRequest = nullptr;  // read again before every curve delivery
};

namespace detail {

template <class H>
concept SliceHandlerHasOnCell = requires(H& h, std::size_t offset) { h.onCell(offset); };
template <class H>
concept SliceHandlerHasWantsCell = requires(const H& h) {
    { h.wantsCell() } -> std::convertible_to<bool>;
};
template <class H>
concept SliceHandlerHasOnControlTick = requires(H& h, std::size_t offset) { h.onControlTick(offset); };
template <class H>
concept SliceHandlerHasWantsControlTick = requires(const H& h) {
    { h.wantsControlTick() } -> std::convertible_to<bool>;
};
template <class H>
concept SliceHandlerHasCutsRender = requires(const H& h, const Steinberg::Vst::Event& e) {
    { h.cutsRender(e) } -> std::convertible_to<bool>;
};
template <class H>
concept SliceHandlerHasIgnoresEvent = requires(const H& h, const Steinberg::Vst::Event& e) {
    { h.ignoresEvent(e) } -> std::convertible_to<bool>;
};
template <class H>
concept SliceHandlerHasCutSource = requires(H& h, const H& ch, std::size_t offset) {
    { ch.nextCut(offset) } -> std::convertible_to<std::size_t>;
    h.onCut(offset);
};
template <class H>
concept SliceHandlerHasSnap = requires(H& h) { h.snapToParameters(); };
template <class H>
concept SliceHandlerHasRetargets = requires(const H& h, Steinberg::Vst::ParamID stepId, Steinberg::Vst::ParamID id) {
    { h.retargets(stepId, id) } -> std::convertible_to<bool>;
};
template <class H>
concept SliceHandlerHasCallStart = requires(H& h, std::size_t total, const Krate::DSP::BlockContext& ctx) {
    h.onCallStart(total, ctx);
};

template <class H>
[[nodiscard]] bool sliceWantsCell(const H& h) noexcept {
    if constexpr (!SliceHandlerHasOnCell<H>) {
        return false;
    } else if constexpr (SliceHandlerHasWantsCell<H>) {
        return static_cast<bool>(h.wantsCell());
    } else {
        return true;
    }
}

template <class H>
[[nodiscard]] bool sliceWantsControlTick(const H& h) noexcept {
    if constexpr (!SliceHandlerHasOnControlTick<H>) {
        return false;
    } else if constexpr (SliceHandlerHasWantsControlTick<H>) {
        return static_cast<bool>(h.wantsControlTick());
    } else {
        return true;
    }
}

/// The handler's re-target declaration for BlockAutomation::popDueSteps; a handler without one re-targets nothing.
template <class H>
[[nodiscard]] bool sliceRetargets(const H& h, Steinberg::Vst::ParamID stepId, Steinberg::Vst::ParamID id) noexcept {
    if constexpr (SliceHandlerHasRetargets<H>) {
        return static_cast<bool>(h.retargets(stepId, id));
    } else {
        return false;
    }
}

/// The handler's role for an event (the cursor's classifier): Ignore when ignoresEvent says so, else Cut or Store
/// by cutsRender (default Cut). A handler that declares neither: every event cuts, as before.
template <class H>
[[nodiscard]] EventRole sliceCuts(const H& h, const Steinberg::Vst::Event& e) noexcept {
    if constexpr (SliceHandlerHasIgnoresEvent<H>) {
        if (static_cast<bool>(h.ignoresEvent(e))) {
            return EventRole::Ignore;
        }
    }
    if constexpr (SliceHandlerHasCutsRender<H>) {
        return static_cast<bool>(h.cutsRender(e)) ? EventRole::Cut : EventRole::Store;
    } else {
        return EventRole::Cut;
    }
}

/// Samples from a slice start to the clock's next tick after it (a full interval when the start is a tick).
[[nodiscard]] inline std::size_t samplesToTickAfter(const Krate::DSP::ControlClock& clock) noexcept {
    return clock.atTick() ? clock.interval() : clock.samplesToNextTick();
}

/// The first tick strictly after offset `after`, as an offset of the call; the clock stands at offset p.
[[nodiscard]] inline std::size_t firstTickAfter(const Krate::DSP::ControlClock& clock, std::size_t p,
                                                std::size_t after) noexcept {
    std::size_t t = p + (clock.atTick() ? 0 : clock.samplesToNextTick());
    if (t <= after) {
        t += ((after - t) / clock.interval() + 1u) * clock.interval();
    }
    return t;
}

}  // namespace detail

/// The slice loop over one rendering call of `total` samples (total > 0). The caller has begun the cursor and the
/// automation for this call (offsets clamped into [0, total - 1]) and ends the automation afterwards.
template <class Cursor, class Automation, class H>
void renderSliced(std::size_t total, Cursor& cursor, Automation& automation, const SliceClocks& clocks,
                  const HostTransport& transport, H& h, const SliceCall& call = SliceCall{}) noexcept {
    using Steinberg::Vst::Event;
    using Steinberg::Vst::ParamID;

    bool delivered = false;
    bool pushPending = call.pushAtFirstSlice;
    const auto onValue = [&delivered, &h](ParamID id, double value, AutomationPolicy policy) {
        delivered = true;
        h.onParam(id, value, policy);
    };
    const auto onPedal = [&h](ParamID id, double value, AutomationPolicy policy) { h.onParam(id, value, policy); };
    const auto onEvent = [&h](const Event& e) { h.onEvent(e); };
    const auto retargets = [&h](ParamID stepId, ParamID id) { return detail::sliceRetargets(h, stepId, id); };
    const auto takeStateLoad = [&call, &automation, &pushPending]() {
        // The pending values go BEFORE the request is cleared: a getState on another thread (readPending) sees either
        // the request or no pending value, never the dropped values over the state just loaded (T4.12).
        std::atomic<bool>* request = call.stateLoadRequest;
        if (request != nullptr && request->load(std::memory_order_acquire)) {
            automation.dropPending();
            if (request->exchange(false, std::memory_order_acq_rel)) {
                pushPending = true;
            }
        }
    };

    Krate::DSP::ControlClock* const cell = clocks.cell.clock;
    Krate::DSP::ControlClock* const controller = clocks.controller.clock;
    std::size_t p = 0;
    bool first = true;
    while (p < total) {
        delivered = false;
        // 0. Controller data the previous slice ran over (every event below p left is a non-cutting one).
        if (p > 0) {
            cursor.popDue(p - 1u, onEvent);
        }
        // 1-2. Pending curve values as they stood one sample earlier, then the steps and triggers.
        if (automation.stepDue(p)) {
            takeStateLoad();
            automation.deliverPendingBefore(p, onValue);
        }
        automation.popDueSteps(p, false, onValue, retargets);
        // 3. Ticks: the cell, then the controller tick.
        if (cell != nullptr && cell->atTick()) {
            takeStateLoad();
            automation.deliverCurves(AutomationPolicy::Continuous, p, onValue);
            if constexpr (detail::SliceHandlerHasOnCell<H>) {
                if (detail::sliceWantsCell(h)) {
                    h.onCell(p);
                }
            }
        }
        if (controller != nullptr && controller->atTick()) {
            takeStateLoad();
            automation.deliverCurves(AutomationPolicy::Controller, p, onValue);
            automation.deliverCurves(AutomationPolicy::ContinuousFine, p, onValue);
            if constexpr (detail::SliceHandlerHasOnControlTick<H>) {
                if (detail::sliceWantsControlTick(h)) {
                    h.onControlTick(p);
                }
            }
        }
        // 4. One push per position with deliveries, and once after a request; the activation snap.
        if (delivered || pushPending) {
            h.onParamsDelivered(p);
            pushPending = false;
        }
        if constexpr (detail::SliceHandlerHasSnap<H>) {
            if (first && call.snapAtFirstSlice) {
                h.snapToParameters();
            }
        }
        // 5-6. Events, then the pedal.
        cursor.popDue(p, onEvent);
        automation.popDueSteps(p, true, onPedal);
        // 7. The handler's own cut source.
        if constexpr (detail::SliceHandlerHasCutSource<H>) {
            if (h.nextCut(p) == p) {
                h.onCut(p);
            }
        }
        // 8. The slice end.
        std::size_t end = total;
        if (cursor.hasPending()) {
            const std::size_t nextCutting = cursor.nextCutOffset();
            end = std::min(end, nextCutting);
            if constexpr (detail::SliceHandlerHasOnControlTick<H>) {
                const std::size_t nextAny = cursor.nextOffset();
                if (controller != nullptr && nextAny < nextCutting) {
                    end = std::min(end, detail::firstTickAfter(*controller, p, nextAny));
                }
            }
        }
        end = std::min(end, automation.nextStepOffset(p + 1u));
        if (cell != nullptr && (automation.curvePending(AutomationPolicy::Continuous) || detail::sliceWantsCell(h))) {
            end = std::min(end, p + detail::samplesToTickAfter(*cell));
        }
        if (controller != nullptr &&
            (automation.curvePending(AutomationPolicy::Controller) ||
             automation.curvePending(AutomationPolicy::ContinuousFine) || detail::sliceWantsControlTick(h))) {
            end = std::min(end, p + detail::samplesToTickAfter(*controller));
        }
        if (clocks.maxSlice > 0) {
            const auto cap = static_cast<std::uint64_t>(clocks.maxSlice);
            const auto abs = static_cast<std::uint64_t>(call.absoluteStart) + p;
            end = std::min(end, p + static_cast<std::size_t>((abs / cap + 1u) * cap - abs));
        }
        if constexpr (detail::SliceHandlerHasCutSource<H>) {
            end = std::min(end, static_cast<std::size_t>(h.nextCut(p + 1u)));
        }
        end = std::max(end, p + 1u);
        const std::size_t n = end - p;
        h.render(p, n, transport.at(p, n));
        if (cell != nullptr && clocks.cell.slicerAdvances) {
            cell->advance(n);
        }
        if (controller != nullptr && controller != cell && clocks.controller.slicerAdvances) {
            controller->advance(n);
        }
        p = end;
        first = false;
    }
    // Non-cutting events after the last slice start.
    cursor.popDue(total, onEvent);
}

/// Sub-slices one slice of n samples at generated items (the arp's output events), sorted by .sampleOffset: offsets
/// are clamped into [0, n - 1]; for each distinct offset in order, render up to it (never a zero-length render), then
/// apply every item at that offset in span order; then render to n. n == 0: apply every item, render nothing.
template <class Item, class Apply, class Render>
void renderAtItems(std::span<const Item> sortedByOffset, std::size_t n, Apply&& apply,  // NOLINT(cppcoreguidelines-missing-std-forward): called once per item
                   Render&& render) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): called once per piece
    if (n == 0) {
        for (const Item& item : sortedByOffset) {
            apply(item);
        }
        return;
    }
    const auto offsetOf = [n](const Item& item) noexcept -> std::size_t {
        const auto o = static_cast<std::int64_t>(item.sampleOffset);
        if (o <= 0) {
            return 0;
        }
        return static_cast<std::size_t>(std::min(o, static_cast<std::int64_t>(n) - 1));
    };
    std::size_t pos = 0;
    std::size_t i = 0;
    while (i < sortedByOffset.size()) {
        const std::size_t off = offsetOf(sortedByOffset[i]);
        if (off > pos) {
            render(pos, off - pos);
            pos = off;
        }
        while (i < sortedByOffset.size() && offsetOf(sortedByOffset[i]) <= pos) {
            apply(sortedByOffset[i]);
            ++i;
        }
    }
    if (pos < n) {
        render(pos, n - pos);
    }
}

/// A BlockEventCursor, a BlockAutomation, a HostTransport, the plugin's clocks, an absolute sample counter, the
/// activation snap and two cross-thread requests; run() is renderSliced plus the call frame.
template <std::size_t kMaxQueues, std::size_t kMaxPoints = 4096, std::size_t kMaxSortedEvents = 1024>
class HostBlockSlicer {
    static_assert(std::atomic<bool>::is_always_lock_free, "the requests must be lock-free");

public:
    HostBlockSlicer() noexcept = default;
    ~HostBlockSlicer() = default;
    HostBlockSlicer(const HostBlockSlicer&) = delete;
    HostBlockSlicer& operator=(const HostBlockSlicer&) = delete;
    HostBlockSlicer(HostBlockSlicer&&) = delete;
    HostBlockSlicer& operator=(HostBlockSlicer&&) = delete;

    /// setupProcessing: the sample rate and the plugin's clocks (the plugin prepares them). No host maximum.
    void prepare(double sampleRate, const SliceClocks& clocks) noexcept {
        sampleRate_ = sampleRate;
        clocks_ = clocks;
    }

    /// setActive(true): rewinds the clocks it advances, clears every pending value, arms the activation snap.
    void reset() noexcept {
        if (clocks_.cell.clock != nullptr && clocks_.cell.slicerAdvances) {
            clocks_.cell.clock->reset();
        }
        if (clocks_.controller.clock != nullptr && clocks_.controller.slicerAdvances) {
            clocks_.controller.clock->reset();
        }
        automation_.reset();
        transport_.reset();
        absolute_ = 0;
        snapArmed_ = true;
    }

    /// One process() call.
    template <class H>
    Steinberg::tresult run(Steinberg::Vst::ProcessData& data, H& h, SliceOptions options = {}) noexcept {
        using Steinberg::Vst::Event;
        using Steinberg::Vst::ParamID;

        // 1. The two requests. A state load drops the pending values BEFORE its request is cleared, so a getState on
        // another thread never reads them once readPending lets values through again (T4.12).
        bool stateLoaded = false;
        if (stateLoadRequest_.load(std::memory_order_acquire)) {
            automation_.dropPending();
            stateLoaded = stateLoadRequest_.exchange(false, std::memory_order_acq_rel);
        }
        const bool paramPush = paramPushRequest_.exchange(false, std::memory_order_acq_rel);
        bool push = stateLoaded || paramPush;

        // 2-4. Transport, the kind of call, the event list and the parameter queues.
        const std::size_t total = data.numSamples > 0 ? static_cast<std::size_t>(data.numSamples) : 0u;
        transport_.begin(data.processContext, sampleRate_, total);
        const bool rendering =
            total > 0 && (!options.needsAudioOut || (options.acceptsMonoOut ? resolveMainOutAnyWidth(data).valid
                                                                             : resolveMainOut(data).valid));
        const std::size_t timeline = rendering ? total : 0u;
        cursor_.begin(data.inputEvents, timeline, [&h](const Event& e) { return detail::sliceCuts(h, e); });
        automation_.begin(data.inputParameterChanges, timeline, [&h](ParamID id) { return h.policyOf(id); });

        const auto onParam = [&h](ParamID id, double value, AutomationPolicy policy) { h.onParam(id, value, policy); };
        const auto onEvent = [&h](const Event& e) { h.onEvent(e); };

        // 5. Migration: the BlockStart values, onCallStart, eventsAtCallStart.
        if (automation_.deliverBlockStart(onParam) > 0) {
            h.onParamsDelivered(0);
        }
        if constexpr (detail::SliceHandlerHasCallStart<H>) {
            h.onCallStart(timeline, transport_.at(0, timeline));
        }
        if (options.eventsAtCallStart) {
            cursor_.popDue(std::numeric_limits<std::size_t>::max(), onEvent);
        }

        // 6. A zero-length call for the timeline: steps 1, 2, 4, 5 and 6, no render, no clock advance.
        if (!rendering) {
            bool delivered = false;
            const auto onValue = [&delivered, &h](ParamID id, double value, AutomationPolicy policy) {
                delivered = true;
                h.onParam(id, value, policy);
            };
            if (automation_.stepDue(0)) {
                if (stateLoadRequest_.load(std::memory_order_acquire)) {
                    automation_.dropPending();  // before the request clears (T4.12)
                    push = stateLoadRequest_.exchange(false, std::memory_order_acq_rel) || push;
                }
                automation_.deliverPendingBefore(0, onValue);
            }
            automation_.popDueSteps(0, false, onValue,
                                    [&h](ParamID stepId, ParamID id) { return detail::sliceRetargets(h, stepId, id); });
            if (delivered || push) {
                h.onParamsDelivered(0);
            }
            if (!options.eventsAtCallStart) {
                cursor_.applyAllNow(onEvent);
            }
            automation_.popDueSteps(0, true, onParam);
            automation_.end();
            return Steinberg::kResultOk;
        }

        // 7. A rendering call.
        const SliceCall call{.absoluteStart = absolute_,
                             .pushAtFirstSlice = push,
                             .snapAtFirstSlice = snapArmed_,
                             .stateLoadRequest = &stateLoadRequest_};
        snapArmed_ = false;
        renderSliced(total, cursor_, automation_, clocks_, transport_, h, call);
        automation_.end();
        absolute_ += static_cast<std::int64_t>(total);
        return Steinberg::kResultOk;
    }

    /// setActive(false), setProcessing(false): every pending value into onParam, then one onParamsDelivered(0) if any.
    /// Call it only while no process() runs. A state load requested since (setState) wins: the pending values are
    /// dropped instead, and the request stays for the next call's one push (design 2.3, "A state load").
    template <class H>
    void flushPending(H& h) noexcept {
        if (stateLoadRequest_.load(std::memory_order_acquire)) {
            automation_.dropPending();
            return;
        }
        bool any = false;
        automation_.deliverAllNow([&any, &h](Steinberg::Vst::ParamID id, double value, AutomationPolicy policy) {
            any = true;
            h.onParam(id, value, policy);
        });
        if (any) {
            h.onParamsDelivered(0);
        }
    }

    /// Processor::getState (any thread): onValue(ParamID, double normalized) for each pending value. Nothing while a
    /// state load is requested and no call has taken the request yet: those values are dropped then, so the state
    /// just loaded stands (design 2.3, "A state load"; ruling T3.42).
    template <class F>
    void readPending(F&& onValue) const noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): forwarded below; the check misses the dependent member call
        if (stateLoadRequest_.load(std::memory_order_acquire)) {
            return;
        }
        automation_.readPending(std::forward<F>(onValue));
    }

    /// Any thread (setState): the pending curve values are dropped at the next call, then one push.
    void requestStateLoaded() noexcept { stateLoadRequest_.store(true, std::memory_order_release); }

    /// Any thread (a message changed the parameter store): one push at the next call, pending values kept.
    void requestParamPush() noexcept { paramPushRequest_.store(true, std::memory_order_release); }

    [[nodiscard]] HostTransport& transport() noexcept { return transport_; }

private:
    BlockEventCursor<kMaxSortedEvents> cursor_;
    BlockAutomation<kMaxQueues, kMaxPoints> automation_{};
    HostTransport transport_;
    SliceClocks clocks_{};
    double sampleRate_ = 44100.0;
    std::int64_t absolute_ = 0;  // samples rendered since reset()
    bool snapArmed_ = false;
    std::atomic<bool> stateLoadRequest_{false};
    std::atomic<bool> paramPushRequest_{false};
};

}  // namespace Krate::Plugins
