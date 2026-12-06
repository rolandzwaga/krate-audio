// ==============================================================================
// Krate::Plugins block slicer - unit tests (block-rate audit T2.7, design 2.4)
// ==============================================================================
// Tests for: plugins/shared/src/processor/block_slicer.h (renderSliced,
// renderAtItems, HostBlockSlicer), the slice loop every plugin calls once per
// process().
//
// The handlers below log (absolute position, action, detail). The position of
// a callback that carries no offset (onParam, onEvent) is the start of the
// slice it runs in: the handler keeps it from the last offset it was given
// (onParamsDelivered, onCell, onControlTick, onCut, the end of render), and the
// test sets it to the call's absolute start before each call.
//
// The ScriptHost delivers one absolute script into each call at its offsets,
// the way block_rate_probe.h does (design section 7): a step on a Continuous ID
// as two points (the held value one sample earlier, then the new value); a ramp
// under BlockEdgeKnots (a knot at the first and the last sample of every
// covered block plus its two ends) or OneKnotPerBlock (one knot at the last
// sample of every covered block plus its two ends); a zero-length call carries
// the steps and events due at its position.
//
// ALLOCATION READING FORM: the count is read from the LIVE detector singleton
// INSIDE the scope and REQUIREd after it closes. This TU must NOT include
// <allocation_operator_overrides.h>; test_allocation_detector.cpp owns them.
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "processor/block_slicer.h"

#include <allocation_detector.h>
#include <test_helpers/process_allocation_probe.h>
#include <test_helpers/vst_event_list.h>

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using Krate::DSP::BlockContext;
using Krate::DSP::ControlClock;
using Krate::Plugins::AutomationPolicy;
using Krate::Plugins::HostBlockSlicer;
using Krate::Plugins::SliceClock;
using Krate::Plugins::SliceClocks;
using Krate::Plugins::SliceOptions;
using Steinberg::int32;
using Steinberg::Vst::Event;
using Steinberg::Vst::ParamID;

namespace {

constexpr double kMargin = 1e-12;
constexpr double kTempo = 128.0;
constexpr std::int64_t kScriptLength = 20000;

using Slicer = HostBlockSlicer<16, 4096, 4096>;

// ---- The log ----------------------------------------------------------------------------------------------------------

enum class Act : std::uint8_t { Param, Delivered, Event, Cell, Tick, Cut, Snap, CallStart, Render, Apply };

const char* actName(Act a) {
    switch (a) {
        case Act::Param: return "param";
        case Act::Delivered: return "delivered";
        case Act::Event: return "event";
        case Act::Cell: return "cell";
        case Act::Tick: return "tick";
        case Act::Cut: return "cut";
        case Act::Snap: return "snap";
        case Act::CallStart: return "callStart";
        case Act::Render: return "render";
        case Act::Apply: return "apply";
    }
    return "?";
}

struct LogEntry {
    std::int64_t pos = 0;
    Act act = Act::Param;
    std::uint32_t id = 0;  // Param: ParamID; Event / Apply: event type; Render / CallStart: length
    double value = 0.0;    // Param: normalized; Event / Apply: pitch or expression value
    int policy = 0;        // Param: AutomationPolicy
    BlockContext ctx{};    // Render, CallStart
};

double eventDetail(const Event& e) {
    switch (e.type) {
        case Event::kNoteOnEvent: return e.noteOn.pitch;
        case Event::kNoteOffEvent: return e.noteOff.pitch;
        case Event::kNoteExpressionValueEvent: return e.noteExpressionValue.value;
        default: return 0.0;
    }
}

std::string describe(const std::vector<LogEntry>& log, long long i) {
    if (i < 0 || static_cast<std::size_t>(i) >= log.size()) return "(none)";
    const LogEntry& e = log[static_cast<std::size_t>(i)];
    char buf[160];
    std::snprintf(buf, sizeof(buf), "pos %lld %s id %u value %.15f policy %d", static_cast<long long>(e.pos),
                  actName(e.act), static_cast<unsigned>(e.id), e.value, e.policy);
    return buf;
}

// ---- Handlers -----------------------------------------------------------------------------------------------------------

/// The required members only (no snap, no cell, no tick, no cut source, no cutsRender, no onCallStart).
class MinimalHandler {
public:
    std::vector<LogEntry> log;
    std::function<AutomationPolicy(ParamID)> policy = [](ParamID) { return AutomationPolicy::Continuous; };
    std::function<void(std::size_t, std::size_t)> onRender;  // a test hook, run inside render()
    std::int64_t callAbs = 0;

    void beginCall(std::int64_t abs) {
        callAbs = abs;
        cur_ = abs;
    }
    [[nodiscard]] AutomationPolicy policyOf(ParamID id) const { return policy(id); }
    void onParam(ParamID id, double v, AutomationPolicy p) {
        add({.pos = cur_, .act = Act::Param, .id = id, .value = v, .policy = static_cast<int>(p)});
    }
    void onParamsDelivered(std::size_t offset) {
        cur_ = callAbs + static_cast<std::int64_t>(offset);
        add({.pos = cur_, .act = Act::Delivered});
    }
    void onEvent(const Event& e) { add({.pos = cur_, .act = Act::Event, .id = e.type, .value = eventDetail(e)}); }
    void render(std::size_t offset, std::size_t n, const BlockContext& ctx) {
        cur_ = callAbs + static_cast<std::int64_t>(offset);
        add({.pos = cur_, .act = Act::Render, .id = static_cast<std::uint32_t>(n), .ctx = ctx});
        if (onRender) onRender(offset, n);
        cur_ += static_cast<std::int64_t>(n);
    }

protected:
    void add(const LogEntry& e) { log.push_back(e); }
    std::int64_t cur_ = 0;
};

/// Every member, required and optional.
class FullHandler : public MinimalHandler {
public:
    bool expressionsCut = false;        // cutsRender's answer for a note expression
    bool storeExpressions = true;       // store a non-cutting event and apply it in onControlTick
    bool alwaysWantCell = true;         // wantsCell()
    bool alwaysWantControlTick = true;  // wantsControlTick() (else: only while something is stored)
    std::int64_t cutEvery = 1000;       // the own cut source: absolute k x cutEvery + cutPhase (0: none)
    std::int64_t cutPhase = 37;
    ControlClock* engineClock = nullptr;  // advanced inside render() (a clock the slicer does not advance)

    void onEvent(const Event& e) {
        if (!cutsRender(e)) {
            if (storeExpressions) stored_.push_back(e);
            return;
        }
        MinimalHandler::onEvent(e);
    }
    void render(std::size_t offset, std::size_t n, const BlockContext& ctx) {
        MinimalHandler::render(offset, n, ctx);
        if (engineClock != nullptr) engineClock->advance(n);
    }
    void onCell(std::size_t offset) {
        cur_ = callAbs + static_cast<std::int64_t>(offset);
        add({.pos = cur_, .act = Act::Cell});
    }
    [[nodiscard]] bool wantsCell() const { return alwaysWantCell; }
    void onControlTick(std::size_t offset) {
        cur_ = callAbs + static_cast<std::int64_t>(offset);
        add({.pos = cur_, .act = Act::Tick});
        for (const Event& e : stored_) {
            add({.pos = cur_, .act = Act::Apply, .id = e.type, .value = eventDetail(e)});
        }
        stored_.clear();
    }
    [[nodiscard]] bool wantsControlTick() const { return alwaysWantControlTick || !stored_.empty(); }
    [[nodiscard]] bool cutsRender(const Event& e) const {
        return e.type != Event::kNoteExpressionValueEvent || expressionsCut;
    }
    [[nodiscard]] std::size_t nextCut(std::size_t from) const {
        if (cutEvery <= 0) return std::numeric_limits<std::size_t>::max();
        const std::int64_t abs = callAbs + static_cast<std::int64_t>(from);
        std::int64_t t = cutPhase;
        if (abs > cutPhase) t = ((abs - cutPhase + cutEvery - 1) / cutEvery) * cutEvery + cutPhase;
        return static_cast<std::size_t>(t - callAbs);
    }
    void onCut(std::size_t offset) {
        cur_ = callAbs + static_cast<std::int64_t>(offset);
        add({.pos = cur_, .act = Act::Cut});
    }
    void snapToParameters() { add({.pos = cur_, .act = Act::Snap}); }
    void onCallStart(std::size_t total, const BlockContext& ctx) {
        add({.pos = cur_, .act = Act::CallStart, .id = static_cast<std::uint32_t>(total), .ctx = ctx});
    }
    [[nodiscard]] std::size_t storedCount() const { return stored_.size(); }

private:
    std::vector<Event> stored_;
};

/// Controller data that does not cut and is ignored; no controller-tick work.
class IgnoreExpressionsHandler : public MinimalHandler {
public:
    [[nodiscard]] static bool cutsRender(const Event& e) { return e.type != Event::kNoteExpressionValueEvent; }
    void onEvent(const Event& e) {
        if (cutsRender(e)) MinimalHandler::onEvent(e);
    }
};

// ---- The rig: clocks, slicer, bus, transport ----------------------------------------------------------------------------

class Rig {
public:
    explicit Rig(double fs, std::size_t maxSlice = 2048, bool controllerAdvances = true) : fs_(fs) {
        cell.prepare(ControlClock::referenceTime(512, fs));
        control.prepare(64);
        clocks = SliceClocks{.cell = SliceClock{.clock = &cell, .slicerAdvances = true},
                             .controller = SliceClock{.clock = &control, .slicerAdvances = controllerAdvances},
                             .maxSlice = maxSlice};
        // A host maximum is never an input: prepare() takes the sample rate and the plugin's own clocks only.
        slicer->prepare(fs, clocks);
        (*slicer).reset();
        for (auto& ch : buffers_) ch.assign(8192, 0.0f);
        ptrs_ = {buffers_[0].data(), buffers_[1].data()};
        bus_.numChannels = 2;
        bus_.channelBuffers32 = ptrs_.data();
    }

