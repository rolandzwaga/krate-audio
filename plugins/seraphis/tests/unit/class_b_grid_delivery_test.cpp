// ==============================================================================
// Seraphis - class-(b) values delivered on the engine's absolute control grid
// (block-rate audit T3.8: BR-090, BR-131; specs/block-rate-audit/tasks/T3.8.md)
// ==============================================================================
// The twelve class-(b) values (801, 802, 1215, 1216, the macros 100-104, 1410,
// 1441, 1443) are read by consumers that latch them once per 64-sample engine
// cell. The value a consumer sees in absolute cell k must depend only on k and
// on the targets in force, never on where the host cut the samples into
// process() calls (bar B1), and a deactivate / activate cycle must leave the
// processor's notion of the grid where the engine's is (bar B4).
//
//  * Seraphis_ClassBDeliveryIsPartitionInvariant - one absolute script, the
//    class-(b) step at a sample that is a block start in every plan, notes in
//    the middle of a cell during the ramp; block sizes 1, 7, 100 and 441 against
//    the 512 render, per sample, to 1e-4 x peak.
//  * Seraphis_ActivateCycleKeepsControlGridAligned - a re-activated instance
//    whose earlier render left the old processor-side grid 43 samples off the
//    engine's renders what a fresh one renders.
//  * Seraphis_StateLoadDuringClassBRampSnaps - THREADING: setState() between
//    two process() calls during a ramp; the next call snaps (no ramp from the
//    old value) and renders what a fresh instance that loaded the state renders.
//
// Every ID is still AutomationPolicy::BlockStart (T3.11 moves them), so every
// parameter change in these scripts lands on a block start of every plan.
// The effects macros (Dissolve 102, Entropy 104), Delay Mix 1410 and Bloom Send
// 1212 stay at their defaults: those paths are BR-212 / BR-093 / BR-091.
// ==============================================================================

#include "plugin_ids.h"
#include "processor/processor.h"
#include "seraphis_test_fixture.h"

#include "public.sdk/source/common/memorystream.h"

#include <pluginterfaces/vst/ivstevents.h>

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/primitives/grid_delivered_value.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

// -----------------------------------------------------------------------------
// Read access to the delivered class-(b) value (resonanceSm_, ID 801), through
// the explicit-instantiation access idiom lifecycle_test.cpp documents: the
// member is private, and [temp.spec]/6 exempts the names in an explicit
// instantiation from access checking. Read-only.
// -----------------------------------------------------------------------------
struct ResonanceAccess {
    using MemberPtr = Krate::DSP::GridDeliveredValue Seraphis::Processor::*;
    friend MemberPtr classBPrivateMember(ResonanceAccess);
};

template <typename Access, typename Access::MemberPtr Member>
struct ClassBMemberBinder {
    friend typename Access::MemberPtr classBPrivateMember(Access) { return Member; }
};

template struct ClassBMemberBinder<ResonanceAccess, &Seraphis::Processor::resonanceSm_>;

/// The value of ID 801 the voices were last handed: the end of the current cell.
[[nodiscard]] float deliveredResonance(const Seraphis::Processor& processor) noexcept {
    return (processor.*classBPrivateMember(ResonanceAccess{})).cellEnd();
}

constexpr double kSampleRate = 44100.0;
constexpr double kBarRelativeToPeak = 1e-4;

struct TimedNote {
    std::int64_t at;
    Steinberg::int16 pitch;
};

struct TimedParam {
    std::int64_t at;
    Steinberg::Vst::ParamID id;
    double normalized;
};

struct StereoRender {
    std::vector<float> l;
    std::vector<float> r;
};

/// Renders absolute samples [from, to) in blocks of `block` (the last one
/// shorter). A note lands at its offset inside the block that holds it; a
/// parameter must land on a block start (every ID is BlockStart).
/// `afterBlock(endAbsolute)` runs after every block.
template <typename AfterBlock>
void renderSpan(SeraphisTest::ProcessorFixture& fx, std::int64_t from, std::int64_t to, std::int64_t block,
                const std::vector<TimedNote>& notes, const std::vector<TimedParam>& params, StereoRender& out,
                const AfterBlock& afterBlock) {
    std::int64_t b0 = from;
    while (b0 < to) {
        const std::int64_t len = std::min(block, to - b0);
        for (const TimedParam& p : params) {
            if (p.at >= b0 && p.at < b0 + len) {
                REQUIRE(p.at == b0);  // the script's own precondition
                fx.setParam(p.id, p.normalized);
            }
        }
        for (const TimedNote& n : notes) {
            if (n.at >= b0 && n.at < b0 + len) {
                fx.pushEvent(Steinberg::Vst::Event::kNoteOnEvent, n.pitch, 0.8f,
                             static_cast<Steinberg::int32>(n.at - b0));
            }
        }
        REQUIRE(fx.processBlock(static_cast<Steinberg::int32>(len)) == Steinberg::kResultOk);
        out.l.insert(out.l.end(), fx.audioL(), fx.audioL() + len);
        out.r.insert(out.r.end(), fx.audioR(), fx.audioR() + len);
        b0 += len;
        afterBlock(b0);
    }
}

