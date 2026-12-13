// ==============================================================================
// Vorago: block size and sample rate (B1..B4 of specs/block-rate-audit/)
// ==============================================================================
// Vorago's permanent block-size and sample-rate test, built on the shared probe (tests/test_helpers/block_rate_probe.h):
// the render at any block size 1..8192 and at varying sizes nulls against the 512-sample render (B1); 44.1, 48, 88.2, 96,
// 176.4 and 192 kHz do the same thing in physical units (B2, B3: 44.1 kHz is the voicing reference); no crash, NaN,
// allocation or silence at any rate x block, zero-length blocks and live re-configuration work (B4). Rows that fail today
// are listed in plugins/vorago/tests/block_rate_baseline.txt (a failing row that is not listed fails the case, and so
// does a listed row that now passes: a fix deletes its rows).
//
// Vorago (dark-ambient drone instrument): 1 event input, 1 stereo output, latency 3072 samples (smear 2048 + cavern
// diffusion 1024), the engine slices every host block at event offsets and at kMaxBlockSamples (2048) and runs its voices
// on a 64-sample control grid. No buffer is sized from maxSamplesPerBlock. Vorago reads no ProcessContext, so there is no
// transport scenario.
//
// The default envelope has a 20 s stage-1 attack shaped by power 4 and a 45 s release, so a few seconds of the true
// default state are near silence. Every scenario but "default" therefore starts from a QUICK state: the default state
// with stage 1 at 150 ms and release at 1.5 s (the device VoragoTest::kShortStage0Ms uses for the same reason), built
// with the plugin's own state writer (component_state.h writeComponentState).
//
// Scenarios: the true default state (BROAD); parameter automation covering every route processParameterChanges feeds;
// dense events with sustain through IMidiMapping; a live reseed and a polyphony drop; the space / freeze / smear effects;
// the noise / resonance / ecology organisms; the body materials; ghost / bloom / events / life; the Growth envelope; a dry
// pitched render (random processes switched off) for pitch, onsets and envelope times; three 15-20 s slow-evolution
// renders for the rate check only (stochastic); every factory preset (BROAD).
//
// Cases: Vorago_BlockRate_<group>_<k>, tags [block-rate][vorago]. Per push: block-null, contract, reconfigure and state of
// the hand-written scenarios, and the rate check at 48 and 192 kHz. [long]: the preset sweeps and the remaining rates
// (88.2, 96, 176.4 kHz). Hidden: Vorago_BlockRate_ReferenceFingerprint ([.][block-rate][fingerprint]), every scenario and
// every factory preset at 44.1 kHz / 512, into $BLOCK_RATE_FINGERPRINT_DIR/vorago-fingerprint.csv.
// ==============================================================================

// Set by plugins/vorago/tests/CMakeLists.txt; the fallback lets a bare compile (tools/check-portability.js) parse the TU.
#ifndef VORAGO_BLOCK_RATE_BASELINE
#define VORAGO_BLOCK_RATE_BASELINE "block_rate_baseline.txt"
#endif

#include "controller/controller.h"
#include "parameters/component_state.h"
#include "parameters/envelope_params.h"
#include "parameters/param_mapping.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace V = ::Vorago;  // never Krate::DSP::TestUtils::Vorago (vorago_test_fixture.h NAMESPACE HAZARD)
namespace T = Krate::TestSupport;
using Hooks = T::BlockRateHooks<V::Controller, V::Processor>;
using Steinberg::Vst::CtrlNumber;

constexpr auto kR = std::memory_order_relaxed;
constexpr int kPolyChoices = 6;  // kPolyphonyId "1".."6"
constexpr CtrlNumber kSustainCc = static_cast<CtrlNumber>(Steinberg::Vst::kCtrlSustainOnOff);
constexpr CtrlNumber kPressureCc = static_cast<CtrlNumber>(Steinberg::Vst::kAfterTouch);

double hz(int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); }

/// A list parameter's normalized value, through the plugin's own law (param_mapping.h indexToNormalized).
double listNorm(int index, int count) { return V::indexToNormalized(index, count); }

/// Polyphony v voices -> normalized (global_params.h: round(n * 5) + 1).
double polyNorm(int voices) { return static_cast<double>(voices - 1) / static_cast<double>(kPolyChoices - 1); }

