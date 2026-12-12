// ==============================================================================
// Profundum: block size and sample rate (B1..B4 of specs/block-rate-audit/)
// ==============================================================================
// Profundum's permanent block-size and sample-rate test, built on the shared probe (tests/test_helpers/block_rate_probe.h):
// the render at any block size 1..8192 and at varying sizes nulls against the 512-sample render (B1); 44.1, 48, 88.2, 96,
// 176.4 and 192 kHz do the same thing in physical units (B2, B3: 44.1 kHz is the voicing reference); no crash, NaN,
// allocation or silence at any rate x block, zero-length blocks and live re-configuration work (B4). Rows that fail today
// are listed in plugins/profundum/tests/block_rate_baseline.txt (a failing row that is not listed fails the case, and so
// does a listed row that now passes: a fix deletes its rows).
//
// Profundum (mass bass instrument): 1 event input, 1 stereo output, latency 1.4512 ms, 64 samples at 44.1 kHz
// (ProfundumEngine::limiterLookaheadSamplesAt). The engine renders on its own 32-sample control grid
// (ProfundumEngine::kControlInterval) with fixed 32-sample arrays, so no buffer is sized from maxSamplesPerBlock
// (processor.cpp, profundum_engine.h; `grep maxSamplesPerBlock plugins/profundum/src` finds nothing). process() takes the
// last point of every parameter queue and pushes it once per call; events are placed by slicing.
// Scenarios (FULL): the default state, parameter automation (morph position, macros, Mass, output gain), dense events, a
// tempo-synced Motion cycle with tempo change and stop / play, low notes 31 Hz (B0) and 78 Hz (D#2), Drop, a legato glide,
// Mass dynamics, Morph Modulation, the stereo field, the Anchor, and three that reach the rate defects the low notes
// cannot: high-E3 (E3, 164.8 Hz: 64 partials reach 10.5 kHz, inside the 24 bands up to 16 kHz), stiff-E2 (Stiffness at
// its maximum, E2) and hot (Output Gain, Clean / Violent, Mass and velocity at their maximum on A1: peaks at the -1 dBFS
// output ceiling, measured by the fingerprint case). BROAD: E1 and A1 (the E1 x 64 partials reach only 2.6 kHz), every factory preset.
//
// Cases: Profundum_BlockRate_<group>_<k>, tags [block-rate][profundum]. Per push: block-null, contract, reconfigure and
// state of the hand-written scenarios, and the rate check at 48 and 192 kHz. [long]: the factory-preset sweeps and the
// remaining rates (88.2, 96, 176.4 kHz). Hidden: Profundum_BlockRate_ReferenceFingerprint ([.][block-rate][fingerprint]),
// every scenario and every factory preset at 44.1 kHz / 512, into $BLOCK_RATE_FINGERPRINT_DIR/profundum-fingerprint.csv.
// ==============================================================================

// Set by plugins/profundum/tests/CMakeLists.txt; the fallback lets a bare compile (tools/check-portability.js) parse the TU.
#ifndef PROFUNDUM_BLOCK_RATE_BASELINE
#define PROFUNDUM_BLOCK_RATE_BASELINE "block_rate_baseline.txt"
#endif

#include "controller/controller.h"
#include "parameters/morph_mod_params.h"
#include "parameters/note_params.h"
#include "parameters/sound_param_table.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace P = Profundum;
namespace T = Krate::TestSupport;
using Hooks = T::BlockRateHooks<P::Controller, P::Processor>;
using Steinberg::Vst::ParamID;

constexpr int kB0 = 23;   // 30.87 Hz
constexpr int kE1 = 28;   // 41.20 Hz
constexpr int kA1 = 33;   // 55.00 Hz
constexpr int kDs2 = 39;  // 77.78 Hz
constexpr int kE2 = 40;   // 82.41 Hz

double hz(int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); }

/// A continuous E-parameter: plain value -> normalized, through the plugin's own law.
double plainNorm(ParamID id, double plain) {
    const P::SoundParamRow* row = P::soundRowOf(id);
    REQUIRE(row != nullptr);
    return P::normalizedFromPlain(P::lawOf(row->leaf), plain);
}

