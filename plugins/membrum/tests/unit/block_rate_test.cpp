// ==============================================================================
// Membrum: block size and sample rate (B1..B4 of specs/block-rate-audit/)
// ==============================================================================
// Membrum's permanent block-size and sample-rate test, built on the shared probe (tests/test_helpers/block_rate_probe.h):
// the render at any block size 1..8192 and at varying sizes nulls against the 512-sample render (B1); 44.1, 48, 88.2, 96,
// 176.4 and 192 kHz do the same thing in physical units (B2, B3: 44.1 kHz is the probe's reference; Membrum's documented
// voicing anchor is 48 kHz, ruling R12); no crash, NaN, allocation or silence at any rate x block, zero-length blocks and
// live re-configuration work (B4). Rows that fail today are listed in plugins/membrum/tests/block_rate_baseline.txt (a
// failing row that is not listed fails the case, and so does a listed row that now passes: a fix deletes its rows).
//
// Membrum (physically-modelled drum synthesizer): 1 event input, 1 main + 15 aux
// stereo outputs, latency = the bus limiter's 1 ms look-ahead (lround(1e-3 x fs),
// processor.cpp:1611-1622). Pads are MIDI 36..67 (pad = note - 36); no MIDI pitch
// tracking, no IMidiMapping, nothing tempo-synced (no ProcessContext read).
// Scenarios: the default kit, parameter automation over every route of
// processParameterChanges (a live smoothed per-pad field, a latched per-pad field,
// a switch, a type selector, the stepped choke mirror, the stepped polyphony, the
// stealing selector, the coupling globals, the master gain ramp), dense events,
// choke groups, voice stealing, sympathetic coupling, the master section; each
// exciter and each body family, unnatural zone, material morph, the three-point
// pitch envelope, noise / click layers and the tone shaper, aux routing and pan,
// an FMImpulse switch while processing; every factory kit as a BROAD scenario.
// Pad and kit set-ups go in as a state chunk (State::writeKitBlob) where possible,
// so setupProcessing's strike-norm prepare measures them (no worker-thread race).
//
// Cases: Membrum_BlockRate_<group>_<k>, tags [block-rate][membrum]. Per push: block-null, contract, reconfigure and
// state of the hand-written scenarios, and the rate check at 48 and 192 kHz. [long]: the factory-kit sweeps and the
// remaining rates (88.2, 96, 176.4 kHz). Hidden: Membrum_BlockRate_ReferenceFingerprint ([.][block-rate][fingerprint]),
// every scenario and every factory kit at 44.1 kHz / 512, into $BLOCK_RATE_FINGERPRINT_DIR/membrum-fingerprint.csv.
// ==============================================================================

// Set by plugins/membrum/tests/CMakeLists.txt; the fallback lets a bare compile (tools/check-portability.js) parse the TU.
#ifndef MEMBRUM_BLOCK_RATE_BASELINE
#define MEMBRUM_BLOCK_RATE_BASELINE "block_rate_baseline.txt"
#endif

#include "controller/controller.h"
#include "dsp/body_model_type.h"
#include "dsp/default_kit.h"
#include "dsp/exciter_type.h"
#include "dsp/pad_config.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/state_codec.h"
#include "test_helpers/block_rate_probe.h"

#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace M = Membrum;
namespace T = Krate::TestSupport;
namespace D = Krate::TestSupport::BlockRateProbeDetail;
using Hooks = T::BlockRateHooks<M::Controller, M::Processor>;
using Steinberg::Vst::ParamID;
using Pads = std::array<M::PadConfig, M::kNumPads>;
using KitEdit = std::function<void(M::State::KitSnapshot&, Pads&)>;

// GM drum map (default kit, dsp/default_kit.h:498-530).
constexpr int kKick = 36;
constexpr int kSideStick = 37;
constexpr int kSnare = 38;
constexpr int kClap = 39;
constexpr int kFloorTom = 41;
constexpr int kClosedHat = 42;
constexpr int kHighFloorTom = 43;
constexpr int kPedalHat = 44;
constexpr int kLowTom = 45;
constexpr int kOpenHat = 46;
constexpr int kLowMidTom = 47;
constexpr int kHiMidTom = 48;
constexpr int kCrash = 49;
constexpr int kHighTom = 50;
constexpr int kRide = 51;
constexpr int kChina = 52;
constexpr int kRideBell = 53;
constexpr int kSplash = 55;
constexpr int kCowbell = 56;
constexpr int kCrash2 = 57;
constexpr int kHiBongo = 60;
constexpr int kLowConga = 64;
constexpr int kAgogo = 67;

// Tom pitch-envelope end = the sustained fundamental (default_kit.h:674-676).
constexpr double kFloorTomHz = 79.24;
constexpr double kLowTomHz = 125.59;
constexpr double kLowMidTomHz = 158.11;
constexpr double kHighTomHz = 199.05;

constexpr double kBlk512 = 512.0 / 44100.0;

std::size_t padOf(int midi) { return static_cast<std::size_t>(midi - M::kFirstDrumNote); }

ParamID padParam(int midi, int offset) {
    return static_cast<ParamID>(M::padParamId(midi - M::kFirstDrumNote, offset));
}

// Normalized values, by the processor's own decode (processor.cpp:229-345, voice_pool.cpp:619-630).
double exciterNorm(M::ExciterType t) {
    return (static_cast<int>(t) + 0.5) / static_cast<int>(M::ExciterType::kCount);
}
double bodyNorm(M::BodyModelType b) {
    return (static_cast<int>(b) + 0.5) / static_cast<int>(M::BodyModelType::kCount);
}
double chokeNorm(int group) { return (group + 0.5) / 9.0; }      // stepFromNormalized(v, 8)
double polyNorm(int voices) { return (voices - 4 + 0.5) / 13.0; } // 4 + stepFromNormalized(v, 12)
double stealNorm(int policy) { return (policy + 0.5) / 3.0; }     // Oldest, Quietest, Priority
double masterNorm(double db) { return (db + 24.0) / 36.0; }       // -24..+12 dB

/// The default kit with `edit` applied, as the component state the processor reads (State::writeKitBlob).
std::string kitState(const KitEdit& edit) {
    Pads pads{};
    M::DefaultKit::apply(pads);
    M::State::KitSnapshot kit;
    edit(kit, pads);
    for (std::size_t p = 0; p < pads.size(); ++p) kit.pads[p] = M::State::toPadSnapshot(pads[p]);
    Steinberg::MemoryStream stream;
    REQUIRE(M::State::writeKitBlob(&stream, kit) == Steinberg::kResultOk);
    return std::string(stream.getData(), static_cast<std::size_t>(stream.getSize()));
}

