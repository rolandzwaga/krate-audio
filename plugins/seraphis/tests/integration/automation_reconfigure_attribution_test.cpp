// ==============================================================================
// Seraphis: attribution of the automation scenario's reconfigure residual (block-rate T9.18, BR-213)
// ==============================================================================
// The block-rate probe's reconfigure check (tests/test_helpers/block_rate_probe.h, runReconfigureStateChecks) plays the
// automation scenario on a live instance, gives it the scenario's initial state again, re-configures it and plays the
// scenario once more; a fresh instance that loads the same state and configuration is the reference. Every "after
// <move>" state row reads 0 differing bytes, so what the live instance carries over is run state outside getState.
//
// Bisection (this TU):
// - Lanes: the live instance's FIRST pass drops one automation lane at a time; the second pass is the full scenario on
//   both sides. Only dropping the Resonator Bypass step (2.2007 s) removes the residual, and that step alone in the
//   first pass reproduces it.
// - Stage and member: after the move, before the first process(), every voice's ContinuousBody on the live instance
//   still holds resonatorBypass_ = true (SeraphisEngine -> SeraphisVoice -> ContinuousBody, continuous_body.h), which
//   ContinuousBody::reset() (from prepare() and from SeraphisEngine::silence() at deactivation) snapped its bypass
//   ramp to. The fresh body holds the construction value false. The first process() pushes the state's false, and the
//   live body ramps out of bypass over kSlotReleaseMs while the fresh one never was in it.
// - Moves: the five rate / block / setState-after-setup rows of BR-213 lose their residual when the first pass drops
//   the bypass step (the reactivate row is another leftover; see kMoves).
//
// kLeftoverOnBase: true while BR-213 is open. The task that returns ContinuousBody's setter-written bypass flag to its
// construction value (design 2.20) sets it false, which turns every reproduction check below into its fixed form.
// ==============================================================================

#include "controller/controller.h"
#include "parameters/dropdown_mappings.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include <krate/dsp/systems/seraphis_engine.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace S = Seraphis;
namespace T = Krate::TestSupport;
namespace D = Krate::TestSupport::BlockRateProbeDetail;
using Hooks = T::BlockRateHooks<S::Controller, S::Processor>;
using Inst = D::Instance<S::Controller, S::Processor>;

/// BR-213 open on this tree (see the banner).
constexpr bool kLeftoverOnBase = false;

double listNorm(int index, std::size_t entries) {
    return static_cast<double>(index) / static_cast<double>(entries - 1);
}

Hooks seraphisHooks() {
    Hooks hooks;
    hooks.plugin = "seraphis";
    return hooks;
}

/// The block-rate test's "automation" scenario (plugins/seraphis/tests/unit/block_rate_test.cpp), verbatim.
T::ProbeScenario automationScenario() {
    T::ProbeScenario s;
    s.named("automation");
    s.lasting(5.5)
        .note(0.05, 60, 0.8f, 3.8)
        .note(4.0, 64, 0.7f, 0.9)
        .ramp(0.4, 1.6, S::kMorphPositionId, 0.0, 0.33)
        .param(0.7731, S::kMacroDreamId, 0.8)
        .param(1.0123, S::kBodyMaterialId, listNorm(2, S::kBodyMaterialLabels.size()))
        .param(1.2229, S::kMorphState1Id, listNorm(6, S::kSpectralStateLabels.size()))
        .ramp(1.7, 2.6, S::kBodyResonanceId, 0.7, 0.2)
        .param(2.2007, S::kBodyResonatorBypassId, 1.0)
        .param(2.5013, S::kMorphTravelModeId, listNorm(1, S::kTravelModeLabels.size()))
        .param(2.5013, S::kMorphSyncNoteId, listNorm(2, S::kSyncNoteLabels.size()))
        .param(2.5013, S::kMorphSyncId, 1.0)
        .param(2.9001, S::kFxDelayMixId, 0.5)
        .param(3.1009, S::kFxDelaySyncId, 1.0)
        .param(3.3017, S::kSeedId, listNorm(5, S::kSeedLabels.size()))
        .ramp(3.4, 3.9, S::kMasterGainId, 0.5, 0.3)
        .param(3.9503, S::kCloudTiltId, 0.3)
        .param(3.9871, S::kEnvModeId, listNorm(1, S::kEnvelopeModeLabels.size()))
        .param(4.4441, S::kAtmosFreezeId, 1.0)
        .isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    return s;
}