void renderSpan(SeraphisTest::ProcessorFixture& fx, std::int64_t from, std::int64_t to, std::int64_t block,
                const std::vector<TimedNote>& notes, const std::vector<TimedParam>& params, StereoRender& out) {
    renderSpan(fx, from, to, block, notes, params, out, [](std::int64_t) {});
}

[[nodiscard]] double peakOf(const StereoRender& r) {
    double peak = 0.0;
    for (const float x : r.l) peak = std::max(peak, static_cast<double>(std::fabs(x)));
    for (const float x : r.r) peak = std::max(peak, static_cast<double>(std::fabs(x)));
    return peak;
}

struct Residual {
    double worst = 0.0;          // max |a - b| over both channels
    std::ptrdiff_t firstOver = -1;  // first sample index over the bar (either channel)
};

/// Per-sample compare against `reference`, bar = kBarRelativeToPeak x peak(reference).
/// Written as !(d <= ...) so a NaN on either side is over the bar.
[[nodiscard]] Residual compareRenders(const StereoRender& reference, const StereoRender& actual) {
    REQUIRE(actual.l.size() == reference.l.size());
    REQUIRE(actual.r.size() == reference.r.size());
    const double limit = kBarRelativeToPeak * peakOf(reference);
    Residual res;
    for (std::size_t i = 0; i < reference.l.size(); ++i) {
        const double dl = std::fabs(static_cast<double>(actual.l[i]) - static_cast<double>(reference.l[i]));
        const double dr = std::fabs(static_cast<double>(actual.r[i]) - static_cast<double>(reference.r[i]));
        const double d = std::max(dl, dr);
        if (!(dl <= res.worst) || !(dr <= res.worst)) {
            res.worst = Krate::DSP::detail::isFinite(d) ? d : 1e30;
        }
        if (res.firstOver < 0 && (!(dl <= limit) || !(dr <= limit))) {
            res.firstOver = static_cast<std::ptrdiff_t>(i);
        }
    }
    return res;
}

[[nodiscard]] std::string dbRePeak(double worst, double peak) {
    if (worst <= 0.0) return "-inf dB";
    return std::to_string(20.0 * std::log10(worst / peak)) + " dB";
}

/// The class-(b) step both partition cases apply at one sample.
[[nodiscard]] std::vector<TimedParam> classBStepAt(std::int64_t at) {
    using namespace Seraphis;
    return {{.at = at, .id = kMacroDreamId, .normalized = 0.8},
            {.at = at, .id = kBodyResonanceId, .normalized = 0.2},
            {.at = at, .id = kBodyDampingId, .normalized = 0.7},
            {.at = at, .id = kFxWanderDepthId, .normalized = 1.0},
            {.at = at, .id = kFxAzimuthDepthId, .normalized = 1.0}};
}

}  // namespace