    /// One host call of n samples. withOutputs false: numOutputs 0. channels: the bus's channel count.
    template <class H>
    void call(H& h, std::size_t n, Steinberg::Vst::IParameterChanges* changes, Steinberg::Vst::IEventList* events,
              bool withOutputs = true, SliceOptions options = {}, int channels = 2) {
        Steinberg::Vst::ProcessContext pc{};
        pc.state = Steinberg::Vst::ProcessContext::kPlaying | Steinberg::Vst::ProcessContext::kTempoValid |
                   Steinberg::Vst::ProcessContext::kProjectTimeMusicValid;
        pc.tempo = kTempo;
        pc.sampleRate = fs_;
        pc.projectTimeMusic = static_cast<double>(hostAbs_) / fs_ * (kTempo / 60.0);
        bus_.numChannels = channels;
        Steinberg::Vst::ProcessData d{};
        d.numSamples = static_cast<int32>(n);
        d.numOutputs = withOutputs ? 1 : 0;
        d.outputs = withOutputs ? &bus_ : nullptr;
        d.inputParameterChanges = changes;
        d.inputEvents = events;
        d.processContext = &pc;
        h.beginCall(timeline_);
        if (slicer->run(d, h, options) != Steinberg::kResultOk) ++badResults;  // no Catch macro: allocation scopes
        const bool rendered = n > 0 && ((withOutputs && channels >= 2) || !options.needsAudioOut);
        if (rendered) timeline_ += static_cast<std::int64_t>(n);
        hostAbs_ += static_cast<std::int64_t>(n);
    }

    [[nodiscard]] std::int64_t timeline() const { return timeline_; }
    void rewindTimeline() { timeline_ = 0; }

    ControlClock cell;
    ControlClock control;
    SliceClocks clocks{};
    std::unique_ptr<Slicer> slicer = std::make_unique<Slicer>();
    std::size_t badResults = 0;

private:
    double fs_;
    std::array<std::vector<float>, 2> buffers_;
    std::array<float*, 2> ptrs_{};
    Steinberg::Vst::AudioBusBuffers bus_{};
    std::int64_t timeline_ = 0;
    std::int64_t hostAbs_ = 0;
};

// ---- Script and host models ---------------------------------------------------------------------------------------------

enum class HostModel : std::uint8_t { BlockEdgeKnots, OneKnotPerBlock };

struct ScriptStep {
    std::int64_t pos;
    ParamID id;
    double value;
    bool twoPoint;  // a step on a Continuous ID: the held value one sample earlier
    double held;
};

struct ScriptRamp {
    std::int64_t p0;
    std::int64_t p1;
    ParamID id;
    double held;
    double from;
    double to;
    [[nodiscard]] double at(std::int64_t x) const {
        if (x <= p0) return from;
        if (x >= p1) return to;
        return from + (to - from) * (static_cast<double>(x - p0) / static_cast<double>(p1 - p0));
    }
};

struct ScriptEvent {
    std::int64_t pos;
    Event e;
};

struct Script {
    std::vector<ScriptStep> steps;  // sorted by position (stable)
    std::vector<ScriptRamp> ramps;
    std::vector<ScriptEvent> events;  // sorted by position (stable)
};

Event noteOn(std::int16_t pitch) {
    Event e{};
    e.type = Event::kNoteOnEvent;
    e.noteOn.pitch = pitch;
    e.noteOn.velocity = 0.8f;
    e.noteOn.noteId = -1;
    return e;
}
Event noteOff(std::int16_t pitch) {
    Event e{};
    e.type = Event::kNoteOffEvent;
    e.noteOff.pitch = pitch;
    e.noteOff.noteId = -1;
    return e;
}
Event expression(double value) {
    Event e{};
    e.type = Event::kNoteExpressionValueEvent;
    e.noteExpressionValue.typeId = Steinberg::Vst::kVolumeTypeID;
    e.noteExpressionValue.noteId = -1;
    e.noteExpressionValue.value = value;
    return e;
}

/// IDs: 1 and 2 Continuous, 3 Controller, 4 Discrete, 5 Trigger, 6 Pedal.
AutomationPolicy scriptPolicy(ParamID id) {
    switch (id) {
        case 1:
        case 2: return AutomationPolicy::Continuous;
        case 3: return AutomationPolicy::Controller;
        case 4: return AutomationPolicy::Discrete;
        case 5: return AutomationPolicy::Trigger;
        case 6: return AutomationPolicy::Pedal;
        default: return AutomationPolicy::Continuous;
    }
}

/// The positions where the varying+zero plan inserts zero-length calls: none is a tick of the controller clock (64),
/// of the cell at 44.1 kHz (512) or 48 kHz (557), or of FullHandler's own cut source (k x 1000 + 37), and neither is
/// the sample before it, so a zero-length call there is exactly "these items at offset 0 of the next call".
constexpr std::array<std::int64_t, 5> kZeroCallPositions{2222, 3000, 4100, 7001, 13333};

Script theScript() {
    Script s;
    const auto lone = [](std::int64_t pos, ParamID id, double v) {
        return ScriptStep{.pos = pos, .id = id, .value = v, .twoPoint = false, .held = 0.0};
    };
    s.steps = {
        lone(300, 4, 0.25),
        lone(500, 3, 0.1),
        lone(2222, 5, 1.0),
        lone(2232, 5, 0.0),
        lone(2500, 3, 0.6),
        lone(3000, 6, 1.0),
        lone(4100, 4, 0.5),
        lone(7777, 3, 0.3),
        lone(8000, 6, 0.0),
        lone(9000, 4, 0.75),  // a step on a ramp knot: the pending curve value goes first
        lone(11111, 5, 1.0),
        lone(11112, 5, 0.0),
        lone(12001, 3, 0.9),
        lone(13333, 4, 0.0),
        lone(14000, 6, 1.0),
        ScriptStep{.pos = 17000, .id = 2, .value = 0.9, .twoPoint = true, .held = 0.4},
        lone(18500, 3, 0.5),
        lone(19000, 6, 0.0),
    };
    s.ramps = {
        ScriptRamp{.p0 = 1000, .p1 = 9000, .id = 1, .held = 0.2, .from = 0.2, .to = 0.8},
        ScriptRamp{.p0 = 12000, .p1 = 16000, .id = 1, .held = 0.8, .from = 0.8, .to = 0.3},
    };
    s.events = {
        {.pos = 300, .e = noteOn(60)},        {.pos = 300, .e = noteOn(64)},
        {.pos = 4100, .e = noteOff(60)},      {.pos = 5050, .e = expression(0.25)},
        {.pos = 5051, .e = expression(0.5)},  {.pos = 7000, .e = noteOn(67)},
        {.pos = 9000, .e = noteOff(64)},      {.pos = 10007, .e = expression(0.75)},
        {.pos = 13333, .e = noteOff(67)},     {.pos = 14000, .e = noteOn(72)},
        {.pos = 19500, .e = noteOff(72)},
    };
    return s;
}

/// Fills each call's changes and events from the script, as block_rate_probe.h does.
class ScriptHost {
public:
    ScriptHost(const Script& script, HostModel model) : script_(&script), model_(model) {}

