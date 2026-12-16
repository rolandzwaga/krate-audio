// ==============================================================================
// Krate::Plugins::BlockAutomation - unit tests (block-rate audit T2.3, design 2.3)
// ==============================================================================
// Tests for: plugins/shared/src/processor/block_automation.h, the shared
// parameter-queue reader that replaces the nine last-point readers (BR-125,
// BR-144) and the two sustain-pedal collectors (BR-111).
//
// The Driver below emulates the slicer (design 2.4) for this object alone: for
// each host call of a plan it calls begin(), walks the call's samples and, at
// every position p it stops at (a step offset, a reference-cell tick, a
// controller tick), runs in the slicer's order:
//   1. deliverPendingBefore(p) when a Discrete or Trigger point is due at p;
//   2. popDueSteps(p, /*pedalPass*/false);
//   3. deliverCurves(Continuous, p) at a cell tick, deliverCurves(Controller, p)
//      at a controller tick (interval 64);
//   6. popDueSteps(p, /*pedalPass*/true);
// then end(). A zero-length call runs 1, 2 and 6 at offset 0. Every delivery
// is recorded as (absolute position, id, value, policy).
//
// The Host below delivers a script the way block_rate_probe.h does (design
// section 7): a step on a Continuous ID as two points (the held value one sample
// earlier, then the new value); a ramp under BlockEdgeKnots (a knot at the first
// and the last sample of every covered block plus its two ends) or
// OneKnotPerBlock (one knot at the last sample of every covered block plus its
// two ends), and, for the R21 measurement only, OnePointAtBlockStart (one point
// per covered block at offset 0); a zero-length call carries the steps due at
// its position.
//
// ALLOCATION READING FORM: the count is read from the LIVE detector singleton
// INSIDE the scope and REQUIREd after it closes. This TU must NOT include
// <allocation_operator_overrides.h>; test_allocation_detector.cpp owns them.
// Non-finite inputs are built from bit patterns through a volatile sink (the
// macOS leg builds with -ffast-math).
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "processor/block_automation.h"

#include <allocation_detector.h>
#include <test_helpers/process_allocation_probe.h>

#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::Plugins::AutomationPolicy;
using Krate::Plugins::BlockAutomation;
using Krate::Plugins::CurveConvention;
using Steinberg::int32;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;

namespace {

constexpr double kMargin = 1e-12;

// ---- A file-local vector-backed fake for queues with more than 16 points --------------------------------------------

class BlockAutomationTestQueue final : public Steinberg::Vst::IParamValueQueue {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return static_cast<int32>(points.size()); }
    Steinberg::tresult PLUGIN_API getPoint(int32 index, int32& offset, ParamValue& value) override {
        if (failReads || index < 0 || index >= getPointCount()) {
            return Steinberg::kResultFalse;
        }
        offset = points[static_cast<std::size_t>(index)].first;
        value = points[static_cast<std::size_t>(index)].second;
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API addPoint(int32 offset, ParamValue value, int32& index) override {
        index = getPointCount();
        points.emplace_back(offset, value);
        return Steinberg::kResultTrue;
    }

    ParamID id = 0;
    bool failReads = false;
    std::vector<std::pair<int32, ParamValue>> points;
};

class BlockAutomationTestChanges final : public Steinberg::Vst::IParameterChanges {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    int32 PLUGIN_API getParameterCount() override { return static_cast<int32>(queues_.size()); }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API getParameterData(int32 index) override {
        return index >= 0 && index < getParameterCount() ? &queues_[static_cast<std::size_t>(index)] : nullptr;
    }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API addParameterData(const ParamID& id, int32& index) override {
        for (std::size_t i = 0; i < queues_.size(); ++i) {
            if (queues_[i].id == id) {
                index = static_cast<int32>(i);
                return &queues_[i];
            }
        }
        index = getParameterCount();
        queues_.emplace_back();
        queues_.back().id = id;
        return &queues_.back();
    }
    void add(ParamID id, int32 offset, double value) {
        int32 index = 0;
        int32 point = 0;
        addParameterData(id, index)->addPoint(offset, value, point);
    }
    void clear() { queues_.clear(); }

private:
    std::vector<BlockAutomationTestQueue> queues_;
};

// ---- Recorder and the slicer emulation -------------------------------------------------------------------------------

struct Rec {
    std::int64_t pos;
    ParamID id;
    double value;
    AutomationPolicy policy;
};

template <class BA>
class Driver {
public:
    Driver(BA& ba, std::int64_t cellInterval, std::int64_t controlInterval = 64)
        : ba_(&ba), cell_(cellInterval), control_(controlInterval) {}

    template <class PolicyOf>
    void call(Steinberg::Vst::IParameterChanges* changes, std::size_t n, const PolicyOf& policyOf) {
        ba_->begin(changes, n, policyOf);
        if (n == 0) {
            if (ba_->stepDue(0)) {
                ba_->deliverPendingBefore(0, recorder(0));
            }
            ba_->popDueSteps(0, false, recorder(0), retargetsFn());
            ba_->popDueSteps(0, true, recorder(0));
        } else {
            std::size_t p = 0;
            while (p < n) {
                at(p);
                std::size_t next = n;
                next = std::min(next, ba_->nextStepOffset(p + 1));
                next = std::min(next, nextTick(p, cell_));
                next = std::min(next, nextTick(p, control_));
                p = next;
            }
        }
        ba_->end();
        start_ += static_cast<std::int64_t>(n);
    }

    std::vector<Rec> rec;
    // T3.43: the adopter's re-target declaration (stepId, entryId); null re-targets nothing (the default).
    bool (*retargets)(ParamID, ParamID) = nullptr;

private:
    [[nodiscard]] auto retargetsFn() const {
        return [fn = retargets](ParamID step, ParamID id) { return fn != nullptr && fn(step, id); };
    }
    auto recorder(std::size_t offset) {
        const std::int64_t pos = start_ + static_cast<std::int64_t>(offset);
        return [this, pos](ParamID id, double v, AutomationPolicy policy) {
            rec.push_back({.pos = pos, .id = id, .value = v, .policy = policy});
        };
    }
    void at(std::size_t p) {
        const std::int64_t abs = start_ + static_cast<std::int64_t>(p);
        if (ba_->stepDue(p)) {
            ba_->deliverPendingBefore(p, recorder(p));
        }
        ba_->popDueSteps(p, false, recorder(p), retargetsFn());
        if (abs % cell_ == 0) {
            ba_->deliverCurves(AutomationPolicy::Continuous, p, recorder(p));
        }
        if (abs % control_ == 0) {
            ba_->deliverCurves(AutomationPolicy::Controller, p, recorder(p));
        }
        ba_->popDueSteps(p, true, recorder(p));
    }
    [[nodiscard]] std::size_t nextTick(std::size_t p, std::int64_t interval) const {
        const std::int64_t abs = start_ + static_cast<std::int64_t>(p);
        return static_cast<std::size_t>((abs / interval + 1) * interval - start_);
    }