// =============================================================================
// BR-090. While a class-(b) value ramps, the value a 64-sample engine cell
// latches must not depend on where the host cut the samples. Before the fix
// the processor advanced every class-(b) smoother by the SLICE length and
// pushed the slice-end value, so a 1-sample block pushed v(64k + 1) where the
// 512 render pushed v(64k + 64), and a note inside a cell did the same.
// =============================================================================
TEST_CASE("Seraphis_ClassBDeliveryIsPartitionInvariant", "[seraphis][block-rate][class-b]") {
    constexpr std::int64_t kStep = 8192;  // a block start in every plan (each plan is cut there)
    constexpr std::int64_t kEnd = kStep + 16384;

    const std::vector<TimedNote> notes{{.at = 2000, .pitch = 60},
                                       {.at = kStep + 37, .pitch = 64},
                                       {.at = kStep + 300, .pitch = 67}};
    const std::vector<TimedParam> params = classBStepAt(kStep);

    float rampAt512 = 0.0f;
    float rampAt1024 = 0.0f;
    const auto renderPlan = [&](std::int64_t block, bool readRamp) {
        SeraphisTest::ProcessorFixture fx;
        REQUIRE(fx.prepare(kSampleRate, 8192) == Steinberg::kResultOk);
        StereoRender out;
        renderSpan(fx, 0, kStep, block, notes, params, out);
        renderSpan(fx, kStep, kEnd, block, notes, params, out, [&](std::int64_t endAbs) {
            if (!readRamp) return;
            if (endAbs == kStep + 512) rampAt512 = deliveredResonance(*fx.proc);
            if (endAbs == kStep + 1024) rampAt1024 = deliveredResonance(*fx.proc);
        });
        REQUIRE(fx.checkCanaries());
        return out;
    };

    const StereoRender reference = renderPlan(512, true);
    const double peak = peakOf(reference);
    INFO("reference peak " << peak);
    REQUIRE(peak > 1e-4);  // non-vacuous: the notes sound
    // Non-vacuous: ID 801 really ramped (0.7 -> 0.2 over 20 ms) across the window.
    INFO("delivered resonance at S+512 " << rampAt512 << ", at S+1024 " << rampAt1024);
    REQUIRE(rampAt512 < 0.7f);
    REQUIRE(rampAt512 > rampAt1024);
    REQUIRE(rampAt1024 > 0.2f);

    bool allWithin = true;
    for (const std::int64_t block : {std::int64_t{1}, std::int64_t{7}, std::int64_t{100}, std::int64_t{441}}) {
        const StereoRender actual = renderPlan(block, false);
        const Residual res = compareRenders(reference, actual);
        INFO("block " << block << ": worst residual " << dbRePeak(res.worst, peak) << " re peak, first sample over "
                      << res.firstOver);
        CHECK(res.firstOver == -1);
        allWithin = allWithin && res.firstOver == -1;
    }
    REQUIRE(allWithin);
}

// =============================================================================
// BR-131. setActive(false) rewinds the engine's 64-sample grid (silence() ->
// clearRunState()). A second, processor-side grid counter that is not rewound
// with it leaves the class-(b) cuts up to 63 samples off the engine's control
// step after the cycle. Instance B renders 3563 samples first (3563 % 64 = 43)
// and is then cycled; it must render what a fresh instance A renders.
// =============================================================================
TEST_CASE("Seraphis_ActivateCycleKeepsControlGridAligned", "[seraphis][block-rate][lifecycle-proc]") {
    constexpr std::int64_t kBlock = 512;
    constexpr std::int64_t kStep = 4 * kBlock;  // block 4: the first-block snap had nothing to snap
    constexpr std::int64_t kEnd = 48 * kBlock;

    const std::vector<TimedNote> notes{{.at = kStep, .pitch = 57}};
    const std::vector<TimedParam> params = classBStepAt(kStep);

    float rampAt512 = 0.0f;
    float rampAt1024 = 0.0f;

    StereoRender fresh;
    {
        SeraphisTest::ProcessorFixture a;
        REQUIRE(a.prepare(kSampleRate, static_cast<Steinberg::int32>(kBlock)) == Steinberg::kResultOk);
        renderSpan(a, 0, kEnd, kBlock, notes, params, fresh, [&](std::int64_t endAbs) {
            if (endAbs == kStep + 512) rampAt512 = deliveredResonance(*a.proc);
            if (endAbs == kStep + 1024) rampAt1024 = deliveredResonance(*a.proc);
        });
        REQUIRE(a.checkCanaries());
    }
    const double peak = peakOf(fresh);
    INFO("reference peak " << peak);
    REQUIRE(peak > 1e-4);
    INFO("delivered resonance at step+512 " << rampAt512 << ", at step+1024 " << rampAt1024);
    REQUIRE(rampAt512 < 0.7f);
    REQUIRE(rampAt512 > rampAt1024);
    REQUIRE(rampAt1024 > 0.2f);

    StereoRender cycled;
    {
        SeraphisTest::ProcessorFixture b;
        REQUIRE(b.prepare(kSampleRate, static_cast<Steinberg::int32>(kBlock)) == Steinberg::kResultOk);
        StereoRender warmUp;
        renderSpan(b, 0, std::int64_t{7} * 509, 509, {}, {}, warmUp);  // 3563 samples of silence, no events
        REQUIRE(b.proc->setActive(false) == Steinberg::kResultOk);
        REQUIRE(b.proc->setActive(true) == Steinberg::kResultOk);
        renderSpan(b, 0, kEnd, kBlock, notes, params, cycled);
        REQUIRE(b.checkCanaries());
    }

    const Residual res = compareRenders(fresh, cycled);
    INFO("cycled vs fresh: worst residual " << dbRePeak(res.worst, peak) << " re peak, first sample over "
                                            << res.firstOver);
    REQUIRE(res.firstOver == -1);
}