/// A component state: the registered defaults with `edit` applied to the plain pack values, written by the
/// plugin's one writer.
std::string stateOf(const std::function<void(V::OwnedStatePacks&)>& edit) {
    auto packs = std::make_unique<V::OwnedStatePacks>();
    edit(*packs);
    Steinberg::MemoryStream stream;
    REQUIRE(V::writeComponentState(packs->refs(), &stream) == Steinberg::kResultOk);
    return {stream.getData(), static_cast<std::size_t>(stream.getSize())};
}

/// The QUICK base: stage 1 attack 150 ms, release 1.5 s, everything else at its default.
void quick(V::OwnedStatePacks& p) {
    p.envelope.stage0TimeMs.store(150.0f, kR);
    p.envelope.releaseMs.store(1500.0f, kR);
}

/// The macros up: the drone's slow movement, life and entropy pronounced.
void macrosUp(V::OwnedStatePacks& p) {
    p.macro.movement.store(0.8f, kR);
    p.macro.life.store(0.8f, kR);
    p.macro.entropy.store(0.6f, kR);
    p.macro.density.store(0.6f, kR);
    p.macro.depth.store(0.6f, kR);
    p.macro.age.store(0.4f, kR);
    p.envelope.stage0TimeMs.store(1000.0f, kR);
    p.envelope.releaseMs.store(3000.0f, kR);
    p.space.decaySeconds.store(4.0f, kR);
}

Hooks makeHooks() {
    Hooks hooks;
    hooks.plugin = "vorago";
    hooks.presetDir = VORAGO_RESOURCES_DIR "/presets";
    hooks.baselineFile = VORAGO_BLOCK_RATE_BASELINE;
    hooks.hasFlushParam = true;
    hooks.flushParam = V::kMasterGainId;  // master gain to 0 (silence after its smoother): audible from the flush on
    hooks.flushValue = 0.0;
    hooks.presetScenario = [](const std::filesystem::path&) {
        // Presets carry attacks of up to minutes (the default 20 s stage 1, Growth up to 120 s). Two steps at t = 0,
        // delivered at offset 0 of the first block in every plan, shorten the attack only: stage 1 to 300 ms and the
        // Growth duration to its 1 s minimum. The rest of the preset's voicing is untouched.
        T::ProbeScenario s;
        s.lasting(3.0)
            .param(0.0, V::kEnvelopeStage0TimeId, V::detail::envelopeTimeToNormalized(300.0))
            .param(0.0, V::kEnvelopeGrowthDurationId, 0.0)
            .note(0.05, 36, 0.8f, 2.5)
            .note(0.8, 43, 0.7f, 1.5)
            .isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
        return s;
    };
    return hooks;
}