    BA* ba_;
    std::int64_t cell_;
    std::int64_t control_;
    std::int64_t start_ = 0;
};

// ---- Script and host models --------------------------------------------------------------------------------------------

enum class HostModel : std::uint8_t { BlockEdgeKnots, OneKnotPerBlock, OnePointAtBlockStart };

const char* modelName(HostModel m) {
    switch (m) {
        case HostModel::BlockEdgeKnots: return "BlockEdgeKnots";
        case HostModel::OneKnotPerBlock: return "OneKnotPerBlock";
        case HostModel::OnePointAtBlockStart: return "OnePointAtBlockStart";
    }
    return "?";
}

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

struct Script {
    std::vector<ScriptStep> steps;  // sorted by position (stable)
    std::vector<ScriptRamp> ramps;
    std::int64_t length = 0;
};

/// A lone point (a Controller message, a Discrete or Trigger step, an initial value).
ScriptStep stepAt(std::int64_t pos, ParamID id, double value) {
    return {.pos = pos, .id = id, .value = value, .twoPoint = false, .held = 0.0};
}
/// A step on a Continuous ID: the held value one sample earlier, then the new value.
ScriptStep twoPointStepAt(std::int64_t pos, ParamID id, double held, double value) {
    return {.pos = pos, .id = id, .value = value, .twoPoint = true, .held = held};
}
ScriptRamp rampOf(std::int64_t p0, std::int64_t p1, ParamID id, double held, double from, double to) {
    return {.p0 = p0, .p1 = p1, .id = id, .held = held, .from = from, .to = to};
}

/// Fills each call's changes from the script, as block_rate_probe.h does.
class Host {
public:
    Host(const Script& script, HostModel model) : script_(&script), model_(model) {}