/// The scenario's automation lanes removed (notes kept).
T::ProbeScenario withoutAutomation(T::ProbeScenario s) {
    s.steps.clear();
    s.ramps.clear();
    return s;
}

/// The scenario without the step of `id`.
T::ProbeScenario withoutStep(T::ProbeScenario s, Steinberg::Vst::ParamID id) {
    std::erase_if(s.steps, [id](const T::ProbeScenario::Step& st) { return st.id == id; });
    return s;
}

/// The processor's default state (the automation scenario has no state chunk of its own).
const std::string& initialState() {
    static const std::string chunk = [] {
        const Hooks hooks = seraphisHooks();
        Inst inst(hooks);
        return inst.saveState();
    }();
    return chunk;
}

/// The five reconfigure moves of the automation scenario this attribution covers (block_rate_baseline.txt, BR-213).
/// The sixth BR-213 row of the scenario, "44.1k/512 reactivate", is a different leftover: it reads +4.3 dB with or
/// without the bypass step, as the same row of sweep-cloud and transport fails with no bypass at all.
enum class MoveKind : std::uint8_t { RateBlock, SetStateAfterSetup };
struct Move {
    const char* label;
    MoveKind kind;
    double sr0;
    int b0;
    double sr1;
    int b1;
};
constexpr std::array<Move, 5> kMoves{{
    {.label = "192k/64 -> 44.1k/512", .kind = MoveKind::RateBlock, .sr0 = 192000.0, .b0 = 64, .sr1 = 44100.0, .b1 = 512},
    {.label = "44.1k/512 setState after setup", .kind = MoveKind::SetStateAfterSetup, .sr0 = 44100.0, .b0 = 512,
     .sr1 = 44100.0, .b1 = 512},
    {.label = "44.1k/8192 -> 44.1k/32", .kind = MoveKind::RateBlock, .sr0 = 44100.0, .b0 = 8192, .sr1 = 44100.0, .b1 = 32},
    {.label = "44.1k/512 -> 96k/64", .kind = MoveKind::RateBlock, .sr0 = 44100.0, .b0 = 512, .sr1 = 96000.0, .b1 = 64},
    {.label = "44.1k/64 -> 44.1k/8192", .kind = MoveKind::RateBlock, .sr0 = 44100.0, .b0 = 64, .sr1 = 44100.0, .b1 = 8192},
}};

/// Runs `firstPass` on the live instance at the move's first configuration, then the probe's move (the initial state
/// re-applied where the probe re-applies it), and leaves the instance active at the second configuration, unplayed.
void liveThroughMove(Inst& inst, const Move& mv, const T::ProbeScenario& firstPass, const D::MidiMap& mm,
                     const D::ParamInfo& info) {
    const D::Timeline tl0 = D::buildTimeline(firstPass, mv.sr0, mm, info);
    REQUIRE(inst.configure(mv.sr0, mv.b0));
    (void)inst.play(tl0, firstPass, D::fixedPlan(mv.b0));
    inst.deactivate();
    switch (mv.kind) {
        case MoveKind::RateBlock:
            REQUIRE(inst.loadState(initialState()));
            REQUIRE(inst.configure(mv.sr1, mv.b1));
            break;
        case MoveKind::SetStateAfterSetup:
            REQUIRE(inst.setup(mv.sr1, mv.b1));
            REQUIRE(inst.loadState(initialState()));
            inst.activate();
            break;
    }
}

/// Peak residual (dB re the reference peak) of the live instance after `firstPass` and the move, against a fresh
/// instance; the second pass is the full scenario on both sides.
D::NullResult residualAfterMove(const Move& mv, const T::ProbeScenario& firstPass) {
    const Hooks hooks = seraphisHooks();
    const T::ProbeScenario sc = automationScenario();
    const D::MidiMap mm = D::midiMapFor({sc}, D::resolveMidiMap<S::Controller>);
    const D::ParamInfo info = D::resolveParamInfo<S::Controller>(initialState());
    const D::Timeline tl1 = D::buildTimeline(sc, mv.sr1, mm, info);
    D::Render live;
    {
        Inst inst(hooks);
        liveThroughMove(inst, mv, firstPass, mm, info);
        live = inst.play(tl1, sc, D::fixedPlan(mv.b1));
    }
    const D::Render fresh = D::freshRender(hooks, initialState(), sc, tl1, mv.sr1, D::fixedPlan(mv.b1));
    D::requireUsableReference(fresh, sc, "attribution fresh reference");
    return D::compareRenders(fresh, live, live.length(), D::kNullBarLinear);
}