    void fill(Krate::TestSupport::ProcessAllocationDetail::Changes& changes, Krate::Test::EventList& events,
              std::int64_t s, std::size_t n) {
        struct Pt {
            ParamID id;
            int32 off;
            double v;
            int order;
        };
        std::vector<Pt> pts;
        int order = 0;
        const auto push = [&](ParamID id, int32 off, double v) {
            pts.push_back({.id = id, .off = off, .v = v, .order = order++});
        };
        const std::vector<ScriptStep>& steps = script_->steps;
        const std::vector<ScriptEvent>& evs = script_->events;
        events.clear();
        if (n > 0) {
            const std::int64_t e = s + static_cast<std::int64_t>(n) - 1;
            for (const auto& rp : script_->ramps) {
                if (rp.p1 < s || rp.p0 > e) continue;
                if (s > rp.p0 && model_ == HostModel::BlockEdgeKnots) push(rp.id, 0, rp.at(s));
                if (rp.p0 >= s) {
                    const auto off = static_cast<int32>(rp.p0 - s);
                    if (off > 0) push(rp.id, off - 1, rp.held);
                    push(rp.id, off, rp.from);
                }
                if (rp.p1 <= e) {
                    push(rp.id, static_cast<int32>(rp.p1 - s), rp.to);
                } else {
                    push(rp.id, static_cast<int32>(n - 1), rp.at(e));
                }
            }
            while (stepNext_ < steps.size() && steps[stepNext_].pos < s + static_cast<std::int64_t>(n)) {
                const auto& st = steps[stepNext_++];
                const auto off = static_cast<int32>(std::max<std::int64_t>(0, st.pos - s));
                if (st.twoPoint && off > 0) push(st.id, off - 1, st.held);
                push(st.id, off, st.value);
            }
            while (eventNext_ < evs.size() && evs[eventNext_].pos < s + static_cast<std::int64_t>(n)) {
                Event ev = evs[eventNext_++].e;
                ev.sampleOffset = static_cast<int32>(std::max<std::int64_t>(0, evs[eventNext_ - 1].pos - s));
                events.addEvent(ev);
            }
        } else {
            while (stepNext_ < steps.size() && steps[stepNext_].pos <= s) {
                const auto& st = steps[stepNext_++];
                push(st.id, 0, st.value);
            }
            while (eventNext_ < evs.size() && evs[eventNext_].pos <= s) {
                Event ev = evs[eventNext_++].e;
                ev.sampleOffset = 0;
                events.addEvent(ev);
            }
        }
        std::stable_sort(pts.begin(), pts.end(), [](const Pt& a, const Pt& b) {
            if (a.id != b.id) return a.id < b.id;
            if (a.off != b.off) return a.off < b.off;
            return a.order < b.order;
        });
        changes.clear();
        for (std::size_t i = 0; i < pts.size(); ++i) {
            // Equal offsets in one queue: the later item wins (block_rate_probe.h).
            if (i + 1 < pts.size() && pts[i + 1].id == pts[i].id && pts[i + 1].off == pts[i].off) continue;
            changes.add(pts[i].id, pts[i].off, pts[i].v);
        }
    }

private:
    const Script* script_;
    HostModel model_;
    std::size_t stepNext_ = 0;
    std::size_t eventNext_ = 0;
};

// ---- Plans ----------------------------------------------------------------------------------------------------------------

struct Plan {
    std::string name;
    std::vector<std::size_t> sizes;
};

std::vector<std::size_t> fixedPlan(std::size_t block, std::int64_t length) {
    std::vector<std::size_t> plan;
    std::int64_t left = length;
    while (left > 0) {
        const auto n = static_cast<std::size_t>(std::min<std::int64_t>(left, static_cast<std::int64_t>(block)));
        plan.push_back(n);
        left -= static_cast<std::int64_t>(n);
    }
    return plan;
}

/// Log-uniform 1..2048, fixed seed.
std::vector<std::size_t> varyingPlan(std::int64_t length) {
    std::mt19937 rng(0xB10C5EEDu);
    std::uniform_real_distribution<double> u(0.0, std::log(2048.0));
    std::vector<std::size_t> plan;
    std::int64_t left = length;
    while (left > 0) {
        auto n = static_cast<std::int64_t>(std::llround(std::exp(u(rng))));
        n = std::clamp<std::int64_t>(n, 1, std::min<std::int64_t>(left, 2048));
        plan.push_back(static_cast<std::size_t>(n));
        left -= n;
    }
    return plan;
}

/// The plan with a zero-length call inserted at each position (the call holding it is split there).
std::vector<std::size_t> withZeroCalls(const std::vector<std::size_t>& plan, std::span<const std::int64_t> at) {
    std::vector<std::size_t> out;
    std::int64_t s = 0;
    std::size_t k = 0;
    for (const std::size_t n : plan) {
        std::int64_t start = s;
        const std::int64_t end = s + static_cast<std::int64_t>(n);
        while (k < at.size() && at[k] < end) {
            if (at[k] > start) out.push_back(static_cast<std::size_t>(at[k] - start));
            out.push_back(0);
            start = at[k];
            ++k;
        }
        out.push_back(static_cast<std::size_t>(end - start));
        s = end;
    }
    return out;
}

std::vector<Plan> tenPlans(std::size_t cell) {
    const auto varying = varyingPlan(kScriptLength);
    return {
        {.name = "512", .sizes = fixedPlan(512, kScriptLength)},
        {.name = "1", .sizes = fixedPlan(1, kScriptLength)},
        {.name = "7", .sizes = fixedPlan(7, kScriptLength)},
        {.name = "64", .sizes = fixedPlan(64, kScriptLength)},
        {.name = "2048", .sizes = fixedPlan(2048, kScriptLength)},
        {.name = "8192", .sizes = fixedPlan(8192, kScriptLength)},
        {.name = "varying", .sizes = varying},
        {.name = "varying+zero", .sizes = withZeroCalls(varying, kZeroCallPositions)},
        {.name = "cell+1", .sizes = fixedPlan(cell + 1, kScriptLength)},
        {.name = "512 again", .sizes = fixedPlan(512, kScriptLength)},
    };
}

template <class H>
std::vector<LogEntry> runScript(double fs, const Plan& plan, HostModel model, H handler, std::size_t maxSlice = 2048) {
    const Script script = theScript();
    Rig rig(fs, maxSlice);
    ScriptHost host(script, model);
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(8);
    Krate::Test::EventList events;
    handler.policy = scriptPolicy;
    std::int64_t s = 0;
    for (const std::size_t n : plan.sizes) {
        host.fill(changes, events, s, n);
        rig.call(handler, n, &changes, &events);
        s += static_cast<std::int64_t>(n);
    }
    return std::move(handler.log);
}

std::vector<LogEntry> withoutRenders(const std::vector<LogEntry>& log) {
    std::vector<LogEntry> out;
    for (const auto& e : log) {
        if (e.act != Act::Render && e.act != Act::CallStart) out.push_back(e);
    }
    return out;
}

std::vector<LogEntry> rendersOf(const std::vector<LogEntry>& log) {
    std::vector<LogEntry> out;
    for (const auto& e : log) {
        if (e.act == Act::Render) out.push_back(e);
    }
    return out;
}

/// Index of the first entry that differs (positions, actions, ids and policies exactly, values within kMargin).
long long firstDifference(const std::vector<LogEntry>& ref, const std::vector<LogEntry>& got) {
    const std::size_t n = std::min(ref.size(), got.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (ref[i].pos != got[i].pos || ref[i].act != got[i].act || ref[i].id != got[i].id ||
            ref[i].policy != got[i].policy || !(got[i].value == Catch::Approx(ref[i].value).margin(kMargin))) {
            return static_cast<long long>(i);
        }
    }
    return ref.size() == got.size() ? -1 : static_cast<long long>(n);
}

/// The render spans tile [0, length) exactly once and each span's context is the transport at its absolute sample.
void checkRenders(const std::vector<LogEntry>& log, double fs, std::int64_t length, const std::string& label) {
    std::int64_t next = 0;
    std::size_t bad = 0;
    for (const auto& r : rendersOf(log)) {
        if (r.pos != next || r.id == 0) ++bad;
        next = r.pos + static_cast<std::int64_t>(r.id);
        const double ppq = static_cast<double>(r.pos) / fs * (kTempo / 60.0);
        if (r.ctx.transportPositionSamples != r.pos || r.ctx.blockSize != r.id || !r.ctx.isPlaying ||
            !r.ctx.projectTimeMusicValid || r.ctx.tempoBPM != kTempo ||
            !(r.ctx.projectTimeMusic == Catch::Approx(ppq).margin(1e-9))) {
            ++bad;
        }
    }
    INFO(label);
    CHECK(bad == 0u);
    CHECK(next == length);
}

std::size_t countOf(const std::vector<LogEntry>& log, Act act) {
    return static_cast<std::size_t>(std::count_if(log.begin(), log.end(), [act](const LogEntry& e) {
        return e.act == act;
    }));
}

std::vector<LogEntry> entriesAt(const std::vector<LogEntry>& log, std::int64_t pos) {
    std::vector<LogEntry> out;
    for (const auto& e : log) {
        if (e.pos == pos && e.act != Act::Render) out.push_back(e);
    }
    return out;
}

// The handler-member probes the tests document.
template <class H>
concept TestHasSnap = requires(H& h) { h.snapToParameters(); };

}  // namespace

// =====================================================================================================================
// 1. One absolute script cut ten ways gives the same log (positions exact, values within 1e-12) and render spans
//    that tile the timeline, each with the transport's context at its absolute sample
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_ScriptIsCutInvariant", "[shared][block-slicer]") {
    for (const double fs : {44100.0, 48000.0}) {
        const std::size_t cell = ControlClock::referenceTime(512, fs);
        const std::vector<Plan> plans = tenPlans(cell);
        for (const HostModel model : {HostModel::BlockEdgeKnots, HostModel::OneKnotPerBlock}) {
            const std::string base = std::string(fs == 44100.0 ? "44.1k " : "48k ") +
                                     (model == HostModel::BlockEdgeKnots ? "BlockEdgeKnots" : "OneKnotPerBlock");

            // The minimal handler: every event cuts, no tick work.
            const auto refMin = runScript(fs, plans[0], model, MinimalHandler{});
            // The full handler, ticks wanted always, expressions stored and applied at the controller tick.
            const auto refFull = runScript(fs, plans[0], model, FullHandler{});
            // The full handler wanting the controller tick only while it holds controller data.
            FullHandler lazy;
            lazy.alwaysWantControlTick = false;
            const auto refLazy = runScript(fs, plans[0], model, lazy);

            // Non-vacuity: the reference holds every kind of action.
            const auto refFullNoRender = withoutRenders(refFull);
            for (const Act a : {Act::Param, Act::Delivered, Act::Event, Act::Cell, Act::Tick, Act::Cut, Act::Snap,
                                Act::Apply}) {
                INFO(base << " action " << actName(a));
                CHECK(countOf(refFullNoRender, a) > 0u);
            }
            CHECK(countOf(refLazy, Act::Apply) == 3u);
            CHECK(countOf(refMin, Act::Event) == 11u);

            for (const Plan& plan : plans) {
                const std::string label = base + " plan " + plan.name;
                INFO(label);
                const auto gotMin = runScript(fs, plan, model, MinimalHandler{});
                const auto gotFull = runScript(fs, plan, model, FullHandler{});
                const auto gotLazy = runScript(fs, plan, model, lazy);
                const auto dMin = firstDifference(withoutRenders(refMin), withoutRenders(gotMin));
                const auto dFull = firstDifference(refFullNoRender, withoutRenders(gotFull));
                const auto dLazy = firstDifference(withoutRenders(refLazy), withoutRenders(gotLazy));
                INFO("minimal: ref " << describe(withoutRenders(refMin), dMin) << " got "
                                     << describe(withoutRenders(gotMin), dMin));
                INFO("full: ref " << describe(refFullNoRender, dFull) << " got "
                                  << describe(withoutRenders(gotFull), dFull));
                INFO("lazy: ref " << describe(withoutRenders(refLazy), dLazy) << " got "
                                  << describe(withoutRenders(gotLazy), dLazy));
                CHECK(dMin == -1);
                CHECK(dFull == -1);
                CHECK(dLazy == -1);
                checkRenders(gotMin, fs, kScriptLength, label + " minimal");
                checkRenders(gotFull, fs, kScriptLength, label + " full");
                checkRenders(gotLazy, fs, kScriptLength, label + " lazy");
            }
        }
    }
}

// =====================================================================================================================
// 2. R16 order at one sample
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_OrderAtEqualOffsets", "[shared][block-slicer]") {
    Rig rig(44100.0);
    FullHandler h;
    h.cutEvery = 0;
    h.policy = [](ParamID id) {
        switch (id) {
            case 4: return AutomationPolicy::Discrete;
            case 5: return AutomationPolicy::Trigger;
            case 6: return AutomationPolicy::Pedal;
            default: return AutomationPolicy::Continuous;
        }
    };
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(8);
    changes.add(1, 0, 0.0);  // a moving ramp: a curve value is pending at 512
    changes.add(1, 1023, 1.0);
    changes.add(4, 512, 0.5);
    changes.add(5, 512, 1.0);
    changes.add(6, 512, 1.0);
    Krate::Test::EventList events;
    events.addNoteOn(60, 0.8f, 512);
    events.addNoteOn(64, 0.8f, 512);
    rig.call(h, 1024, &changes, &events);

    const auto at = entriesAt(h.log, 512);
    REQUIRE(at.size() == 10u);
    CHECK(at[0].act == Act::Param);  // pending before: the curve as it stood at 511
    CHECK(at[0].id == 1u);
    CHECK(at[0].value == Catch::Approx(511.0 / 1023.0).margin(kMargin));
    CHECK((at[1].act == Act::Param && at[1].id == 4u));  // steps and triggers, queue order
    CHECK((at[2].act == Act::Param && at[2].id == 5u));
    CHECK(at[3].act == Act::Param);  // the curve value at the tick
    CHECK(at[3].id == 1u);
    CHECK(at[3].value == Catch::Approx(512.0 / 1023.0).margin(kMargin));
    CHECK(at[4].act == Act::Cell);
    CHECK(at[5].act == Act::Tick);
    CHECK(at[6].act == Act::Delivered);
    CHECK((at[7].act == Act::Event && at[7].value == 60.0));  // events in list order
    CHECK((at[8].act == Act::Event && at[8].value == 64.0));
    CHECK((at[9].act == Act::Param && at[9].id == 6u));  // the pedal, after the notes
}