    void fill(BlockAutomationTestChanges& changes, std::int64_t s, std::size_t n) {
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
        if (n > 0) {
            const std::int64_t e = s + static_cast<std::int64_t>(n) - 1;
            for (const auto& rp : script_->ramps) {
                if (rp.p1 < s || rp.p0 > e) continue;
                if (model_ == HostModel::OnePointAtBlockStart) {
                    push(rp.id, 0, s < rp.p0 ? rp.held : rp.at(s));
                    continue;
                }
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
        } else {
            while (stepNext_ < steps.size() && steps[stepNext_].pos <= s) {
                const auto& st = steps[stepNext_++];
                push(st.id, 0, st.value);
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

/// Log-uniform 1..2048 (fixed seed); with zero-length calls inserted before every second call.
std::vector<std::size_t> varyingPlan(std::int64_t length, bool withZero) {
    std::mt19937 rng(0xB10C5EEDu);
    std::uniform_real_distribution<double> u(0.0, std::log(2048.0));
    std::vector<std::size_t> plan;
    std::int64_t left = length;
    int k = 0;
    while (left > 0) {
        auto n = static_cast<std::int64_t>(std::llround(std::exp(u(rng))));
        n = std::clamp<std::int64_t>(n, 1, std::min<std::int64_t>(left, 2048));
        if (withZero && (k++ % 2) == 0) {
            plan.push_back(0);
        }
        plan.push_back(static_cast<std::size_t>(n));
        left -= n;
    }
    return plan;
}

template <class BA, class PolicyOf>
std::vector<Rec> runPlan(const Script& script, HostModel model, const std::vector<std::size_t>& plan,
                         std::int64_t cellInterval, PolicyOf policyOf,
                         bool (*retargets)(ParamID, ParamID) = nullptr) {
    auto ba = std::make_unique<BA>();
    Driver<BA> driver(*ba, cellInterval);
    driver.retargets = retargets;
    Host host(script, model);
    BlockAutomationTestChanges changes;
    std::int64_t s = 0;
    for (const std::size_t n : plan) {
        host.fill(changes, s, n);
        driver.call(&changes, n, policyOf);
        s += static_cast<std::int64_t>(n);
    }
    return std::move(driver.rec);
}

/// Index of the first delivery that differs (positions, ids and policies exactly, values within kMargin); -1 if none.
long long firstDifference(const std::vector<Rec>& ref, const std::vector<Rec>& got) {
    const std::size_t n = std::min(ref.size(), got.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (ref[i].pos != got[i].pos || ref[i].id != got[i].id || ref[i].policy != got[i].policy ||
            !(got[i].value == Catch::Approx(ref[i].value).margin(kMargin))) {
            return static_cast<long long>(i);
        }
    }
    return ref.size() == got.size() ? -1 : static_cast<long long>(n);
}

std::string describe(const std::vector<Rec>& list, long long i) {
    if (i < 0 || static_cast<std::size_t>(i) >= list.size()) return "(none)";
    const Rec& r = list[static_cast<std::size_t>(i)];
    char buf[160];
    std::snprintf(buf, sizeof(buf), "pos %lld id %u value %.15f policy %d", static_cast<long long>(r.pos),
                  static_cast<unsigned>(r.id), r.value, static_cast<int>(r.policy));
    return buf;
}

double nonFiniteFromBits(std::uint64_t pattern) {
    volatile std::uint64_t sink = pattern;
    return std::bit_cast<double>(static_cast<std::uint64_t>(sink));
}

constexpr auto kAllContinuous = [](ParamID) { return AutomationPolicy::Continuous; };

}  // namespace

// =====================================================================================================================
// 1. lastPointOf, Profundum's function moved verbatim
// =====================================================================================================================

TEST_CASE("BlockAutomation_LastPointOfMatchesProfundum", "[shared][block-automation]") {
    using Krate::Plugins::lastPointOf;
    BlockAutomationTestQueue q;
    ParamValue v = -1.0;

    SECTION("null") { CHECK_FALSE(lastPointOf(nullptr, v)); }
    SECTION("empty") { CHECK_FALSE(lastPointOf(&q, v)); }
    SECTION("failed read") {
        q.points = {{0, 0.3}};
        q.failReads = true;
        CHECK_FALSE(lastPointOf(&q, v));
    }
    SECTION("NaN last point") {
        q.points = {{0, 0.3}, {10, nonFiniteFromBits(0x7FF8000000000000ull)}};
        CHECK_FALSE(lastPointOf(&q, v));
    }
    SECTION("Inf last point") {
        q.points = {{0, 0.3}, {10, nonFiniteFromBits(0x7FF0000000000000ull)}};
        CHECK_FALSE(lastPointOf(&q, v));
    }
    SECTION("-Inf last point") {
        q.points = {{0, 0.3}, {10, nonFiniteFromBits(0xFFF0000000000000ull)}};
        CHECK_FALSE(lastPointOf(&q, v));
    }
    SECTION("above range clamps to 1") {
        q.points = {{0, 0.3}, {10, 1.7}};
        REQUIRE(lastPointOf(&q, v));
        CHECK(v == 1.0);
    }
    SECTION("below range clamps to 0") {
        q.points = {{0, 0.3}, {10, -0.25}};
        REQUIRE(lastPointOf(&q, v));
        CHECK(v == 0.0);
    }
    SECTION("normal: the LAST point") {
        q.points = {{0, 0.1}, {100, 0.6}};
        REQUIRE(lastPointOf(&q, v));
        CHECK(v == 0.6);
    }
}

// =====================================================================================================================
// 2. The same script delivers the same values at the same absolute positions under every cut
// =====================================================================================================================

namespace {

constexpr ParamID kCont1 = 1;
constexpr ParamID kCont2 = 2;
constexpr ParamID kCtrl = 3;
constexpr ParamID kDisc = 4;
constexpr ParamID kTrig = 5;

AutomationPolicy scriptPolicy(ParamID id) {
    switch (id) {
        case kCont1:
        case kCont2: return AutomationPolicy::Continuous;
        case kCtrl: return AutomationPolicy::Controller;
        case kDisc: return AutomationPolicy::Discrete;
        case kTrig: return AutomationPolicy::Trigger;
        default: return AutomationPolicy::Continuous;
    }
}

Script cutInvarianceScript() {
    Script sc;
    sc.length = 16384;
    sc.steps.push_back(stepAt(0, kCont1, 0.2));
    sc.steps.push_back(stepAt(0, kCont2, 0.5));
    sc.steps.push_back(stepAt(0, kCtrl, 0.0));
    sc.steps.push_back(stepAt(0, kDisc, 0.0));
    sc.steps.push_back(twoPointStepAt(1000, kCont1, 0.2, 0.6));  // a step at an offset that is not a block multiple
    for (int k = 0; k < 300; ++k) {                                // a Controller stream of lone points
        sc.steps.push_back(stepAt(13 + (37 * k), kCtrl, static_cast<double>((k * 7919) % 101) / 100.0));
    }
    sc.steps.push_back(stepAt(2500, kDisc, 0.25));  // Discrete steps
    sc.steps.push_back(stepAt(7777, kDisc, 0.75));
    sc.steps.push_back(stepAt(6000, kTrig, 1.0));  // a Trigger pulse
    sc.steps.push_back(stepAt(6010, kTrig, 0.0));
    std::stable_sort(sc.steps.begin(), sc.steps.end(),
                     [](const ScriptStep& a, const ScriptStep& b) { return a.pos < b.pos; });
    sc.ramps.push_back(rampOf(3000, 8000, kCont1, 0.6, 0.4, 0.1));  // a ramp over 5000 samples (jumps from the held 0.6)
    sc.ramps.push_back(rampOf(4321, 9876, kCont2, 0.5, 0.5, 0.9));  // a ramp that starts at the held value
    return sc;
}

}  // namespace

TEST_CASE("BlockAutomation_CurveIsCutInvariant", "[shared][block-automation]") {
    using BA = BlockAutomation<16>;
    const Script script = cutInvarianceScript();

    for (const auto& [rateName, interval] :
         std::vector<std::pair<const char*, std::int64_t>>{{"44.1k", 512}, {"48k", 557}}) {
        for (const HostModel model : {HostModel::BlockEdgeKnots, HostModel::OneKnotPerBlock}) {
            const std::vector<Rec> ref = runPlan<BA>(script, model, fixedPlan(512, script.length), interval,
                                                     scriptPolicy);
            // Non-vacuity: every ID of the script delivers (214 deliveries at 44.1k under either model).
            for (const ParamID id : {kCont1, kCont2, kCtrl, kDisc, kTrig}) {
                INFO("id " << id);
                CHECK(std::any_of(ref.begin(), ref.end(), [id](const Rec& r) { return r.id == id; }));
            }
            REQUIRE(ref.size() > 100u);

            std::vector<std::pair<std::string, std::vector<std::size_t>>> plans;
            for (const std::size_t b : {std::size_t{1}, std::size_t{7}, std::size_t{64}, std::size_t{512},
                                        std::size_t{2048}, std::size_t{8192}}) {
                plans.emplace_back("blocks of " + std::to_string(b), fixedPlan(b, script.length));
            }
            plans.emplace_back("varying", varyingPlan(script.length, false));
            plans.emplace_back("varying+zero", varyingPlan(script.length, true));
            plans.emplace_back("blocks of interval+1",
                               fixedPlan(static_cast<std::size_t>(interval + 1), script.length));

            for (const auto& [planName, plan] : plans) {
                const std::vector<Rec> got = runPlan<BA>(script, model, plan, interval, scriptPolicy);
                const long long diff = firstDifference(ref, got);
                INFO(rateName << " " << modelName(model) << " " << planName << ": " << got.size() << " vs "
                              << ref.size() << " deliveries; first difference at " << diff << ": got "
                              << describe(got, diff) << ", 512 plan " << describe(ref, diff));
                CHECK(got.size() == ref.size());
                CHECK(diff == -1);
            }
        }
    }
}

// =====================================================================================================================
// 3. Ruling R21: both conventions against three host models, a 0 -> 1 ramp over 1 s at 44.1 kHz
// =====================================================================================================================

namespace {

struct R21Result {
    double vs512 = 0.0;
    double vsIdeal = 0.0;
};

/// The delivered value at each cell tick (the last delivery at or before it), NaN-free: ticks before the first
/// delivery are absent.
std::map<std::int64_t, double> tickValues(const std::vector<Rec>& rec, std::int64_t length, std::int64_t interval) {
    std::map<std::int64_t, double> out;
    std::size_t k = 0;
    bool have = false;
    double v = 0.0;
    for (std::int64_t t = 0; t < length; t += interval) {
        while (k < rec.size() && rec[k].pos <= t) {
            v = rec[k++].value;
            have = true;
        }
        if (have) out[t] = v;
    }
    return out;
}

template <CurveConvention kConv>
std::vector<std::pair<std::size_t, R21Result>> measureR21(HostModel model) {
    using BA = BlockAutomation<8, 4096, kConv>;
    constexpr std::int64_t kInterval = 512;
    Script sc;
    sc.length = 57344;
    sc.steps.push_back(stepAt(0, kCont1, 0.0));
    sc.ramps.push_back(rampOf(1000, 1000 + 44100, kCont1, 0.0, 0.0, 1.0));

    const auto ref = tickValues(runPlan<BA>(sc, model, fixedPlan(512, sc.length), kInterval, kAllContinuous),
                                sc.length, kInterval);
    std::vector<std::pair<std::size_t, R21Result>> out;
    for (const std::size_t block : {std::size_t{64}, std::size_t{512}, std::size_t{2048}, std::size_t{8192}}) {
        const auto got = tickValues(runPlan<BA>(sc, model, fixedPlan(block, sc.length), kInterval, kAllContinuous),
                                    sc.length, kInterval);
        R21Result r;
        for (const auto& [t, v] : got) {
            const double ideal = t < sc.ramps[0].p0 ? 0.0 : sc.ramps[0].at(t);
            r.vsIdeal = std::max(r.vsIdeal, std::abs(v - ideal));
            const auto it = ref.find(t);
            if (it != ref.end()) r.vs512 = std::max(r.vs512, std::abs(v - it->second));
        }
        out.emplace_back(block, r);
    }
    return out;
}

}  // namespace

TEST_CASE("BlockAutomation_R21CurveMeasurement", "[shared][block-automation]") {
    for (const HostModel model :
         {HostModel::BlockEdgeKnots, HostModel::OneKnotPerBlock, HostModel::OnePointAtBlockStart}) {
        const auto linear = measureR21<CurveConvention::LinearFromPreviousCall>(model);
        const auto hold = measureR21<CurveConvention::HoldUntilFirstPoint>(model);
        for (const auto& [name, rows] : std::vector<std::pair<const char*, const decltype(linear)*>>{
                 {"LinearFromPreviousCall", &linear}, {"HoldUntilFirstPoint", &hold}}) {
            for (const auto& [block, r] : *rows) {
                char line[200];
                std::snprintf(line, sizeof(line), "R21 | %-22s | %-20s | block %4zu | max dev vs 512 cut %.3e | vs ideal %.3e",
                              name, modelName(model), block, r.vs512, r.vsIdeal);
                WARN(line);
                const bool guaranteed = model == HostModel::BlockEdgeKnots ||
                                        (model == HostModel::OneKnotPerBlock && rows == &linear);
                if (guaranteed) {
                    INFO(line);
                    CHECK(r.vs512 <= kMargin);
                    CHECK(r.vsIdeal <= kMargin);
                }
            }
        }
    }
}

// =====================================================================================================================
// 4-5. Steps at their exact offsets; a Trigger pulse inside one block
// =====================================================================================================================

TEST_CASE("BlockAutomation_StepsAtExactOffsets", "[shared][block-automation]") {
    auto ba = std::make_unique<BlockAutomation<8>>();
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(4);
    changes.add(7, 0, 0.1);
    changes.add(7, 1, 0.2);
    changes.add(7, 300, 0.3);
    changes.add(7, 511, 0.4);
    ba->begin(&changes, 512, [](ParamID) { return AutomationPolicy::Discrete; });

    std::vector<std::pair<std::size_t, double>> got;
    std::size_t cursor = 0;
    std::vector<std::size_t> walk;
    while ((cursor = ba->nextStepOffset(cursor)) < 512) {
        walk.push_back(cursor);
        CHECK(ba->stepDue(cursor));
        ba->popDueSteps(cursor, false, [&](ParamID id, double v, AutomationPolicy policy) {
            CHECK(id == 7u);
            CHECK(policy == AutomationPolicy::Discrete);
            got.emplace_back(cursor, v);
        });
        ++cursor;
    }
    ba->end();
    CHECK(walk == std::vector<std::size_t>{0, 1, 300, 511});
    REQUIRE(got.size() == 4u);
    CHECK(got[0] == std::pair<std::size_t, double>{0, 0.1});
    CHECK(got[1] == std::pair<std::size_t, double>{1, 0.2});
    CHECK(got[2] == std::pair<std::size_t, double>{300, 0.3});
    CHECK(got[3] == std::pair<std::size_t, double>{511, 0.4});
}

TEST_CASE("BlockAutomation_TriggerPulseInOneBlockIsSeen", "[shared][block-automation]") {
    auto ba = std::make_unique<BlockAutomation<8>>();
    Driver<BlockAutomation<8>> driver(*ba, 512);
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(2);
    changes.add(5, 10, 1.0);
    changes.add(5, 20, 0.0);
    driver.call(&changes, 512, [](ParamID) { return AutomationPolicy::Trigger; });
    REQUIRE(driver.rec.size() == 2u);
    CHECK(driver.rec[0].pos == 10);
    CHECK(driver.rec[0].value == 1.0);
    CHECK(driver.rec[0].policy == AutomationPolicy::Trigger);
    CHECK(driver.rec[1].pos == 20);
    CHECK(driver.rec[1].value == 0.0);
    CHECK(driver.rec[1].policy == AutomationPolicy::Trigger);
}

// =====================================================================================================================
// 6. BR-111: Pedal keeps transitions, so more than 128 points in one block lose none
// =====================================================================================================================

TEST_CASE("BlockAutomation_PedalKeepsTransitionsPast128", "[shared][block-automation]") {
    constexpr ParamID kPedal = 64;
    constexpr int kPoints = 300;
    constexpr int kSpacing = 27;  // 300 points inside one 8192 block
    // Pairs of equal state: d d u u d d u u ... (0.9, 1.0 down; 0.1, 0.0 up); a transition at every even index.
    const auto valueOf = [](int i) {
        const bool down = ((i / 2) % 2) == 0;
        const bool firstOfPair = (i % 2) == 0;
        if (down) {
            return firstOfPair ? 0.9 : 1.0;
        }
        return firstOfPair ? 0.1 : 0.0;
    };
    std::vector<Rec> expected;
    for (int i = 0; i < kPoints; i += 2) {
        expected.push_back({.pos = static_cast<std::int64_t>(i) * kSpacing,
                            .id = kPedal,
                            .value = valueOf(i),
                            .policy = AutomationPolicy::Pedal});
    }
    REQUIRE(expected.size() == 150u);
    // An up transition after index 126: what a 128-slot overwrite loses.
    CHECK(std::any_of(expected.begin(), expected.end(), [](const Rec& r) {
        return r.pos > static_cast<std::int64_t>(126) * kSpacing && r.value < 0.5;
    }));

    const auto policyOf = [](ParamID) { return AutomationPolicy::Pedal; };
    const auto run = [&](std::size_t block) {
        auto ba = std::make_unique<BlockAutomation<8>>();
        Driver<BlockAutomation<8>> driver(*ba, 512);
        BlockAutomationTestChanges changes;
        for (std::int64_t s = 0; s < 8192; s += static_cast<std::int64_t>(block)) {
            changes.clear();
            for (int i = 0; i < kPoints; ++i) {
                const std::int64_t pos = static_cast<std::int64_t>(i) * kSpacing;
                if (pos >= s && pos < s + static_cast<std::int64_t>(block)) {
                    changes.add(kPedal, static_cast<int32>(pos - s), valueOf(i));
                }
            }
            driver.call(&changes, block, policyOf);
        }
        return std::move(driver.rec);
    };
    for (const std::size_t block : {std::size_t{8192}, std::size_t{512}}) {
        const std::vector<Rec> got = run(block);
        const long long diff = firstDifference(expected, got);
        INFO("block " << block << ": " << got.size() << " deliveries; first difference at " << diff << ": got "
                      << describe(got, diff) << ", expected " << describe(expected, diff));
        CHECK(got.size() == expected.size());
        CHECK(diff == -1);
    }
}

// =====================================================================================================================
// 7. A full point pool keeps every queue's last value; a full ID table delivers as Discrete steps
// =====================================================================================================================

TEST_CASE("BlockAutomation_FullPoolKeepsLastValues", "[shared][block-automation]") {
    SECTION("kMaxPoints = 64, 20 queues of 10 points") {
        using BA = BlockAutomation<32, 64>;
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        Krate::TestSupport::ProcessAllocationDetail::Changes changes(20);
        for (ParamID q = 0; q < 20; ++q) {
            for (int k = 0; k < 10; ++k) {
                changes.add(100 + q, 10 * k, static_cast<double>(q * 10 + static_cast<ParamID>(k)) / 1000.0);
            }
        }
        driver.call(&changes, 512, kAllContinuous);
        Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
        driver.call(&none, 512, kAllContinuous);  // the tick at 512 is after every point

        std::map<ParamID, double> last;
        for (const auto& r : driver.rec) last[r.id] = r.value;
        REQUIRE(last.size() == 20u);
        for (ParamID q = 0; q < 20; ++q) {
            INFO("queue " << q);
            CHECK(last[100 + q] == Catch::Approx(static_cast<double>(q * 10 + 9) / 1000.0).margin(kMargin));
        }
    }
    SECTION("a table-full ID is delivered as Discrete steps") {
        using BA = BlockAutomation<4, 64>;
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        Krate::TestSupport::ProcessAllocationDetail::Changes changes(6);
        for (ParamID id = 200; id < 206; ++id) {
            changes.add(id, 10, 0.3);
            changes.add(id, 20, 0.7);
        }
        driver.call(&changes, 512, kAllContinuous);
        for (ParamID id = 204; id < 206; ++id) {
            std::vector<Rec> mine;
            for (const auto& r : driver.rec) {
                if (r.id == id) mine.push_back(r);
            }
            INFO("table-full id " << id);
            REQUIRE(mine.size() == 2u);
            CHECK(mine[0].pos == 10);
            CHECK(mine[0].value == 0.3);
            CHECK(mine[0].policy == AutomationPolicy::Discrete);
            CHECK(mine[1].pos == 20);
            CHECK(mine[1].value == 0.7);
            CHECK(mine[1].policy == AutomationPolicy::Discrete);
        }
        // The four that fit stay curves: no tick after their first point in this call, so the only delivery is the
        // one before the step at 20 (the curve at 19, rule 9), and they stay pending.
        for (ParamID id = 200; id < 204; ++id) {
            std::vector<Rec> mine;
            for (const auto& r : driver.rec) {
                if (r.id == id) mine.push_back(r);
            }
            INFO("id " << id);
            REQUIRE(mine.size() == 1u);
            CHECK(mine[0].pos == 20);
            CHECK(mine[0].policy == AutomationPolicy::Continuous);
            CHECK(mine[0].value == Catch::Approx(0.3 + (0.7 - 0.3) * 0.9).margin(kMargin));
        }
        CHECK(ba->curvePending(AutomationPolicy::Continuous));
    }
}

// =====================================================================================================================
// 8-9. A pending value is delivered before a step; it survives calls; a zero-length call equals offset 0 of the next
// =====================================================================================================================

TEST_CASE("BlockAutomation_PendingDeliveredBeforeStep", "[shared][block-automation]") {
    using BA = BlockAutomation<8>;
    auto ba = std::make_unique<BA>();
    Driver<BA> driver(*ba, 512);
    const auto policyOf = [](ParamID id) { return id == 9 ? AutomationPolicy::Discrete : AutomationPolicy::Continuous; };
    Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
    c1.add(1, 0, 0.0);
    driver.call(&c1, 512, policyOf);
    REQUIRE(driver.rec.size() == 1u);  // the tick at 0

    Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
    c2.add(1, 0, 0.0);
    c2.add(1, 511, 1.0);
    c2.add(9, 300, 0.5);
    driver.call(&c2, 512, policyOf);
    REQUIRE(driver.rec.size() == 3u);
    CHECK(driver.rec[1].pos == 812);
    CHECK(driver.rec[1].id == 1u);
    CHECK(driver.rec[1].policy == AutomationPolicy::Continuous);
    CHECK(driver.rec[1].value == Catch::Approx(299.0 / 511.0).margin(kMargin));  // the curve at 811
    CHECK(driver.rec[2].pos == 812);
    CHECK(driver.rec[2].id == 9u);
    CHECK(driver.rec[2].value == 0.5);
    CHECK(ba->curvePending(AutomationPolicy::Continuous));  // the ramp still waits for its last point's tick
}

TEST_CASE("BlockAutomation_PendingSurvivesCallsAndZeroLength", "[shared][block-automation]") {
    SECTION("a point after the last tick of a call is delivered at the first tick of a later call") {
        using BA = BlockAutomation<8>;
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 1024);
        Krate::TestSupport::ProcessAllocationDetail::Changes c(1);
        c.add(1, 100, 0.3);
        driver.call(&c, 512, kAllContinuous);
        CHECK(ba->curvePending(AutomationPolicy::Continuous));
        Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
        driver.call(&none, 512, kAllContinuous);  // no tick in [512, 1024)
        CHECK(driver.rec.empty());
        driver.call(&none, 512, kAllContinuous);  // tick at 1024
        REQUIRE(driver.rec.size() == 1u);
        CHECK(driver.rec[0].pos == 1024);
        CHECK(driver.rec[0].value == 0.3);
        CHECK_FALSE(ba->curvePending(AutomationPolicy::Continuous));
    }
    SECTION("a point in a zero-length call is delivered exactly as a point at offset 0 of the next call") {
        using BA = BlockAutomation<8>;
        const auto policyOf = [](ParamID id) {
            switch (id) {
                case 1: return AutomationPolicy::Continuous;
                case 2: return AutomationPolicy::Controller;
                default: return AutomationPolicy::Discrete;
            }
        };
        const auto run = [&](bool zeroLength) {
            auto ba = std::make_unique<BA>();
            Driver<BA> driver(*ba, 512);
            Krate::TestSupport::ProcessAllocationDetail::Changes first(3);
            first.add(1, 0, 0.1);
            first.add(2, 0, 0.2);
            first.add(1, 400, 0.15);  // pending at the call's end: no tick after it
            driver.call(&first, 512, policyOf);
            Krate::TestSupport::ProcessAllocationDetail::Changes carried(3);
            carried.add(1, 0, 0.7);
            carried.add(2, 0, 0.4);
            carried.add(3, 0, 0.9);
            Krate::TestSupport::ProcessAllocationDetail::Changes rest(3);
            rest.add(1, 100, 0.8);
            if (zeroLength) {
                driver.call(&carried, 0, policyOf);
                driver.call(&rest, 512, policyOf);
            } else {
                carried.add(1, 100, 0.8);
                driver.call(&carried, 512, policyOf);
            }
            Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
            driver.call(&none, 512, policyOf);
            return std::move(driver.rec);
        };
        const std::vector<Rec> viaZero = run(true);
        const std::vector<Rec> atOffset0 = run(false);
        const long long diff = firstDifference(atOffset0, viaZero);
        INFO("first difference at " << diff << ": zero-length " << describe(viaZero, diff) << ", offset 0 "
                                    << describe(atOffset0, diff));
        CHECK(viaZero.size() == atOffset0.size());
        CHECK(diff == -1);
        // Non-vacuity: the carried Continuous, Controller and Discrete values all arrive at position 512.
        const auto at512 = std::count_if(viaZero.begin(), viaZero.end(), [](const Rec& r) { return r.pos == 512; });
        CHECK(at512 >= 3);
    }
}

// Block-rate T3.40 (ruling T3.3 (a), 2026-12-03): call order beats sample position. A curve value a zero-length call
// leaves pending is delivered before a Discrete or Trigger step of a LATER call, also at that call's offset 0, and is
// never merged with the later call's own point of the same ID across that step: both are delivered, in call order.
TEST_CASE("BlockAutomation_CarriedValueBeatsLaterStep", "[shared][block-automation]") {
    using BA = BlockAutomation<8>;
    constexpr ParamID kX = 1;  // Continuous: an E-parameter
    constexpr ParamID kD = 9;  // Discrete: the selector (Profundum's Edit Target)
    const auto policyOf = [](ParamID id) { return id == kD ? AutomationPolicy::Discrete : AutomationPolicy::Continuous; };
    const auto order = [](const std::vector<Rec>& rec) {
        std::string s;
        for (const Rec& r : rec) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%s%u=%.3f@%lld", s.empty() ? "" : ", ", static_cast<unsigned>(r.id), r.value,
                          static_cast<long long>(r.pos));
            s += buf;
        }
        return s;
    };

    SECTION("call 1 zero-length X = v1; call 2 a step D and X = v2, both at offset 0: X = v1, then D, then X = v2") {
        for (const std::size_t secondLength : {std::size_t{0}, std::size_t{512}}) {
            for (const double v2 : {0.6, 0.3}) {  // 0.3 == v1: both are delivered all the same
                auto ba = std::make_unique<BA>();
                Driver<BA> driver(*ba, 512);
                Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
                c1.add(kX, 0, 0.3);
                driver.call(&c1, 0, policyOf);
                Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
                c2.add(kD, 0, 1.0);
                c2.add(kX, 0, v2);
                driver.call(&c2, secondLength, policyOf);
                Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
                driver.call(&none, 512, policyOf);  // delivers what the second call left pending
                INFO("second call " << secondLength << " samples, v2 " << v2 << ": " << order(driver.rec));
                REQUIRE(driver.rec.size() == 3u);
                CHECK((driver.rec[0].id == kX && driver.rec[0].value == 0.3));
                CHECK((driver.rec[1].id == kD && driver.rec[1].value == 1.0));
                CHECK((driver.rec[2].id == kX && driver.rec[2].value == v2));
                CHECK(driver.rec[0].pos == 0);
                CHECK(driver.rec[1].pos == 0);
            }
        }
    }

    SECTION("three zero-length calls toggle the selector A, B, A between curve points") {
        // Profundum's preset generator: Edit Target A + endpoint A, then B + endpoint B, then A + the controls. Every
        // curve value is delivered while the selector it was made under is active, equal values included.
        const std::array<std::array<double, 3>, 2> valueSets{{{0.2, 0.8, 0.5}, {0.5, 0.5, 0.5}}};
        for (const auto& values : valueSets) {
            auto ba = std::make_unique<BA>();
            Driver<BA> driver(*ba, 512);
            const std::array<double, 3> selector{0.0, 1.0, 0.0};
            for (std::size_t k = 0; k < 3; ++k) {
                Krate::TestSupport::ProcessAllocationDetail::Changes c(2);
                c.add(kD, 0, selector[k]);
                c.add(kX, 0, values[k]);
                driver.call(&c, 0, policyOf);
            }
            Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
            driver.call(&none, 512, policyOf);  // the last value reaches its tick
            INFO("values " << values[0] << ", " << values[1] << ", " << values[2] << ": " << order(driver.rec));
            double active = -1.0;
            std::vector<double> selectorOfValue;
            std::vector<double> xValues;
            for (const Rec& r : driver.rec) {
                if (r.id == kD) {
                    active = r.value;
                } else {
                    xValues.push_back(r.value);
                    selectorOfValue.push_back(active);
                }
            }
            REQUIRE(xValues.size() == 3u);
            for (std::size_t k = 0; k < 3; ++k) {
                CHECK(xValues[k] == values[k]);
                CHECK(selectorOfValue[k] == selector[k]);
            }
        }
    }

    SECTION("unchanged: with no later step the carried value stays pending and merges with the later point") {
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
        c1.add(kX, 0, 0.3);
        driver.call(&c1, 0, policyOf);
        Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
        c2.add(kX, 0, 0.6);
        driver.call(&c2, 512, policyOf);
        INFO(order(driver.rec));
        REQUIRE(driver.rec.size() == 1u);
        CHECK(driver.rec[0].value == 0.6);  // the later point wins at equal positions (rule 2)
        CHECK(driver.rec[0].pos == 0);
    }
}

// Block-rate T3.42 (ruling 2026-12-03, row "T3.3", second stop): a curve value deliverPendingBefore delivered in full
// before a step ends its episode there. It is neither still pending (readPending, which getState lays over the
// state) nor delivered again after the step, where the selector in force is another.
TEST_CASE("BlockAutomation_EpisodeEndsWhenDeliveredBeforeStep", "[shared][block-automation]") {
    using BA = BlockAutomation<8>;
    constexpr ParamID kX = 1;  // Continuous: an E-parameter
    constexpr ParamID kY = 2;  // Continuous: a control the generator sets after selecting A again
    constexpr ParamID kD = 9;  // Discrete: the selector (Profundum's Edit Target)
    const auto policyOf = [](ParamID id) { return id == kD ? AutomationPolicy::Discrete : AutomationPolicy::Continuous; };
    const auto pendingOf = [](const BA& ba) {
        std::vector<std::pair<ParamID, double>> seen;
        ba.readPending([&](ParamID id, double v) { seen.emplace_back(id, v); });
        return seen;
    };
    const auto describeRec = [](const std::vector<Rec>& rec) {
        std::string s;
        for (const Rec& r : rec) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%s%u=%.3f@%lld", s.empty() ? "" : ", ", static_cast<unsigned>(r.id), r.value,
                          static_cast<long long>(r.pos));
            s += buf;
        }
        return s;
    };

