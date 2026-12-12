// ==============================================================================
// Seraphis: block size and sample rate (B1..B4 of specs/block-rate-audit/)
// ==============================================================================
// Seraphis's permanent block-size and sample-rate test, built on the shared probe (tests/test_helpers/block_rate_probe.h):
// the render at any block size 1..8192 and at varying sizes nulls against the 512-sample render (B1); 44.1, 48, 88.2, 96,
// 176.4 and 192 kHz do the same thing in physical units (B2, B3: 44.1 kHz is the voicing reference); no crash, NaN,
// allocation or silence at any rate x block, zero-length blocks and live re-configuration work (B4). Rows that fail today
// are listed in plugins/seraphis/tests/block_rate_baseline.txt (a failing row that is not listed fails the case, and so
// does a listed row that now passes: a fix deletes its rows).
//
// Seraphis (spectral-organism synthesizer): 1 event input, 1 stereo output, no audio input, no IMidiMapping (the processor
// ignores every event but note on / off). Reported latency is AetherReverb's constant 1024 samples. process() takes the
// LAST point of every parameter queue and pushes it once per call; events are placed by slicing; slices are capped at
// kMaxBlockSamples = 2048 and, while a class-(b) smoother moves, at the absolute 64-sample control grid.
// Scenarios (FULL): the default state (short and a 10 s evolving one), a clean pitched voice (every random source off),
// parameter automation over every dispatch kind (smoothed continuous, unsmoothed continuous, switch, type selector, seed
// selector, tempo-sync toggles, master gain), dense events against 4 voices, a tempo-synced morph journey and synced delay
// under a tempo change / stop / play, the effects chain (spectral delay echoes, wander / azimuth / width, spectral
// freeze), the effects cycle (send 0.5 -> 0 -> 0.5, wander 0 -> 0.7 -> 0, Dissolve and Entropy ramps, a second note while
// the bloom runs), Aether (latency, freeze, shimmer), Atmosphere (grains, freeze), a cloud character sweep. BROAD: the
// macro sweep, a long evolving life-modulator scenario, a non-default seed, every factory preset.
// Scenario states are built through the plugin's own codec (parameters/component_state.h) from the processor's default
// getState, so they carry no automation at t = 0 and the reconfigure check replays them exactly.
//
// Cases: Seraphis_BlockRate_<group>_<k>, tags [block-rate][seraphis]. Per push: block-null, contract, reconfigure and
// state of the hand-written scenarios, and the rate check at 48 and 192 kHz. [long]: the factory-preset sweeps and the
// remaining rates (88.2, 96, 176.4 kHz). Hidden: Seraphis_BlockRate_ReferenceFingerprint ([.][block-rate][fingerprint]),
// every scenario and every factory preset at 44.1 kHz / 512, into $BLOCK_RATE_FINGERPRINT_DIR/seraphis-fingerprint.csv.
// ==============================================================================

// Set by plugins/seraphis/tests/CMakeLists.txt; the fallback lets a bare compile (tools/check-portability.js) parse the TU.
#ifndef SERAPHIS_BLOCK_RATE_BASELINE
#define SERAPHIS_BLOCK_RATE_BASELINE "block_rate_baseline.txt"
#endif

#include "controller/controller.h"
#include "parameters/component_state.h"
#include "parameters/dropdown_mappings.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <krate/dsp/processors/spectral_state.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace S = Seraphis;
namespace T = Krate::TestSupport;
using Hooks = T::BlockRateHooks<S::Controller, S::Processor>;

double hz(int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); }

/// A list parameter: index -> normalized (index / (entries - 1)), the inverse of the
/// packs' round(value * (entries - 1)) denormalization.
double listNorm(int index, std::size_t entries) {
    return static_cast<double>(index) / static_cast<double>(entries - 1);
}

/// A linear parameter: plain -> normalized.
double linNorm(double plain, double lo, double hi) { return (plain - lo) / (hi - lo); }

// ---- States, through the plugin's own codec ----------------------------------

std::string chunkOf(const S::ComponentState& cs) {
    Steinberg::MemoryStream out;
    REQUIRE(S::writeComponentState(cs, &out) == Steinberg::kResultTrue);
    return {out.getData(), static_cast<std::size_t>(out.getSize())};
}