/// A list parameter: index -> normalized, through the registered step count.
double listNorm(ParamID id, int index) {
    static const std::vector<std::pair<ParamID, int>> steps = [] {
        std::vector<std::pair<ParamID, int>> out;
        Steinberg::Vst::HostApplication host;
        auto controller = Steinberg::owned(new P::Controller());
        REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
        for (Steinberg::int32 i = 0; i < controller->getParameterCount(); ++i) {
            Steinberg::Vst::ParameterInfo info{};
            controller->getParameterInfo(i, info);
            out.emplace_back(info.id, info.stepCount);
        }
        controller->terminate();
        return out;
    }();
    int stepCount = 0;
    for (const auto& [pid, count] : steps) {
        if (pid == id) stepCount = count;
    }
    INFO("parameter " << id << " is a registered list parameter");
    REQUIRE(stepCount > 0);
    return static_cast<double>(index) / static_cast<double>(stepCount);
}

Hooks makeHooks() {
    Hooks hooks;
    hooks.plugin = "profundum";
    hooks.presetDir = PROFUNDUM_RESOURCES_DIR "/presets";
    hooks.baselineFile = PROFUNDUM_BLOCK_RATE_BASELINE;
    hooks.hasFlushParam = true;
    hooks.flushParam = P::kOutputGainId;  // output gain to -inf: audible from the flush on
    hooks.flushValue = 0.0;
    hooks.presetScenario = [](const std::filesystem::path&) {
        T::ProbeScenario s;
        s.lasting(2.0).note(0.05, kA1, 0.8f, 0.8);
        return s;
    };
    return hooks;
}

/// Endpoint B made different from A (Edit Target stays on B for the rest of the scenario).
void distinctEndpointB(T::ProbeScenario& s) {
    s.param(0.0, P::kMorphEditTargetId, 1.0)
        .param(0.0, P::kCharacterAmountId, 0.8)
        .param(0.0, P::kFoldAmountId, 0.6)
        .param(0.0, P::kCoreEdgeId, 0.85)
        .param(0.0, P::kCoreBodyId, 0.2);
}

/// A controller stream: one lone point every dt seconds from t0 to t1, rising linearly from `from` to `to`.
void controllerStream(T::ProbeScenario& s, ParamID id, double t0, double t1, double dt, double from, double to) {
    const auto n = static_cast<int>(std::llround((t1 - t0) / dt));
    for (int k = 0; k <= n; ++k) {
        s.param(t0 + k * dt, id, from + (to - from) * static_cast<double>(k) / static_cast<double>(n));
    }
}