    SECTION("zero-length calls: A + X = a, B + X = b, A + Y (Profundum's preset generator)") {
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
        c1.add(kD, 0, 0.0);
        c1.add(kX, 0, 0.5);
        driver.call(&c1, 0, policyOf);
        Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
        c2.add(kD, 0, 1.0);
        c2.add(kX, 0, 0.8);
        driver.call(&c2, 0, policyOf);
        Krate::TestSupport::ProcessAllocationDetail::Changes c3(2);
        c3.add(kD, 0, 0.0);
        c3.add(kY, 0, 0.25);
        driver.call(&c3, 0, policyOf);

        // getState now: the B episode of X was delivered under B before the third call's step; nothing of it is
        // pending to be laid onto the endpoint A selects
        const auto pending = pendingOf(*ba);
        for (const auto& [id, v] : pending) {
            INFO("pending " << id << " = " << v);
            CHECK(id != kX);
        }
        REQUIRE(pending.size() == 1u);
        CHECK((pending[0].first == kY && pending[0].second == 0.25));

        Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
        driver.call(&none, 512, policyOf);  // Y reaches its tick
        INFO(describeRec(driver.rec));
        double active = -1.0;
        std::vector<std::pair<double, double>> xUnder;  // (value, selector in force)
        std::vector<std::pair<double, double>> yUnder;
        for (const Rec& r : driver.rec) {
            if (r.id == kD) {
                active = r.value;
            } else if (r.id == kX) {
                xUnder.emplace_back(r.value, active);
            } else {
                yUnder.emplace_back(r.value, active);
            }
        }
        const std::vector<std::pair<double, double>> xExpected{{0.5, 0.0}, {0.8, 1.0}};
        const std::vector<std::pair<double, double>> yExpected{{0.25, 0.0}};
        CHECK(xUnder == xExpected);
        CHECK(yUnder == yExpected);
        CHECK(pendingOf(*ba).empty());
    }