S::ComponentState decodeState(const std::string& chunk) {
    std::vector<char> bytes(chunk.begin(), chunk.end());
    Steinberg::MemoryStream in(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    S::ComponentState cs;
    REQUIRE(S::readComponentState(&in, cs) == Steinberg::kResultTrue);
    return cs;
}

/// The processor's own default state (its getState after initialize), decoded.
const S::ComponentState& defaultComponentState() {
    static const S::ComponentState cs = [] {
        Steinberg::Vst::HostApplication host;
        auto proc = Steinberg::owned(new S::Processor());
        REQUIRE(proc->initialize(&host) == Steinberg::kResultOk);
        Steinberg::MemoryStream saved;
        REQUIRE(proc->getState(&saved) == Steinberg::kResultOk);
        proc->terminate();
        return decodeState(std::string(saved.getData(), static_cast<std::size_t>(saved.getSize())));
    }();
    return cs;
}

/// Morph slots by index, with the factory payload each dropdown index names.
void setSlots(S::ComponentState& cs, const std::array<int, 4>& slots, int stateCount) {
    cs.morph.stateCount = stateCount;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        cs.morph.slot[i] = slots[i];
        cs.payloads[i] = Krate::DSP::makeFactoryState(S::toSpectralStateId(slots[i]));
        cs.payloadLoaded[i] = true;
    }
}

/// Every random source off (mutation, morph entropy, drift, Atmosphere, Aether, the
/// orbit, inharmonicity), a short envelope: a pitched, repeatable voice.
S::ComponentState cleanState() {
    S::ComponentState cs = defaultComponentState();
    cs.cloud.mutation = 0.0f;
    cs.cloud.inharmonicity = 0.0f;
    cs.cloud.driftDepthCents = 0.0f;
    cs.morph.entropy = 0.0f;
    cs.atmosphere.level = 0.0f;
    cs.aether.mix = 0.0f;
    cs.life.spatialDepth = 0.0f;
    cs.life.envMode = 0;  // Standard
    cs.life.stage0Ms = 30.0f;
    cs.life.stage1Ms = 300.0f;
    cs.life.releaseMs = 400.0f;
    return cs;
}

/// A short percussive envelope on the clean voice (dense events, echoes).
S::ComponentState blipState() {
    S::ComponentState cs = cleanState();
    cs.life.stage0Ms = 2.0f;
    cs.life.stage1Ms = 40.0f;
    cs.life.releaseMs = 30.0f;
    return cs;
}

/// A state whose randomness is drawn on a fixed sample grid or per grain (drift
/// lanes per 64-sample control step, harmonic_cloud.h:1902; atmosphere drift and
/// grains, atmosphere_engine.h:1545, :1743; Aether's modulation; the spectral
/// delay's RNG; the wander walks): compared on statistics across rates.
bool isStochasticState(const S::ComponentState& cs) {
    return cs.cloud.mutation > 0.0f || cs.cloud.driftDepthCents > 0.0f || cs.morph.entropy > 0.0f ||
           cs.atmosphere.level > 0.0f || cs.aether.mix > 0.0f || cs.life.spatialDepth > 0.0f ||
           cs.effects.delayMix > 0.0f || cs.effects.wanderDepth > 0.0f || cs.effects.azimuthDepth > 0.0f ||
           cs.macro.entropy > 0.0f;
}

Hooks makeHooks() {
    Hooks hooks;
    hooks.plugin = "seraphis";
    hooks.presetDir = SERAPHIS_RESOURCES_DIR "/presets";
    hooks.baselineFile = SERAPHIS_BLOCK_RATE_BASELINE;
    hooks.hasFlushParam = true;
    hooks.flushParam = S::kMasterGainId;  // master gain 0 (normalized 0 = linear 0): audible from the flush on
    hooks.flushValue = 0.0;
    hooks.presetScenario = [](const std::filesystem::path& file) {
        // One sustained note held past the preset's attack (Standard: stage 0;
        // Growth: the growth duration), clamped to 2..4 s, then 2 s of release.
        const S::ComponentState cs = decodeState(T::ProcessAllocationDetail::componentChunkOf(file));
        const bool growth = cs.life.envMode == 1;
        const double attack = growth ? static_cast<double>(cs.life.growthDurationSec)
                                     : static_cast<double>(cs.life.stage0Ms) * 1.0e-3;
        const double hold = std::clamp(attack + 1.0, 2.0, 4.0);
        T::ProbeScenario s;
        s.lasting(hold + 2.0).note(0.05, 60, 0.8f, hold);
        if (isStochasticState(cs)) {
            s.isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
        } else {
            s.pitchedAt(0.0);
        }
        return s;
    };
    return hooks;
}