std::string laneName(Steinberg::Vst::ParamID id) {
    switch (id) {
        case S::kMorphPositionId: return "Morph Position (ramp)";
        case S::kMacroDreamId: return "Macro Dream";
        case S::kBodyMaterialId: return "Body Material";
        case S::kMorphState1Id: return "Morph State 1";
        case S::kBodyResonanceId: return "Body Resonance (ramp)";
        case S::kBodyResonatorBypassId: return "Body Resonator Bypass";
        case S::kMorphTravelModeId: return "Morph Travel Mode";
        case S::kMorphSyncNoteId: return "Morph Sync Note";
        case S::kMorphSyncId: return "Morph Sync";
        case S::kFxDelayMixId: return "Fx Delay Mix";
        case S::kFxDelaySyncId: return "Fx Delay Sync";
        case S::kSeedId: return "Seed";
        case S::kMasterGainId: return "Master Gain (ramp)";
        case S::kCloudTiltId: return "Cloud Tilt";
        case S::kEnvModeId: return "Envelope Mode";
        case S::kAtmosFreezeId: return "Atmosphere Freeze";
        default: return "parameter " + std::to_string(id);
    }
}

bool overBar(const D::NullResult& nr) { return nr.residualPeakDb > D::kNullBarDb; }

}  // namespace

// Per lane, on the "44.1k/512 setState after setup" move: the first pass drops one lane at a time.
TEST_CASE("Seraphis_AutomationReconfigure_LaneAttribution", "[seraphis][block-rate]") {
    const Move& mv = kMoves[1];
    const T::ProbeScenario full = automationScenario();
    const D::NullResult whole = residualAfterMove(mv, full);
    const D::NullResult none = residualAfterMove(mv, withoutAutomation(full));
    std::ostringstream table;
    table << "BR-213 lane attribution, " << mv.label << " (bar " << D::kNullBarDb << " dB)\n"
          << "  full first pass: " << D::fmt(whole.residualPeakDb, 3) << " dB (rms " << D::fmt(whole.residualRmsDb, 3)
          << " dB, first over the bar at sample " << whole.firstOver << ")\n"
          << "  first pass without automation: " << D::fmt(none.residualPeakDb, 3) << " dB\n";

    // Every lane dropped in turn: only the bypass step's absence removes the residual.
    std::vector<std::pair<std::string, D::NullResult>> dropped;
    for (std::size_t k = 0; k < full.steps.size(); ++k) {
        T::ProbeScenario first = full;
        first.steps.erase(first.steps.begin() + static_cast<std::ptrdiff_t>(k));
        dropped.emplace_back(laneName(full.steps[k].id), residualAfterMove(mv, first));
    }
    for (std::size_t k = 0; k < full.ramps.size(); ++k) {
        T::ProbeScenario first = full;
        first.ramps.erase(first.ramps.begin() + static_cast<std::ptrdiff_t>(k));
        dropped.emplace_back(laneName(full.ramps[k].id), residualAfterMove(mv, first));
    }
    T::ProbeScenario bypassOnly = withoutAutomation(full);
    for (const auto& st : full.steps)
        if (st.id == S::kBodyResonatorBypassId) bypassOnly.steps.push_back(st);
    const D::NullResult alone = residualAfterMove(mv, bypassOnly);
    for (const auto& [name, nr] : dropped) table << "  without " << name << ": " << D::fmt(nr.residualPeakDb, 3) << " dB\n";
    table << "  the Body Resonator Bypass step alone: " << D::fmt(alone.residualPeakDb, 3) << " dB\n";
    WARN(table.str());
    INFO(table.str());

    CHECK(overBar(whole) == kLeftoverOnBase);  // reproduces the BR-213 rows
    CHECK_FALSE(overBar(none));
    CHECK(overBar(alone) == kLeftoverOnBase);
    for (const auto& [name, nr] : dropped) {
        INFO("without " << name);
        if (name == laneName(S::kBodyResonatorBypassId)) {
            CHECK_FALSE(overBar(nr));
        } else {
            CHECK(overBar(nr) == kLeftoverOnBase);
        }
    }
}