    SECTION("one rendering call: a lone X point, later a step of the selector") {
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        Krate::TestSupport::ProcessAllocationDetail::Changes c(2);
        c.add(kX, 100, 0.4);
        c.add(kD, 300, 1.0);
        driver.call(&c, 512, policyOf);
        INFO(describeRec(driver.rec));
        REQUIRE(driver.rec.size() == 2u);
        CHECK((driver.rec[0].id == kX && driver.rec[0].value == 0.4 && driver.rec[0].pos == 300));
        CHECK((driver.rec[1].id == kD && driver.rec[1].value == 1.0 && driver.rec[1].pos == 300));
        CHECK(pendingOf(*ba).empty());  // delivered in full before the step
        CHECK_FALSE(ba->curvePending(AutomationPolicy::Continuous));

        Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
        driver.call(&none, 512, policyOf);  // the tick at 512: X is not delivered again under the new selector
        CHECK(driver.rec.size() == 2u);
    }
}

// Block-rate T3.42: change-only delivery is per ID between steps. A step may change what a curve value means (the
// target it addresses), so the first curve value after a Discrete or Trigger step is delivered even when it equals the
// last value delivered for its ID (Profundum_MassPerformanceOffset: Mass 0 on A, Edit Target B, Mass 0 for B).
TEST_CASE("BlockAutomation_EqualValueAfterStepIsDelivered", "[shared][block-automation]") {
    using BA = BlockAutomation<8>;
    constexpr ParamID kMass = 1;  // Continuous
    constexpr ParamID kD = 9;     // Discrete: the selector
    const auto policyOf = [](ParamID id) { return id == kD ? AutomationPolicy::Discrete : AutomationPolicy::Continuous; };
    // T3.43: the selector re-targets Mass (Profundum declares Edit Target -> its E-parameters)
    constexpr auto retargetsMass = [](ParamID step, ParamID id) { return step == kD && id == kMass; };
    const auto massValues = [](const std::vector<Rec>& rec, std::int64_t from) {
        std::vector<double> v;
        for (const Rec& r : rec) {
            if (r.id == kMass && r.pos >= from) v.push_back(r.value);
        }
        return v;
    };

    SECTION("Mass 0, then the step and Mass 0 in one call") {
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        driver.retargets = retargetsMass;
        Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
        c1.add(kMass, 0, 0.0);
        driver.call(&c1, 512, policyOf);
        REQUIRE(massValues(driver.rec, 0) == std::vector<double>{0.0});
        Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
        c2.add(kD, 0, 1.0);
        c2.add(kMass, 0, 0.0);
        driver.call(&c2, 512, policyOf);
        CHECK(massValues(driver.rec, 512) == std::vector<double>{0.0});  // the second 0, for the target B
    }

    SECTION("Mass 0, the step, then Mass 0 in three calls") {
        for (const std::size_t length : {std::size_t{0}, std::size_t{512}}) {
            auto ba = std::make_unique<BA>();
            Driver<BA> driver(*ba, 512);
            driver.retargets = retargetsMass;
            Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
            c1.add(kMass, 0, 0.0);
            driver.call(&c1, length, policyOf);
            Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
            c2.add(kD, 0, 1.0);
            driver.call(&c2, length, policyOf);
            Krate::TestSupport::ProcessAllocationDetail::Changes c3(2);
            c3.add(kMass, 0, 0.0);
            driver.call(&c3, length, policyOf);
            Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
            driver.call(&none, 512, policyOf);
            INFO("calls of " << length << " samples");
            std::vector<ParamID> order(driver.rec.size());
            std::transform(driver.rec.begin(), driver.rec.end(), order.begin(), [](const Rec& r) { return r.id; });
            CHECK(order == std::vector<ParamID>{kMass, kD, kMass});
            CHECK(massValues(driver.rec, 0) == std::vector<double>{0.0, 0.0});
        }
    }

    SECTION("the equal value after the step is cut-invariant: delivered at the first tick at or after its point") {
        // The force is anchored at the point's absolute position, never at the first evaluation after the step: a
        // tick between the step and the point evaluates this ID only in cuts whose call already holds the point.
        constexpr auto retargetsScript = [](ParamID step, ParamID id) { return step == kDisc && id == kCont1; };
        Script script;
        script.length = 8192;
        script.steps.push_back(stepAt(0, kCont1, 0.0));
        script.steps.push_back(stepAt(0, kDisc, 0.0));
        script.steps.push_back(stepAt(2500, kDisc, 1.0));
        script.steps.push_back(twoPointStepAt(3000, kCont1, 0.0, 0.0));  // Mass 0 again, for the target 1
        for (const std::int64_t interval : {std::int64_t{512}, std::int64_t{557}}) {
            for (const HostModel model : {HostModel::BlockEdgeKnots, HostModel::OneKnotPerBlock}) {
                using BA16 = BlockAutomation<16>;
                const std::vector<Rec> ref = runPlan<BA16>(script, model, fixedPlan(512, script.length), interval,
                                                           scriptPolicy, retargetsScript);
                const std::int64_t firstTick = (3000 + interval - 1) / interval * interval;
                const auto forced = std::count_if(ref.begin(), ref.end(), [&](const Rec& r) {
                    return r.id == kCont1 && r.value == 0.0 && r.pos == firstTick;
                });
                INFO("interval " << interval << " " << modelName(model));
                CHECK(forced == 1);
                std::vector<std::pair<std::string, std::vector<std::size_t>>> plans;
                for (const std::size_t b : {std::size_t{1}, std::size_t{7}, std::size_t{64}, std::size_t{2048},
                                            std::size_t{8192}}) {
                    plans.emplace_back("blocks of " + std::to_string(b), fixedPlan(b, script.length));
                }
                plans.emplace_back("varying", varyingPlan(script.length, false));
                plans.emplace_back("varying+zero", varyingPlan(script.length, true));
                for (const auto& [planName, plan] : plans) {
                    const std::vector<Rec> got =
                        runPlan<BA16>(script, model, plan, interval, scriptPolicy, retargetsScript);
                    const long long diff = firstDifference(ref, got);
                    INFO(planName << ": first difference at " << diff << ": got " << describe(got, diff)
                                  << ", 512 plan " << describe(ref, diff));
                    CHECK(diff == -1);
                }
            }
        }
    }

    SECTION("unchanged: with no step between, an equal value is not delivered again") {
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        Krate::TestSupport::ProcessAllocationDetail::Changes c(2);
        c.add(kMass, 0, 0.0);
        driver.call(&c, 512, policyOf);
        driver.call(&c, 512, policyOf);
        CHECK(massValues(driver.rec, 0) == std::vector<double>{0.0});
    }
}