Hooks makeHooks(bool allBuses = false) {
    Hooks hooks;
    hooks.plugin = "membrum";
    hooks.presetDir = MEMBRUM_RESOURCES_DIR "/presets";
    hooks.baselineFile = MEMBRUM_BLOCK_RATE_BASELINE;
    hooks.activateAllBuses = allBuses;
    hooks.notesArePitches = false;  // a note number selects a pad, not a pitch (BR-210)
    hooks.hasFlushParam = true;
    hooks.flushParam = M::kMasterGainId;  // master gain -6 dB -> -24 dB: audible from the flush on
    hooks.flushValue = 0.0;
    // T9.33: every noise source of a hit is seeded from hitNoiseSeed(pad, hit count) (dsp/hit_seed.h); salt s starts
    // every pad's hit count at s x 2^16, a realisation no other salt's hits reach. Salt 0: the default counts.
    hooks.reseedNoise = [](M::Processor& proc, std::uint32_t salt) {
        if (salt == 0) return;
        for (int pad = 0; pad < M::kNumPads; ++pad) proc.voicePoolForTest().setPadHitCountForTest(pad, salt << 16);
    };
    hooks.presetScenario = [](const std::filesystem::path&) {
        // Every pad of the kit once, 80 ms apart, velocities 0.55..1.0, with note-offs (Friction and
        // modeInject pads sustain until note-off by design).
        T::ProbeScenario s;
        s.lasting(3.6);
        for (int i = 0; i < M::kNumPads; ++i) {
            s.note(0.05 + 0.08 * i, M::kFirstDrumNote + i, 0.55f + 0.15f * static_cast<float>(i % 4), 0.07);
        }
        return s;
    };
    return hooks;
}

/// Three hits on one pad at rising velocities (the exciter and body family scenarios).
void threeHits(T::ProbeScenario& s, int midi, double len) {
    s.note(0.05, midi, 0.4f, len).note(0.65, midi, 0.75f, len).note(1.25, midi, 1.0f, len);
}

/// Long-ringing pads hit in a row (voice stealing).
void stealPattern(T::ProbeScenario& s) {
    const int pads[] = {kCrash, kRide, kFloorTom, kLowTom, kChina, kCrash2, kCowbell, kAgogo, kKick, kSnare};
    for (int i = 0; i < 10; ++i) s.note(0.1 + 0.1 * i, pads[i], 0.6f + 0.04f * static_cast<float>(i), 0.6);
}