T::ProbeScenario scenario(const std::string& key) {
    T::ProbeScenario s;
    s.named(key);
    if (key == "default") {
        // The true default state: 20 s attack (about -32 dB of its sustain at 8 s), 45 s release.
        s.broad().lasting(8.0).note(0.05, 36, 0.8f, 7.5).isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "automation") {
        // Every route of processParameterChanges (param_routes.h): steps at odd offsets and ramps.
        s.state(stateOf(quick))
            .lasting(4.0)
            .note(0.05, 36, 0.8f, 3.6)
            .note(0.3001, 43, 0.7f, 3.2)
            .ramp(0.4, 1.4, V::kMacroDarknessId, 0.0, 0.8)                       // Macro
            .param(0.7731, V::kMasterGainId, 0.35)                               // Local, smoothed (gain 0.7)
            .param(1.0123, V::kCloudTiltId, 0.2)                                 // MB step
            .param(1.2347, V::kCloudStereoSpreadId, 0.9)                         // VP continuous
            .ramp(1.5, 2.2, V::kSpaceMixId, 1.0, 0.4)                            // MB ramp (matrix-composed)
            .param(1.6011, V::kBodyMaterialAId, listNorm(2, V::kNumBodyMaterialChoices))  // VP type selector
            .param(1.8009, V::kSubDiv2LevelId, 0.95)                             // ENG continuous
            .ramp(2.0, 2.8, V::kSpaceDensityId, 0.75, 0.2)                       // CV continuous
            .param(2.4007, V::kSpaceFreezeId, 1.0)                               // CV switch on
            .param(2.6003, V::kEnvelopeModeId, listNorm(1, V::kNumEnvelopeModes))  // ENG type selector (Growth)
            .ramp(2.9, 3.5, V::kMasterGainId, 0.35, 0.5)                         // Local, smoothed ramp
            .midiController(3.1001, kPressureCc, 0.7)                            // channel pressure -> Pressure macro
            .param(3.3, V::kSpaceFreezeId, 0.0)                                  // CV switch off
            .isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "dense-events") {
        // 4 voices (default). Odd offsets; on 44.1 kHz / 512 block boundaries; note-on and note-off inside one block;
        // more notes than voices (stealing); a pitch released under the pedal and re-struck; sustain (CC64) and channel
        // pressure through IMidiMapping (the only two controllers Vorago maps, controller.cpp:216-223).
        const double blk = 512.0 / 44100.0;
        s.state(stateOf(quick))
            .lasting(2.5)
            .note(0.0123457, 36, 0.9f, 1.2)
            .note(20 * blk, 43, 0.7f, 0.9)
            .note(0.1013, 48, 0.6f, 0.002)
            .note(0.2229, 55, 0.5f, 1.0)
            .midiController(0.3001, kPressureCc, 0.4)
            .note(40 * blk, 60, 1.0f, 0.6)
            .note(40 * blk + 7.0 / 44100.0, 31, 0.4f, 0.0015)
            .note(0.6, 52, 0.8f, 0.002)
            .note(0.6031, 57, 0.8f, 0.9)
            .midiController(0.7003, kSustainCc, 1.0)
            .note(60 * blk, 64, 0.3f, 0.5)
            .note(0.8899, 40, 0.9f, 0.003)
            .note(0.9411, 45, 0.75f, 0.6)
            .midiController(0.9507, kPressureCc, 0.9)
            .note(1.2345, 36, 0.85f, 0.4)
            .midiController(1.5017, kSustainCc, 0.0)
            .midiController(1.7, kPressureCc, 0.0)
            .isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "seed-poly") {
        // Seed 8 in the state; a live reseed to seed 12 while one voice sounds (rewindIdleVoices + cavern matrix
        // rebuild, processor.cpp:866-878); then polyphony 4 -> 2 under four held notes.
        s.state(stateOf([](V::OwnedStatePacks& p) {
             quick(p);
             p.global.seedIndex.store(7, kR);
         }))
            .lasting(3.5)
            .note(0.05, 38, 0.8f, 2.5)
            .param(0.4007, V::kSeedId, listNorm(11, V::kNumSeeds))
            .note(0.7, 45, 0.7f, 1.8)
            .note(0.9013, 50, 0.7f, 1.5)
            .note(1.1, 57, 0.6f, 1.0)
            .param(1.6021, V::kPolyphonyId, polyNorm(2))
            .note(2.0, 62, 0.8f, 0.6)
            .isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "space-freeze") {
        // CavernVerb at 4 s decay, smear up (its 2048-sample latency stage), size ramp, Freeze on and off,
        // dimensionality ramp, smear tilt ramp.
        s.state(stateOf([](V::OwnedStatePacks& p) {
             quick(p);
             p.space.decaySeconds.store(4.0f, kR);
             p.space.earlyLevel.store(1.0f, kR);
             p.space.damperDepth.store(0.8f, kR);
             p.smear.amount.store(0.8f, kR);
             p.smear.decoherence.store(0.6f, kR);
         }))
            .lasting(4.5)
            .note(0.05, 40, 0.8f, 1.5)
            .note(0.6, 47, 0.7f, 1.0)
            .ramp(0.5, 1.5, V::kSpaceSizeId, 0.3, 0.9)
            .param(1.7503, V::kSpaceFreezeId, 1.0)
            .ramp(2.0, 2.6, V::kSpaceDimensionalityId, 0.5, 0.9)
            .param(2.9001, V::kSpaceFreezeId, 0.0)
            .ramp(3.0, 3.6, V::kSmearTiltId, 0.5, 0.1)
            .isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "noise-ecology") {
        // The noise organism, resonance drift network and feedback ecology loud; their list selectors switched live.
        s.state(stateOf([](V::OwnedStatePacks& p) {
             quick(p);
             p.noise.levelDb.store(0.0f, kR);
             p.noise.wake.store(0.8f, kR);
             p.ecology.mix.store(0.7f, kR);
             p.ecology.loopGain.store(0.85f, kR);
             p.resonance.mix.store(0.7f, kR);
         }))
            .lasting(4.0)
            .note(0.05, 33, 0.8f, 3.3)
            .param(0.8111, V::kNoiseSlot0ModelId, listNorm(3, V::kNumNoiseModelChoices))
            .ramp(1.0, 2.0, V::kNoiseSlot1CombFundamentalId, 0.2, 0.7)
            .param(1.5013, V::kResonanceAnchorModeId, listNorm(2, V::kNumResonanceAnchorModes))
            .param(2.1009, V::kEcologyLoop1FilterModeId, 1.0)
            .ramp(2.2, 3.0, V::kNoiseWanderRateId, 0.3, 0.8)
            .param(2.5005, V::kNoiseSlot2TypeId, 0.5)
            .isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "materials") {
        // ContinuousBody at full mix between material 0 and material 10, blend swept, damping and material B switched.
        s.state(stateOf([](V::OwnedStatePacks& p) {
             quick(p);
             p.body.mix.store(1.0f, kR);
             p.body.blend.store(0.0f, kR);
             p.body.resonance.store(0.8f, kR);
             p.body.materialA.store(0, kR);
             p.body.materialB.store(V::kNumBodyMaterialChoices - 1, kR);
         }))
            .lasting(4.0)
            .note(0.05, 41, 0.8f, 3.3)
            .ramp(0.5, 3.0, V::kBodyBlendId, 0.0, 1.0)
            .param(1.7007, V::kBodyDampingId, 0.8)
            .param(2.3003, V::kBodyMaterialBId, listNorm(4, V::kNumBodyMaterialChoices))
            .isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "ghost-bloom") {
        // Ghost grains loud with event triggers on, fast events, bloom and life at full depth.
        s.state(stateOf([](V::OwnedStatePacks& p) {
             quick(p);
             p.ghost.peakLevel.store(0.8f, kR);
             p.ghost.blur.store(0.5f, kR);
             p.ghost.reverseProbability.store(0.5f, kR);
             p.ghost.eventTriggers.store(1, kR);
             p.events.eventRateScale.store(10.0f, kR);
             p.bloom.depth.store(1.0f, kR);
             p.bloom.spawnRateHz.store(0.05f, kR);
             p.life.breathingDepth.store(0.9f, kR);
             p.life.tidalDepth.store(0.9f, kR);
         }))
            .lasting(4.0)
            .note(0.05, 38, 0.8f, 3.3)
            .note(1.0, 45, 0.6f, 2.0)
            .param(1.9, V::kGhostEventTriggersId, 0.0)
            .ramp(2.0, 3.0, V::kLifeTidalDepthId, 0.9, 0.2)
            .param(2.5003, V::kGhostReverseProbabilityId, 1.0)
            .isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "growth") {
        // The Growth envelope (1.5 s), its duration changed under the held note.
        s.state(stateOf([](V::OwnedStatePacks& p) {
             quick(p);
             p.envelope.mode.store(1, kR);
             p.envelope.growthDurationSeconds.store(1.5f, kR);
         }))
            .lasting(4.0)
            .note(0.05, 36, 0.8f, 3.0)
            .param(1.2007, V::kEnvelopeGrowthDurationId, V::detail::growthDurationToNormalized(3.0))
            .isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "dry-pitched") {
        // The random processes and every coloured layer switched off, so pitch, onsets and envelope times are defined:
        // the harmonic cloud alone (no mutation, drift or inharmonicity), dry. Two notes, A3 then E4.
        s.state(stateOf([](V::OwnedStatePacks& p) {
             p.envelope.stage0TimeMs.store(150.0f, kR);
             p.envelope.releaseMs.store(800.0f, kR);
             p.cloud.mutation.store(0.0f, kR);
             p.cloud.inharmonicity.store(0.0f, kR);
             p.cloud.driftCents.store(0.0f, kR);
             p.noise.levelDb.store(-96.0f, kR);
             p.resonance.mix.store(0.0f, kR);
             p.ecology.mix.store(0.0f, kR);
             p.sub.div2LevelDb.store(-60.0f, kR);
             p.sub.div4LevelDb.store(-60.0f, kR);
             p.sub.fifthBelowLevelDb.store(-60.0f, kR);
             p.smear.amount.store(0.0f, kR);
             p.ecosystem.depth.store(0.0f, kR);
             p.body.mix.store(0.0f, kR);
             p.space.mix.store(0.0f, kR);
             p.bloom.depth.store(0.0f, kR);
             p.life.breathingDepth.store(0.0f, kR);
             p.life.tidalDepth.store(0.0f, kR);
             p.events.eventRateScale.store(0.1f, kR);
         }))
            .lasting(6.0)
            .note(0.1, 57, 0.8f, 2.0)
            .note(3.0, 64, 0.8f, 1.5)
            .pitchedAt(hz(57))
            .pitchWindow(3.3, 4.3, hz(64));
    } else if (key == "macros-6s") {
        // The slow-evolution state, short enough for the block-null check (BROAD).
        s.broad().state(stateOf(macrosUp)).lasting(6.0).note(0.05, 36, 0.8f, 5.0).isStochastic();  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
    } else if (key == "evolve-default-15s") {
        // Rate check only: the default voicing with a 1 s attack, one held note, 15 s.
        s.state(stateOf([](V::OwnedStatePacks& p) { p.envelope.stage0TimeMs.store(1000.0f, kR); }))
            .lasting(15.0)
            .note(0.05, 36, 0.8f, 13.0)
            .isStochastic()  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
            .isModulated(0.0, 3.0, 13.0);
    } else if (key == "evolve-macros-15s") {
        // Rate check only: the macros up, two overlapping notes, 2 s of tail.
        s.state(stateOf(macrosUp))
            .lasting(15.0)
            .note(0.05, 36, 0.8f, 11.0)
            .note(2.0, 43, 0.7f, 9.0)
            .isStochastic()  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
            .isModulated(0.0, 3.0, 11.0);
    } else if (key == "growth-20s") {
        // Rate check only: a 10 s Growth envelope under one held low note, 2 s release.
        s.state(stateOf([](V::OwnedStatePacks& p) {
             p.envelope.mode.store(1, kR);
             p.envelope.growthDurationSeconds.store(10.0f, kR);
             p.envelope.releaseMs.store(2000.0f, kR);
         }))
            .lasting(20.0)
            .note(0.05, 31, 0.8f, 16.0)
            .isStochastic()  // stochastic: NoiseOrganism, dsp/include/krate/dsp/systems/noise_organism.h
            .isModulated(0.0, 11.0, 16.0);
    } else {
        FAIL("unknown scenario " << key);
    }
    return s;
}