// Block-rate T3.43 (ruling 2026-12-04, row "T3.42 (c)"): change-only memory is cleared only for the IDs a step
// re-targets, as the adopter declares them. Every other ID keeps change-only delivery across a Discrete or Trigger step,
// as the VST3 SDK's sample-accurate helper (sampleaccurate.h:236-260) and JUCE do: a host that resends a touched value
// every block (Reaper) never re-delivers it because an unrelated step shares the block.
TEST_CASE("BlockAutomation_EqualValueAfterUnrelatedStepIsNotRedelivered", "[shared][block-automation]") {
    using BA = BlockAutomation<8>;
    constexpr ParamID kX = 1;  // Continuous
    constexpr ParamID kD = 9;  // Discrete, unrelated to kX (the default declaration re-targets nothing)
    const auto policyOf = [](ParamID id) { return id == kD ? AutomationPolicy::Discrete : AutomationPolicy::Continuous; };
    const auto xValues = [](const std::vector<Rec>& rec) {
        std::vector<double> v;
        for (const Rec& r : rec) {
            if (r.id == kX) v.push_back(r.value);
        }
        return v;
    };

    SECTION("X 0.3, then the step and X 0.3 in one call") {
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
        c1.add(kX, 0, 0.3);
        driver.call(&c1, 512, policyOf);
        REQUIRE(xValues(driver.rec) == std::vector<double>{0.3});
        Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
        c2.add(kD, 0, 1.0);
        c2.add(kX, 0, 0.3);
        driver.call(&c2, 512, policyOf);
        CHECK(xValues(driver.rec) == std::vector<double>{0.3});  // the second 0.3 is not delivered
        REQUIRE(driver.rec.size() == 2u);
        CHECK((driver.rec[1].id == kD && driver.rec[1].value == 1.0));  // non-vacuity: the step was delivered
    }

    SECTION("X 0.3, the step, then X 0.3 in three calls") {
        for (const std::size_t length : {std::size_t{0}, std::size_t{512}}) {
            auto ba = std::make_unique<BA>();
            Driver<BA> driver(*ba, 512);
            Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
            c1.add(kX, 0, 0.3);
            driver.call(&c1, length, policyOf);
            Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
            c2.add(kD, 0, 1.0);
            driver.call(&c2, length, policyOf);
            Krate::TestSupport::ProcessAllocationDetail::Changes c3(2);
            c3.add(kX, 0, 0.3);
            driver.call(&c3, length, policyOf);
            Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
            driver.call(&none, 512, policyOf);
            INFO("calls of " << length << " samples");
            std::vector<ParamID> order(driver.rec.size());
            std::transform(driver.rec.begin(), driver.rec.end(), order.begin(), [](const Rec& r) { return r.id; });
            CHECK(order == std::vector<ParamID>{kX, kD});
            CHECK(xValues(driver.rec) == std::vector<double>{0.3});
        }
    }

    SECTION("a host that resends the touched value every block, with a step inside one block") {
        // Reaper: about one point per block for a touched parameter. No block re-delivers X, whatever the steps.
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        for (int block = 0; block < 8; ++block) {
            Krate::TestSupport::ProcessAllocationDetail::Changes c(2);
            c.add(kX, 0, 0.3);
            if (block % 2 == 1) {
                c.add(kD, 200, block % 4 == 1 ? 1.0 : 0.0);
            }
            driver.call(&c, 512, policyOf);
        }
        CHECK(xValues(driver.rec) == std::vector<double>{0.3});
        const auto steps = std::count_if(driver.rec.begin(), driver.rec.end(), [](const Rec& r) { return r.id == kD; });
        CHECK(steps == 4);  // non-vacuity: every step was delivered
    }

    SECTION("a changed value after the unrelated step is delivered as always") {
        auto ba = std::make_unique<BA>();
        Driver<BA> driver(*ba, 512);
        Krate::TestSupport::ProcessAllocationDetail::Changes c1(2);
        c1.add(kX, 0, 0.3);
        driver.call(&c1, 512, policyOf);
        Krate::TestSupport::ProcessAllocationDetail::Changes c2(2);
        c2.add(kD, 0, 1.0);
        c2.add(kX, 0, 0.4);
        driver.call(&c2, 512, policyOf);
        CHECK(xValues(driver.rec) == std::vector<double>{0.3, 0.4});
    }
}