T::ProbeScenario scenario(const std::string& key) {
    T::ProbeScenario s;
    s.named(key);
    if (key == "default") {
        // The processor's defaults: 2 s / 4 s envelope, Atmosphere, Aether, mutation, orbit.
        s.lasting(6.0).note(0.1, 60, 0.8f, 4.0).isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    } else if (key == "evolve-default") {
        // The defaults for 10 s: the slow life processes run for the whole render.
        s.lasting(10.0).note(0.1, 60, 0.8f, 7.5).isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    } else if (key == "clean") {
        s.state(chunkOf(cleanState()))
            .lasting(3.5)
            .note(0.1, 48, 0.8f, 1.4)
            .note(1.8, 55, 0.7f, 0.6)
            .pitchedAt(0.0)
            .pitchWindow(2.0, 2.38, hz(55));
    } else if (key == "automation") {
        // Default state; one parameter of every dispatch kind, steps at odd offsets, ramps.
        s.lasting(5.5)
            .note(0.05, 60, 0.8f, 3.8)
            .note(4.0, 64, 0.7f, 0.9)
            .ramp(0.4, 1.6, S::kMorphPositionId, 0.0, 0.33)                                   // unsmoothed continuous
            .param(0.7731, S::kMacroDreamId, 0.8)                                             // smoothed (macro)
            .param(1.0123, S::kBodyMaterialId, listNorm(2, S::kBodyMaterialLabels.size()))   // type selector
            .param(1.2229, S::kMorphState1Id, listNorm(6, S::kSpectralStateLabels.size()))  // slot (payload handoff)
            .ramp(1.7, 2.6, S::kBodyResonanceId, 0.7, 0.2)                                    // smoothed (class b)
            .param(2.2007, S::kBodyResonatorBypassId, 1.0)                                    // switch
            .param(2.5013, S::kMorphTravelModeId, listNorm(1, S::kTravelModeLabels.size()))  // Spline
            .param(2.5013, S::kMorphSyncNoteId, listNorm(2, S::kSyncNoteLabels.size()))      // 1/4
            .param(2.5013, S::kMorphSyncId, 1.0)                                              // tempo-sync toggle
            .param(2.9001, S::kFxDelayMixId, 0.5)                                             // smoothed send (bypass machine)
            .param(3.1009, S::kFxDelaySyncId, 1.0)                                            // tempo-sync toggle
            .param(3.3017, S::kSeedId, listNorm(5, S::kSeedLabels.size()))                   // seed selector
            .ramp(3.4, 3.9, S::kMasterGainId, 0.5, 0.3)                                       // master gain (smoothed)
            .param(3.9503, S::kCloudTiltId, 0.3)                                              // unsmoothed, voice push
            .param(3.9871, S::kEnvModeId, listNorm(1, S::kEnvelopeModeLabels.size()))        // Growth for the next note
            .param(4.4441, S::kAtmosFreezeId, 1.0)                                            // switch
            .isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    } else if (key == "dense-events") {
        // 4 voices, blip envelope. Odd offsets; on 44.1 kHz / 512 block boundaries; note-on and
        // note-off inside one block (2 ms notes); more overlapping notes than voices; retriggers.
        S::ComponentState cs = blipState();
        cs.global.polyphony = 4;
        cs.life.stage1Ms = 150.0f;
        cs.life.releaseMs = 120.0f;
        s.state(chunkOf(cs)).lasting(2.5);
        const double blk = 512.0 / 44100.0;
        s.note(0.0123457, 48, 0.9f, 0.4)
            .note(20 * blk, 55, 0.7f, 0.3)
            .note(0.1013, 60, 0.6f, 0.002)
            .note(0.2229, 64, 0.5f, 0.25)
            .note(40 * blk, 67, 1.0f, 0.2)
            .note(40 * blk + 7.0 / 44100.0, 72, 0.4f, 0.0015)
            .note(0.5003, 52, 0.8f, 0.6)
            .note(0.5101, 59, 0.8f, 0.6)
            .note(0.5207, 62, 0.8f, 0.6)
            .note(0.5309, 69, 0.8f, 0.6)
            .note(0.5411, 74, 0.8f, 0.6)  // the fifth held note: a steal at 4 voices
            .note(60 * blk, 48, 0.3f, 60 * blk)
            .note(0.8899, 76, 0.9f, 0.003)
            .note(1.2345, 48, 0.85f, 0.15)
            .note(1.2345 + 64.0 / 44100.0, 48, 0.6f, 0.2)  // retrigger of the same pitch
            .note(1.6001, 57, 0.7f, 0.4);
    } else if (key == "transport") {
        // A synced Spline journey through four states ("1/2": 1 journey/s at 120 BPM,
        // 0.75 at 90) and the synced spectral delay ("1/16": 125 ms, then 166.7 ms);
        // tempo 120 -> 90 at 2.0003 s, stop at 3.5001 s, play at 4.0007 s.
        S::ComponentState cs = cleanState();
        setSlots(cs, {0, 1, 2, 3}, 4);
        cs.morph.travelMode = 1;  // Spline
        cs.morph.sync = true;
        cs.morph.syncNote = 3;    // 1/2
        cs.effects.delayMix = 0.35f;
        cs.effects.delaySync = true;
        cs.effects.delaySyncNote = 7;  // 1/16
        cs.effects.delayFeedback = 0.4f;
        cs.life.stage0Ms = 100.0f;
        cs.life.releaseMs = 600.0f;
        s.state(chunkOf(cs))
            .lasting(6.0)
            .note(0.05, 57, 0.8f, 5.2)
            .startTempo(120.0)
            .tempo(2.0003, 90.0)
            .stop(3.5001)
            .play(4.0007)
            // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
            .isStochastic()  // the spectral-delay send draws its stereo phases per frame (isStochasticState, BR-219)
            .isModulated(0.0, 0.3, 2.0);
    } else if (key == "effects-delay") {
        // A blip into the spectral delay: 300 ms, feedback 0.5; the time steps to 200 ms at 1.5 s.
        S::ComponentState cs = blipState();
        cs.effects.delayMix = 0.6f;
        cs.effects.delayTimeMs = 300.0f;
        cs.effects.delayFeedback = 0.5f;
        cs.effects.delayDiffusion = 0.0f;
        cs.effects.delaySpreadMs = 0.0f;
        cs.effects.saturation = 0.3f;
        s.state(chunkOf(cs))
            .lasting(3.0)
            .note(0.1, 72, 0.9f, 0.06)
            .param(1.5013, S::kFxDelayTimeId, linNorm(200.0, S::kFxDelayTimeMinMs, S::kFxDelayTimeMaxMs))
            .withEchoes(0.300);  // the declared delay: the echo search starts from it (BR-218)
    } else if (key == "effects-wander") {
        // Width, wander and azimuth on, a diffuse spread delay, spectral freeze on then off.
        S::ComponentState cs = cleanState();
        cs.life.stage0Ms = 100.0f;
        cs.effects.width = 160.0f;
        cs.effects.wanderDepth = 0.7f;
        cs.effects.wanderRate = 0.6f;
        cs.effects.azimuthDepth = 0.5f;
        cs.effects.delayMix = 0.3f;
        cs.effects.delayDiffusion = 0.6f;
        cs.effects.delaySpreadMs = 400.0f;
        cs.effects.spreadDirection = 2;  // Center -> Out
        cs.effects.delayTilt = 0.3f;
        s.state(chunkOf(cs))
            .lasting(4.0)
            .note(0.1, 60, 0.8f, 3.0)
            .param(2.0013, S::kFxSpectralFreezeId, 1.0)
            .param(3.0011, S::kFxSpectralFreezeId, 0.0)
            .isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    } else if (key == "effects-cycle") {
        // The send and the wander engage and drain at odd offsets, a second note while the bloom runs, macro-composed
        // send level (Dissolve) and wander depth (Entropy) ramps (BR-096).
        S::ComponentState cs = cleanState();
        cs.life.stage0Ms = 100.0f;
        cs.effects.delayMix = 0.5f;
        cs.effects.delayTimeMs = 250.0f;
        cs.effects.delayFeedback = 0.4f;
        cs.effects.wanderDepth = 0.0f;
        cs.aether.mix = 0.4f;
        cs.aether.bloomSend = 0.4f;
        s.state(chunkOf(cs))
            .lasting(5.0)
            .note(0.1, 60, 0.8f, 4.4)
            .note(2.6011, 67, 0.7f, 1.6)
            .param(0.8011, S::kFxWanderDepthId, 0.7)        // wander engages
            .param(1.2003, S::kFxDelayMixId, 0.0)           // the send drains to Bypassed
            .param(2.0009, S::kFxWanderDepthId, 0.0)        // wander disengages
            .param(2.4007, S::kFxDelayMixId, 0.5)           // the send re-engages
            .ramp(3.0, 3.6, S::kMacroDissolveId, 0.0, 1.0)  // macro-composed send level
            .ramp(3.7, 4.2, S::kMacroEntropyId, 0.0, 1.0)   // macro-composed wander depth
            .isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    } else if (key == "aether") {
        // Aether with spectral diffusion (the reported latency), shimmer, bloom, pre-delay; freeze on / off.
        S::ComponentState cs = cleanState();
        cs.life.stage0Ms = 20.0f;
        cs.life.releaseMs = 200.0f;
        cs.aether.mix = 0.6f;
        cs.aether.size = 0.7f;
        cs.aether.decaySeconds = 3.0f;
        cs.aether.preDelayMs = 40.0f;
        cs.aether.shimmerOctave = 0.4f;
        cs.aether.bloomSend = 0.3f;
        cs.aether.spectralDiffusion = 0.4f;
        cs.aether.modDepth = 0.4f;
        cs.aether.tideDepth = 0.3f;
        s.state(chunkOf(cs))
            .lasting(4.5)
            .note(0.1, 64, 0.8f, 0.8)
            .param(1.5011, S::kAetherFreezeId, 1.0)
            .param(2.5007, S::kAetherFreezeId, 0.0)
            .isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    } else if (key == "atmosphere") {
        // Granular Atmosphere at full level; freeze at 1.7 s; level ramp down.
        S::ComponentState cs = cleanState();
        cs.life.stage0Ms = 100.0f;
        cs.atmosphere.level = 1.0f;
        cs.atmosphere.density = 6.0f;
        cs.atmosphere.grainSeconds = 0.4f;
        cs.atmosphere.jitter = 0.6f;
        cs.atmosphere.pitchSpread = 0.3f;
        cs.atmosphere.decorrelation = 0.7f;
        cs.atmosphere.blur = 0.3f;
        cs.atmosphere.positionSeconds = 0.5f;
        s.state(chunkOf(cs))
            .lasting(4.0)
            .note(0.1, 57, 0.8f, 2.8)
            .param(1.7003, S::kAtmosFreezeId, 1.0)
            .ramp(2.2, 3.0, S::kAtmosLevelId, linNorm(1.0, S::kAtmosLevelMin, S::kAtmosLevelMax),
                  linNorm(0.5, S::kAtmosLevelMin, S::kAtmosLevelMax))
            .isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    } else if (key == "sweep-cloud") {
        // Character sweeps on the clean voice: richness, inharmonicity, tilt, body drive, stereo spread.
        S::ComponentState cs = cleanState();
        cs.life.releaseMs = 300.0f;
        s.state(chunkOf(cs))
            .lasting(5.6)
            .note(0.1, 48, 0.8f, 5.0)
            .ramp(0.4, 1.3, S::kCloudRichnessId, 0.2, 1.0)
            .ramp(1.4, 2.3, S::kCloudInharmonicityId, 0.0, 0.6)
            .ramp(2.4, 3.3, S::kCloudTiltId, 0.3, 0.8)
            .ramp(3.4, 4.3, S::kBodyDriveId, 0.2, 0.9)
            .ramp(4.4, 5.0, S::kCloudStereoSpreadId, 0.0, 1.0)
            .pitchWindow(0.15, 0.39, hz(48));
    } else if (key == "sweep-macros") {
        // The five macros swept in turn over the default state (smoothed, class b).
        s.broad()
            .lasting(6.0)
            .note(0.05, 60, 0.8f, 5.2)
            .ramp(0.5, 1.5, S::kMacroDreamId, 0.0, 1.0)
            .ramp(1.5, 2.5, S::kMacroBloomId, 0.0, 1.0)
            .ramp(2.5, 3.5, S::kMacroDissolveId, 0.0, 1.0)
            .ramp(3.5, 4.5, S::kMacroGravityId, 0.5, 0.0)
            .ramp(4.5, 5.2, S::kMacroEntropyId, 0.0, 1.0)
            .isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    } else if (key == "evolve-life") {
        // Long evolving: orbit at its 0.5 Hz maximum with coupling and growth, mutation, drift,
        // a free Spline journey through four states, morph entropy, Growth envelope (6 s).
        S::ComponentState cs = defaultComponentState();
        setSlots(cs, {0, 2, 5, 9}, 4);
        cs.morph.travelMode = 1;
        cs.morph.travelRate = 0.25f;
        cs.morph.entropy = 0.6f;
        cs.cloud.mutation = 0.6f;
        cs.cloud.driftDepthCents = 20.0f;
        cs.life.spatialDepth = 1.0f;
        cs.life.spatialRateHz = 0.5f;
        cs.life.spatialCoupling = 0.5f;
        cs.life.spatialGrowth = 0.5f;
        cs.life.envMode = 1;  // Growth
        cs.life.growthDurationSec = 6.0f;
        cs.macro.bloom = 0.6f;
        cs.macro.dissolve = 0.4f;
        s.broad()
            .state(chunkOf(cs))
            .lasting(12.0)
            .note(0.1, 55, 0.8f, 9.0)
            .note(2.0, 62, 0.6f, 7.1)
            .isModulated(0.5, 6.5, 9.0)
            .isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
    } else if (key == "seed-7") {
        // A non-default seed with every random source turned up: the seeded processes must give
        // the same samples at every block size.
        S::ComponentState cs = defaultComponentState();
        cs.global.seedIndex = 7;
        cs.cloud.mutation = 0.8f;
        cs.morph.entropy = 0.8f;
        cs.macro.entropy = 0.7f;
        cs.atmosphere.jitter = 1.0f;
        cs.effects.wanderDepth = 0.5f;
        cs.life.stage0Ms = 500.0f;
        s.broad().state(chunkOf(cs)).lasting(6.0).note(0.1, 62, 0.8f, 4.0).isStochastic();  // stochastic: SeraphisEngine, dsp/include/krate/dsp/systems/seraphis_engine.h (isStochasticState sources)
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
#define BR_CASE(name, tags, ...)                                           \
    TEST_CASE("Seraphis_BlockRate_" name, "[block-rate][seraphis]" tags) { \
        const std::string caseName = "Seraphis_BlockRate_" name;           \
        __VA_ARGS__;                                                       \
    }

// The hidden reference fingerprint: every scenario and every factory preset at 44.1 kHz / 512.
TEST_CASE("Seraphis_BlockRate_ReferenceFingerprint", "[.][block-rate][fingerprint]") {
    const Hooks hooks = makeHooks();
    std::vector<T::ProbeScenario> all;
    for (const char* k : {"default", "evolve-default", "clean", "automation", "dense-events", "transport", "effects-delay",
                          "effects-wander", "effects-cycle", "aether", "atmosphere", "sweep-cloud", "sweep-macros",
                          "evolve-life", "seed-7"})
        all.push_back(scenario(k));
    for (auto& p : T::factoryPresetScenarios(hooks, 0, 1)) all.push_back(std::move(p));
    T::writeReferenceFingerprint(hooks, all);
}

// ---- block-null (B1): every block plan against 512 ----
BR_CASE("Null_default_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default", {0, 3}))
BR_CASE("Null_default_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default", {1, 3}))
BR_CASE("Null_default_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default", {2, 3}))
BR_CASE("Null_evolve-default_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "evolve-default", {0, 4}))
BR_CASE("Null_evolve-default_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "evolve-default", {1, 4}))
BR_CASE("Null_evolve-default_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "evolve-default", {2, 4}))
BR_CASE("Null_evolve-default_3", "", runKey(caseName, T::BlockRateCheck::BlockNull, "evolve-default", {3, 4}))
BR_CASE("Null_clean_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "clean", {0, 3}))
BR_CASE("Null_clean_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "clean", {1, 3}))
BR_CASE("Null_clean_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "clean", {2, 3}))
BR_CASE("Null_automation_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "automation", {0, 4}))
BR_CASE("Null_automation_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "automation", {1, 4}))
BR_CASE("Null_automation_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "automation", {2, 4}))
BR_CASE("Null_automation_3", "", runKey(caseName, T::BlockRateCheck::BlockNull, "automation", {3, 4}))
BR_CASE("Null_dense-events_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "dense-events", {0, 3}))
BR_CASE("Null_dense-events_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "dense-events", {1, 3}))
BR_CASE("Null_dense-events_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "dense-events", {2, 3}))
BR_CASE("Null_transport_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "transport", {0, 3}))
BR_CASE("Null_transport_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "transport", {1, 3}))
BR_CASE("Null_transport_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "transport", {2, 3}))
BR_CASE("Null_effects-delay_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "effects-delay", {0, 3}))
BR_CASE("Null_effects-delay_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "effects-delay", {1, 3}))
BR_CASE("Null_effects-delay_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "effects-delay", {2, 3}))
BR_CASE("Null_effects-wander_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "effects-wander", {0, 3}))
BR_CASE("Null_effects-wander_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "effects-wander", {1, 3}))
BR_CASE("Null_effects-wander_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "effects-wander", {2, 3}))
BR_CASE("Null_effects-cycle_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "effects-cycle", {0, 3}))
BR_CASE("Null_effects-cycle_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "effects-cycle", {1, 3}))
BR_CASE("Null_effects-cycle_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "effects-cycle", {2, 3}))
BR_CASE("Null_aether_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "aether", {0, 3}))
BR_CASE("Null_aether_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "aether", {1, 3}))
BR_CASE("Null_aether_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "aether", {2, 3}))
BR_CASE("Null_atmosphere_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "atmosphere", {0, 3}))
BR_CASE("Null_atmosphere_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "atmosphere", {1, 3}))
BR_CASE("Null_atmosphere_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "atmosphere", {2, 3}))
BR_CASE("Null_sweep-cloud_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-cloud", {0, 3}))
BR_CASE("Null_sweep-cloud_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-cloud", {1, 3}))
BR_CASE("Null_sweep-cloud_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-cloud", {2, 3}))
BR_CASE("Null_sweep-macros", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-macros"))
BR_CASE("Null_evolve-life", "", runKey(caseName, T::BlockRateCheck::BlockNull, "evolve-life"))
BR_CASE("Null_seed-7", "", runKey(caseName, T::BlockRateCheck::BlockNull, "seed-7"))

// ---- contract (B4): every rate x block, zero-length blocks ----
BR_CASE("Contract_default_0", "", runKey(caseName, T::BlockRateCheck::Contract, "default", {0, 3}))
BR_CASE("Contract_default_1", "", runKey(caseName, T::BlockRateCheck::Contract, "default", {1, 3}))
BR_CASE("Contract_default_2", "", runKey(caseName, T::BlockRateCheck::Contract, "default", {2, 3}))
BR_CASE("Contract_clean_0", "", runKey(caseName, T::BlockRateCheck::Contract, "clean", {0, 3}))
BR_CASE("Contract_clean_1", "", runKey(caseName, T::BlockRateCheck::Contract, "clean", {1, 3}))
BR_CASE("Contract_clean_2", "", runKey(caseName, T::BlockRateCheck::Contract, "clean", {2, 3}))
BR_CASE("Contract_automation_0", "", runKey(caseName, T::BlockRateCheck::Contract, "automation", {0, 3}))
BR_CASE("Contract_automation_1", "", runKey(caseName, T::BlockRateCheck::Contract, "automation", {1, 3}))
BR_CASE("Contract_automation_2", "", runKey(caseName, T::BlockRateCheck::Contract, "automation", {2, 3}))
BR_CASE("Contract_dense-events_0", "", runKey(caseName, T::BlockRateCheck::Contract, "dense-events", {0, 3}))
BR_CASE("Contract_dense-events_1", "", runKey(caseName, T::BlockRateCheck::Contract, "dense-events", {1, 3}))
BR_CASE("Contract_dense-events_2", "", runKey(caseName, T::BlockRateCheck::Contract, "dense-events", {2, 3}))
BR_CASE("Contract_transport_0", "", runKey(caseName, T::BlockRateCheck::Contract, "transport", {0, 3}))
BR_CASE("Contract_transport_1", "", runKey(caseName, T::BlockRateCheck::Contract, "transport", {1, 3}))
BR_CASE("Contract_transport_2", "", runKey(caseName, T::BlockRateCheck::Contract, "transport", {2, 3}))
BR_CASE("Contract_effects-delay_0", "", runKey(caseName, T::BlockRateCheck::Contract, "effects-delay", {0, 3}))
BR_CASE("Contract_effects-delay_1", "", runKey(caseName, T::BlockRateCheck::Contract, "effects-delay", {1, 3}))
BR_CASE("Contract_effects-delay_2", "", runKey(caseName, T::BlockRateCheck::Contract, "effects-delay", {2, 3}))
BR_CASE("Contract_effects-wander_0", "", runKey(caseName, T::BlockRateCheck::Contract, "effects-wander", {0, 3}))
BR_CASE("Contract_effects-wander_1", "", runKey(caseName, T::BlockRateCheck::Contract, "effects-wander", {1, 3}))
BR_CASE("Contract_effects-wander_2", "", runKey(caseName, T::BlockRateCheck::Contract, "effects-wander", {2, 3}))
BR_CASE("Contract_effects-cycle_0", "", runKey(caseName, T::BlockRateCheck::Contract, "effects-cycle", {0, 3}))
BR_CASE("Contract_effects-cycle_1", "", runKey(caseName, T::BlockRateCheck::Contract, "effects-cycle", {1, 3}))
BR_CASE("Contract_effects-cycle_2", "", runKey(caseName, T::BlockRateCheck::Contract, "effects-cycle", {2, 3}))
BR_CASE("Contract_aether_0", "", runKey(caseName, T::BlockRateCheck::Contract, "aether", {0, 3}))
BR_CASE("Contract_aether_1", "", runKey(caseName, T::BlockRateCheck::Contract, "aether", {1, 3}))
BR_CASE("Contract_aether_2", "", runKey(caseName, T::BlockRateCheck::Contract, "aether", {2, 3}))
BR_CASE("Contract_atmosphere_0", "", runKey(caseName, T::BlockRateCheck::Contract, "atmosphere", {0, 3}))
BR_CASE("Contract_atmosphere_1", "", runKey(caseName, T::BlockRateCheck::Contract, "atmosphere", {1, 3}))
BR_CASE("Contract_atmosphere_2", "", runKey(caseName, T::BlockRateCheck::Contract, "atmosphere", {2, 3}))
BR_CASE("Contract_sweep-cloud_0", "", runKey(caseName, T::BlockRateCheck::Contract, "sweep-cloud", {0, 3}))
BR_CASE("Contract_sweep-cloud_1", "", runKey(caseName, T::BlockRateCheck::Contract, "sweep-cloud", {1, 3}))
BR_CASE("Contract_sweep-cloud_2", "", runKey(caseName, T::BlockRateCheck::Contract, "sweep-cloud", {2, 3}))

// ---- reconfigure and state (B4) ----
BR_CASE("Reconfigure_default", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "default"))
BR_CASE("Reconfigure_evolve-default_0", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "evolve-default", {0, 2}))
BR_CASE("Reconfigure_evolve-default_1", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "evolve-default", {1, 2}))
BR_CASE("Reconfigure_clean", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "clean"))
BR_CASE("Reconfigure_automation_0", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "automation", {0, 2}))
BR_CASE("Reconfigure_automation_1", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "automation", {1, 2}))
BR_CASE("Reconfigure_dense-events", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "dense-events"))
BR_CASE("Reconfigure_transport_0", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "transport", {0, 2}))
BR_CASE("Reconfigure_transport_1", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "transport", {1, 2}))
BR_CASE("Reconfigure_effects-delay", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "effects-delay"))
BR_CASE("Reconfigure_effects-wander", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "effects-wander"))
BR_CASE("Reconfigure_effects-cycle", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "effects-cycle"))
BR_CASE("Reconfigure_aether", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "aether"))
BR_CASE("Reconfigure_atmosphere", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "atmosphere"))
BR_CASE("Reconfigure_sweep-cloud_0", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "sweep-cloud", {0, 2}))
BR_CASE("Reconfigure_sweep-cloud_1", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "sweep-cloud", {1, 2}))
BR_CASE("State_broad", "", run(caseName, T::BlockRateCheck::ReconfigureState, {scenario("sweep-macros"), scenario("evolve-life"), scenario("seed-7")}))

// ---- rates (B2, B3): 48 and 192 kHz per push, 88.2, 96 and 176.4 kHz [long] ----
BR_CASE("Rate_default_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "default", {0, 5}))
BR_CASE("Rate_default_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default", {1, 5}))
BR_CASE("Rate_default_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default", {2, 5}))
BR_CASE("Rate_default_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default", {3, 5}))
BR_CASE("Rate_default_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "default", {4, 5}))
BR_CASE("Rate_evolve-default_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "evolve-default", {0, 5}))
BR_CASE("Rate_evolve-default_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "evolve-default", {1, 5}))
BR_CASE("Rate_evolve-default_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "evolve-default", {2, 5}))
BR_CASE("Rate_evolve-default_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "evolve-default", {3, 5}))
BR_CASE("Rate_evolve-default_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "evolve-default", {4, 5}))
BR_CASE("Rate_clean_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "clean", {0, 5}))
BR_CASE("Rate_clean_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "clean", {1, 5}))
BR_CASE("Rate_clean_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "clean", {2, 5}))
BR_CASE("Rate_clean_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "clean", {3, 5}))
BR_CASE("Rate_clean_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "clean", {4, 5}))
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
BR_CASE("Rate_effects-delay_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "effects-delay", {0, 5}))
BR_CASE("Rate_effects-delay_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "effects-delay", {1, 5}))
BR_CASE("Rate_effects-delay_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "effects-delay", {2, 5}))
BR_CASE("Rate_effects-delay_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "effects-delay", {3, 5}))
BR_CASE("Rate_effects-delay_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "effects-delay", {4, 5}))
BR_CASE("Rate_effects-wander_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "effects-wander", {0, 5}))
BR_CASE("Rate_effects-wander_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "effects-wander", {1, 5}))
BR_CASE("Rate_effects-wander_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "effects-wander", {2, 5}))
BR_CASE("Rate_effects-wander_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "effects-wander", {3, 5}))
BR_CASE("Rate_effects-wander_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "effects-wander", {4, 5}))
BR_CASE("Rate_effects-cycle_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "effects-cycle", {0, 5}))
BR_CASE("Rate_effects-cycle_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "effects-cycle", {1, 5}))
BR_CASE("Rate_effects-cycle_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "effects-cycle", {2, 5}))
BR_CASE("Rate_effects-cycle_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "effects-cycle", {3, 5}))
BR_CASE("Rate_effects-cycle_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "effects-cycle", {4, 5}))
BR_CASE("Rate_aether_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "aether", {0, 5}))
BR_CASE("Rate_aether_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "aether", {1, 5}))
BR_CASE("Rate_aether_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "aether", {2, 5}))
BR_CASE("Rate_aether_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "aether", {3, 5}))
BR_CASE("Rate_aether_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "aether", {4, 5}))
BR_CASE("Rate_atmosphere_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "atmosphere", {0, 5}))
BR_CASE("Rate_atmosphere_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "atmosphere", {1, 5}))
BR_CASE("Rate_atmosphere_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "atmosphere", {2, 5}))
BR_CASE("Rate_atmosphere_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "atmosphere", {3, 5}))
BR_CASE("Rate_atmosphere_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "atmosphere", {4, 5}))
BR_CASE("Rate_sweep-cloud_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "sweep-cloud", {0, 5}))
BR_CASE("Rate_sweep-cloud_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-cloud", {1, 5}))
BR_CASE("Rate_sweep-cloud_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-cloud", {2, 5}))
BR_CASE("Rate_sweep-cloud_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-cloud", {3, 5}))
BR_CASE("Rate_sweep-cloud_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "sweep-cloud", {4, 5}))
BR_CASE("Rate_sweep-macros_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "sweep-macros", {0, 3}))
BR_CASE("Rate_sweep-macros_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-macros", {1, 3}))
BR_CASE("Rate_sweep-macros_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "sweep-macros", {2, 3}))
BR_CASE("Rate_evolve-life_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "evolve-life", {0, 3}))
BR_CASE("Rate_evolve-life_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "evolve-life", {1, 3}))
BR_CASE("Rate_evolve-life_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "evolve-life", {2, 3}))
BR_CASE("Rate_seed-7_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "seed-7", {0, 3}))
BR_CASE("Rate_seed-7_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "seed-7", {1, 3}))
BR_CASE("Rate_seed-7_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "seed-7", {2, 3}))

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