// =====================================================================================================================
// 3. The cap cuts on absolute multiples of maxSlice, never inside the 512 plan
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_CapCutsOnAbsoluteMultiples", "[shared][block-slicer]") {
    // prepare(sampleRate, clocks) has no host-maximum argument: the cap is the plugin's constexpr (SliceClocks::maxSlice),
    // so the cuts are the same whatever maximum the host declared in setupProcessing (512, 8192, ...).
    constexpr std::size_t kCap = 2048;
    const std::vector<Plan> plans = tenPlans(512);
    for (const Plan& plan : plans) {
        INFO("plan " << plan.name);
        const auto log = runScript(44100.0, plan, HostModel::BlockEdgeKnots, FullHandler{}, kCap);
        std::size_t crossing = 0;
        for (const auto& r : rendersOf(log)) {
            const std::int64_t last = r.pos + static_cast<std::int64_t>(r.id) - 1;
            if (r.pos / static_cast<std::int64_t>(kCap) != last / static_cast<std::int64_t>(kCap)) ++crossing;
        }
        CHECK(crossing == 0u);
    }
    // No span of the 512 plan is cut by the cap: the spans with the cap equal those without it.
    const auto capped = rendersOf(runScript(44100.0, plans[0], HostModel::BlockEdgeKnots, FullHandler{}, kCap));
    const auto uncapped = rendersOf(runScript(44100.0, plans[0], HostModel::BlockEdgeKnots, FullHandler{}, 0));
    REQUIRE(capped.size() == uncapped.size());
    for (std::size_t i = 0; i < capped.size(); ++i) {
        CHECK(capped[i].pos == uncapped[i].pos);
        CHECK(capped[i].id == uncapped[i].id);
    }
    // With nothing else to cut, blocks of 3000 are cut exactly at the absolute multiples of the cap.
    Rig rig(44100.0, kCap);
    MinimalHandler h;
    for (int i = 0; i < 3; ++i) rig.call(h, 3000, nullptr, nullptr);
    std::vector<std::pair<std::int64_t, std::uint32_t>> spans;
    for (const auto& r : rendersOf(h.log)) spans.emplace_back(r.pos, r.id);
    const std::vector<std::pair<std::int64_t, std::uint32_t>> expected{
        {0, 2048}, {2048, 952}, {3000, 1096}, {4096, 1904}, {6000, 144}, {6144, 2048}, {8192, 808}};
    CHECK(spans == expected);
}

// =====================================================================================================================
// 4. Controller data does not cut (Ruinae's R-006 rule)
// =====================================================================================================================

namespace {

/// One 8192 block: four notes among 2000 note expressions (value k / 4096 at offset 4k + 1), sorted by offset.
void fillExpressionBlock(Krate::Test::EventList& events) {
    events.clear();
    const std::array<std::pair<int32, Event>, 4> notes{{{1000, noteOn(60)}, {3000, noteOn(64)},
                                                        {5000, noteOff(60)}, {7000, noteOff(64)}}};
    std::size_t nextNote = 0;
    for (int k = 0; k < 2000; ++k) {
        const int32 off = 4 * k + 1;
        while (nextNote < notes.size() && notes[nextNote].first <= off) {
            Event e = notes[nextNote].second;
            e.sampleOffset = notes[nextNote].first;
            events.addEvent(e);
            ++nextNote;
        }
        Event e = expression(static_cast<double>(k) / 4096.0);
        e.sampleOffset = off;
        events.addEvent(e);
    }
}

}  // namespace

TEST_CASE("HostBlockSlicer_ControllerDataDoesNotCut", "[shared][block-slicer]") {
    Krate::Test::EventList events;
    fillExpressionBlock(events);
    REQUIRE(events.getEventCount() == 2004);

    SECTION("ignored: exactly the cuts of the four notes") {
        Rig rig(44100.0, 8192);
        IgnoreExpressionsHandler h;
        rig.call(h, 8192, nullptr, &events);
        std::vector<std::pair<std::int64_t, std::uint32_t>> spans;
        for (const auto& r : rendersOf(h.log)) spans.emplace_back(r.pos, r.id);
        const std::vector<std::pair<std::int64_t, std::uint32_t>> expected{
            {0, 1000}, {1000, 2000}, {3000, 2000}, {5000, 2000}, {7000, 1192}};
        CHECK(spans == expected);
        CHECK(countOf(h.log, Act::Event) == 4u);
    }

    SECTION("stored and applied at the controller tick: at most one extra cut per tick, nothing at the block end") {
        Rig rig(44100.0, 8192);
        FullHandler h;
        h.cutEvery = 0;
        h.alwaysWantCell = false;
        h.alwaysWantControlTick = false;
        Event late = expression(0.999);  // after the block's last controller tick (8128)
        late.sampleOffset = 8150;
        events.addEvent(late);
        rig.call(h, 8192, nullptr, &events);

        const std::size_t renders = countOf(h.log, Act::Render);
        CHECK(renders <= 5u + 8192u / 64u);
        CHECK(renders > 5u);
        CHECK(countOf(h.log, Act::Event) == 4u);
        // Each expression is applied at the first controller tick strictly after its offset, inside this call.
        std::size_t applied = 0;
        std::size_t wrongTick = 0;
        for (const auto& e : h.log) {
            if (e.act != Act::Apply) continue;
            ++applied;
            const auto off = static_cast<std::int64_t>(std::llround(e.value * 4096.0)) * 4 + 1;
            const std::int64_t tick = (off / 64 + 1) * 64;
            if (e.pos != tick || e.pos >= 8192) ++wrongTick;
        }
        CHECK(applied == 2000u);
        CHECK(wrongTick == 0u);
        CHECK(h.storedCount() == 1u);  // the late one waits: nothing is flushed at the block end

        rig.call(h, 512, nullptr, nullptr);
        CHECK(h.storedCount() == 0u);
        const auto atNext = entriesAt(h.log, 8192);
        const bool lateApplied = std::any_of(atNext.begin(), atNext.end(), [](const LogEntry& e) {
            return e.act == Act::Apply && e.value == 0.999;
        });
        CHECK(lateApplied);
    }
}

// =====================================================================================================================
// 4b. An event type the handler ignores never cuts the render (T3.44, ruling row T3.20, design 2.4)
// =====================================================================================================================

namespace {

/// Note expressions do not cut and are stored for the controller tick; the tick itself is never wanted.
class TickStoresExpressionsHandler : public MinimalHandler {
public:
    [[nodiscard]] static bool cutsRender(const Event& e) { return e.type != Event::kNoteExpressionValueEvent; }
    void onControlTick(std::size_t offset) {
        cur_ = callAbs + static_cast<std::int64_t>(offset);
        add({.pos = cur_, .act = Act::Tick});
    }
    [[nodiscard]] static bool wantsControlTick() { return false; }
};

/// The same handler, declaring note expressions ignored.
class TickIgnoresExpressionsHandler : public TickStoresExpressionsHandler {
public:
    [[nodiscard]] static bool ignoresEvent(const Event& e) { return e.type == Event::kNoteExpressionValueEvent; }
};

/// One 512 block: 2000 note expressions (offset 512k / 2000) and two notes (100, 300), sorted by offset.
void fillIgnoredBlock(Krate::Test::EventList& events) {
    events.clear();
    const std::array<std::pair<int32, Event>, 2> notes{{{100, noteOn(60)}, {300, noteOn(64)}}};
    std::size_t nextNote = 0;
    for (int k = 0; k < 2000; ++k) {
        const auto off = static_cast<int32>((k * 512) / 2000);
        while (nextNote < notes.size() && notes[nextNote].first <= off) {
            Event e = notes[nextNote].second;
            e.sampleOffset = notes[nextNote].first;
            events.addEvent(e);
            ++nextNote;
        }
        Event e = expression(static_cast<double>(k) / 4096.0);
        e.sampleOffset = off;
        events.addEvent(e);
    }
}

using SpanList = std::vector<std::pair<std::int64_t, std::uint32_t>>;

SpanList spansOf(const std::vector<LogEntry>& log) {
    SpanList spans;
    for (const auto& r : rendersOf(log)) spans.emplace_back(r.pos, r.id);
    return spans;
}

}  // namespace

TEST_CASE("BlockSlicer_IgnoredEventsNeverCut", "[shared][block-slicer]") {
    Krate::Test::EventList events;
    fillIgnoredBlock(events);
    REQUIRE(events.getEventCount() == 2002);

    SECTION("ignored: exactly the two note cuts, only the notes reach onEvent") {
        Rig rig(44100.0);
        TickIgnoresExpressionsHandler h;
        rig.call(h, 512, nullptr, &events);
        CHECK(spansOf(h.log) == SpanList{{0, 100}, {100, 200}, {300, 212}});
        CHECK(countOf(h.log, Act::Render) == 3u);
        CHECK(countOf(h.log, Act::Event) == 2u);
    }

    SECTION("ignored in a zero-length call: only the notes reach onEvent") {
        Rig rig(44100.0);
        TickIgnoresExpressionsHandler h;
        rig.call(h, 0, nullptr, &events);
        CHECK(countOf(h.log, Act::Render) == 0u);
        CHECK(countOf(h.log, Act::Event) == 2u);
    }

    SECTION("not ignored (no ignoresEvent): stored, so every controller tick after a pending one cuts") {
        Rig rig(44100.0);
        TickStoresExpressionsHandler h;
        rig.call(h, 512, nullptr, &events);
        CHECK(spansOf(h.log) == SpanList{{0, 64},   {64, 36},  {100, 28}, {128, 64}, {192, 64},
                                         {256, 44}, {300, 20}, {320, 64}, {384, 64}, {448, 64}});
        CHECK(countOf(h.log, Act::Event) == 2002u);
    }

    SECTION("the cursor: ignored events take no capacity, so 2000 of them leave no overflow event to cut") {
        auto cursor = std::make_unique<Krate::Plugins::BlockEventCursor<1024>>();
        cursor->begin(&events, 512, [](const Event& e) {
            return e.type == Event::kNoteExpressionValueEvent ? Krate::Plugins::EventRole::Ignore
                                                              : Krate::Plugins::EventRole::Cut;
        });
        REQUIRE(cursor->hasPending());
        CHECK(cursor->nextOffset() == 100u);
        CHECK(cursor->nextCutOffset() == 100u);
        std::vector<std::uint16_t> types;
        cursor->popDue(511, [&](const Event& e) { types.push_back(e.type); });
        CHECK(types == std::vector<std::uint16_t>{Event::kNoteOnEvent, Event::kNoteOnEvent});
        CHECK_FALSE(cursor->hasPending());
        CHECK(cursor->nextCutOffset() == 512u);
    }
}