// =====================================================================================================================
// 10-11. THREADING: a state load drops pending values; readPending from a second thread never sees a torn pair
// =====================================================================================================================

TEST_CASE("BlockAutomation_StateLoadDropsPending", "[shared][block-automation][threading]") {
    using BA = BlockAutomation<8>;
    auto ba = std::make_unique<BA>();
    Driver<BA> driver(*ba, 512);
    Krate::TestSupport::ProcessAllocationDetail::Changes c(1);
    c.add(1, 300, 0.75);
    driver.call(&c, 512, kAllContinuous);  // call 1: the point waits for the tick at 512
    REQUIRE(driver.rec.empty());

    std::vector<std::pair<ParamID, double>> seen;
    ba->readPending([&](ParamID id, double v) { seen.emplace_back(id, v); });  // the message thread's getState
    REQUIRE(seen.size() == 1u);
    CHECK(seen[0].first == 1u);
    CHECK(seen[0].second == 0.75);

    ba->dropPending();  // the audio thread turns the state-load request into this
    seen.clear();
    ba->readPending([&](ParamID id, double v) { seen.emplace_back(id, v); });
    CHECK(seen.empty());
    CHECK_FALSE(ba->curvePending(AutomationPolicy::Continuous));

    Krate::TestSupport::ProcessAllocationDetail::Changes none(1);
    driver.call(&none, 512, kAllContinuous);  // the tick at 512 delivers nothing for that ID
    CHECK(driver.rec.empty());
}