T::ProbeScenario scenario(const std::string& key) {
    T::ProbeScenario s;
    s.named(key);
    if (key == "default") {
        s.lasting(2.5).note(0.1, kA1, 0.8f, 1.2).pitchedAt(hz(kA1));
    } else if (key == "automation") {
        s.lasting(3.0).note(0.1, kE1, 0.8f, 2.4).pitchedAt(hz(kE1));
        distinctEndpointB(s);
        s.ramp(0.3, 1.3, P::kMorphPositionId, 0.0, 1.0)
            .param(0.7731, P::kMacroWeightId, 0.8)
            .param(1.0123, P::kMassId, 0.85)
            .ramp(1.4, 2.0, P::kMacroDarkBrightId, 0.5, 0.9)
            .ramp(2.05, 2.3, P::kMacroTightLooseId, 0.5, 0.2)
            .param(2.2007, P::kOutputGainId, 0.7);
    } else if (key == "dense-events") {
        // Poly, 8 voices. Odd offsets; on 44.1 kHz / 512 block boundaries (k * 512 / 44100 s); note-on and note-off
        // inside one block (2 ms notes); notes overlapping and retriggered.
        s.lasting(1.5).param(0.0, P::kVoiceModeId, 1.0).param(0.0, P::kPolyphonyId, 1.0);
        const double blk = 512.0 / 44100.0;
        s.note(0.0123457, kE1, 0.9f, 0.4)
            .note(20 * blk, kA1, 0.7f, 0.3)
            .note(0.1013, kDs2, 0.6f, 0.002)
            .note(0.2229, 45, 0.5f, 0.25)
            .note(40 * blk, kE1, 1.0f, 0.2)
            .note(40 * blk + 7.0 / 44100.0, kB0, 0.4f, 0.0015)
            .note(0.6, 36, 0.8f, 0.002)
            .note(0.6031, 43, 0.8f, 0.5)
            .note(60 * blk, kA1, 0.3f, 60 * blk)
            .note(0.8899, kE2, 0.9f, 0.003)
            .note(0.9411, 31, 0.75f, 0.4)
            .note(1.2345, kE1, 0.85f, 0.15);
    } else if (key == "transport") {
        // Motion: Cycle, target Depth, amount and depth full, synced at 1/8 (120 BPM: 4 Hz), tempo 120 -> 90 at 2.0 s,
        // stop at 3.0 s, play at 3.25 s.
        s.lasting(4.0)
            .note(0.05, kA1, 0.8f, 3.6)
            .param(0.0, P::kMotionSourceId, listNorm(P::kMotionSourceId, 2))
            .param(0.0, P::kMotionTargetId, listNorm(P::kMotionTargetId, 1))
            .param(0.0, P::kMotionAmountId, 1.0)
            .param(0.0, P::kMotionDepthId, 1.0)
            .param(0.0, P::kMotionCycleSyncId, 1.0)
            .param(0.0, P::kMotionCycleSyncRateId, listNorm(P::kMotionCycleSyncRateId, 10))
            .startTempo(120.0)
            .tempo(2.0003, 90.0)
            .stop(3.0001)
            .play(3.2507)
            .isModulated(4.0, 0.3, 1.95);
    } else if (key == "low-B0") {
        s.lasting(2.0).note(0.05, kB0, 0.8f, 1.4).pitchedAt(hz(kB0));
    } else if (key == "low-E1") {
        s.broad().lasting(2.0).note(0.05, kE1, 0.8f, 1.4).pitchedAt(hz(kE1));
    } else if (key == "low-A1") {
        s.broad().lasting(2.0).note(0.05, kA1, 0.8f, 1.4).pitchedAt(hz(kA1));
    } else if (key == "low-Ds2") {
        s.lasting(2.0).note(0.05, kDs2, 0.8f, 1.4).pitchedAt(hz(kDs2));
    } else if (key == "high-E3") {
        // E3 (164.81 Hz): 64 partials reach 10.5 kHz, inside the 24 bands up to 16 kHz (BR-113, BR-115).
        s.lasting(2.0).note(0.05, 52, 0.8f, 1.4).pitchedAt(hz(52));
    } else if (key == "stiff-E2") {
        // Stiffness at its maximum (a percent law, normalized 1.0), E2.
        s.lasting(2.0).param(0.0, P::kCoreStiffnessId, 1.0).note(0.05, kE2, 0.8f, 1.4).pitchedAt(hz(kE2));
    } else if (key == "hot") {
        // Output Gain, Clean / Violent, Mass and velocity at their maximum: the 44.1 kHz / 512 fingerprint reads peak_db -1.007
        // (the -1 dBFS output ceiling) at rms -14.6 dB, 2.7 dB hotter than the default scenario, so the limiter is working
        // (BR-114, BR-115).
        s.lasting(2.0)
            .param(0.0, P::kOutputGainId, 1.0)
            .param(0.0, P::kMacroCleanViolentId, 1.0)
            .param(0.0, P::kMassId, 1.0)
            .note(0.05, kA1, 1.0f, 1.4)
            .pitchedAt(hz(kA1));
    } else if (key == "drop") {
        // Drop 12 st over 80 ms: the pitch after the drop and the onset envelope.
        s.lasting(2.0)
            .param(0.0, P::kDropAmountId, plainNorm(P::kDropAmountId, 12.0))
            .param(0.0, P::kDropTimeId, plainNorm(P::kDropTimeId, 80.0))
            .note(0.1, kA1, 0.9f, 1.0)
            .note(1.3, kE1, 0.6f, 0.4)
            .pitchWindow(0.4, 1.05, hz(kA1));
    } else if (key == "glide") {
        // Mono, legato, portamento 200 ms (Always, Constant Time): E1 -> E2 overlapping at 0.6 s.
        s.lasting(2.2)
            .param(0.0, P::kNoteLegatoId, 1.0)
            .param(0.0, P::kNotePortamentoId, P::normalizedFromPlain(P::kPortamentoLaw, 200.0))
            .note(0.1, kE1, 0.8f, 1.0)
            .note(0.6, kE2, 0.8f, 1.0)
            .pitchWindow(0.3, 0.58, hz(kE1))
            .pitchWindow(1.0, 1.58, hz(kE2));
    } else if (key == "mass") {
        // Mass ramp under a held note, Clean/Violent up, transient shaping, then a soft note (velocity -> Mass dynamics).
        s.lasting(3.0)
            .param(0.0, P::kMacroCleanViolentId, 0.8)
            .param(0.0, P::kDynamicsTransientAttackId, 0.9)
            .param(0.0, P::kDynamicsTransientSustainId, 0.2)
            .note(0.05, kE1, 1.0f, 1.6)
            .ramp(0.3, 1.3, P::kMassId, 0.2, 1.0)
            .note(1.9, kE1, 0.3f, 0.6);
    } else if (key == "morph-mod") {
        // Morph Modulation: Cycle (sine) at 2 Hz, amount full, between distinct endpoints.
        s.lasting(3.5).note(0.05, kA1, 0.8f, 3.0);
        distinctEndpointB(s);
        s.param(0.0, P::kMorphModSourceId, listNorm(P::kMorphModSourceId, 2))
            .param(0.0, P::kMorphModAmountId, 1.0)
            .param(0.0, P::kMorphModCycleShapeId, 0.0)
            .param(0.0, P::kMorphModCycleRateId, P::normalizedFromPlain(P::kMorphModRateLaw, 2.0))
            .isModulated(2.0, 0.5, 3.0);
    } else if (key == "stereo-field") {
        // Wide image, full spread, field motion by the Cycle.
        s.lasting(3.0)
            .note(0.05, kA1, 0.8f, 2.5)
            .param(0.0, P::kFieldImageModeId, listNorm(P::kFieldImageModeId, 2))
            .param(0.0, P::kFieldSpreadId, 1.0)
            .param(0.0, P::kFieldMotionDepthId, 1.0)
            .param(0.0, P::kFieldMotionSourceId, listNorm(P::kFieldMotionSourceId, 1))
            .param(0.0, P::kFieldMotionRateId, 0.5)
            .isModulated(0.0, 0.4, 2.5);
    } else if (key == "anchor") {
        // Anchor at full level with full punch, two staccato low notes.
        s.lasting(1.8)
            .param(0.0, P::kAnchorLevelId, 1.0)
            .param(0.0, P::kAnchorPunchBoostId, 1.0)
            .note(0.05, kB0, 1.0f, 0.4)
            .note(0.8, kB0, 0.7f, 0.4)
            .pitchedAt(hz(kB0));
    } else if (key == "controllers") {
        // BR-109: the MIDI-mapped controllers as lone points, one per message (section 7), under one held A1: Pitch
        // Bend every 3 ms 0.5 -> 1.0 over 0.30-0.80 s, Mod Wheel every 5 ms 0 -> 1 over 0.90-1.30 s, Channel Pressure
        // every 5 ms 0 -> 0.8 over 1.35-1.60 s. No pitchedAt: the bend moves the pitch.
        s.lasting(2.0).note(0.05, kA1, 0.8f, 1.8);
        controllerStream(s, P::kPitchBendId, 0.30, 0.80, 0.003, 0.5, 1.0);
        controllerStream(s, P::kModWheelId, 0.90, 1.30, 0.005, 0.0, 1.0);
        controllerStream(s, P::kChannelPressureId, 1.35, 1.60, 0.005, 0.0, 0.8);
    } else {
        FAIL("unknown scenario " << key);
    }
    return s;
}