T::ProbeScenario scenario(const std::string& key) {
    T::ProbeScenario s;
    s.named(key);
    if (key == "default") {
        // FULL. Kick, snare, Low-Mid Tom (glides onto 158.11 Hz in 160 ms).
        s.lasting(2.6)
            .note(0.1, kKick, 0.9f, 0.3)
            .note(0.6, kSnare, 0.8f, 0.2)
            .note(1.1, kLowMidTom, 0.85f, 0.9)
            .pitchWindow(1.45, 1.9, kLowMidTomHz);
    } else if (key == "automation") {
        // FULL, default kit. Every route of processParameterChanges, steps at odd offsets and ramps:
        // stealing selector, a live per-pad field (Level, cutoff, drive) on a ringing pad, a switch
        // (Morph Enabled), the exciter / body type selectors (no FMImpulse: see fm-switch), the coupling
        // globals, the stepped polyphony, the choke mirror, the master gain ramp, the coupling delay.
        // Membrum has no tempo-synced parameter.
        s.lasting(3.0)
            .param(0.0, M::kVoiceStealingId, stealNorm(1))
            .note(0.1, kCrash, 0.9f, 2.5)
            .ramp(0.3, 1.3, padParam(kCrash, M::kPadLevel), 0.8, 0.3)
            .param(0.4507, padParam(kLowTom, M::kPadMorphEnabled), 1.0)
            .note(0.5, kLowTom, 0.8f, 0.4)
            .param(0.7731, padParam(kSideStick, M::kPadExciterType), exciterNorm(M::ExciterType::NoiseBurst))
            .note(0.8, kSideStick, 0.7f, 0.1)
            .note(1.0, kSideStick, 1.0f, 0.1)
            .param(1.0123, padParam(kHiBongo, M::kPadBodyModel), bodyNorm(M::BodyModelType::Plate))
            .note(1.05, kHiBongo, 0.8f, 0.1)
            .param(1.2219, M::kGlobalCouplingId, 0.8)
            .param(1.2219, M::kSnareBuzzId, 0.9)
            .note(1.25, kKick, 0.9f, 0.1)
            .note(1.3, kSnare, 0.8f, 0.1)
            .ramp(1.4, 2.0, padParam(kCrash, M::kPadTSFilterCutoff), 1.0, 0.45)
            .param(1.5003, padParam(kSnare, M::kPadTSDriveAmount), 0.7)
            .param(1.7001, M::kMaxPolyphonyId, polyNorm(4))
            .ramp(2.05, 2.4, M::kMasterGainId, 0.5, 0.35)
            .param(2.2007, padParam(kCrash, M::kPadChokeGroup), chokeNorm(2))
            .param(2.2007, padParam(kSplash, M::kPadChokeGroup), chokeNorm(2))
            .note(2.3, kSplash, 0.8f, 0.2)
            .param(2.5011, M::kCouplingDelayId, 0.0)
            .note(2.55, kKick, 0.9f, 0.1);
    } else if (key == "dense-events") {
        // FULL. Odd offsets; on 44.1 kHz / 512 block boundaries; note-on and note-off inside one block;
        // a snare roll every 5 ms (faster than a 512 block); 12 long pads in 90 ms (more than the 8 voices);
        // a same-pad retrigger 3 ms apart; open hat choked by the closed hat.
        s.lasting(2.2)
            .note(0.0123457, kKick, 0.9f, 0.2)
            .note(20 * kBlk512, kSnare, 0.7f, 0.1)
            .note(0.1013, kClosedHat, 0.6f, 0.002)
            .note(40 * kBlk512, kLowTom, 1.0f, 0.3)
            .note(40 * kBlk512 + 7.0 / 44100.0, kHighTom, 0.5f, 0.0015);
        for (int i = 0; i < 40; ++i) s.note(0.6 + 0.005 * i, kSnare, (i % 2) != 0 ? 0.8f : 0.5f, 0.003);
        const int pads[] = {kCrash, kRide, kFloorTom, kLowTom, kHiMidTom, kChina,
                            kCowbell, kAgogo, kHiBongo, kLowConga, kCrash2, kRideBell};
        for (int i = 0; i < 12; ++i) s.note(1.0 + 0.0075 * i + 0.00013 * i, pads[i], 0.7f, 0.5);
        s.note(1.3, kOpenHat, 0.8f, 0.4)
            .note(1.303, kOpenHat, 0.6f, 0.4)
            .note(1.4011, kClosedHat, 0.7f, 0.05)
            .note(60 * kBlk512, kKick, 1.0f, 0.2)
            .note(1.8, kClap, 0.9f, 0.1);
    } else if (key == "choke") {
        // FULL. Hats in choke group 1 (default_kit.h:701-703): open, closed, pedal; two ons 2 samples apart.
        s.lasting(2.0)
            .note(0.1, kOpenHat, 0.8f, 1.5)
            .note(0.4013, kClosedHat, 0.7f, 0.05)
            .note(0.7, kOpenHat, 0.9f, 1.0)
            .note(0.9001, kPedalHat, 0.6f, 0.1)
            .note(1.2, kOpenHat, 0.8f, 0.5)
            .note(1.2 + 2.0 / 44100.0, kClosedHat, 0.8f, 0.05);
    } else if (key == "steal-oldest" || key == "steal-quietest" || key == "steal-priority") {
        // Polyphony 4, ten long-ringing hits: six steals. Oldest FULL, the others BROAD.
        const int policy = key == "steal-oldest" ? 0 : key == "steal-quietest" ? 1 : 2;
        if (policy != 0) s.broad();
        s.state(kitState([policy](M::State::KitSnapshot& kit, Pads&) {
             kit.maxPolyphony = 4;
             kit.voiceStealingPolicy = policy;
         })).lasting(2.5);
        stealPattern(s);
    } else if (key == "coupling") {
        // FULL. Sympathetic coupling: Global 100 %, Snare Buzz 100 %, Tom Resonance 100 %, delay 1 ms; kicks
        // drive the snare, toms drive toms; a kick after an idle gap (> 102 ms idle hold).
        s.state(kitState([](M::State::KitSnapshot& kit, Pads&) {
             kit.globalCoupling = 1.0;
             kit.snareBuzz = 1.0;
             kit.tomResonance = 1.0;
             kit.couplingDelayMs = 1.0;
         }))
            .lasting(2.8)
            .note(0.1, kKick, 0.9f, 0.2)
            .note(0.5, kKick, 1.0f, 0.2)
            .note(0.9, kFloorTom, 0.9f, 0.4)
            .note(1.3, kLowTom, 0.9f, 0.3)
            .note(1.31, kHiMidTom, 0.7f, 0.3)
            .note(2.2, kKick, 0.8f, 0.2);
    } else if (key == "master") {
        // FULL. Master gain +12 dB (bus limiter engaged), four pads at once, a master ramp and a step.
        s.state(kitState([](M::State::KitSnapshot& kit, Pads&) { kit.masterGainNorm = 1.0; })).lasting(2.5);
        for (const double t : {0.1, 0.6}) {
            s.note(t, kKick, 1.0f, 0.2).note(t, kSnare, 1.0f, 0.2).note(t, kCrash, 1.0f, 0.4).note(t, kFloorTom, 1.0f, 0.3);
        }
        s.note(1.0, kKick, 1.0f, 0.2)
            .ramp(1.0, 1.4, M::kMasterGainId, 1.0, 0.3)
            .param(1.6123, M::kMasterGainId, masterNorm(3.0))
            .note(1.7, kSnare, 1.0f, 0.2)
            .note(1.7, kKick, 1.0f, 0.2);
    } else if (key == "velocity") {
        // BROAD. Several pads at different velocities and offsets.
        s.broad()
            .lasting(2.8)
            .note(0.1, kKick, 0.2f, 0.1)
            .note(0.35, kKick, 0.5f, 0.1)
            .note(0.6, kKick, 1.0f, 0.1)
            .note(0.85, kSnare, 0.15f, 0.1)
            .note(1.1031, kSnare, 0.6f, 0.1)
            .note(1.35, kSnare, 1.0f, 0.1)
            .note(1.6, kLowMidTom, 0.3f, 0.2)
            .note(1.9007, kLowMidTom, 0.9f, 0.2)
            .note(2.2, kAgogo, 0.5f, 0.2);
    } else if (key == "roll") {
        // BROAD. Rolls faster than the block: snare every 4 ms, hat every 7 ms, kick flams every 50 ms.
        s.broad().lasting(1.8);
        for (int i = 0; i < 100; ++i) s.note(0.05 + 0.004 * i, kSnare, (i % 2) != 0 ? 0.9f : 0.6f, 0.002);
        for (int i = 0; i < 43; ++i) s.note(0.6 + 0.007 * i, kClosedHat, 0.7f, 0.003);
        for (int i = 0; i < 6; ++i) s.note(1.0 + 0.05 * i, kKick, 0.8f, 0.02);
    } else if (key == "toms-pitch") {
        // BROAD. Floor, low and high tom: each sustained pitch = its pitch-envelope end.
        s.broad()
            .lasting(3.2)
            .note(0.1, kFloorTom, 0.85f, 0.9)
            .note(1.1, kLowTom, 0.85f, 0.9)
            .note(2.1, kHighTom, 0.85f, 0.9)
            .pitchWindow(0.45, 0.9, kFloorTomHz)
            .pitchWindow(1.4, 1.85, kLowTomHz)
            .pitchWindow(2.35, 2.8, kHighTomHz);
    } else if (key.rfind("exciter-", 0) == 0) {
        // BROAD. One exciter family on the Hi Bongo (Membrane body), three velocities.
        static const std::vector<std::pair<std::string, M::ExciterType>> kExciters = {
            {"impulse", M::ExciterType::Impulse},     {"mallet", M::ExciterType::Mallet},
            {"noiseburst", M::ExciterType::NoiseBurst}, {"friction", M::ExciterType::Friction},
            {"fmimpulse", M::ExciterType::FMImpulse}, {"feedback", M::ExciterType::Feedback},
            {"clap", M::ExciterType::Clap}};
        M::ExciterType type = M::ExciterType::Impulse;
        bool found = false;
        for (const auto& [name, t] : kExciters) {
            if (key == "exciter-" + name) {
                type = t;
                found = true;
            }
        }
        REQUIRE(found);
        s.broad().lasting(2.0).state(kitState([type](M::State::KitSnapshot&, Pads& pads) {
            auto& c = pads[padOf(kHiBongo)];
            c.exciterType = type;
            c.frictionPressure = 0.6f;
            c.feedbackAmount = 0.6f;
        }));
        threeHits(s, kHiBongo, 0.3);
        // A noise source draws a different realisation at each rate (BR-210).
        if (key == "exciter-noiseburst")
            s.isStochastic();  // stochastic: NoiseBurstExciter, plugins/membrum/src/dsp/exciters/noise_burst_exciter.h
        if (key == "exciter-clap") s.isStochastic();  // stochastic: ClapExciter, plugins/membrum/src/dsp/exciters/clap_exciter.h
        if (key == "exciter-friction")
            s.isStochastic();  // stochastic: FrictionExciter, plugins/membrum/src/dsp/exciters/friction_exciter.h
    } else if (key.rfind("body-", 0) == 0) {
        // BROAD. One body family on the Side Stick, struck by a Mallet.
        static const std::vector<std::pair<std::string, M::BodyModelType>> kBodies = {
            {"membrane", M::BodyModelType::Membrane}, {"plate", M::BodyModelType::Plate},
            {"shell", M::BodyModelType::Shell},       {"string", M::BodyModelType::String},
            {"bell", M::BodyModelType::Bell},         {"noisebody", M::BodyModelType::NoiseBody}};
        M::BodyModelType body = M::BodyModelType::Membrane;
        bool found = false;
        for (const auto& [name, b] : kBodies) {
            if (key == "body-" + name) {
                body = b;
                found = true;
            }
        }
        REQUIRE(found);
        s.broad().lasting(2.2).state(kitState([body](M::State::KitSnapshot&, Pads& pads) {
            auto& c = pads[padOf(kSideStick)];
            c.exciterType = M::ExciterType::Mallet;
            c.bodyModel = body;
        }));
        threeHits(s, kSideStick, 0.4);
        // The WaveguideString's excitation is a noise burst: a different realisation at each rate (BR-210).
        if (key == "body-string") s.isStochastic();  // stochastic: StringBody, plugins/membrum/src/dsp/bodies/string_body.h
    } else if (key == "unnatural") {
        // BROAD. Unnatural zone on the Low-Mid Tom: mode inject (sustains to note-off), nonlinear coupling,
        // decay skew, mode stretch, tension modulation.
        s.broad().lasting(2.5).state(kitState([](M::State::KitSnapshot&, Pads& pads) {
            auto& c = pads[padOf(kLowMidTom)];
            c.modeInjectAmount = 0.6f;
            c.nonlinearCoupling = 0.5f;
            c.decaySkew = 0.8f;
            c.modeStretch = 0.6f;
            c.tensionModAmt = 0.7f;
        }));
        s.note(0.05, kLowMidTom, 0.9f, 0.8).note(1.2, kLowMidTom, 0.6f, 0.3);
    } else if (key == "morph") {
        // BROAD. Material morph metallic -> woody over ~200 ms on the Low Tom.
        s.broad().lasting(2.0).state(kitState([](M::State::KitSnapshot&, Pads& pads) {
            auto& c = pads[padOf(kLowTom)];
            c.morphEnabled = 1.0f;
            c.morphStart = 1.0f;
            c.morphEnd = 0.0f;
            c.morphCurve = 0.0f;
        }));
        s.note(0.05, kLowTom, 0.9f, 0.6).note(1.0, kLowTom, 0.5f, 0.6);
    } else if (key == "pitch-env") {
        // BROAD. The kick's three-point pitch envelope (knee on), 100 ms, three velocities.
        s.broad().lasting(1.8).state(kitState([](M::State::KitSnapshot&, Pads& pads) {
            auto& c = pads[padOf(kKick)];
            c.tsPitchEnvTime = 0.2f;
            c.tsPitchEnvKneeEnabled = 1.0f;
            c.tsPitchEnvMidPitch = 0.6f;
            c.tsPitchEnvMidFraction = 0.4f;
            c.tsPitchEnvCurve2 = 0.3f;
        }));
        s.note(0.05, kKick, 1.0f, 0.3).note(0.6, kKick, 0.6f, 0.3).note(1.15, kKick, 0.3f, 0.3);
    } else if (key == "layers-tone") {
        // BROAD. Noise and click layers, the dense noise cloud, head coupling, kettle, the shell pair, and the
        // tone shaper (band-pass, resonance, filter envelope, drive, fold).
        s.broad().lasting(2.4).state(kitState([](M::State::KitSnapshot&, Pads& pads) {
            auto& sn = pads[padOf(kSnare)];
            sn.noiseLayerMix = 0.9f;
            sn.clickLayerMix = 0.9f;
            pads[padOf(kClosedHat)].noiseCloud = 1.0f;
            pads[padOf(kLowMidTom)].headCoupling = 0.6f;
            pads[padOf(kFloorTom)].kettle = 0.7f;
            auto& hft = pads[padOf(kHighFloorTom)];
            hft.secondaryEnabled = 1.0f;
            hft.couplingStrength = 0.6f;
            auto& bg = pads[padOf(kHiBongo)];
            bg.tsFilterType = 0.5f;
            bg.tsFilterResonance = 0.7f;
            bg.tsFilterEnvAmount = 0.9f;
            bg.tsDriveAmount = 0.6f;
            bg.tsFoldAmount = 0.4f;
        }));
        s.note(0.05, kSnare, 0.9f, 0.2)
            .note(0.4, kClosedHat, 0.8f, 0.1)
            .note(0.7, kLowMidTom, 0.8f, 0.3)
            .note(1.1, kFloorTom, 0.8f, 0.3)
            .note(1.5, kHighFloorTom, 0.8f, 0.3)
            .note(1.9, kHiBongo, 0.9f, 0.2)
            // The noise layer and the noise cloud: a different realisation at each rate (BR-210).
            .isStochastic();  // stochastic: NoiseLayer, plugins/membrum/src/dsp/noise_layer.h
    } else if (key == "aux-pan") {
        // BROAD, every bus active (hooksFor). Kick to Aux 1, snare to Aux 2 panned left, hat panned right.
        s.broad().lasting(1.8).state(kitState([](M::State::KitSnapshot&, Pads& pads) {
            pads[padOf(kKick)].outputBus = 1;
            pads[padOf(kSnare)].outputBus = 2;
            pads[padOf(kSnare)].pan = 0.1f;
            pads[padOf(kClosedHat)].pan = 0.9f;
        }));
        s.note(0.1, kKick, 0.9f, 0.1).note(0.4, kSnare, 0.9f, 0.1).note(0.7, kClosedHat, 0.9f, 0.1).note(1.0, kKick, 0.7f, 0.1);
    } else if (key == "fm-switch") {
        // BROAD. The Side Stick switched to FMImpulse while processing, hit 50 ms later: the strike-norm
        // table measures it inline or on its worker thread (strike_norm_table.h:49-55), whichever is first.
        s.broad()
            .lasting(1.2)
            .note(0.05, kSideStick, 0.5f, 0.1)
            .param(0.3001, padParam(kSideStick, M::kPadExciterType), exciterNorm(M::ExciterType::FMImpulse))
            .note(0.35, kSideStick, 0.8f, 0.1)
            .note(0.6, kSideStick, 1.0f, 0.1)
            .note(0.85, kSideStick, 0.3f, 0.1);
    } else {
        FAIL("unknown scenario " << key);
    }
    return s;
}