// =====================================================================================================================
// 5. A pending curve value is delivered, as it stood one sample earlier, before a step
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_PendingDeliveredBeforeStep", "[shared][block-slicer]") {
    Rig rig(44100.0);
    MinimalHandler h;
    h.policy = [](ParamID id) { return id == 2 ? AutomationPolicy::Discrete : AutomationPolicy::Continuous; };
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(4);
    changes.add(1, 0, 0.0);
    changes.add(1, 511, 0.511);
    changes.add(2, 300, 1.0);
    rig.call(h, 512, &changes, nullptr);

    const auto at = entriesAt(h.log, 300);
    REQUIRE(at.size() == 3u);
    CHECK((at[0].act == Act::Param && at[0].id == 1u));
    CHECK(at[0].value == Catch::Approx(0.299).margin(kMargin));
    CHECK((at[1].act == Act::Param && at[1].id == 2u && at[1].value == 1.0));
    CHECK(at[2].act == Act::Delivered);
}

// =====================================================================================================================
// 6. The activation snap: once after reset(), on the first slice of the first rendering call; opt-in
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_ActivationSnapOnce", "[shared][block-slicer]") {
    static_assert(TestHasSnap<FullHandler>);
    static_assert(!TestHasSnap<MinimalHandler>, "the minimal handler has no snap member: it gets no snap");

    Rig rig(44100.0);
    FullHandler h;
    h.cutEvery = 0;
    rig.call(h, 0, nullptr, nullptr);  // a zero-length call before the first rendering call: no snap
    CHECK(countOf(h.log, Act::Snap) == 0u);
    rig.call(h, 512, nullptr, nullptr);
    REQUIRE(countOf(h.log, Act::Snap) == 1u);
    const auto snap = std::find_if(h.log.begin(), h.log.end(), [](const LogEntry& e) { return e.act == Act::Snap; });
    const auto firstRender =
        std::find_if(h.log.begin(), h.log.end(), [](const LogEntry& e) { return e.act == Act::Render; });
    CHECK(snap->pos == 0);
    CHECK(snap < firstRender);
    rig.call(h, 512, nullptr, nullptr);
    rig.call(h, 0, nullptr, nullptr);
    CHECK(countOf(h.log, Act::Snap) == 1u);

    (*rig.slicer).reset();  // setActive(true) again: one more snap, at the next rendering call
    rig.rewindTimeline();
    rig.call(h, 0, nullptr, nullptr);
    CHECK(countOf(h.log, Act::Snap) == 1u);
    rig.call(h, 64, nullptr, nullptr);
    CHECK(countOf(h.log, Act::Snap) == 2u);

    Rig rig2(44100.0);
    MinimalHandler m;
    rig2.call(m, 512, nullptr, nullptr);
    CHECK(countOf(m.log, Act::Snap) == 0u);
}

// =====================================================================================================================
// 7. BR-126: a call with no samples, or with no usable output, applies its events and steps in order with no render
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_ZeroLengthAndNoOutputCalls", "[shared][block-slicer]") {
    const auto policy = [](ParamID id) { return id == 4 ? AutomationPolicy::Discrete : AutomationPolicy::Continuous; };
    Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
    Krate::TestSupport::ProcessAllocationDetail::Changes changesC(4);
    changesC.add(4, 200, 1.0);
    changesC.add(1, 300, 0.7);
    Krate::Test::EventList eventsA;
    eventsA.addNoteOn(60, 0.8f, 100);
    Krate::Test::EventList eventsB;
    eventsB.addNoteOff(60, 0);
    Krate::Test::EventList eventsC;
    eventsC.addNoteOn(62, 0.8f, 50);

    SECTION("needsAudioOut: the zero-length and the output-less call render nothing and advance no clock") {
        Rig rig(44100.0);
        MinimalHandler h;
        h.policy = policy;
        rig.call(h, 512, &none, &eventsA);  // A: a rendering call
        const std::size_t afterA = h.log.size();
        CHECK(rig.cell.position() == 512);
        CHECK(rig.control.position() == 512);

        rig.call(h, 0, &none, &eventsB);  // B: numSamples 0
        rig.call(h, 512, &changesC, &eventsC, /*withOutputs*/ false);  // C: numOutputs 0
        const std::vector<LogEntry> bc(h.log.begin() + static_cast<std::ptrdiff_t>(afterA), h.log.end());
        REQUIRE(bc.size() == 4u);
        CHECK((bc[0].act == Act::Event && bc[0].id == Event::kNoteOffEvent && bc[0].value == 60.0));
        CHECK((bc[1].act == Act::Param && bc[1].id == 4u && bc[1].value == 1.0));
        CHECK(bc[2].act == Act::Delivered);
        CHECK((bc[3].act == Act::Event && bc[3].id == Event::kNoteOnEvent && bc[3].value == 62.0));
        for (const auto& e : bc) CHECK(e.pos == 512);
        CHECK(rig.cell.position() == 512);
        CHECK(rig.control.position() == 512);

        // One channel: no usable output either.
        Krate::Test::EventList eventsMono;
        eventsMono.addNoteOff(62, 10);
        rig.call(h, 512, &none, &eventsMono, true, {}, /*channels*/ 1);
        CHECK(countOf(h.log, Act::Render) == 2u);  // A's two slices only
        CHECK(h.log.back().act == Act::Event);

        // D: the curve point of C is delivered at the first tick of the next rendering call, as a point at its
        // offset 0 would be.
        rig.call(h, 512, &none, nullptr);
        const auto atD = entriesAt(h.log, 512);
        const auto curve = std::find_if(atD.begin(), atD.end(), [](const LogEntry& e) {
            return e.act == Act::Param && e.id == 1u;
        });
        REQUIRE(curve != atD.end());
        CHECK(curve->value == 0.7);

        Rig ref(44100.0);
        MinimalHandler r;
        r.policy = policy;
        ref.call(r, 512, &none, &eventsA);
        Krate::TestSupport::ProcessAllocationDetail::Changes atZero(4);
        atZero.add(1, 0, 0.7);
        ref.call(r, 512, &atZero, nullptr);
        const auto refAt = entriesAt(r.log, 512);
        const auto refCurve = std::find_if(refAt.begin(), refAt.end(), [](const LogEntry& e) {
            return e.act == Act::Param && e.id == 1u;
        });
        REQUIRE(refCurve != refAt.end());
        CHECK(refCurve->value == curve->value);
        CHECK(refCurve->pos == curve->pos);
    }

    SECTION("needsAudioOut false: the output-less call renders") {
        Rig rig(44100.0);
        MinimalHandler h;
        h.policy = policy;
        rig.call(h, 512, &none, &eventsA);
        rig.call(h, 512, &changesC, &eventsC, /*withOutputs*/ false, SliceOptions{.needsAudioOut = false});
        const auto renders = rendersOf(h.log);
        // A: [0,100), [100,512); C at its offsets: [512,562) to its note-on, [562,712) to its step, [712,1024).
        REQUIRE(renders.size() == 5u);
        CHECK((renders[2].pos == 512 && renders[2].id == 50u));
        CHECK((renders[3].pos == 562 && renders[3].id == 150u));
        CHECK((renders[4].pos == 712 && renders[4].id == 312u));
        CHECK(rig.cell.position() == 1024);
    }
}

TEST_CASE("BlockSlicer_MonoOutRendersWhenAccepted", "[shared][block-slicer]") {
    // T3.37 (ruling on T3.30): SliceOptions::acceptsMonoOut lets a plugin with a mono render path (Innexus FR-013)
    // render a call whose main out has one channel. Each rig makes one call, so the log positions start at 0.
    Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
    Krate::Test::EventList events;
    events.addNoteOn(60, 0.8f, 100);
    events.addNoteOff(60, 300);
    const SliceOptions mono{.acceptsMonoOut = true};

    SECTION("acceptsMonoOut: a 1-channel call renders its whole length, events at their offsets") {
        Rig rig(44100.0);
        MinimalHandler h;
        rig.call(h, 512, &none, &events, true, mono, /*channels*/ 1);
        checkRenders(h.log, 44100.0, 512, "mono, accepted");
        const auto renders = rendersOf(h.log);
        REQUIRE(renders.size() == 3u);
        CHECK((renders[0].pos == 0 && renders[0].id == 100u));
        CHECK((renders[1].pos == 100 && renders[1].id == 200u));
        CHECK((renders[2].pos == 300 && renders[2].id == 212u));
        CHECK(entriesAt(h.log, 100).size() == 1u);
        CHECK(entriesAt(h.log, 300).size() == 1u);
        CHECK((entriesAt(h.log, 100).front().act == Act::Event &&
               entriesAt(h.log, 100).front().id == Event::kNoteOnEvent));
        CHECK((entriesAt(h.log, 300).front().act == Act::Event &&
               entriesAt(h.log, 300).front().id == Event::kNoteOffEvent));
        CHECK(rig.cell.position() == 512);
        CHECK(rig.control.position() == 512);
        CHECK(rig.badResults == 0u);

        // The same log as the stereo call with the default options.
        Rig ref(44100.0);
        MinimalHandler r;
        ref.call(r, 512, &none, &events);
        INFO("first difference: " << describe(r.log, firstDifference(r.log, h.log)));
        CHECK(firstDifference(r.log, h.log) == -1);
    }

    SECTION("acceptsMonoOut with a stereo bus renders as the default does") {
        Rig rig(44100.0);
        MinimalHandler h;
        rig.call(h, 512, &none, &events, true, mono);
        checkRenders(h.log, 44100.0, 512, "stereo, mono accepted");
        CHECK(countOf(h.log, Act::Render) == 3u);
    }

    SECTION("the default options: a 1-channel call is a zero-length call") {
        Rig rig(44100.0);
        MinimalHandler h;
        rig.call(h, 512, &none, &events, true, {}, /*channels*/ 1);
        CHECK(countOf(h.log, Act::Render) == 0u);
        CHECK(countOf(h.log, Act::Event) == 2u);
        for (const auto& e : h.log) CHECK(e.pos == 0);
        CHECK(rig.cell.position() == 0);
        CHECK(rig.control.position() == 0);
    }

    SECTION("acceptsMonoOut: no channel or no output bus is still a zero-length call") {
        Rig rig(44100.0);
        MinimalHandler h;
        rig.call(h, 512, &none, &events, true, mono, /*channels*/ 0);
        rig.call(h, 512, &none, nullptr, /*withOutputs*/ false, mono);
        CHECK(countOf(h.log, Act::Render) == 0u);
        CHECK(countOf(h.log, Act::Event) == 2u);
        CHECK(rig.cell.position() == 0);
    }
}