std::vector<T::ProbeScenario> scenarios(const std::vector<std::string>& keys) {
    std::vector<T::ProbeScenario> out;
    out.reserve(keys.size());
    for (const auto& k : keys) out.push_back(scenario(k));
    return out;
}

// ---- One group of checks through the shared entry point ----
void run(const std::string& caseName, T::BlockRateCheck check, const std::vector<std::string>& keys,
         T::ProbeSlice slice = {}) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check, .scenarios = scenarios(keys), .name = caseName,
                                                        .slice = slice});
}

void runPresets(const std::string& caseName, T::BlockRateCheck check, std::size_t batch, std::size_t batches) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check,
                                                        .scenarios = T::factoryPresetScenarios(hooks, batch, batches),
                                                        .name = caseName});
}

const std::vector<std::string> kAllKeys = {
    "default",       "automation",         "dense-events",       "seed-poly",         "space-freeze",
    "noise-ecology", "materials",          "ghost-bloom",        "growth",            "dry-pitched",
    "macros-6s",     "evolve-default-15s", "evolve-macros-15s",  "growth-20s"};

}  // namespace

// One TEST_CASE per line (Catch2 names its functions by line). "name" is the case name of every baseline key.
#define BR_CASE(name, tags, ...)                                       \
    TEST_CASE("Vorago_BlockRate_" name, "[block-rate][vorago]" tags) { \
        const std::string caseName = "Vorago_BlockRate_" name;        \
        __VA_ARGS__;                                                   \
    }