TEST_CASE("BlockAutomation_ReadPendingFromSecondThread", "[shared][block-automation][threading]") {
    using BA = BlockAutomation<8>;
    auto ba = std::make_unique<BA>();
    // Disjoint value sets per ID, each exact in float: a pair whose value is not its ID's would be a torn pair.
    const std::array<std::array<double, 2>, 3> sets{{{0.125, 0.25}, {0.5, 0.625}, {0.75, 0.875}}};
    std::atomic<bool> stop{false};
    std::atomic<std::uint64_t> pairsSeen{0};
    std::atomic<std::uint64_t> badPairs{0};

    std::thread reader([&] {
        while (!stop.load(std::memory_order_acquire)) {
            ba->readPending([&](ParamID id, double v) {
                pairsSeen.fetch_add(1, std::memory_order_relaxed);
                if (id < 1 || id > 3 || (v != sets[id - 1][0] && v != sets[id - 1][1])) {
                    badPairs.fetch_add(1, std::memory_order_relaxed);
                }
            });
        }
    });

    Driver<BA> driver(*ba, 557);
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(3);
    for (int i = 0; i < 20000; ++i) {
        changes.clear();
        const auto id = static_cast<ParamID>(1 + (i % 3));
        changes.add(id, i % 64, sets[id - 1][static_cast<std::size_t>((i / 3) % 2)]);
        if ((i % 7) == 0) {
            const auto other = static_cast<ParamID>(1 + ((i + 1) % 3));
            changes.add(other, 63, sets[other - 1][static_cast<std::size_t>(i % 2)]);
        }
        driver.call(&changes, (i % 5) == 0 ? 0 : 64, kAllContinuous);
        driver.rec.clear();
    }
    // Leave one value pending (a zero-length call never ticks) until the reader has seen a pair.
    changes.clear();
    changes.add(1, 0, 0.25);
    driver.call(&changes, 0, kAllContinuous);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (pairsSeen.load(std::memory_order_relaxed) == 0 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }
    stop.store(true, std::memory_order_release);
    reader.join();
    CHECK(pairsSeen.load() > 0u);
    CHECK(badPairs.load() == 0u);
}

// =====================================================================================================================
// 12. No allocation on the audio-thread methods
// =====================================================================================================================

TEST_CASE("BlockAutomation_AllocatesNothing", "[shared][block-automation]") {
    using BA = BlockAutomation<16>;
    auto ba = std::make_unique<BA>();
    const auto policyOf = [](ParamID id) {
        switch (id) {
            case 1: return AutomationPolicy::Continuous;
            case 2: return AutomationPolicy::Controller;
            case 3: return AutomationPolicy::Discrete;
            case 4: return AutomationPolicy::Trigger;
            case 5: return AutomationPolicy::Pedal;
            default: return AutomationPolicy::ContinuousFine;
        }
    };
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(8);
    for (ParamID id = 1; id <= 6; ++id) {
        changes.add(id, 0, 0.2);
        changes.add(id, 100, 0.8);
        changes.add(id, 300, 0.1);
    }
    Krate::TestSupport::ProcessAllocationDetail::Changes none(1);

    std::size_t allocs = 0;
    std::size_t delivered = 0;
    {
        TestHelpers::AllocationScope scope;
        const auto count = [&](ParamID, double, AutomationPolicy) { ++delivered; };
        ba->begin(&changes, 512, policyOf);
        for (std::size_t p = 0; p < 512; p = ba->nextStepOffset(p + 1)) {
            if (ba->stepDue(p)) ba->deliverPendingBefore(p, count);
            ba->popDueSteps(p, false, count);
            ba->deliverCurves(AutomationPolicy::Continuous, p, count);
            ba->deliverCurves(AutomationPolicy::Controller, p, count);
            ba->popDueSteps(p, true, count);
            (void)ba->curvePending(AutomationPolicy::Continuous);
        }
        ba->readPending([&](ParamID, double) { ++delivered; });
        ba->deliverAllNow(count);
        ba->end();
        ba->begin(&changes, 0, policyOf);  // zero-length
        ba->popDueSteps(0, false, count);
        ba->popDueSteps(0, true, count);
        ba->end();
        ba->dropPending();
        ba->begin(&none, 512, policyOf);
        ba->deliverCurves(AutomationPolicy::Continuous, 0, count);
        ba->end();
        ba->begin(nullptr, 512, policyOf);
        ba->end();
        (*ba).reset();
        allocs = scope.getAllocationCount();
    }
    REQUIRE(allocs == 0u);
    CHECK(delivered > 0u);

    // Non-vacuity: the detector counts in this binary.
    std::size_t probe = 0;
    {
        TestHelpers::AllocationScope scope;
        TestHelpers::allocateObservably();
        probe = scope.getAllocationCount();
    }
    CHECK(probe > 0u);
}

}} // namespace KRATE_UNITY_ID