// =====================================================================================================================
// 8. Clocks advance by exactly the samples rendered; a clock the slicer does not advance is read only
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_ClocksAdvanceByRenderedSamples", "[shared][block-slicer]") {
    const auto plan = withZeroCalls(varyingPlan(kScriptLength), kZeroCallPositions);
    for (const bool engineAdvances : {false, true}) {
        INFO("the engine advances its own clock: " << engineAdvances);
        Rig rig(48000.0, 2048, /*controllerAdvances*/ false);
        FullHandler h;
        h.engineClock = engineAdvances ? &rig.control : nullptr;
        std::int64_t rendered = 0;
        for (const std::size_t n : plan) {
            rig.call(h, n, nullptr, nullptr);
            rendered += static_cast<std::int64_t>(n);
            CHECK(rig.cell.position() == rendered);
            CHECK(rig.control.position() == (engineAdvances ? rendered : 0));
        }
        CHECK(rendered == kScriptLength);
        // The output-less call advances nothing.
        rig.call(h, 512, nullptr, nullptr, /*withOutputs*/ false);
        CHECK(rig.cell.position() == rendered);
    }
}

// =====================================================================================================================
// 9-10. THREADING (deterministic interleaving): requestStateLoaded drops a pending value and pushes once;
//       requestParamPush pushes once and keeps it
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_StateLoadRequestDropsAndPushesOnce", "[shared][block-slicer][threading]") {
    Rig rig(44100.0);
    MinimalHandler h;
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(2);
    changes.add(1, 100, 0.75);
    rig.call(h, 300, &changes, nullptr);  // call 1: the point waits for the cell tick at 512
    CHECK(countOf(h.log, Act::Param) == 0u);
    std::vector<std::pair<ParamID, double>> seen;
    rig.slicer->readPending([&](ParamID id, double v) { seen.emplace_back(id, v); });
    REQUIRE(seen.size() == 1u);

    SECTION("raised between calls") {
        rig.slicer->requestStateLoaded();  // the message thread's setState
        h.log.clear();
        rig.call(h, 512, nullptr, nullptr);  // call 2
        REQUIRE(h.log.size() == 2u);
        CHECK((h.log[0].act == Act::Delivered && h.log[0].pos == 300));
        CHECK(h.log[1].act == Act::Render);
        CHECK(countOf(h.log, Act::Param) == 0u);
    }

    SECTION("raised inside a call: dropped before the next curve delivery, one push") {
        h.policy = [](ParamID id) { return id == 2 ? AutomationPolicy::Discrete : AutomationPolicy::Continuous; };
        h.onRender = [&](std::size_t offset, std::size_t) {
            if (offset == 0) rig.slicer->requestStateLoaded();
        };
        Krate::TestSupport::ProcessAllocationDetail::Changes step(2);
        step.add(2, 100, 1.0);  // absolute 400
        h.log.clear();
        rig.call(h, 512, &step, nullptr);
        CHECK(countOf(h.log, Act::Param) == 1u);  // the step only: the pending 0.75 is not delivered at 399
        CHECK(countOf(h.log, Act::Delivered) == 1u);
        const auto at = entriesAt(h.log, 400);
        REQUIRE(at.size() == 2u);
        CHECK((at[0].act == Act::Param && at[0].id == 2u));
        CHECK(at[1].act == Act::Delivered);
    }

    seen.clear();
    rig.slicer->readPending([&](ParamID id, double v) { seen.emplace_back(id, v); });
    CHECK(seen.empty());
}

TEST_CASE("HostBlockSlicer_ParamPushRequestKeepsPending", "[shared][block-slicer][threading]") {
    Rig rig(44100.0);
    MinimalHandler h;
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(2);
    changes.add(1, 100, 0.75);
    rig.call(h, 300, &changes, nullptr);
    rig.slicer->requestParamPush();
    h.log.clear();
    rig.call(h, 512, nullptr, nullptr);
    const auto noRenders = withoutRenders(h.log);
    REQUIRE(noRenders.size() == 3u);
    CHECK((noRenders[0].act == Act::Delivered && noRenders[0].pos == 300));
    CHECK((noRenders[1].act == Act::Param && noRenders[1].pos == 512 && noRenders[1].value == 0.75));
    CHECK((noRenders[2].act == Act::Delivered && noRenders[2].pos == 512));
}

// =====================================================================================================================
// 11. Migration: BlockStart values, then onCallStart, then the events of offset 0, also in a zero-length call;
//     eventsAtCallStart hands every event over before the first render
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_OnCallStartOrder", "[shared][block-slicer]") {
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(4);
    changes.add(1, 0, 0.1);
    changes.add(1, 200, 0.5);
    changes.add(2, 300, 0.9);
    Krate::Test::EventList events;
    events.addNoteOn(60, 0.8f, 0);
    events.addNoteOn(64, 0.8f, 100);

    Rig rig(44100.0);
    FullHandler h;
    h.cutEvery = 0;
    h.alwaysWantCell = false;
    h.alwaysWantControlTick = false;
    h.policy = [](ParamID) { return AutomationPolicy::BlockStart; };
    rig.call(h, 64, nullptr, nullptr);  // takes the activation snap, so the calls below show only the call frame
    h.log.clear();

    const auto checkHead = [](const std::vector<LogEntry>& log) {
        REQUIRE(log.size() >= 6u);
        CHECK((log[0].act == Act::Param && log[0].id == 1u && log[0].value == 0.5 &&
               log[0].policy == static_cast<int>(AutomationPolicy::BlockStart)));
        CHECK((log[1].act == Act::Param && log[1].id == 2u && log[1].value == 0.9));
        CHECK((log[2].act == Act::Delivered && log[2].pos == log[0].pos));
        CHECK(log[3].act == Act::CallStart);
        CHECK((log[4].act == Act::Event && log[4].value == 60.0));
    };

    SECTION("rendering call") {
        rig.call(h, 512, &changes, &events);
        checkHead(h.log);
        CHECK(h.log[3].id == 512u);
        REQUIRE(h.log.size() == 8u);
        CHECK((h.log[5].act == Act::Render && h.log[5].id == 100u));
        CHECK((h.log[6].act == Act::Event && h.log[6].value == 64.0));
        CHECK((h.log[7].act == Act::Render && h.log[7].pos == 164));
    }
    SECTION("zero-length call") {
        rig.call(h, 0, &changes, &events);
        checkHead(h.log);
        CHECK(h.log[3].id == 0u);
        REQUIRE(h.log.size() == 6u);
        CHECK((h.log[5].act == Act::Event && h.log[5].value == 64.0));
    }
    SECTION("eventsAtCallStart") {
        rig.call(h, 512, &changes, &events, true, SliceOptions{.eventsAtCallStart = true});
        checkHead(h.log);
        REQUIRE(h.log.size() == 7u);
        CHECK((h.log[5].act == Act::Event && h.log[5].value == 64.0));
        CHECK((h.log[6].act == Act::Render && h.log[6].pos == 64 && h.log[6].id == 512u));
    }
}

// =====================================================================================================================
// 12. renderAtItems: one slice sub-sliced at generated items
// =====================================================================================================================

TEST_CASE("RenderAtItems_SubSlicesAtItems", "[shared][block-slicer]") {
    struct Item {
        int32 sampleOffset;
        int tag;
    };
    const std::array<Item, 5> items{{{.sampleOffset = 0, .tag = 1},
                                     {.sampleOffset = 0, .tag = 2},
                                     {.sampleOffset = 10, .tag = 3},
                                     {.sampleOffset = 300, .tag = 4},
                                     {.sampleOffset = 600, .tag = 5}}};
    std::vector<std::string> log;
    const auto apply = [&](const Item& it) { log.push_back("apply " + std::to_string(it.tag)); };
    const auto render = [&](std::size_t offset, std::size_t n) {
        log.push_back("render " + std::to_string(offset) + " " + std::to_string(n));
    };
    Krate::Plugins::renderAtItems(std::span<const Item>(items), 512, apply, render);
    const std::vector<std::string> expected{"apply 1",        "apply 2", "render 0 10",  "apply 3",
                                            "render 10 290",  "apply 4", "render 300 211", "apply 5",
                                            "render 511 1"};
    CHECK(log == expected);

    log.clear();
    Krate::Plugins::renderAtItems(std::span<const Item>(items), 0, apply, render);
    const std::vector<std::string> expectedZero{"apply 1", "apply 2", "apply 3", "apply 4", "apply 5"};
    CHECK(log == expectedZero);

    log.clear();
    Krate::Plugins::renderAtItems(std::span<const Item>(), 64, apply, render);
    CHECK(log == std::vector<std::string>{"render 0 64"});
}

// =====================================================================================================================
// 13. flushPending and readPending
// =====================================================================================================================

TEST_CASE("HostBlockSlicer_FlushAndReadPending", "[shared][block-slicer]") {
    Rig rig(44100.0);
    MinimalHandler h;
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(2);
    changes.add(1, 100, 0.75);
    rig.call(h, 300, &changes, nullptr);

    std::vector<std::pair<ParamID, double>> seen;
    rig.slicer->readPending([&](ParamID id, double v) { seen.emplace_back(id, v); });
    REQUIRE(seen.size() == 1u);
    CHECK(seen[0].first == 1u);
    CHECK(seen[0].second == 0.75);

    h.log.clear();
    rig.slicer->flushPending(h);  // setActive(false): no process() runs
    REQUIRE(h.log.size() == 2u);
    CHECK((h.log[0].act == Act::Param && h.log[0].id == 1u && h.log[0].value == 0.75));
    CHECK(h.log[1].act == Act::Delivered);

    seen.clear();
    rig.slicer->readPending([&](ParamID id, double v) { seen.emplace_back(id, v); });
    CHECK(seen.empty());
    h.log.clear();
    rig.slicer->flushPending(h);
    CHECK(h.log.empty());
}