// =============================================================================
// THREADING (T3.8 flag). The state-load hand-off: setState() on the test
// thread between two process() calls, while a class-(b) value ramps. The next
// call snaps every class-(b) value to the loaded state (no ramp from the value
// the old ramp had reached), and the render equals that of an instance that
// never ramped and loaded the same state at the same sample.
//
// The reference renders the SAME 1536 samples of silence at the defaults before
// its load. A reference loaded before its first call is not comparable: with no
// class-(b) value moved at all, a load after 1536 silent samples renders
// differently from a load at sample 0 (-21.7 dB re peak from sample 2628 after
// the load, measured 2026-12-03): setState() is not a reset, and the state of
// the free-running parts at the moment of the load is not this test's subject.
// =============================================================================
TEST_CASE("Seraphis_StateLoadDuringClassBRampSnaps", "[seraphis][class-b][threading]") {
    constexpr std::int64_t kBlock = 512;
    constexpr std::int64_t kRender = 32 * kBlock;
    constexpr float kLoadedResonance = 0.9f;

    // The state to load: a processor holding non-default class-(b) values,
    // written by the one state writer.
    Steinberg::MemoryStream state;
    {
        SeraphisTest::ProcessorFixture source;
        REQUIRE(source.prepare(kSampleRate, static_cast<Steinberg::int32>(kBlock)) == Steinberg::kResultOk);
        source.setParam(Seraphis::kMacroDreamId, 0.3);
        source.setParam(Seraphis::kBodyResonanceId, static_cast<double>(kLoadedResonance));
        source.setParam(Seraphis::kBodyDampingId, 0.4);
        REQUIRE(source.processBlock(static_cast<Steinberg::int32>(kBlock)) == Steinberg::kResultOk);
        REQUIRE(source.proc->getState(&state) == Steinberg::kResultOk);
    }
    const auto rewound = [&state]() -> Steinberg::MemoryStream& {
        state.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        return state;
    };

    const std::vector<TimedNote> notes{{.at = 0, .pitch = 57}};

    // The reference: the same silent history with no class-(b) value moved, then
    // the same load.
    StereoRender fresh;
    {
        SeraphisTest::ProcessorFixture f;
        REQUIRE(f.prepare(kSampleRate, static_cast<Steinberg::int32>(kBlock)) == Steinberg::kResultOk);
        StereoRender history;
        renderSpan(f, 0, 3 * kBlock, kBlock, {}, {}, history);
        REQUIRE(f.proc->setState(&rewound()) == Steinberg::kResultOk);
        renderSpan(f, 0, kRender, kBlock, notes, {}, fresh);
    }
    const double peak = peakOf(fresh);
    INFO("reference peak " << peak);
    REQUIRE(peak > 1e-4);

    // The subject: silent history, a class-(b) step, one call into the ramp,
    // then setState() on the test thread before the next call.
    StereoRender loaded;
    {
        SeraphisTest::ProcessorFixture x;
        REQUIRE(x.prepare(kSampleRate, static_cast<Steinberg::int32>(kBlock)) == Steinberg::kResultOk);
        StereoRender history;
        renderSpan(x, 0, 2 * kBlock, kBlock, {}, {}, history);
        // Only class-(b) IDs whose consumer keeps no smoothing state of its own:
        // ContinuousBody stores 801 and 802 raw. A macro (Dream reaches the
        // reverb's own smoothed controls) or the wander depths (the stereo
        // stage's own smoothers) would leave class-(a) state mid-flight that no
        // load resets, which is not this test's subject.
        const std::vector<TimedParam> step{{.at = 0, .id = Seraphis::kBodyResonanceId, .normalized = 0.2},
                                           {.at = 0, .id = Seraphis::kBodyDampingId, .normalized = 0.7}};
        renderSpan(x, 0, kBlock, kBlock, {}, step, history);
        const float midRamp = deliveredResonance(*x.proc);
        INFO("delivered resonance one call into the ramp: " << midRamp);
        REQUIRE(midRamp < 0.7f);  // the 0.7 -> 0.2 ramp is under way...
        REQUIRE(midRamp > 0.2f);  // ...and not finished

        REQUIRE(x.proc->setState(&rewound()) == Steinberg::kResultOk);
        bool checkedSnap = false;
        renderSpan(x, 0, kRender, kBlock, notes, {}, loaded, [&](std::int64_t endAbs) {
            if (endAbs == kBlock) {
                // The first call after the load delivered the loaded value whole.
                REQUIRE(deliveredResonance(*x.proc) == kLoadedResonance);
                checkedSnap = true;
            }
        });
        REQUIRE(checkedSnap);
    }

    const Residual res = compareRenders(fresh, loaded);
    INFO("loaded-during-ramp vs loaded-at-rest: worst residual " << dbRePeak(res.worst, peak)
                                                              << " re peak, first sample over " << res.firstOver);
    REQUIRE(res.firstOver == -1);
}

}} // namespace KRATE_UNITY_ID