// The hidden reference fingerprint: every scenario and every factory preset at 44.1 kHz / 512.
TEST_CASE("Vorago_BlockRate_ReferenceFingerprint", "[.][block-rate][fingerprint]") {
    const Hooks hooks = makeHooks();
    std::vector<T::ProbeScenario> all = scenarios(kAllKeys);
    for (auto& p : T::factoryPresetScenarios(hooks, 0, 1)) all.push_back(std::move(p));
    T::writeReferenceFingerprint(hooks, all);
}

// ---- block-null (B1): every block plan against 512; events at their sample offsets ----
BR_CASE("Null_default", "", run(caseName, T::BlockRateCheck::BlockNull, {"default"}))
BR_CASE("Null_automation_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {0, 3}))
BR_CASE("Null_automation_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {1, 3}))
BR_CASE("Null_automation_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {2, 3}))
BR_CASE("Null_dense-events_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {0, 3}))
BR_CASE("Null_dense-events_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {1, 3}))
BR_CASE("Null_dense-events_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {2, 3}))
BR_CASE("Null_seed-poly_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"seed-poly"}, {0, 2}))
BR_CASE("Null_seed-poly_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"seed-poly"}, {1, 2}))
BR_CASE("Null_space-freeze_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"space-freeze"}, {0, 3}))
BR_CASE("Null_space-freeze_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"space-freeze"}, {1, 3}))
BR_CASE("Null_space-freeze_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"space-freeze"}, {2, 3}))
BR_CASE("Null_noise-ecology_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"noise-ecology"}, {0, 3}))
BR_CASE("Null_noise-ecology_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"noise-ecology"}, {1, 3}))
BR_CASE("Null_noise-ecology_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"noise-ecology"}, {2, 3}))
BR_CASE("Null_materials_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"materials"}, {0, 2}))
BR_CASE("Null_materials_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"materials"}, {1, 2}))
BR_CASE("Null_ghost-bloom_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"ghost-bloom"}, {0, 2}))
BR_CASE("Null_ghost-bloom_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"ghost-bloom"}, {1, 2}))
BR_CASE("Null_growth_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"growth"}, {0, 2}))
BR_CASE("Null_growth_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"growth"}, {1, 2}))
BR_CASE("Null_dry-pitched_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"dry-pitched"}, {0, 2}))
BR_CASE("Null_dry-pitched_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"dry-pitched"}, {1, 2}))
BR_CASE("Null_macros-6s", "", run(caseName, T::BlockRateCheck::BlockNull, {"macros-6s"}))

// ---- contract: zero-length blocks, a flush, varying sizes ----
BR_CASE("Contract_automation_0", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {0, 3}))
BR_CASE("Contract_automation_1", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {1, 3}))
BR_CASE("Contract_automation_2", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {2, 3}))
BR_CASE("Contract_dense-events_0", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {0, 3}))
BR_CASE("Contract_dense-events_1", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {1, 3}))
BR_CASE("Contract_dense-events_2", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {2, 3}))
BR_CASE("Contract_seed-poly_0", "", run(caseName, T::BlockRateCheck::Contract, {"seed-poly"}, {0, 3}))
BR_CASE("Contract_seed-poly_1", "", run(caseName, T::BlockRateCheck::Contract, {"seed-poly"}, {1, 3}))
BR_CASE("Contract_seed-poly_2", "", run(caseName, T::BlockRateCheck::Contract, {"seed-poly"}, {2, 3}))

// ---- live re-configuration and state ----
BR_CASE("Reconfigure_automation", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"automation"}))
BR_CASE("Reconfigure_dense-events", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"dense-events"}))
BR_CASE("Reconfigure_seed-poly", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"seed-poly"}))
BR_CASE("Reconfigure_space-freeze", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"space-freeze"}))
BR_CASE("Reconfigure_noise-ecology", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"noise-ecology"}))
BR_CASE("Reconfigure_materials", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"materials"}))
BR_CASE("Reconfigure_ghost-bloom", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"ghost-bloom"}))
BR_CASE("Reconfigure_growth", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"growth"}))
BR_CASE("Reconfigure_dry-pitched", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"dry-pitched"}))
BR_CASE("Reconfigure_default-macros-6s-state", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"default", "macros-6s"}))