void run(const std::string& caseName, T::BlockRateCheck check, std::vector<T::ProbeScenario> scenarios,
         T::ProbeSlice slice = {}) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check, .scenarios = std::move(scenarios),
                                                        .name = caseName, .slice = slice});
}
void runKey(const std::string& caseName, T::BlockRateCheck check, const std::string& key, T::ProbeSlice slice = {}) {
    run(caseName, check, {scenario(key)}, slice);
}
void runPresets(const std::string& caseName, T::BlockRateCheck check, std::size_t batch, std::size_t batches) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check,
                                                        .scenarios = T::factoryPresetScenarios(hooks, batch, batches),
                                                        .name = caseName});
}

}  // namespace

// One TEST_CASE per line (Catch2 names its functions by line). `name` is the case name of every baseline key.
#define BR_CASE(name, tags, ...)                                             \
    TEST_CASE("Profundum_BlockRate_" name, "[block-rate][profundum]" tags) { \
        const std::string caseName = "Profundum_BlockRate_" name;            \
        __VA_ARGS__;                                                         \
    }

// The hidden reference fingerprint: every scenario and every factory preset at 44.1 kHz / 512.
TEST_CASE("Profundum_BlockRate_ReferenceFingerprint", "[.][block-rate][fingerprint][profundum]") {
    const Hooks hooks = makeHooks();
    std::vector<T::ProbeScenario> all;
    for (const char* k : {"default", "automation", "dense-events", "transport", "low-B0", "low-E1", "low-A1", "low-Ds2",
                          "high-E3", "stiff-E2", "hot", "drop", "glide", "mass", "morph-mod", "stereo-field", "anchor"})
        all.push_back(scenario(k));
    all.push_back(scenario("controllers"));  // T3.3 (BR-109)
    for (auto& p : T::factoryPresetScenarios(hooks, 0, 1)) all.push_back(std::move(p));
    T::writeReferenceFingerprint(hooks, all);
}