Hooks hooksFor(const std::string& key) { return makeHooks(key == "aux-pan"); }

const std::vector<std::string>& broadKeys() {
    static const std::vector<std::string> keys = {
        "steal-quietest", "steal-priority", "velocity", "roll", "toms-pitch",
        "exciter-impulse", "exciter-mallet", "exciter-noiseburst", "exciter-friction", "exciter-fmimpulse",
        "exciter-feedback", "exciter-clap",
        "body-membrane", "body-plate", "body-shell", "body-string", "body-bell", "body-noisebody",
        "unnatural", "morph", "pitch-env", "layers-tone", "fm-switch"};
    return keys;
}

// ---- One group of checks through the shared entry point ----
void run(const std::string& caseName, T::BlockRateCheck check, const std::string& key, T::ProbeSlice slice = {}) {
    const Hooks hooks = hooksFor(key);
    T::checkBlockRateInvariance(
        hooks, T::BlockRateCase{.check = check, .scenarios = {scenario(key)}, .name = caseName, .slice = slice});
}

/// The state check of the BROAD scenarios (every bus layout of makeHooks() except aux-pan's), half of them.
void runBroadState(const std::string& caseName, std::size_t part) {
    const Hooks hooks = makeHooks();
    std::vector<T::ProbeScenario> scs;
    for (std::size_t i = 0; i < broadKeys().size(); ++i) {
        if (i % 2 == part) scs.push_back(scenario(broadKeys()[i]));
    }
    T::checkBlockRateInvariance(
        hooks, T::BlockRateCase{.check = T::BlockRateCheck::ReconfigureState, .scenarios = std::move(scs), .name = caseName});
}