// The stage and the member: right after the move, before the first process(), the live engine's voices still hold the
// first pass's resonator bypass in their ContinuousBody; the fresh instance's hold the construction value.
TEST_CASE("Seraphis_AutomationReconfigure_BodyBypassMember", "[seraphis][block-rate]") {
    const Hooks hooks = seraphisHooks();
    const Move& mv = kMoves[1];
    const T::ProbeScenario full = automationScenario();
    T::ProbeScenario bypassOnly = withoutAutomation(full);
    for (const auto& st : full.steps)
        if (st.id == S::kBodyResonatorBypassId) bypassOnly.steps.push_back(st);
    const D::MidiMap mm = D::midiMapFor({full}, D::resolveMidiMap<S::Controller>);
    const D::ParamInfo info = D::resolveParamInfo<S::Controller>(initialState());
    const D::Timeline tl = D::buildTimeline(full, mv.sr1, mm, info);
    const auto bypassedVoices = [](S::Processor& proc) {
        std::size_t n = 0;
        for (std::size_t v = 0; v < Krate::DSP::SeraphisEngine::kMaxVoices; ++v)
            if (proc.engineForTest()->getVoice(v).body().isResonatorBypass()) ++n;
        return n;
    };

    Inst live(hooks);
    liveThroughMove(live, mv, bypassOnly, mm, info);
    Inst fresh(hooks);
    REQUIRE(fresh.loadState(initialState()));
    REQUIRE(fresh.configure(mv.sr1, mv.b1));
    const std::size_t liveBefore = bypassedVoices(live.processor());
    const std::size_t freshBefore = bypassedVoices(fresh.processor());
    // One block: the first process() pushes the loaded state's voice parameters to every voice.
    (void)live.play(tl, full, D::fixedPlan(mv.b1), mv.b1);
    (void)fresh.play(tl, full, D::fixedPlan(mv.b1), mv.b1);
    const std::size_t liveAfter = bypassedVoices(live.processor());
    const std::size_t freshAfter = bypassedVoices(fresh.processor());
    WARN("voices whose ContinuousBody::isResonatorBypass() is set, before the first process(): live " << liveBefore
         << ", fresh " << freshBefore << "; after it: live " << liveAfter << ", fresh " << freshAfter);

    CHECK(freshBefore == std::size_t{0});
    CHECK((liveBefore == Krate::DSP::SeraphisEngine::kMaxVoices) == kLeftoverOnBase);
    CHECK(liveAfter == std::size_t{0});
    CHECK(freshAfter == std::size_t{0});
}

// The five moves: the first pass without the bypass step leaves no residual at any of them.
TEST_CASE("Seraphis_AutomationReconfigure_EveryMove", "[seraphis][block-rate]") {
    const T::ProbeScenario full = automationScenario();
    const T::ProbeScenario noBypass = withoutStep(full, S::kBodyResonatorBypassId);
    std::ostringstream table;
    std::vector<std::pair<D::NullResult, D::NullResult>> rows;
    for (const Move& mv : kMoves) {
        rows.emplace_back(residualAfterMove(mv, full), residualAfterMove(mv, noBypass));
        table << "  " << mv.label << ": full " << D::fmt(rows.back().first.residualPeakDb, 3)
              << " dB, without the bypass step " << D::fmt(rows.back().second.residualPeakDb, 3) << " dB\n";
    }
    WARN("BR-213 per move (bar " << D::kNullBarDb << " dB)\n" << table.str());
    INFO(table.str());
    for (std::size_t i = 0; i < kMoves.size(); ++i) {
        INFO(kMoves[i].label);
        CHECK(overBar(rows[i].first) == kLeftoverOnBase);
        CHECK_FALSE(overBar(rows[i].second));
    }
}

}} // namespace KRATE_UNITY_ID