TEST_CASE("HostBlockSlicer_FlushAfterZeroLengthCall", "[shared][block-slicer]") {
    // A zero-length call's Continuous point waits for the next call's start (rule 6); setActive(false) before that
    // call delivers the point's value, not the empty hold (0) under it
    Rig rig(44100.0);
    MinimalHandler h;
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(2);
    changes.add(1, 0, 0.75);
    rig.call(h, 0, &changes, nullptr);

    h.log.clear();
    rig.slicer->flushPending(h);
    REQUIRE(h.log.size() == 2u);
    CHECK((h.log[0].act == Act::Param && h.log[0].id == 1u && h.log[0].value == 0.75));
    CHECK(h.log[1].act == Act::Delivered);

    // The flushed value anchors the next curve: a later point ramps from it
    h.log.clear();
    changes.clear();
    changes.add(1, 300, 0.25);
    rig.call(h, 512, &changes, nullptr);
    bool rampFromFlushed = false;
    for (const auto& e : h.log) {
        if (e.act == Act::Param && e.id == 1u) {
            CHECK(e.value <= 0.75);
            CHECK(e.value >= 0.25);
            rampFromFlushed = rampFromFlushed || e.value > 0.25;
        }
    }
    CHECK(rampFromFlushed);
}

TEST_CASE("HostBlockSlicer_FlushHonoursStateLoadRequest", "[shared][block-slicer][threading]") {
    // Block-rate T3.40 (T3.3's note, design 2.3 "A state load"): a host point that was waiting never overwrites a
    // state loaded after it. setState's request is raised, then setActive / setupProcessing flushes before any call
    // takes the request: the flush delivers nothing, and the next call still pushes once.
    Rig rig(44100.0);
    MinimalHandler h;
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(2);
    changes.add(1, 0, 0.75);
    rig.call(h, 0, &changes, nullptr);  // a parameter-only call: the value waits for the next call's start
    h.log.clear();

    rig.slicer->requestStateLoaded();  // the message thread's setState
    rig.slicer->flushPending(h);       // no process() runs
    CHECK(h.log.empty());
    std::vector<std::pair<ParamID, double>> seen;
    rig.slicer->readPending([&](ParamID id, double v) { seen.emplace_back(id, v); });
    CHECK(seen.empty());  // getState no longer lays the dropped value over the loaded state

    rig.call(h, 64, nullptr, nullptr);
    std::size_t pushes = 0;
    for (const auto& e : h.log) {
        CHECK(e.act != Act::Param);
        pushes += e.act == Act::Delivered ? 1u : 0u;
    }
    CHECK(pushes == 1u);  // the request still pushes the loaded state once
}

TEST_CASE("BlockSlicer_StateLoadBeatsPendingValues", "[shared][block-slicer][threading]") {
    // Block-rate T3.42 (design 2.3 "A state load": the load wins): a getState right after setState, before the next
    // process() takes the request, lays no pending host value over the state just loaded.
    const auto pendingOf = [](const Slicer& slicer) {
        std::vector<std::pair<ParamID, double>> seen;
        slicer.readPending([&](ParamID id, double v) { seen.emplace_back(id, v); });
        return seen;
    };
    for (const std::size_t firstLength : {std::size_t{0}, std::size_t{300}}) {
        INFO("the value was left pending by a call of " << firstLength << " samples");
        Rig rig(44100.0);
        MinimalHandler h;
        Krate::TestSupport::ProcessAllocationDetail::Changes changes(2);
        changes.add(1, 100, 0.75);
        rig.call(h, firstLength, &changes, nullptr);  // the value waits for the next call's start / the tick at 512
        REQUIRE(pendingOf(*rig.slicer).size() == 1u);

        rig.slicer->requestStateLoaded();  // the message thread's setState
        CHECK(pendingOf(*rig.slicer).empty());  // its getState: the loaded state stands
        CHECK(pendingOf(*rig.slicer).empty());  // read twice: reading consumes nothing

        h.log.clear();
        rig.call(h, 512, nullptr, nullptr);  // the request is taken: the value is dropped, one push
        CHECK(countOf(h.log, Act::Param) == 0u);
        CHECK(countOf(h.log, Act::Delivered) == 1u);
        CHECK(pendingOf(*rig.slicer).empty());

        // Non-vacuity: once the request is taken, a new pending value is read again
        changes.clear();
        changes.add(1, 0, 0.25);
        rig.call(h, 0, &changes, nullptr);
        const auto after = pendingOf(*rig.slicer);
        REQUIRE(after.size() == 1u);
        CHECK((after[0].first == 1u && after[0].second == 0.25));
    }
}

namespace {

/// BlockAutomation as renderSliced drives it, with dropPending observed: what a getState on another thread reads at
/// that instant (HostBlockSlicer::readPending: nothing while the state-load request is set, else the pending values).
class DropObservingAutomation : public Krate::Plugins::BlockAutomation<16, 4096> {
public:
    std::atomic<bool>* request = nullptr;
    std::size_t drops = 0;
    std::size_t visibleBeforeDrop = 0;
    std::size_t visibleAfterDrop = 0;

    void dropPending() noexcept {
        ++drops;
        visibleBeforeDrop += visibleToGetState();
        BlockAutomation::dropPending();
        visibleAfterDrop += visibleToGetState();
    }

private:
    [[nodiscard]] std::size_t visibleToGetState() const noexcept {
        if (request->load(std::memory_order_acquire)) {
            return 0;
        }
        std::size_t n = 0;
        readPending([&n](Steinberg::Vst::ParamID /*id*/, double /*value*/) { ++n; });
        return n;
    }
};

}  // namespace

TEST_CASE("BlockSlicer_StateLoadDropsPendingBeforeClearingRequest", "[shared][block-slicer][threading]") {
    // Block-rate T4.12: renderSliced drops the pending values BEFORE it clears the state-load request, so a getState on
    // another thread, at any instant of the hand-over, sees either the request or no pending value: never the dropped
    // values laid over the state just loaded. HostBlockSlicer::run (step 1 and its zero-length path) keeps the same
    // order; it holds a BlockAutomation of its own, so this case drives renderSliced, whose automation is a parameter.
    ControlClock cell;
    cell.prepare(ControlClock::referenceTime(512, 44100.0));
    const SliceClocks clocks{.cell = SliceClock{.clock = &cell, .slicerAdvances = true}};
    Krate::Plugins::BlockEventCursor<> cursor;
    Krate::Plugins::HostTransport transport;
    auto automation = std::make_unique<DropObservingAutomation>();
    std::atomic<bool> request{false};
    automation->request = &request;
    MinimalHandler h;
    const auto policyOf = [&h](ParamID id) { return h.policyOf(id); };
    Steinberg::Vst::ProcessContext pc{};
    pc.sampleRate = 44100.0;

    // A Continuous point at 100 of a 300-sample call waits for the cell tick at 512.
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(2);
    changes.add(1, 100, 0.75);
    transport.begin(&pc, 44100.0, 300);
    cursor.begin(nullptr, 300);
    automation->begin(&changes, 300, policyOf);
    Krate::Plugins::renderSliced(300, cursor, *automation, clocks, transport, h);
    automation->end();
    std::size_t pending = 0;
    automation->readPending([&pending](ParamID /*id*/, double /*value*/) { ++pending; });
    REQUIRE(pending == 1u);

    request.store(true, std::memory_order_release);  // the message thread's setState
    h.log.clear();
    transport.begin(&pc, 44100.0, 512);
    cursor.begin(nullptr, 512);
    automation->begin(nullptr, 512, policyOf);
    Krate::Plugins::renderSliced(512, cursor, *automation, clocks, transport, h,
                                 Krate::Plugins::SliceCall{.absoluteStart = 300, .stateLoadRequest = &request});
    automation->end();
    CHECK(automation->drops == 1u);
    CHECK(automation->visibleBeforeDrop == 0u);  // the request still stands while the values are dropped
    CHECK(automation->visibleAfterDrop == 0u);
    CHECK_FALSE(request.load(std::memory_order_acquire));  // taken
    CHECK(countOf(h.log, Act::Param) == 0u);                // the dropped value never reaches the handler
    CHECK(countOf(h.log, Act::Delivered) == 1u);            // the load's one push
}

TEST_CASE("HostBlockSlicer_CarriedValueBeatsLaterStep", "[shared][block-slicer]") {
    // Block-rate T3.40 (ruling T3.3 (a)): through run(), a curve value a parameter-only call left pending is delivered
    // before the step at offset 0 of the next call, and that call's own point of the same ID after the step.
    for (const std::size_t secondLength : {std::size_t{0}, std::size_t{512}}) {
        Rig rig(44100.0);
        MinimalHandler h;
        h.policy = scriptPolicy;  // 1 Continuous, 4 Discrete
        Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
        c1.add(1, 0, 0.3);
        rig.call(h, 0, &c1, nullptr);
        Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
        c2.add(4, 0, 1.0);
        c2.add(1, 0, 0.6);
        rig.call(h, secondLength, &c2, nullptr);
        rig.call(h, 512, nullptr, nullptr);
        std::vector<std::pair<ParamID, double>> params;
        for (const auto& e : h.log) {
            if (e.act == Act::Param) params.emplace_back(e.id, e.value);
        }
        INFO("second call " << secondLength << " samples, " << params.size() << " values");
        REQUIRE(params.size() == 3u);
        CHECK((params[0].first == 1u && params[0].second == 0.3));
        CHECK((params[1].first == 4u && params[1].second == 1.0));
        CHECK((params[2].first == 1u && params[2].second == 0.6));
    }
}

// =====================================================================================================================
// 14. THREADING stress: requests and readPending from a second thread while the audio thread runs (TSan lane)
// =====================================================================================================================

namespace {

class StressHandler {
public:
    explicit StressHandler(const std::atomic<std::uint64_t>& gen) : gen_(&gen) {}
    // Controller: every point a step, so every delivered value is one the script sent (no interpolation).
    [[nodiscard]] static AutomationPolicy policyOf(ParamID /*id*/) { return AutomationPolicy::Controller; }
    void onParam(ParamID id, double v, AutomationPolicy /*policy*/) {
        if (id < 1 || id > 3 || (v != kSets[id - 1][0] && v != kSets[id - 1][1])) ++badValues;
    }
    void onParamsDelivered(std::size_t /*offset*/) {
        ++pushes;
        seenGen = gen_->load(std::memory_order_acquire);
    }
    void onEvent(const Event& /*e*/) {}
    void render(std::size_t /*offset*/, std::size_t n, const BlockContext& /*ctx*/) { rendered += n; }
    void beginCall(std::int64_t /*abs*/) {}