constexpr std::size_t kPresetBatches = 8;
void runPresets(const std::string& caseName, T::BlockRateCheck check, std::size_t batch, std::size_t batches) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check,
                                                        .scenarios = T::factoryPresetScenarios(hooks, batch, batches),
                                                        .name = caseName});
}

/// The reference fingerprint of every scenario and every factory kit: one writeReferenceFingerprint pass per bus layout
/// (aux-pan keeps its own), merged into membrum-fingerprint.csv.
void writeMembrumFingerprint() {
    const std::filesystem::path dir = D::readBlockRateEnvironment().fingerprintDir;
    if (dir.empty()) FAIL("BLOCK_RATE_FINGERPRINT_DIR is not set: name the directory the fingerprint CSV goes to");
    std::vector<T::ProbeScenario> main;
    for (const char* k : {"default", "automation", "dense-events", "choke", "steal-oldest", "coupling", "master"})
        main.push_back(scenario(k));
    for (const auto& k : broadKeys()) main.push_back(scenario(k));
    for (auto& p : T::factoryPresetScenarios(makeHooks(), 0, 1)) main.push_back(std::move(p));
    std::string merged;
    int part = 0;
    const auto pass = [&](const Hooks& hooks, const std::vector<T::ProbeScenario>& scs) {
        const std::filesystem::path sub = dir / ("membrum-part-" + std::to_string(part++));
        T::writeReferenceFingerprint(hooks, scs, sub);
        std::ifstream in(sub / "membrum-fingerprint.csv", std::ios::binary);
        REQUIRE(in.is_open());
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        if (!merged.empty()) text.erase(0, text.find('\n') + 1);  // one header
        merged += text;
        std::error_code ec;
        std::filesystem::remove_all(sub, ec);
    };
    pass(makeHooks(), main);
    pass(makeHooks(true), {scenario("aux-pan")});
    std::ofstream out(dir / "membrum-fingerprint.csv", std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());
    out << merged;
}

}  // namespace

// One TEST_CASE per line (Catch2 names its functions by line). `name` is the case name of every baseline key.
#define MB_CASE(name, tags, ...)                                         \
    TEST_CASE("Membrum_BlockRate_" name, "[block-rate][membrum]" tags) { \
        const std::string caseName = "Membrum_BlockRate_" name;          \
        __VA_ARGS__;                                                     \
    }

// The hidden reference fingerprint: every scenario and every factory kit at 44.1 kHz / 512.
TEST_CASE("Membrum_BlockRate_ReferenceFingerprint", "[.][block-rate][fingerprint]") { writeMembrumFingerprint(); }