// ---- rates (B2, B3): 48 and 192 kHz per push, 88.2, 96 and 176.4 kHz [long] ----
BR_CASE("Rate_default_48k", "", run(caseName, T::BlockRateCheck::Rate, {"default"}, {0, 3}))
BR_CASE("Rate_default_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"default"}, {1, 3}))
BR_CASE("Rate_default_192k", "", run(caseName, T::BlockRateCheck::Rate, {"default"}, {2, 3}))
BR_CASE("Rate_automation_48k", "", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {0, 5}))
BR_CASE("Rate_automation_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {1, 5}))
BR_CASE("Rate_automation_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {2, 5}))
BR_CASE("Rate_automation_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {3, 5}))
BR_CASE("Rate_automation_192k", "", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {4, 5}))
BR_CASE("Rate_dense-events_48k", "", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {0, 5}))
BR_CASE("Rate_dense-events_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {1, 5}))
BR_CASE("Rate_dense-events_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {2, 5}))
BR_CASE("Rate_dense-events_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {3, 5}))
BR_CASE("Rate_dense-events_192k", "", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {4, 5}))
BR_CASE("Rate_seed-poly_48k", "", run(caseName, T::BlockRateCheck::Rate, {"seed-poly"}, {0, 5}))
BR_CASE("Rate_seed-poly_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"seed-poly"}, {1, 5}))
BR_CASE("Rate_seed-poly_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"seed-poly"}, {2, 5}))
BR_CASE("Rate_seed-poly_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"seed-poly"}, {3, 5}))
BR_CASE("Rate_seed-poly_192k", "", run(caseName, T::BlockRateCheck::Rate, {"seed-poly"}, {4, 5}))
BR_CASE("Rate_space-freeze_48k", "", run(caseName, T::BlockRateCheck::Rate, {"space-freeze"}, {0, 5}))
BR_CASE("Rate_space-freeze_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"space-freeze"}, {1, 5}))
BR_CASE("Rate_space-freeze_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"space-freeze"}, {2, 5}))
BR_CASE("Rate_space-freeze_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"space-freeze"}, {3, 5}))
BR_CASE("Rate_space-freeze_192k", "", run(caseName, T::BlockRateCheck::Rate, {"space-freeze"}, {4, 5}))
BR_CASE("Rate_noise-ecology_48k", "", run(caseName, T::BlockRateCheck::Rate, {"noise-ecology"}, {0, 5}))
BR_CASE("Rate_noise-ecology_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"noise-ecology"}, {1, 5}))
BR_CASE("Rate_noise-ecology_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"noise-ecology"}, {2, 5}))
BR_CASE("Rate_noise-ecology_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"noise-ecology"}, {3, 5}))
BR_CASE("Rate_noise-ecology_192k", "", run(caseName, T::BlockRateCheck::Rate, {"noise-ecology"}, {4, 5}))
BR_CASE("Rate_materials_48k", "", run(caseName, T::BlockRateCheck::Rate, {"materials"}, {0, 5}))
BR_CASE("Rate_materials_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"materials"}, {1, 5}))
BR_CASE("Rate_materials_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"materials"}, {2, 5}))
BR_CASE("Rate_materials_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"materials"}, {3, 5}))
BR_CASE("Rate_materials_192k", "", run(caseName, T::BlockRateCheck::Rate, {"materials"}, {4, 5}))
BR_CASE("Rate_ghost-bloom_48k", "", run(caseName, T::BlockRateCheck::Rate, {"ghost-bloom"}, {0, 5}))
BR_CASE("Rate_ghost-bloom_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ghost-bloom"}, {1, 5}))
BR_CASE("Rate_ghost-bloom_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ghost-bloom"}, {2, 5}))
BR_CASE("Rate_ghost-bloom_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ghost-bloom"}, {3, 5}))
BR_CASE("Rate_ghost-bloom_192k", "", run(caseName, T::BlockRateCheck::Rate, {"ghost-bloom"}, {4, 5}))
BR_CASE("Rate_growth_48k", "", run(caseName, T::BlockRateCheck::Rate, {"growth"}, {0, 5}))
BR_CASE("Rate_growth_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"growth"}, {1, 5}))
BR_CASE("Rate_growth_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"growth"}, {2, 5}))
BR_CASE("Rate_growth_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"growth"}, {3, 5}))
BR_CASE("Rate_growth_192k", "", run(caseName, T::BlockRateCheck::Rate, {"growth"}, {4, 5}))
BR_CASE("Rate_dry-pitched_48k", "", run(caseName, T::BlockRateCheck::Rate, {"dry-pitched"}, {0, 5}))
BR_CASE("Rate_dry-pitched_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"dry-pitched"}, {1, 5}))
BR_CASE("Rate_dry-pitched_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"dry-pitched"}, {2, 5}))
BR_CASE("Rate_dry-pitched_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"dry-pitched"}, {3, 5}))
BR_CASE("Rate_dry-pitched_192k", "", run(caseName, T::BlockRateCheck::Rate, {"dry-pitched"}, {4, 5}))
BR_CASE("Rate_evolve-default-15s_48k", "", run(caseName, T::BlockRateCheck::Rate, {"evolve-default-15s"}, {0, 5}))
BR_CASE("Rate_evolve-default-15s_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"evolve-default-15s"}, {1, 5}))
BR_CASE("Rate_evolve-default-15s_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"evolve-default-15s"}, {2, 5}))
BR_CASE("Rate_evolve-default-15s_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"evolve-default-15s"}, {3, 5}))
BR_CASE("Rate_evolve-default-15s_192k", "", run(caseName, T::BlockRateCheck::Rate, {"evolve-default-15s"}, {4, 5}))
BR_CASE("Rate_evolve-macros-15s_48k", "", run(caseName, T::BlockRateCheck::Rate, {"evolve-macros-15s"}, {0, 5}))
BR_CASE("Rate_evolve-macros-15s_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"evolve-macros-15s"}, {1, 5}))
BR_CASE("Rate_evolve-macros-15s_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"evolve-macros-15s"}, {2, 5}))
BR_CASE("Rate_evolve-macros-15s_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"evolve-macros-15s"}, {3, 5}))
BR_CASE("Rate_evolve-macros-15s_192k", "", run(caseName, T::BlockRateCheck::Rate, {"evolve-macros-15s"}, {4, 5}))
BR_CASE("Rate_growth-20s_48k", "", run(caseName, T::BlockRateCheck::Rate, {"growth-20s"}, {0, 5}))
BR_CASE("Rate_growth-20s_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"growth-20s"}, {1, 5}))
BR_CASE("Rate_growth-20s_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"growth-20s"}, {2, 5}))
BR_CASE("Rate_growth-20s_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"growth-20s"}, {3, 5}))
BR_CASE("Rate_growth-20s_192k", "", run(caseName, T::BlockRateCheck::Rate, {"growth-20s"}, {4, 5}))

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

// ---- the delivery policy follows the controller (design section 3 Vorago (2), T3.6) ----
TEST_CASE("Vorago_PolicyFollowsStepCount", "[block-rate][vorago][params]") {
    // Sustain (CC64) is Pedal and channel pressure Controller, the two IDs the controller maps through IMidiMapping;
    // every other ID with stepCount > 0 is Discrete and every ID with stepCount 0 Continuous. No ID keeps the
    // migration policy BlockStart.
    using Krate::Plugins::AutomationPolicy;
    V::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    const Steinberg::int32 count = controller.getParameterCount();
    REQUIRE(count > 0);
    int discrete = 0;
    int continuous = 0;
    for (Steinberg::int32 i = 0; i < count; ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        const AutomationPolicy policy = V::Processor::policyOf(info.id);
        INFO("parameter " << info.id << ", stepCount " << info.stepCount);
        if (info.id == V::kSustainPedalId) {
            CHECK(policy == AutomationPolicy::Pedal);
        } else if (info.id == V::kChannelPressureId) {
            CHECK(policy == AutomationPolicy::Controller);
        } else if (info.stepCount > 0) {
            CHECK(policy == AutomationPolicy::Discrete);
            ++discrete;
        } else {
            CHECK(policy == AutomationPolicy::Continuous);
            ++continuous;
        }
    }
    CHECK(discrete == 22);
    CHECK(continuous > 0);
    // The two MIDI-mapped IDs are the ones policyOf singles out.
    Steinberg::Vst::ParamID mapped = Steinberg::Vst::kNoParamId;
    REQUIRE(controller.getMidiControllerAssignment(0, 0, kSustainCc, mapped) == Steinberg::kResultOk);
    CHECK(mapped == V::kSustainPedalId);
    REQUIRE(controller.getMidiControllerAssignment(0, 0, kPressureCc, mapped) == Steinberg::kResultOk);
    CHECK(mapped == V::kChannelPressureId);
    controller.terminate();
}