    // Disjoint value sets per ID, each exact in float: a pair whose value is not its ID's would be a torn pair.
    static constexpr std::array<std::array<double, 2>, 3> kSets{{{0.125, 0.25}, {0.5, 0.625}, {0.75, 0.875}}};
    std::uint64_t pushes = 0;
    std::uint64_t seenGen = 0;
    std::uint64_t badValues = 0;
    std::size_t rendered = 0;

private:
    const std::atomic<std::uint64_t>* gen_;
};

}  // namespace

TEST_CASE("HostBlockSlicer_RequestsFromSecondThread", "[shared][block-slicer][threading]") {
    Rig rig(48000.0);
    std::atomic<std::uint64_t> gen{0};
    std::atomic<bool> stop{false};
    std::atomic<std::uint64_t> pairsSeen{0};
    std::atomic<std::uint64_t> badPairs{0};
    std::atomic<bool> readOnly{false};  // the final phase: the message thread only reads (T4.12)
    std::atomic<bool> quiet{false};     // it has seen readOnly and sends no more requests
    StressHandler h(gen);
    Slicer& slicer = *rig.slicer;

    std::thread messageThread([&] {
        std::uint64_t i = 0;
        while (!stop.load(std::memory_order_acquire)) {
            if (readOnly.load(std::memory_order_acquire)) {
                quiet.store(true, std::memory_order_release);
            } else if ((i % 2) == 0) {
                gen.fetch_add(1, std::memory_order_acq_rel);  // the state a setState stored
                slicer.requestStateLoaded();
            } else {
                slicer.requestParamPush();
            }
            slicer.readPending([&](ParamID id, double v) {
                pairsSeen.fetch_add(1, std::memory_order_relaxed);
                if (id < 1 || id > 3 ||
                    (v != StressHandler::kSets[id - 1][0] && v != StressHandler::kSets[id - 1][1])) {
                    badPairs.fetch_add(1, std::memory_order_relaxed);
                }
            });
            ++i;
            std::this_thread::yield();
        }
    });

    Krate::TestSupport::ProcessAllocationDetail::Changes changes(3);
    for (int i = 0; i < 20000; ++i) {
        changes.clear();
        const auto id = static_cast<ParamID>(1 + (i % 3));
        changes.add(id, i % 64, StressHandler::kSets[id - 1][static_cast<std::size_t>((i / 3) % 2)]);
        rig.call(h, (i % 5) == 0 ? 0 : 64, &changes, nullptr);
    }
    // A state-load request the message thread sent after the last call would hide every pending value from it
    // (readPending, T3.42): it stops requesting, and a call takes whatever request is left.
    readOnly.store(true, std::memory_order_release);
    const auto quietDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!quiet.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < quietDeadline) {
        std::this_thread::yield();
    }
    rig.call(h, 0, nullptr, nullptr);
    // Keep a value pending until the reader has seen a pair (a zero-length call never ticks).
    changes.clear();
    changes.add(1, 0, 0.25);
    rig.call(h, 0, &changes, nullptr);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (pairsSeen.load(std::memory_order_relaxed) == 0 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }
    stop.store(true, std::memory_order_release);
    messageThread.join();

    // Every pushed state is accounted for: the push after the last request saw the last state.
    const std::uint64_t finalGen = gen.load();
    rig.call(h, 64, nullptr, nullptr);
    CHECK(finalGen > 0u);
    CHECK(h.seenGen == finalGen);
    CHECK(h.pushes > 0u);
    CHECK(h.badValues == 0u);
    CHECK(pairsSeen.load() > 0u);
    CHECK(badPairs.load() == 0u);
    CHECK(h.rendered == 16000u * 64u + 64u);
}

// =====================================================================================================================
// 15. No allocation on any kind of call after prepare()
// =====================================================================================================================

namespace {

class CountingHandler {
public:
    AutomationPolicy forced = AutomationPolicy::Continuous;
    bool useForced = false;
    std::size_t count = 0;
    [[nodiscard]] AutomationPolicy policyOf(ParamID id) const {
        if (useForced) return forced;
        return scriptPolicy(id);
    }
    void onParam(ParamID, double, AutomationPolicy) { ++count; }
    void onParamsDelivered(std::size_t) { ++count; }
    void onEvent(const Event&) { ++count; }
    void render(std::size_t, std::size_t, const BlockContext&) { ++count; }
    void onCell(std::size_t) { ++count; }
    void onControlTick(std::size_t) { ++count; }
    [[nodiscard]] static bool wantsControlTick() { return true; }
    [[nodiscard]] static bool cutsRender(const Event& e) { return e.type != Event::kNoteExpressionValueEvent; }
    [[nodiscard]] static std::size_t nextCut(std::size_t from) { return from + 333; }
    void onCut(std::size_t) { ++count; }
    void snapToParameters() { ++count; }
    void onCallStart(std::size_t, const BlockContext&) { ++count; }
    void beginCall(std::int64_t) {}
};

}  // namespace

TEST_CASE("HostBlockSlicer_AllocatesNothing", "[shared][block-slicer]") {
    Rig rig(96000.0);
    CountingHandler h;
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(8);
    for (ParamID id = 1; id <= 6; ++id) {
        changes.add(id, 0, 0.2);
        changes.add(id, 100, 0.8);
        changes.add(id, 300, 0.1);
    }
    Krate::TestSupport::ProcessAllocationDetail::Events events(2100);
    events.noteOn(60, 0.8f, 10);
    events.noteOn(64, 0.8f, 250);
    for (int k = 0; k < 2000; ++k) {
        Event e = expression(0.5);
        e.sampleOffset = k % 512;
        events.addEvent(e);
    }
    events.noteOff(60, 400);
    struct Item {
        int32 sampleOffset;
    };
    const std::array<Item, 3> items{{{.sampleOffset = 0}, {.sampleOffset = 7}, {.sampleOffset = 7}}};

    std::size_t allocs = 0;
    {
        TestHelpers::AllocationScope scope;
        rig.call(h, 512, &changes, &events);                        // rendering
        rig.call(h, 0, &changes, &events);                          // zero-length
        rig.call(h, 512, &changes, &events, /*withOutputs*/ false);  // no usable output
        rig.slicer->requestStateLoaded();
        rig.slicer->requestParamPush();
        rig.call(h, 8192, &changes, &events);
        rig.slicer->readPending([&](ParamID, double) { ++h.count; });
        rig.slicer->flushPending(h);
        h.useForced = true;
        h.forced = AutomationPolicy::BlockStart;
        rig.call(h, 1, &changes, &events, true, SliceOptions{.eventsAtCallStart = true});
        rig.call(h, 0, &changes, &events, true, SliceOptions{.eventsAtCallStart = true});
        rig.call(h, 64, nullptr, nullptr, false, SliceOptions{.needsAudioOut = false});
        Krate::Plugins::renderAtItems(std::span<const Item>(items), 64, [&](const Item&) { ++h.count; },
                                      [&](std::size_t, std::size_t) { ++h.count; });
        (*rig.slicer).reset();
        allocs = scope.getAllocationCount();
    }
    REQUIRE(allocs == 0u);
    CHECK(h.count > 0u);
    CHECK(rig.badResults == 0u);

    // Non-vacuity: the detector counts in this binary.
    std::size_t probe = 0;
    {
        TestHelpers::AllocationScope scope;
        TestHelpers::allocateObservably();
        probe = scope.getAllocationCount();
    }
    CHECK(probe > 0u);
}

// =====================================================================================================================
// AutomationPolicy::ContinuousFine (ruling "T3.20 (3)", 2026-12-05): the host curve, linear between its points as
// Continuous, delivered at every fine control tick. The values depend on the curve alone, never on the host's blocks.
// =====================================================================================================================

TEST_CASE("BlockSlicer_ContinuousFineIsBlockInvariant", "[shared][block-slicer]") {
    constexpr std::int64_t kLength = 10000;
    constexpr std::int64_t kTick = 64;  // the Rig's controller clock
    Script script;
    script.ramps = {ScriptRamp{.p0 = 1000, .p1 = 9000, .id = 1, .held = 0.2, .from = 0.2, .to = 0.8}};
    const ScriptRamp ramp = script.ramps[0];

    const auto run = [&script](double fs, const std::vector<std::size_t>& sizes, HostModel model) {
        Rig rig(fs);
        ScriptHost host(script, model);
        Krate::TestSupport::ProcessAllocationDetail::Changes changes(8);
        Krate::Test::EventList events;
        MinimalHandler h;  // no onControlTick: only the pending ContinuousFine curve stops a slice at a fine tick
        h.policy = [](ParamID) { return AutomationPolicy::ContinuousFine; };
        std::int64_t s = 0;
        for (const std::size_t n : sizes) {
            host.fill(changes, events, s, n);
            rig.call(h, n, &changes, &events);
            s += static_cast<std::int64_t>(n);
        }
        std::vector<LogEntry> params;
        for (const auto& e : h.log) {
            if (e.act == Act::Param) params.push_back(e);
        }
        return params;
    };

    // The linear curve at every fine tick from the first point (999 or 1000) to the first tick at or after the last.
    std::vector<LogEntry> expected;
    for (std::int64_t t = kTick * 16; t <= kTick * 141; t += kTick) {
        expected.push_back({.pos = t,
                            .act = Act::Param,
                            .id = 1,
                            .value = ramp.at(t),
                            .policy = static_cast<int>(AutomationPolicy::ContinuousFine)});
    }
    REQUIRE(expected.front().pos == 1024);
    REQUIRE(expected.back().pos == 9024);  // the first tick after the last point (9000): the held 0.8

    const auto varying = varyingPlan(kLength);
    const std::vector<Plan> plans = {
        {.name = "512", .sizes = fixedPlan(512, kLength)},
        {.name = "1", .sizes = fixedPlan(1, kLength)},
        {.name = "64", .sizes = fixedPlan(64, kLength)},
        {.name = "4096", .sizes = fixedPlan(4096, kLength)},
        {.name = "varying", .sizes = varying},
        {.name = "varying+zero", .sizes = withZeroCalls(varying, kZeroCallPositions)},
    };
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        for (const HostModel model : {HostModel::BlockEdgeKnots, HostModel::OneKnotPerBlock}) {
            for (const Plan& plan : plans) {
                INFO("fs " << fs << (model == HostModel::BlockEdgeKnots ? " BlockEdgeKnots" : " OneKnotPerBlock")
                           << " plan " << plan.name);
                const auto got = run(fs, plan.sizes, model);
                const auto d = firstDifference(expected, got);
                INFO("expected " << describe(expected, d) << " got " << describe(got, d) << " (" << got.size()
                                 << " deliveries, " << expected.size() << " expected)");
                CHECK(d == -1);
            }
        }
    }
}