// ---- block-null (B1): every block plan against 512; events at their sample offsets ----
MB_CASE("Null_default_0", "", run(caseName, T::BlockRateCheck::BlockNull, "default", {0, 2}))
MB_CASE("Null_default_1", "", run(caseName, T::BlockRateCheck::BlockNull, "default", {1, 2}))
MB_CASE("Null_automation_0", "", run(caseName, T::BlockRateCheck::BlockNull, "automation", {0, 2}))
MB_CASE("Null_automation_1", "", run(caseName, T::BlockRateCheck::BlockNull, "automation", {1, 2}))
MB_CASE("Null_dense-events_0", "", run(caseName, T::BlockRateCheck::BlockNull, "dense-events", {0, 2}))
MB_CASE("Null_dense-events_1", "", run(caseName, T::BlockRateCheck::BlockNull, "dense-events", {1, 2}))
MB_CASE("Null_choke_0", "", run(caseName, T::BlockRateCheck::BlockNull, "choke", {0, 2}))
MB_CASE("Null_choke_1", "", run(caseName, T::BlockRateCheck::BlockNull, "choke", {1, 2}))
MB_CASE("Null_steal-oldest_0", "", run(caseName, T::BlockRateCheck::BlockNull, "steal-oldest", {0, 2}))
MB_CASE("Null_steal-oldest_1", "", run(caseName, T::BlockRateCheck::BlockNull, "steal-oldest", {1, 2}))
MB_CASE("Null_coupling_0", "", run(caseName, T::BlockRateCheck::BlockNull, "coupling", {0, 2}))
MB_CASE("Null_coupling_1", "", run(caseName, T::BlockRateCheck::BlockNull, "coupling", {1, 2}))
MB_CASE("Null_master_0", "", run(caseName, T::BlockRateCheck::BlockNull, "master", {0, 2}))
MB_CASE("Null_master_1", "", run(caseName, T::BlockRateCheck::BlockNull, "master", {1, 2}))
MB_CASE("Null_steal-quietest", "", run(caseName, T::BlockRateCheck::BlockNull, "steal-quietest"))
MB_CASE("Null_steal-priority", "", run(caseName, T::BlockRateCheck::BlockNull, "steal-priority"))
MB_CASE("Null_velocity", "", run(caseName, T::BlockRateCheck::BlockNull, "velocity"))
MB_CASE("Null_roll", "", run(caseName, T::BlockRateCheck::BlockNull, "roll"))
MB_CASE("Null_toms-pitch", "", run(caseName, T::BlockRateCheck::BlockNull, "toms-pitch"))
MB_CASE("Null_exciter-impulse", "", run(caseName, T::BlockRateCheck::BlockNull, "exciter-impulse"))
MB_CASE("Null_exciter-mallet", "", run(caseName, T::BlockRateCheck::BlockNull, "exciter-mallet"))
MB_CASE("Null_exciter-noiseburst", "", run(caseName, T::BlockRateCheck::BlockNull, "exciter-noiseburst"))
MB_CASE("Null_exciter-friction", "", run(caseName, T::BlockRateCheck::BlockNull, "exciter-friction"))
MB_CASE("Null_exciter-fmimpulse", "", run(caseName, T::BlockRateCheck::BlockNull, "exciter-fmimpulse"))
MB_CASE("Null_exciter-feedback", "", run(caseName, T::BlockRateCheck::BlockNull, "exciter-feedback"))
MB_CASE("Null_exciter-clap", "", run(caseName, T::BlockRateCheck::BlockNull, "exciter-clap"))
MB_CASE("Null_body-membrane", "", run(caseName, T::BlockRateCheck::BlockNull, "body-membrane"))
MB_CASE("Null_body-plate", "", run(caseName, T::BlockRateCheck::BlockNull, "body-plate"))
MB_CASE("Null_body-shell", "", run(caseName, T::BlockRateCheck::BlockNull, "body-shell"))
MB_CASE("Null_body-string", "", run(caseName, T::BlockRateCheck::BlockNull, "body-string"))
MB_CASE("Null_body-bell", "", run(caseName, T::BlockRateCheck::BlockNull, "body-bell"))
MB_CASE("Null_body-noisebody", "", run(caseName, T::BlockRateCheck::BlockNull, "body-noisebody"))
MB_CASE("Null_unnatural", "", run(caseName, T::BlockRateCheck::BlockNull, "unnatural"))
MB_CASE("Null_morph", "", run(caseName, T::BlockRateCheck::BlockNull, "morph"))
MB_CASE("Null_pitch-env", "", run(caseName, T::BlockRateCheck::BlockNull, "pitch-env"))
MB_CASE("Null_layers-tone", "", run(caseName, T::BlockRateCheck::BlockNull, "layers-tone"))
MB_CASE("Null_aux-pan", "", run(caseName, T::BlockRateCheck::BlockNull, "aux-pan"))
MB_CASE("Null_fm-switch", "", run(caseName, T::BlockRateCheck::BlockNull, "fm-switch"))

// ---- contract (B4): zero-length blocks, declared maximum, NaN / silence; FULL scenarios ----
MB_CASE("Contract_default_0", "", run(caseName, T::BlockRateCheck::Contract, "default", {0, 3}))
MB_CASE("Contract_default_1", "", run(caseName, T::BlockRateCheck::Contract, "default", {1, 3}))
MB_CASE("Contract_default_2", "", run(caseName, T::BlockRateCheck::Contract, "default", {2, 3}))
MB_CASE("Contract_automation_0", "", run(caseName, T::BlockRateCheck::Contract, "automation", {0, 3}))
MB_CASE("Contract_automation_1", "", run(caseName, T::BlockRateCheck::Contract, "automation", {1, 3}))
MB_CASE("Contract_automation_2", "", run(caseName, T::BlockRateCheck::Contract, "automation", {2, 3}))
MB_CASE("Contract_dense-events_0", "", run(caseName, T::BlockRateCheck::Contract, "dense-events", {0, 3}))
MB_CASE("Contract_dense-events_1", "", run(caseName, T::BlockRateCheck::Contract, "dense-events", {1, 3}))
MB_CASE("Contract_dense-events_2", "", run(caseName, T::BlockRateCheck::Contract, "dense-events", {2, 3}))
MB_CASE("Contract_choke_0", "", run(caseName, T::BlockRateCheck::Contract, "choke", {0, 3}))
MB_CASE("Contract_choke_1", "", run(caseName, T::BlockRateCheck::Contract, "choke", {1, 3}))
MB_CASE("Contract_choke_2", "", run(caseName, T::BlockRateCheck::Contract, "choke", {2, 3}))
MB_CASE("Contract_steal-oldest_0", "", run(caseName, T::BlockRateCheck::Contract, "steal-oldest", {0, 3}))
MB_CASE("Contract_steal-oldest_1", "", run(caseName, T::BlockRateCheck::Contract, "steal-oldest", {1, 3}))
MB_CASE("Contract_steal-oldest_2", "", run(caseName, T::BlockRateCheck::Contract, "steal-oldest", {2, 3}))
MB_CASE("Contract_coupling_0", "", run(caseName, T::BlockRateCheck::Contract, "coupling", {0, 3}))
MB_CASE("Contract_coupling_1", "", run(caseName, T::BlockRateCheck::Contract, "coupling", {1, 3}))
MB_CASE("Contract_coupling_2", "", run(caseName, T::BlockRateCheck::Contract, "coupling", {2, 3}))
MB_CASE("Contract_master_0", "", run(caseName, T::BlockRateCheck::Contract, "master", {0, 3}))
MB_CASE("Contract_master_1", "", run(caseName, T::BlockRateCheck::Contract, "master", {1, 3}))
MB_CASE("Contract_master_2", "", run(caseName, T::BlockRateCheck::Contract, "master", {2, 3}))

// ---- reconfigure and state (B4) ----
MB_CASE("Reconfigure_default", "", run(caseName, T::BlockRateCheck::ReconfigureState, "default"))
MB_CASE("Reconfigure_automation", "", run(caseName, T::BlockRateCheck::ReconfigureState, "automation"))
MB_CASE("Reconfigure_dense-events", "", run(caseName, T::BlockRateCheck::ReconfigureState, "dense-events"))
MB_CASE("Reconfigure_choke", "", run(caseName, T::BlockRateCheck::ReconfigureState, "choke"))
MB_CASE("Reconfigure_steal-oldest", "", run(caseName, T::BlockRateCheck::ReconfigureState, "steal-oldest"))
MB_CASE("Reconfigure_coupling", "", run(caseName, T::BlockRateCheck::ReconfigureState, "coupling"))
MB_CASE("Reconfigure_master", "", run(caseName, T::BlockRateCheck::ReconfigureState, "master"))
MB_CASE("State_broad_0", "", runBroadState(caseName, 0))
MB_CASE("State_broad_1", "", runBroadState(caseName, 1))
MB_CASE("State_aux-pan", "", run(caseName, T::BlockRateCheck::ReconfigureState, "aux-pan"))