// ---- block-null (B1): every block plan against 512 ----
BR_CASE("Null_default_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default", {0, 2}))
BR_CASE("Null_default_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default", {1, 2}))
BR_CASE("Null_automation_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "automation", {0, 2}))
BR_CASE("Null_automation_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "automation", {1, 2}))
BR_CASE("Null_dense-events_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "dense-events", {0, 2}))
BR_CASE("Null_dense-events_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "dense-events", {1, 2}))
BR_CASE("Null_transport_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "transport", {0, 3}))
BR_CASE("Null_transport_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "transport", {1, 3}))
BR_CASE("Null_transport_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "transport", {2, 3}))
BR_CASE("Null_low-B0_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "low-B0", {0, 2}))
BR_CASE("Null_low-B0_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "low-B0", {1, 2}))
BR_CASE("Null_low-Ds2_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "low-Ds2", {0, 2}))
BR_CASE("Null_low-Ds2_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "low-Ds2", {1, 2}))
BR_CASE("Null_high-E3_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "high-E3", {0, 2}))
BR_CASE("Null_high-E3_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "high-E3", {1, 2}))
BR_CASE("Null_stiff-E2_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "stiff-E2", {0, 2}))
BR_CASE("Null_stiff-E2_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "stiff-E2", {1, 2}))
BR_CASE("Null_hot_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "hot", {0, 2}))
BR_CASE("Null_hot_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "hot", {1, 2}))
BR_CASE("Null_drop_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "drop", {0, 2}))
BR_CASE("Null_drop_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "drop", {1, 2}))
BR_CASE("Null_glide_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "glide", {0, 2}))
BR_CASE("Null_glide_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "glide", {1, 2}))
BR_CASE("Null_mass_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mass", {0, 2}))
BR_CASE("Null_mass_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mass", {1, 2}))
BR_CASE("Null_morph-mod_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "morph-mod", {0, 2}))
BR_CASE("Null_morph-mod_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "morph-mod", {1, 2}))
BR_CASE("Null_stereo-field_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "stereo-field", {0, 2}))
BR_CASE("Null_stereo-field_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "stereo-field", {1, 2}))
BR_CASE("Null_anchor_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "anchor", {0, 2}))
BR_CASE("Null_anchor_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "anchor", {1, 2}))
BR_CASE("Null_low-E1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "low-E1"))
BR_CASE("Null_low-A1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "low-A1"))
BR_CASE("Null_controllers_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "controllers", {0, 2}))
BR_CASE("Null_controllers_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "controllers", {1, 2}))

// ---- the delivery policy of every registered ID (design section 3 Profundum (3), 5.1): the MIDI-mapped Pitch Bend,
//      Mod Wheel and Channel Pressure are Controller, Sustain is Pedal, every ID with stepCount > 0 is Discrete, the
//      rest Continuous. The processor keeps its own table (it includes no controller code); this case holds it to the
//      controller's registration. ----
TEST_CASE("Profundum_BlockRate_Policy_registered", "[block-rate][profundum]") {
    using Krate::Plugins::AutomationPolicy;
    namespace D = T::BlockRateProbeDetail;
    const D::ParamInfo info = D::resolveParamInfo<P::Controller>("");
    REQUIRE_FALSE(info.empty());
    for (const D::ParamFacts& f : info) {
        AutomationPolicy expected = AutomationPolicy::Continuous;
        if (f.id == P::kSustainPedalId) {
            expected = AutomationPolicy::Pedal;
        } else if (f.controller) {
            expected = AutomationPolicy::Controller;
        } else if (f.stepCount > 0) {
            expected = AutomationPolicy::Discrete;
        }
        INFO("param " << f.id << " stepCount " << f.stepCount << " midi-mapped " << f.controller);
        CHECK(static_cast<int>(P::Processor::policyOf(f.id)) == static_cast<int>(expected));
    }
    for (const ParamID id : {P::kPitchBendId, P::kModWheelId, P::kChannelPressureId}) {
        INFO("param " << id);
        CHECK(P::Processor::policyOf(id) == AutomationPolicy::Controller);
    }
}

// ---- contract (B4): zero-length blocks, flush heard in the next block ----
BR_CASE("Contract_default_0", "", runKey(caseName, T::BlockRateCheck::Contract, "default", {0, 3}))
BR_CASE("Contract_default_1", "", runKey(caseName, T::BlockRateCheck::Contract, "default", {1, 3}))
BR_CASE("Contract_default_2", "", runKey(caseName, T::BlockRateCheck::Contract, "default", {2, 3}))
BR_CASE("Contract_automation_0", "", runKey(caseName, T::BlockRateCheck::Contract, "automation", {0, 3}))
BR_CASE("Contract_automation_1", "", runKey(caseName, T::BlockRateCheck::Contract, "automation", {1, 3}))
BR_CASE("Contract_automation_2", "", runKey(caseName, T::BlockRateCheck::Contract, "automation", {2, 3}))
BR_CASE("Contract_dense-events_0", "", runKey(caseName, T::BlockRateCheck::Contract, "dense-events", {0, 3}))
BR_CASE("Contract_dense-events_1", "", runKey(caseName, T::BlockRateCheck::Contract, "dense-events", {1, 3}))
BR_CASE("Contract_dense-events_2", "", runKey(caseName, T::BlockRateCheck::Contract, "dense-events", {2, 3}))
BR_CASE("Contract_transport_0", "", runKey(caseName, T::BlockRateCheck::Contract, "transport", {0, 3}))
BR_CASE("Contract_transport_1", "", runKey(caseName, T::BlockRateCheck::Contract, "transport", {1, 3}))
BR_CASE("Contract_transport_2", "", runKey(caseName, T::BlockRateCheck::Contract, "transport", {2, 3}))
BR_CASE("Contract_low-B0", "", runKey(caseName, T::BlockRateCheck::Contract, "low-B0"))
BR_CASE("Contract_low-Ds2", "", runKey(caseName, T::BlockRateCheck::Contract, "low-Ds2"))
BR_CASE("Contract_high-E3", "", runKey(caseName, T::BlockRateCheck::Contract, "high-E3"))
BR_CASE("Contract_stiff-E2", "", runKey(caseName, T::BlockRateCheck::Contract, "stiff-E2"))
BR_CASE("Contract_hot", "", runKey(caseName, T::BlockRateCheck::Contract, "hot"))
BR_CASE("Contract_drop", "", runKey(caseName, T::BlockRateCheck::Contract, "drop"))
BR_CASE("Contract_glide", "", runKey(caseName, T::BlockRateCheck::Contract, "glide"))
BR_CASE("Contract_mass", "", runKey(caseName, T::BlockRateCheck::Contract, "mass"))
BR_CASE("Contract_morph-mod", "", runKey(caseName, T::BlockRateCheck::Contract, "morph-mod"))
BR_CASE("Contract_stereo-field", "", runKey(caseName, T::BlockRateCheck::Contract, "stereo-field"))
BR_CASE("Contract_anchor", "", runKey(caseName, T::BlockRateCheck::Contract, "anchor"))

// ---- reconfigure and state (B4) ----
BR_CASE("Reconfigure_default", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "default"))
BR_CASE("Reconfigure_automation", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "automation"))
BR_CASE("Reconfigure_dense-events", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "dense-events"))
BR_CASE("Reconfigure_transport", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "transport"))
BR_CASE("Reconfigure_low-B0", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "low-B0"))
BR_CASE("Reconfigure_low-Ds2", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "low-Ds2"))
BR_CASE("Reconfigure_high-E3", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "high-E3"))
BR_CASE("Reconfigure_stiff-E2", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "stiff-E2"))
BR_CASE("Reconfigure_hot", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "hot"))
BR_CASE("Reconfigure_drop", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "drop"))
BR_CASE("Reconfigure_glide", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "glide"))
BR_CASE("Reconfigure_mass", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "mass"))
BR_CASE("Reconfigure_morph-mod", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "morph-mod"))
BR_CASE("Reconfigure_stereo-field", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "stereo-field"))
BR_CASE("Reconfigure_anchor", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "anchor"))
BR_CASE("State_broad", "", run(caseName, T::BlockRateCheck::ReconfigureState, {scenario("low-E1"), scenario("low-A1")}))

// ---- rates (B2, B3): 48 and 192 kHz per push, 88.2, 96 and 176.4 kHz [long] ----
BR_CASE("Rate_default_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "default", {0, 5}))
BR_CASE("Rate_default_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default", {1, 5}))
BR_CASE("Rate_default_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default", {2, 5}))
BR_CASE("Rate_default_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default", {3, 5}))
BR_CASE("Rate_default_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "default", {4, 5}))
BR_CASE("Rate_automation_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "automation", {0, 5}))
BR_CASE("Rate_automation_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "automation", {1, 5}))
BR_CASE("Rate_automation_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "automation", {2, 5}))
BR_CASE("Rate_automation_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "automation", {3, 5}))
BR_CASE("Rate_automation_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "automation", {4, 5}))
BR_CASE("Rate_dense-events_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "dense-events", {0, 5}))
BR_CASE("Rate_dense-events_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "dense-events", {1, 5}))
BR_CASE("Rate_dense-events_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "dense-events", {2, 5}))
BR_CASE("Rate_dense-events_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "dense-events", {3, 5}))
BR_CASE("Rate_dense-events_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "dense-events", {4, 5}))
BR_CASE("Rate_transport_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "transport", {0, 5}))
BR_CASE("Rate_transport_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "transport", {1, 5}))
BR_CASE("Rate_transport_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "transport", {2, 5}))
BR_CASE("Rate_transport_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "transport", {3, 5}))
BR_CASE("Rate_transport_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "transport", {4, 5}))
BR_CASE("Rate_low-B0_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "low-B0", {0, 5}))
BR_CASE("Rate_low-B0_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "low-B0", {1, 5}))
BR_CASE("Rate_low-B0_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "low-B0", {2, 5}))
BR_CASE("Rate_low-B0_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "low-B0", {3, 5}))
BR_CASE("Rate_low-B0_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "low-B0", {4, 5}))
BR_CASE("Rate_low-Ds2_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "low-Ds2", {0, 5}))
BR_CASE("Rate_low-Ds2_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "low-Ds2", {1, 5}))
BR_CASE("Rate_low-Ds2_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "low-Ds2", {2, 5}))
BR_CASE("Rate_low-Ds2_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "low-Ds2", {3, 5}))
BR_CASE("Rate_low-Ds2_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "low-Ds2", {4, 5}))
BR_CASE("Rate_high-E3_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "high-E3", {0, 5}))
BR_CASE("Rate_high-E3_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "high-E3", {1, 5}))
BR_CASE("Rate_high-E3_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "high-E3", {2, 5}))
BR_CASE("Rate_high-E3_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "high-E3", {3, 5}))
BR_CASE("Rate_high-E3_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "high-E3", {4, 5}))
BR_CASE("Rate_stiff-E2_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "stiff-E2", {0, 5}))
BR_CASE("Rate_stiff-E2_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "stiff-E2", {1, 5}))
BR_CASE("Rate_stiff-E2_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "stiff-E2", {2, 5}))
BR_CASE("Rate_stiff-E2_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "stiff-E2", {3, 5}))
BR_CASE("Rate_stiff-E2_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "stiff-E2", {4, 5}))
BR_CASE("Rate_hot_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "hot", {0, 5}))
BR_CASE("Rate_hot_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "hot", {1, 5}))
BR_CASE("Rate_hot_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "hot", {2, 5}))
BR_CASE("Rate_hot_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "hot", {3, 5}))
BR_CASE("Rate_hot_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "hot", {4, 5}))
BR_CASE("Rate_drop_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "drop", {0, 5}))
BR_CASE("Rate_drop_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "drop", {1, 5}))
BR_CASE("Rate_drop_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "drop", {2, 5}))
BR_CASE("Rate_drop_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "drop", {3, 5}))
BR_CASE("Rate_drop_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "drop", {4, 5}))
BR_CASE("Rate_glide_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "glide", {0, 5}))
BR_CASE("Rate_glide_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "glide", {1, 5}))
BR_CASE("Rate_glide_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "glide", {2, 5}))
BR_CASE("Rate_glide_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "glide", {3, 5}))
BR_CASE("Rate_glide_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "glide", {4, 5}))
BR_CASE("Rate_mass_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "mass", {0, 5}))
BR_CASE("Rate_mass_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mass", {1, 5}))
BR_CASE("Rate_mass_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mass", {2, 5}))
BR_CASE("Rate_mass_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mass", {3, 5}))
BR_CASE("Rate_mass_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "mass", {4, 5}))
BR_CASE("Rate_morph-mod_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "morph-mod", {0, 5}))
BR_CASE("Rate_morph-mod_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "morph-mod", {1, 5}))
BR_CASE("Rate_morph-mod_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "morph-mod", {2, 5}))
BR_CASE("Rate_morph-mod_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "morph-mod", {3, 5}))
BR_CASE("Rate_morph-mod_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "morph-mod", {4, 5}))
BR_CASE("Rate_stereo-field_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "stereo-field", {0, 5}))
BR_CASE("Rate_stereo-field_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "stereo-field", {1, 5}))
BR_CASE("Rate_stereo-field_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "stereo-field", {2, 5}))
BR_CASE("Rate_stereo-field_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "stereo-field", {3, 5}))
BR_CASE("Rate_stereo-field_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "stereo-field", {4, 5}))
BR_CASE("Rate_anchor_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "anchor", {0, 5}))
BR_CASE("Rate_anchor_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "anchor", {1, 5}))
BR_CASE("Rate_anchor_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "anchor", {2, 5}))
BR_CASE("Rate_anchor_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "anchor", {3, 5}))
BR_CASE("Rate_anchor_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "anchor", {4, 5}))
BR_CASE("Rate_low-E1_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "low-E1", {0, 3}))
BR_CASE("Rate_low-E1_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "low-E1", {1, 3}))
BR_CASE("Rate_low-E1_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "low-E1", {2, 3}))
BR_CASE("Rate_low-A1_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "low-A1", {0, 3}))
BR_CASE("Rate_low-A1_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "low-A1", {1, 3}))
BR_CASE("Rate_low-A1_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "low-A1", {2, 3}))

// ---- every factory preset (BROAD), [long] ----
BR_CASE("Presets_Null_0", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 0, 8))
BR_CASE("Presets_Null_1", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 1, 8))
BR_CASE("Presets_Null_2", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 2, 8))
BR_CASE("Presets_Null_3", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 3, 8))
BR_CASE("Presets_Null_4", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 4, 8))
BR_CASE("Presets_Null_5", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 5, 8))
BR_CASE("Presets_Null_6", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 6, 8))
BR_CASE("Presets_Null_7", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 7, 8))
BR_CASE("Presets_Rate_0", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 0, 8))
BR_CASE("Presets_Rate_1", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 1, 8))
BR_CASE("Presets_Rate_2", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 2, 8))
BR_CASE("Presets_Rate_3", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 3, 8))
BR_CASE("Presets_Rate_4", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 4, 8))
BR_CASE("Presets_Rate_5", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 5, 8))
BR_CASE("Presets_Rate_6", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 6, 8))
BR_CASE("Presets_Rate_7", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 7, 8))
BR_CASE("Presets_State", "[long]", runPresets(caseName, T::BlockRateCheck::ReconfigureState, 0, 1))