// ---- rate (B2, B3): against 44.1 kHz; FULL at 48 / 88.2 / 96 / 176.4 / 192 kHz, BROAD at 48 / 96 / 192 kHz ----
MB_CASE("Rate_default_48k", "", run(caseName, T::BlockRateCheck::Rate, "default", {0, 5}))
MB_CASE("Rate_default_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, "default", {1, 5}))
MB_CASE("Rate_default_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "default", {2, 5}))
MB_CASE("Rate_default_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, "default", {3, 5}))
MB_CASE("Rate_default_192k", "", run(caseName, T::BlockRateCheck::Rate, "default", {4, 5}))
MB_CASE("Rate_automation_48k", "", run(caseName, T::BlockRateCheck::Rate, "automation", {0, 5}))
MB_CASE("Rate_automation_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, "automation", {1, 5}))
MB_CASE("Rate_automation_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "automation", {2, 5}))
MB_CASE("Rate_automation_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, "automation", {3, 5}))
MB_CASE("Rate_automation_192k", "", run(caseName, T::BlockRateCheck::Rate, "automation", {4, 5}))
MB_CASE("Rate_dense-events_48k", "", run(caseName, T::BlockRateCheck::Rate, "dense-events", {0, 5}))
MB_CASE("Rate_dense-events_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, "dense-events", {1, 5}))
MB_CASE("Rate_dense-events_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "dense-events", {2, 5}))
MB_CASE("Rate_dense-events_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, "dense-events", {3, 5}))
MB_CASE("Rate_dense-events_192k", "", run(caseName, T::BlockRateCheck::Rate, "dense-events", {4, 5}))
MB_CASE("Rate_choke_48k", "", run(caseName, T::BlockRateCheck::Rate, "choke", {0, 5}))
MB_CASE("Rate_choke_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, "choke", {1, 5}))
MB_CASE("Rate_choke_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "choke", {2, 5}))
MB_CASE("Rate_choke_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, "choke", {3, 5}))
MB_CASE("Rate_choke_192k", "", run(caseName, T::BlockRateCheck::Rate, "choke", {4, 5}))
MB_CASE("Rate_steal-oldest_48k", "", run(caseName, T::BlockRateCheck::Rate, "steal-oldest", {0, 5}))
MB_CASE("Rate_steal-oldest_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, "steal-oldest", {1, 5}))
MB_CASE("Rate_steal-oldest_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "steal-oldest", {2, 5}))
MB_CASE("Rate_steal-oldest_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, "steal-oldest", {3, 5}))
MB_CASE("Rate_steal-oldest_192k", "", run(caseName, T::BlockRateCheck::Rate, "steal-oldest", {4, 5}))
MB_CASE("Rate_coupling_48k", "", run(caseName, T::BlockRateCheck::Rate, "coupling", {0, 5}))
MB_CASE("Rate_coupling_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, "coupling", {1, 5}))
MB_CASE("Rate_coupling_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "coupling", {2, 5}))
MB_CASE("Rate_coupling_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, "coupling", {3, 5}))
MB_CASE("Rate_coupling_192k", "", run(caseName, T::BlockRateCheck::Rate, "coupling", {4, 5}))
MB_CASE("Rate_master_48k", "", run(caseName, T::BlockRateCheck::Rate, "master", {0, 5}))
MB_CASE("Rate_master_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, "master", {1, 5}))
MB_CASE("Rate_master_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "master", {2, 5}))
MB_CASE("Rate_master_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, "master", {3, 5}))
MB_CASE("Rate_master_192k", "", run(caseName, T::BlockRateCheck::Rate, "master", {4, 5}))
MB_CASE("Rate_steal-quietest_48k", "", run(caseName, T::BlockRateCheck::Rate, "steal-quietest", {0, 3}))
MB_CASE("Rate_steal-quietest_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "steal-quietest", {1, 3}))
MB_CASE("Rate_steal-quietest_192k", "", run(caseName, T::BlockRateCheck::Rate, "steal-quietest", {2, 3}))
MB_CASE("Rate_steal-priority_48k", "", run(caseName, T::BlockRateCheck::Rate, "steal-priority", {0, 3}))
MB_CASE("Rate_steal-priority_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "steal-priority", {1, 3}))
MB_CASE("Rate_steal-priority_192k", "", run(caseName, T::BlockRateCheck::Rate, "steal-priority", {2, 3}))
MB_CASE("Rate_velocity_48k", "", run(caseName, T::BlockRateCheck::Rate, "velocity", {0, 3}))
MB_CASE("Rate_velocity_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "velocity", {1, 3}))
MB_CASE("Rate_velocity_192k", "", run(caseName, T::BlockRateCheck::Rate, "velocity", {2, 3}))
MB_CASE("Rate_roll_48k", "", run(caseName, T::BlockRateCheck::Rate, "roll", {0, 3}))
MB_CASE("Rate_roll_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "roll", {1, 3}))
MB_CASE("Rate_roll_192k", "", run(caseName, T::BlockRateCheck::Rate, "roll", {2, 3}))
MB_CASE("Rate_toms-pitch_48k", "", run(caseName, T::BlockRateCheck::Rate, "toms-pitch", {0, 3}))
MB_CASE("Rate_toms-pitch_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "toms-pitch", {1, 3}))
MB_CASE("Rate_toms-pitch_192k", "", run(caseName, T::BlockRateCheck::Rate, "toms-pitch", {2, 3}))
MB_CASE("Rate_exciter-impulse_48k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-impulse", {0, 3}))
MB_CASE("Rate_exciter-impulse_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "exciter-impulse", {1, 3}))
MB_CASE("Rate_exciter-impulse_192k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-impulse", {2, 3}))
MB_CASE("Rate_exciter-mallet_48k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-mallet", {0, 3}))
MB_CASE("Rate_exciter-mallet_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "exciter-mallet", {1, 3}))
MB_CASE("Rate_exciter-mallet_192k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-mallet", {2, 3}))
MB_CASE("Rate_exciter-noiseburst_48k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-noiseburst", {0, 3}))
MB_CASE("Rate_exciter-noiseburst_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "exciter-noiseburst", {1, 3}))
MB_CASE("Rate_exciter-noiseburst_192k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-noiseburst", {2, 3}))
MB_CASE("Rate_exciter-friction_48k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-friction", {0, 3}))
MB_CASE("Rate_exciter-friction_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "exciter-friction", {1, 3}))
MB_CASE("Rate_exciter-friction_192k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-friction", {2, 3}))
MB_CASE("Rate_exciter-fmimpulse_48k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-fmimpulse", {0, 3}))
MB_CASE("Rate_exciter-fmimpulse_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "exciter-fmimpulse", {1, 3}))
MB_CASE("Rate_exciter-fmimpulse_192k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-fmimpulse", {2, 3}))
MB_CASE("Rate_exciter-feedback_48k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-feedback", {0, 3}))
MB_CASE("Rate_exciter-feedback_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "exciter-feedback", {1, 3}))
MB_CASE("Rate_exciter-feedback_192k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-feedback", {2, 3}))
MB_CASE("Rate_exciter-clap_48k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-clap", {0, 3}))
MB_CASE("Rate_exciter-clap_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "exciter-clap", {1, 3}))
MB_CASE("Rate_exciter-clap_192k", "", run(caseName, T::BlockRateCheck::Rate, "exciter-clap", {2, 3}))
MB_CASE("Rate_body-membrane_48k", "", run(caseName, T::BlockRateCheck::Rate, "body-membrane", {0, 3}))
MB_CASE("Rate_body-membrane_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "body-membrane", {1, 3}))
MB_CASE("Rate_body-membrane_192k", "", run(caseName, T::BlockRateCheck::Rate, "body-membrane", {2, 3}))
MB_CASE("Rate_body-plate_48k", "", run(caseName, T::BlockRateCheck::Rate, "body-plate", {0, 3}))
MB_CASE("Rate_body-plate_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "body-plate", {1, 3}))
MB_CASE("Rate_body-plate_192k", "", run(caseName, T::BlockRateCheck::Rate, "body-plate", {2, 3}))
MB_CASE("Rate_body-shell_48k", "", run(caseName, T::BlockRateCheck::Rate, "body-shell", {0, 3}))
MB_CASE("Rate_body-shell_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "body-shell", {1, 3}))
MB_CASE("Rate_body-shell_192k", "", run(caseName, T::BlockRateCheck::Rate, "body-shell", {2, 3}))
MB_CASE("Rate_body-string_48k", "", run(caseName, T::BlockRateCheck::Rate, "body-string", {0, 3}))
MB_CASE("Rate_body-string_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "body-string", {1, 3}))
MB_CASE("Rate_body-string_192k", "", run(caseName, T::BlockRateCheck::Rate, "body-string", {2, 3}))
MB_CASE("Rate_body-bell_48k", "", run(caseName, T::BlockRateCheck::Rate, "body-bell", {0, 3}))
MB_CASE("Rate_body-bell_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "body-bell", {1, 3}))
MB_CASE("Rate_body-bell_192k", "", run(caseName, T::BlockRateCheck::Rate, "body-bell", {2, 3}))
MB_CASE("Rate_body-noisebody_48k", "", run(caseName, T::BlockRateCheck::Rate, "body-noisebody", {0, 3}))
MB_CASE("Rate_body-noisebody_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "body-noisebody", {1, 3}))
MB_CASE("Rate_body-noisebody_192k", "", run(caseName, T::BlockRateCheck::Rate, "body-noisebody", {2, 3}))
MB_CASE("Rate_unnatural_48k", "", run(caseName, T::BlockRateCheck::Rate, "unnatural", {0, 3}))
MB_CASE("Rate_unnatural_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "unnatural", {1, 3}))
MB_CASE("Rate_unnatural_192k", "", run(caseName, T::BlockRateCheck::Rate, "unnatural", {2, 3}))
MB_CASE("Rate_morph_48k", "", run(caseName, T::BlockRateCheck::Rate, "morph", {0, 3}))
MB_CASE("Rate_morph_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "morph", {1, 3}))
MB_CASE("Rate_morph_192k", "", run(caseName, T::BlockRateCheck::Rate, "morph", {2, 3}))
MB_CASE("Rate_pitch-env_48k", "", run(caseName, T::BlockRateCheck::Rate, "pitch-env", {0, 3}))
MB_CASE("Rate_pitch-env_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "pitch-env", {1, 3}))
MB_CASE("Rate_pitch-env_192k", "", run(caseName, T::BlockRateCheck::Rate, "pitch-env", {2, 3}))
MB_CASE("Rate_layers-tone_48k", "", run(caseName, T::BlockRateCheck::Rate, "layers-tone", {0, 3}))
MB_CASE("Rate_layers-tone_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "layers-tone", {1, 3}))
MB_CASE("Rate_layers-tone_192k", "", run(caseName, T::BlockRateCheck::Rate, "layers-tone", {2, 3}))
MB_CASE("Rate_aux-pan_48k", "", run(caseName, T::BlockRateCheck::Rate, "aux-pan", {0, 3}))
MB_CASE("Rate_aux-pan_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "aux-pan", {1, 3}))
MB_CASE("Rate_aux-pan_192k", "", run(caseName, T::BlockRateCheck::Rate, "aux-pan", {2, 3}))
MB_CASE("Rate_fm-switch_48k", "", run(caseName, T::BlockRateCheck::Rate, "fm-switch", {0, 3}))
MB_CASE("Rate_fm-switch_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, "fm-switch", {1, 3}))
MB_CASE("Rate_fm-switch_192k", "", run(caseName, T::BlockRateCheck::Rate, "fm-switch", {2, 3}))

// ---- factory kits (BROAD): 8 batches for null and for rate, one state case; all [long] ----
MB_CASE("Presets_Null_0", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 0, kPresetBatches))
MB_CASE("Presets_Null_1", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 1, kPresetBatches))
MB_CASE("Presets_Null_2", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 2, kPresetBatches))
MB_CASE("Presets_Null_3", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 3, kPresetBatches))
MB_CASE("Presets_Null_4", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 4, kPresetBatches))
MB_CASE("Presets_Null_5", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 5, kPresetBatches))
MB_CASE("Presets_Null_6", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 6, kPresetBatches))
MB_CASE("Presets_Null_7", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 7, kPresetBatches))
MB_CASE("Presets_Rate_0", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 0, kPresetBatches))
MB_CASE("Presets_Rate_1", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 1, kPresetBatches))
MB_CASE("Presets_Rate_2", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 2, kPresetBatches))
MB_CASE("Presets_Rate_3", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 3, kPresetBatches))
MB_CASE("Presets_Rate_4", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 4, kPresetBatches))
MB_CASE("Presets_Rate_5", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 5, kPresetBatches))
MB_CASE("Presets_Rate_6", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 6, kPresetBatches))
MB_CASE("Presets_Rate_7", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 7, kPresetBatches))
MB_CASE("Presets_State", "[long]", runPresets(caseName, T::BlockRateCheck::ReconfigureState, 0, 1))
