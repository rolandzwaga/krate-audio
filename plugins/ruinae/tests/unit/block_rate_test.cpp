// ==============================================================================
// Ruinae: block size and sample rate (B1..B4 of specs/block-rate-audit/)
// ==============================================================================
// Ruinae's permanent block-size and sample-rate test, built on the shared probe (tests/test_helpers/block_rate_probe.h):
// the render at any block size 1..8192 and at varying sizes nulls against the 512-sample render (B1); 44.1, 48, 88.2, 96,
// 176.4 and 192 kHz do the same thing in physical units (B2, B3: 44.1 kHz is the voicing reference); no crash, NaN,
// allocation or silence at any rate x block, zero-length blocks and live re-configuration work (B4). Rows that fail today
// are listed in plugins/ruinae/tests/block_rate_baseline.txt (a failing row that is not listed fails the case, and so
// does a listed row that now passes: a fix deletes its rows).
//
// Ruinae (chaos / spectral hybrid synthesizer): 1 event input, 1 event output ("MIDI Output", the arp's MIDI out when
// kArpMidiOutId is on), 1 stereo aux "Sidechain" input (not default-active; EnvFollower / PitchFollower / Transient read
// it), 1 stereo output. Each scenario's patch reaches the processor as a STATE CHUNK built by a donor processor (the
// patch as parameter changes in one block, then getState), so a type switch at t = 0 is not what is measured; parameter
// automation is measured by the "automation" scenario. Per-voice mod routes travel as IMessages: the presets carry
// them, and the vmod-* scenarios send them to their donor (stateForWithVoiceRoutes).
//
// This file REPLACES plugins/ruinae/tests/integration/block_size_invariance_test.cpp ("Render is block-size invariant",
// R-150, R-151, R-051: 48 kHz, blocks 32 / 100 / 441 / 2048 vs 512, max |diff| <= 1e-5, diff energy <= -60 dB re signal
// for the granular and spectral delays). Its eleven sections are the scenarios "inv-<section>" below:
//   dry engine with pitch bends          -> inv-dry-bends
//   LFO1 to global and all-voice cutoff  -> inv-lfo-cutoff
//   mono legato portamento               -> inv-mono-porta
//   Digital / Tape / PingPong delay      -> inv-delay-digital / inv-delay-tape / inv-delay-pingpong
//   Granular / Spectral delay            -> inv-delay-granular / inv-delay-spectral
//   Plate / Hall reverb                  -> inv-reverb-plate / inv-reverb-hall
//   Env Follower to global cutoff        -> inv-envfollower
// Each keeps the section's exact patch and its note stream (notes on at 1000 / 7777 / 30001 samples and off at 20000 /
// 40000 / 60000 of 48 kHz, converted to seconds, 2 s long). Each is judged at the B1 bar of every other scenario (max
// |diff| <= 1e-4 x peak, -80 dB): there is no energy bar and no exception for the granular and spectral delays.
// What the mapping changes: the probe renders block-null at 44.1 kHz (and the 32 / 2048 plans at 96 and 192 kHz) where
// the old test used 48 kHz, and the three pitch bends of inv-dry-bends arrive through the controller's IMidiMapping (the
// processor's parameter path) instead of as kLegacyMIDICCOutEvent events. The legacy-CC decode itself stays covered by
// plugins/shared/tests/test_midi_event_dispatcher.cpp and plugins/ruinae/tests/integration/midi_events_test.cpp. The
// old file's R-052 case ("Arp Pitch source returns to zero when the arp leaves a Mod mode") moved to
// integration/arp_pitch_source_reset_test.cpp.
//
// Scenarios (FULL): default, automation, dense-events (MIDI mapped pitch bend / mod wheel / aftertouch), transport
// (tempo-synced LFO, trance gate and delay; tempo change, stop, play), arp-sync (event output too), arp-dense (a 12-note
// chord at 1/64 with four ratchets: more arp events due in one 8192 block than the event list holds), mixer-spectral,
// modmatrix-lfo, modmatrix-chaos, pitch-bend, mono-legato, fx-delay-digital (echo times), sidechain, the eleven
// inv-* scenarios and the five vmod-* scenarios (per-voice mod routes, BR-033; block-null only). BROAD groups: the
// nine other oscillator types, five filter types, six distortion types, the other delay / reverb / modulation-effect / harmonizer types, free-running arp and arp-as-mod-source, soft
// voice steal, free trance gate. Every factory preset as a BROAD scenario ([long], 16 batches).
//
// Cases: Ruinae_BlockRate_<group>_<k>, tags [block-rate][ruinae]. Per push: block-null, event-out, contract,
// reconfigure and state of the hand-written scenarios, and the rate check at 48 and 192 kHz. [long]: the preset sweeps
// and the remaining rates (88.2, 96, 176.4 kHz). Hidden: Ruinae_BlockRate_ReferenceFingerprint
// ([.][block-rate][fingerprint]), every scenario and every factory preset at 44.1 kHz / 512, into
// $BLOCK_RATE_FINGERPRINT_DIR/ruinae-fingerprint.csv.
// ==============================================================================

// Set by plugins/ruinae/tests/CMakeLists.txt; the fallback lets a bare compile (tools/check-portability.js) parse the TU.
#ifndef RUINAE_BLOCK_RATE_BASELINE
#define RUINAE_BLOCK_RATE_BASELINE "block_rate_baseline.txt"
#endif

#include "controller/controller.h"
#include "parameters/arp_params_common.h"
#include "parameters/arpeggiator_params.h"
#include "parameters/dropdown_mappings.h"
#include "parameters/lfo_params.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include <krate/dsp/core/modulation_types.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/systems/voice_mod_types.h>

#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace R = Ruinae;
namespace T = Krate::TestSupport;
namespace D = Krate::TestSupport::BlockRateProbeDetail;
using Hooks = T::BlockRateHooks<R::Controller, R::Processor>;
using Steinberg::Vst::ParamID;
using Krate::DSP::ModSource;
using Patch = std::vector<std::pair<ParamID, double>>;

double hz(int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); }

constexpr auto kBend = static_cast<Steinberg::Vst::CtrlNumber>(Steinberg::Vst::kPitchBend);
constexpr auto kModWheel = static_cast<Steinberg::Vst::CtrlNumber>(Steinberg::Vst::kCtrlModWheel);
constexpr auto kPressure = static_cast<Steinberg::Vst::CtrlNumber>(Steinberg::Vst::kAfterTouch);

// ---- The processor's own laws (plugins/ruinae/src/parameters/*_params.h) ----
/// A list parameter stored as value * (count - 1) + 0.5.
double idx(int index, int count) { return count > 1 ? static_cast<double>(index) / static_cast<double>(count - 1) : 0.0; }
/// Envelope times: cbrt(ms / 10000).
double envNorm(double ms) { return std::cbrt(std::clamp(ms, 0.0, 10000.0) / 10000.0); }
/// Filter / global filter cutoff: 20 * 1000^v Hz.
double cutoffNorm(double cutoffHz) { return std::log(cutoffHz / 20.0) / std::log(1000.0); }
/// Mod matrix amount: v * 2 - 1.
double amountNorm(double amount) { return 0.5 * (amount + 1.0); }
double srcNorm(ModSource s) { return idx(static_cast<int>(s), R::kModSourceCount); }
/// Global destination index: 0 Global Flt Cutoff, 2 Master Volume, 4 All Voice Flt Cutoff, 5 All Voice Morph,
/// 7 All Voice Spectral Tilt (plugins/shared/src/ui/mod_matrix_types.h kGlobalDestNames).
double destNorm(int index) { return idx(index, R::kModDestCount); }
/// Note value dropdown: 7 = 1/16, 10 = 1/8, 13 = 1/4 (dsp/include/krate/dsp/core/note_value.h).
double noteValueNorm(int index) { return idx(index, Krate::DSP::kNoteValueDropdownCount); }
double polyNorm(int voices) { return static_cast<double>(voices - 1) / 15.0; }
double delayTimeNorm(double ms) { return (ms - 1.0) / 4999.0; }
double feedbackNorm(double fb) { return fb / 1.2; }
double portaNorm(double ms) { return std::cbrt(ms / 5000.0); }
double tuneNorm(double semitones) { return (semitones + 24.0) / 48.0; }
double arpRateNorm(double rateHz) { return (rateHz - 0.5) / 49.5; }
double gateRateNorm(double rateHz) { return (rateHz - 0.1) / 99.9; }
double lfoRateNorm(double rateHz) { return R::lfoRateToNormalized(static_cast<float>(rateHz)); }

constexpr int kNoteSixteenth = 7;
constexpr int kNoteEighth = 10;
constexpr int kNoteQuarter = 13;

constexpr int kA3 = 57;  // 220 Hz

Hooks makeHooks(bool sidechain = false) {
    Hooks hooks;
    hooks.plugin = "ruinae";
    hooks.activateAllBuses = sidechain;
    hooks.presetDir = RUINAE_RESOURCES_DIR "/presets";
    hooks.baselineFile = RUINAE_BLOCK_RATE_BASELINE;
    hooks.hasFlushParam = true;
    hooks.flushParam = R::kMasterGainId;  // master gain to 0: silent from the flush on
    hooks.flushValue = 0.0;
    hooks.presetScenario = [](const std::filesystem::path& file) {
        // Two overlapping notes, so an arp preset has a phrase to play; the transport runs at 120 BPM.
        T::ProbeScenario s;
        s.lasting(2.5).note(0.05, 60, 0.8f, 1.3).note(0.4, 64, 0.7f, 0.9);
        // T9.33: a preset whose OSC A or OSC B (level > 0) is Noise (type 9), read from its state as the controller
        // reports it.
        const D::ParamInfo info = D::resolveParamInfo<R::Controller>(Krate::TestSupport::ProcessAllocationDetail::componentChunkOf(file));
        const auto noiseOsc = [&info](ParamID typeId, ParamID levelId) {
            const D::ParamFacts* type = D::findParam(info, typeId);
            const D::ParamFacts* level = D::findParam(info, levelId);
            return type != nullptr && level != nullptr && level->initial > 0.0 &&
                   std::lround(type->initial * (R::kOscTypeCount - 1)) == static_cast<long>(Krate::DSP::OscType::Noise);
        };
        if (noiseOsc(R::kOscATypeId, R::kOscALevelId) || noiseOsc(R::kOscBTypeId, R::kOscBLevelId))
            s.isStochastic();  // stochastic: NoiseOscillator, dsp/include/krate/dsp/primitives/noise_oscillator.h
        return s;
    };
    // T9.33: every voice's Noise oscillator (OSC A and B) gets another seed; salt 0 keeps NoiseOscillator's default.
    hooks.reseedNoise = [](R::Processor& proc, std::uint32_t salt) {
        if (salt == 0) return;
        std::uint32_t seed = salt * 0x9E3779B9u;
        seed ^= seed >> 16;
        seed *= 0x85EBCA6Bu;
        seed ^= seed >> 13;
        proc.setNoiseSeedForTest(seed | 2u);
    };
    return hooks;
}

/// OSC A saw only, filter open-ish, Clean distortion, every effect off, 8 voices.
Patch basePatch() {
    return {
        {R::kMasterGainId, 0.5},
        {R::kVoiceModeId, 0.0},
        {R::kPolyphonyId, polyNorm(8)},
        {R::kSoftLimitId, 1.0},
        {R::kWidthId, 0.5},
        {R::kSpreadId, 0.0},
        {R::kOscATypeId, 0.0},
        {R::kOscAWaveformId, idx(1, R::kOscWaveformCount)},  // Saw
        {R::kOscALevelId, 1.0},
        {R::kOscATuneId, 0.5},
        {R::kOscAFineId, 0.5},
        {R::kOscBLevelId, 0.0},
        {R::kMixerModeId, 0.0},
        {R::kMixerPositionId, 0.0},
        {R::kFilterTypeId, 0.0},
        {R::kFilterCutoffId, 0.6},
        {R::kFilterResonanceId, 0.3},
        {R::kFilterEnvAmountId, 0.7},
        {R::kFilterEnvAttackId, envNorm(30)},
        {R::kFilterEnvDecayId, envNorm(300)},
        {R::kFilterEnvSustainId, 0.3},
        {R::kFilterKeyTrackId, 0.0},
        {R::kDistortionTypeId, 0.0},
        {R::kDistortionMixId, 1.0},
        {R::kTranceGateEnabledId, 0.0},
        {R::kAmpEnvAttackId, envNorm(5)},
        {R::kAmpEnvDecayId, envNorm(200)},
        {R::kAmpEnvSustainId, 1.0},
        {R::kAmpEnvReleaseId, envNorm(100)},
        {R::kDelayEnabledId, 0.0},
        {R::kReverbEnabledId, 0.0},
        {R::kModulationTypeId, 0.0},
        {R::kHarmonizerEnabledId, 0.0},
        {R::kGlobalFilterEnabledId, 0.0},
        {R::kSettingsTuningReferenceId, 0.5},
        {R::kSettingsPitchBendRangeId, 2.0 / 24.0},
        {R::kSettingsVelocityCurveId, 0.0},
        {R::kArpOperatingModeId, 0.0},
    };
}

Patch with(Patch p, const Patch& extra) {
    p.insert(p.end(), extra.begin(), extra.end());
    return p;
}

/// The processor state with `patch` applied: a donor processor takes the patch as parameter changes at offset 0 of one
/// 64-sample block (44.1 kHz) and saves its state. Later points of one ID win, so `with` overrides the base.
std::string stateFor(const Patch& patch) {
    const Hooks hooks = makeHooks();
    D::Instance<R::Controller, R::Processor> donor(hooks);
    REQUIRE(donor.configure(44100.0, 512));
    T::ProbeScenario s;
    s.lasting(64.0 / 44100.0);
    for (const auto& [id, v] : patch) s.param(0.0, id, v);
    const D::Timeline tl = D::buildTimeline(s, 44100.0, {}, {});
    (void)donor.play(tl, s, D::fixedPlan(64));
    std::string chunk = donor.saveState();
    REQUIRE_FALSE(chunk.empty());
    return chunk;
}

/// One per-voice mod route as the controller's voice tab sends it: `destination` is the tab's UI index
/// (0 cutoff, 1 resonance, 2 morph, 3 drive, 4 gate depth, 5 OSC A pitch, 6 OSC B pitch, 7 spectral tilt).
struct VoiceRouteSpec {
    Krate::DSP::VoiceModSource source;
    int destination;
    double amount;
};

/// stateFor with per-voice mod routes: each route reaches the donor through the controller's IMessage
/// ("VoiceModRouteUpdate", plugins/ruinae/src/processor/processor_messaging.cpp) before getState, so the
/// component state carries it, as the factory presets do.
std::string stateForWithVoiceRoutes(const Patch& patch, const std::vector<VoiceRouteSpec>& routes) {
    const Hooks hooks = makeHooks();
    D::Instance<R::Controller, R::Processor> donor(hooks);
    REQUIRE(donor.configure(44100.0, 512));
    for (std::size_t i = 0; i < routes.size(); ++i) {
        auto msg = Steinberg::owned(new Steinberg::Vst::HostMessage());
        msg->setMessageID("VoiceModRouteUpdate");
        auto* attrs = msg->getAttributes();
        attrs->setInt("slotIndex", static_cast<Steinberg::int64>(i));
        attrs->setInt("source", static_cast<Steinberg::int64>(routes[i].source));
        attrs->setInt("destination", routes[i].destination);
        attrs->setFloat("amount", routes[i].amount);
        attrs->setInt("curve", 0);
        attrs->setFloat("smoothMs", 0.0);
        attrs->setInt("scale", 2);  // x1
        attrs->setInt("bypass", 0);
        attrs->setInt("active", 1);
        REQUIRE(donor.processor().notify(msg) == Steinberg::kResultOk);
    }
    T::ProbeScenario s;
    s.lasting(64.0 / 44100.0);
    for (const auto& [id, v] : patch) s.param(0.0, id, v);
    const D::Timeline tl = D::buildTimeline(s, 44100.0, {}, {});
    (void)donor.play(tl, s, D::fixedPlan(64));
    std::string chunk = donor.saveState();
    REQUIRE_FALSE(chunk.empty());
    return chunk;
}

Patch alternatingGateSteps() {
    Patch p{{R::kTranceGateNumStepsId, 14.0 / 30.0}};  // 16 steps
    for (int i = 0; i < 16; ++i) p.emplace_back(static_cast<ParamID>(R::kTranceGateStepLevel0Id + i), i % 2 == 0 ? 1.0 : 0.0);
    return p;
}

Patch delayPatch(int type) {
    return {{R::kDelayEnabledId, 1.0},
            {R::kDelayTypeId, idx(type, R::kDelayTypeCount)},
            {R::kDelayMixId, 0.4},
            {R::kDelaySyncId, 0.0},
            {R::kDelayTimeId, delayTimeNorm(300.0)},
            {R::kDelayFeedbackId, feedbackNorm(0.45)}};
}

/// One sustained A3, or (staccato) short notes for the effects' tails and echoes.
void sustained(T::ProbeScenario& s, double len = 1.2) { s.note(0.1, kA3, 0.8f, len); }
void staccato(T::ProbeScenario& s) { s.note(0.1, kA3, 0.9f, 0.04).note(0.9, 64, 0.8f, 0.04); }

// ---- The eleven sections of the replaced block_size_invariance_test.cpp: its exact patches and note stream ----
/// The old test's delay patch: type / 4, 299 ms, mix 0.4, free-running, feedback at its default.
Patch invDelayPatch(int type) {
    return with(basePatch(), {{R::kDelayEnabledId, 1.0},
                              {R::kDelayTypeId, static_cast<double>(type) / 4.0},
                              {R::kDelayMixId, 0.4},
                              {R::kDelaySyncId, 0.0},
                              {R::kDelayTimeId, 299.0 / 4999.0}});
}
Patch invReverbPatch(int type) {
    return with(basePatch(), {{R::kReverbEnabledId, 1.0},
                              {R::kReverbTypeId, static_cast<double>(type)},
                              {R::kReverbMixId, 0.4}});
}
/// Notes on at 1000 / 7777 / 30001 and off at 20000 / 40000 / 60000 samples of 48 kHz (none on a 64-sample grid
/// line), 2 s long.
void invNotes(T::ProbeScenario& s) {
    constexpr double kOldRate = 48000.0;
    s.lasting(2.0)
        .note(1000.0 / kOldRate, 60, 0.8f, 19000.0 / kOldRate)
        .note(7777.0 / kOldRate, 64, 0.7f, 32223.0 / kOldRate)
        .note(30001.0 / kOldRate, 67, 0.9f, 29999.0 / kOldRate);
}

const char* const kOscNames[] = {"polyblep", "wavetable", "phasedist", "sync", "additive",
                                 "chaos", "particle", "formant", "spectralfreeze", "noise"};
const char* const kDistNames[] = {"clean", "chaos", "spectral", "granular", "wavefolder", "tape", "ringmod"};

T::ProbeScenario scenario(const std::string& key) {
    T::ProbeScenario s;
    s.named(key);
    const double blk = 512.0 / 44100.0;
    if (key == "default") {
        s.lasting(2.5).note(0.1, kA3, 0.8f, 1.2).pitchedAt(hz(kA3));
    } else if (key == "automation") {
        // Steps at odd offsets and ramps covering each way processParameterChanges takes a parameter: a smoothed
        // continuous one (filter cutoff ramp, master gain, tune), switches (delay on, LFO1 sync), type selectors (OSC A
        // type, filter type, modulation-effect type with its crossfade), a mixer ramp and a mod-matrix amount ramp.
        s.state(stateFor(with(basePatch(), {{R::kOscBLevelId, 0.8},
                                            {R::kOscBWaveformId, idx(2, R::kOscWaveformCount)},
                                            {R::kGlobalFilterEnabledId, 1.0},
                                            {R::kGlobalFilterCutoffId, cutoffNorm(2500.0)},
                                            {R::kLFO1RateId, lfoRateNorm(2.0)},
                                            {R::kLFO1DepthId, 1.0},
                                            {R::kLFO1SyncId, 0.0},
                                            {R::kLFO1NoteValueId, noteValueNorm(kNoteEighth)},
                                            {R::kModMatrixSlot0SourceId, srcNorm(ModSource::LFO1)},
                                            {R::kModMatrixSlot0DestId, destNorm(0)},
                                            {R::kModMatrixSlot0AmountId, amountNorm(0.8)},
                                            {R::kDelayMixId, 0.3},
                                            {R::kDelayTimeId, delayTimeNorm(250.0)},
                                            {R::kDelayFeedbackId, feedbackNorm(0.4)}})));
        s.lasting(3.2)
            .note(0.1, kA3, 0.8f, 2.6)
            .note(1.1, 64, 0.7f, 1.2)
            .ramp(0.3, 1.3, R::kFilterCutoffId, cutoffNorm(300.0), cutoffNorm(5000.0))
            .param(0.5003, R::kDelayEnabledId, 1.0)
            .param(0.7731, R::kMasterGainId, 0.35)
            .param(1.0123, R::kOscATypeId, idx(2, R::kOscTypeCount))
            .param(1.2345, R::kLFO1SyncId, 1.0)
            .ramp(1.4, 1.9, R::kMixerPositionId, 0.0, 0.8)
            .param(1.6017, R::kFilterTypeId, idx(4, R::kFilterTypeCount))
            .param(2.0011, R::kModulationTypeId, idx(3, 4))
            .param(2.2229, R::kOscATuneId, tuneNorm(7.0))
            .ramp(2.3, 2.7, R::kModMatrixSlot0AmountId, amountNorm(0.8), amountNorm(0.0));
    } else if (key == "dense-events") {
        // 8 voices. Odd offsets; on 44.1 kHz / 512 block boundaries; note-on and note-off inside one block; a burst of
        // ten overlapping notes (more than the voices); a retriggered pitch; pitch bend, mod wheel (Macro 1, routed to
        // the all-voice cutoff) and channel pressure through the controller's IMidiMapping.
        s.state(stateFor(with(basePatch(), {{R::kModMatrixSlot0SourceId, srcNorm(ModSource::Macro1)},
                                            {R::kModMatrixSlot0DestId, destNorm(4)},
                                            {R::kModMatrixSlot0AmountId, amountNorm(0.8)}})));
        s.lasting(1.6)
            .note(0.0123457, 60, 0.9f, 0.4)
            .note(20 * blk, 64, 0.7f, 0.3)
            .note(0.1013, 67, 0.6f, 0.002)
            .note(0.2229, 72, 0.5f, 0.25)
            .note(40 * blk, 55, 1.0f, 0.2)
            .note(40 * blk + 7.0 / 44100.0, 48, 0.4f, 0.0015);
        for (int k = 0; k < 10; ++k) s.note(0.5 + 0.0097 * k, 50 + 2 * k, 0.5f + 0.04f * static_cast<float>(k), 0.5);
        s.note(60 * blk, 62, 0.3f, 60 * blk)
            .note(0.95, 60, 0.7f, 0.1)
            .note(0.9711, 60, 0.6f, 0.1)
            .note(1.2345, 59, 0.85f, 0.15)
            .midiController(0.3011, kBend, 0.8)
            .midiController(0.4507, kBend, 0.5)
            .midiController(0.6111, kModWheel, 1.0)
            .midiController(0.7003, kPressure, 0.7)
            .midiController(0.9001, kBend, 0.2)
            .midiController(1.0507, kModWheel, 0.0)
            .midiController(1.1003, kBend, 0.5);
    } else if (key == "transport") {
        // LFO1 synced 1/4 -> global filter cutoff; trance gate synced 1/16 with alternating step levels (4 Hz level
        // modulation at 120 BPM); delay synced 1/8. Tempo 120 -> 90 at 1.5 s, stop at 2.5 s, play at 2.75 s.
        Patch p = with(basePatch(), {{R::kGlobalFilterEnabledId, 1.0},
                                     {R::kGlobalFilterCutoffId, cutoffNorm(1500.0)},
                                     {R::kLFO1SyncId, 1.0},
                                     {R::kLFO1NoteValueId, noteValueNorm(kNoteQuarter)},
                                     {R::kLFO1DepthId, 1.0},
                                     {R::kModMatrixSlot0SourceId, srcNorm(ModSource::LFO1)},
                                     {R::kModMatrixSlot0DestId, destNorm(0)},
                                     {R::kModMatrixSlot0AmountId, amountNorm(0.8)},
                                     {R::kTranceGateEnabledId, 1.0},
                                     {R::kTranceGateTempoSyncId, 1.0},
                                     {R::kTranceGateNoteValueId, noteValueNorm(kNoteSixteenth)},
                                     {R::kTranceGateDepthId, 1.0},
                                     {R::kDelayEnabledId, 1.0},
                                     {R::kDelayTypeId, idx(0, R::kDelayTypeCount)},
                                     {R::kDelaySyncId, 1.0},
                                     {R::kDelayNoteValueId, noteValueNorm(kNoteEighth)},
                                     {R::kDelayMixId, 0.25},
                                     {R::kDelayFeedbackId, feedbackNorm(0.4)}});
        p = with(p, alternatingGateSteps());
        s.state(stateFor(p));
        s.lasting(3.8)
            .note(0.05, kA3, 0.8f, 3.3)
            .startTempo(120.0)
            .tempo(1.5003, 90.0)
            .stop(2.5001)
            .play(2.7507)
            .isModulated(4.0, 0.3, 1.45);
    } else if (key == "arp-sync") {
        // Arp MIDI mode, Up, 2 octaves, synced 1/16, MIDI out on (event output), a held C major chord; tempo 120 -> 100
        // at 1.2 s, stop at 2.2 s, play at 2.4 s.
        s.state(stateFor(with(basePatch(), {{R::kArpOperatingModeId, idx(R::kArpMIDI, 4)},
                                            {R::kArpModeId, idx(0, 10)},
                                            {R::kArpOctaveRangeId, idx(1, 4)},
                                            {R::kArpTempoSyncId, 1.0},
                                            {R::kArpNoteValueId, noteValueNorm(kNoteSixteenth)},
                                            {R::kArpMidiOutId, 1.0}})));
        s.lasting(3.0)
            .note(0.05, 60, 0.8f, 2.6)
            .note(0.05, 64, 0.8f, 2.6)
            .note(0.05, 67, 0.8f, 2.6)
            .startTempo(120.0)
            .tempo(1.2003, 100.0)
            .stop(2.2001)
            .play(2.4003);
    } else if (key == "arp-dense") {
        // Arp MIDI mode, Chord mode, synced 1/64, gate 150 %, ratchet lane of length 4 with step 0 at 4 ratchets, MIDI
        // out on, a 12-note chord held 1.2 s from 0.0113 s at odd offsets: more arp events are due in one 8192-sample
        // block than the arp's event list holds (the arp event-cap evidence, BR-030 / BR-072).
        s.state(stateFor(with(basePatch(), {{R::kArpOperatingModeId, idx(R::kArpMIDI, 4)},
                                            {R::kArpModeId, idx(9, 10)},  // Chord
                                            {R::kArpTempoSyncId, 1.0},
                                            {R::kArpNoteValueId, noteValueNorm(1)},
                                            {R::kArpGateLengthId,
                                             Krate::Shared::arpContinuousToNormalized(Krate::Shared::kArpGateLengthRange, 150.0)},
                                            {R::kArpRatchetLaneLengthId, 3.0 / 31.0},  // length 4
                                            {R::kArpRatchetLaneStep0Id, 1.0},          // 4 ratchets
                                            {R::kArpMidiOutId, 1.0}})));
        s.lasting(1.5);
        for (int k = 0; k < 12; ++k) s.note(0.0113 + 0.000731 * k, 48 + 3 * k, 0.8f, 1.2);
    } else if (key == "arp-free") {
        // Free-running arp at 7.3 Hz, UpDown, swing 25 %, notes arriving at odd offsets.
        s.broad();
        s.state(stateFor(with(basePatch(), {{R::kArpOperatingModeId, idx(R::kArpMIDI, 4)},
                                            {R::kArpModeId, idx(2, 10)},
                                            {R::kArpTempoSyncId, 0.0},
                                            {R::kArpFreeRateId, arpRateNorm(7.3)},
                                            {R::kArpSwingId, 25.0 / 75.0},
                                            {R::kArpMidiOutId, 1.0}})));
        s.lasting(2.2).note(0.05, kA3, 0.8f, 1.6).note(0.0731, 60, 0.8f, 1.6).note(0.1013, 64, 0.8f, 1.6);
    } else if (key == "arp-mod") {
        // Arp as a modulation source only (Arp Pitch -> global filter cutoff), synced 1/8; MIDI goes to the engine.
        s.broad();
        s.state(stateFor(with(basePatch(), {{R::kArpOperatingModeId, idx(R::kArpMod, 4)},
                                            {R::kArpTempoSyncId, 1.0},
                                            {R::kArpNoteValueId, noteValueNorm(kNoteEighth)},
                                            {R::kGlobalFilterEnabledId, 1.0},
                                            {R::kGlobalFilterCutoffId, cutoffNorm(600.0)},
                                            {R::kModMatrixSlot0SourceId, srcNorm(ModSource::External0)},
                                            {R::kModMatrixSlot0DestId, destNorm(0)},
                                            {R::kModMatrixSlot0AmountId, amountNorm(1.0)}})));
        s.lasting(2.2).note(0.05, 60, 0.8f, 1.6).note(0.05, 67, 0.8f, 1.6);
    } else if (key == "mixer-spectral") {
        // Spectral Morph mixer (FFT) between a saw and a square, position ramp.
        s.state(stateFor(with(basePatch(), {{R::kOscBLevelId, 1.0},
                                            {R::kOscBTypeId, 0.0},
                                            {R::kOscBWaveformId, idx(2, R::kOscWaveformCount)},
                                            {R::kOscBTuneId, 0.5},
                                            {R::kOscBFineId, 0.5},
                                            {R::kMixerModeId, 1.0}})));
        s.lasting(2.4).note(0.1, kA3, 0.8f, 1.8).ramp(0.4, 1.6, R::kMixerPositionId, 0.1, 0.9).pitchedAt(hz(kA3));
    } else if (key == "modmatrix-lfo") {
        // LFO1 3.3 Hz sine -> all-voice cutoff and master volume; LFO2 0.45 Hz triangle -> all-voice spectral tilt.
        s.state(stateFor(with(basePatch(), {{R::kLFO1RateId, lfoRateNorm(3.3)},
                                            {R::kLFO1ShapeId, idx(0, R::kWaveformCount)},
                                            {R::kLFO1DepthId, 1.0},
                                            {R::kLFO1SyncId, 0.0},
                                            {R::kLFO2RateId, lfoRateNorm(0.45)},
                                            {R::kLFO2ShapeId, idx(1, R::kWaveformCount)},
                                            {R::kLFO2DepthId, 1.0},
                                            {R::kLFO2SyncId, 0.0},
                                            {R::kModMatrixSlot0SourceId, srcNorm(ModSource::LFO1)},
                                            {R::kModMatrixSlot0DestId, destNorm(4)},
                                            {R::kModMatrixSlot0AmountId, amountNorm(0.8)},
                                            {R::kModMatrixSlot1SourceId, srcNorm(ModSource::LFO1)},
                                            {R::kModMatrixSlot1DestId, destNorm(2)},
                                            {R::kModMatrixSlot1AmountId, amountNorm(0.5)},
                                            {R::kModMatrixSlot2SourceId, srcNorm(ModSource::LFO2)},
                                            {R::kModMatrixSlot2DestId, destNorm(7)},
                                            {R::kModMatrixSlot2AmountId, amountNorm(0.6)}})));
        s.lasting(3.0).note(0.05, kA3, 0.8f, 2.7).isModulated(3.3, 0.3, 2.6);
    } else if (key == "modmatrix-chaos") {
        // Chaos (Lorenz) -> global cutoff, Rungler -> all-voice cutoff, Sample & Hold -> all-voice morph (OSC B on),
        // Random -> master volume. Stochastic: compared across rates on statistics only.
        s.state(stateFor(with(basePatch(), {{R::kOscBLevelId, 1.0},
                                            {R::kOscBWaveformId, idx(2, R::kOscWaveformCount)},
                                            {R::kGlobalFilterEnabledId, 1.0},
                                            {R::kGlobalFilterCutoffId, cutoffNorm(1500.0)},
                                            {R::kRunglerDepthId, 0.5},
                                            {R::kRandomSmoothnessId, 0.5},
                                            {R::kModMatrixSlot0SourceId, srcNorm(ModSource::Chaos)},
                                            {R::kModMatrixSlot0DestId, destNorm(0)},
                                            {R::kModMatrixSlot0AmountId, amountNorm(0.8)},
                                            {R::kModMatrixSlot1SourceId, srcNorm(ModSource::Rungler)},
                                            {R::kModMatrixSlot1DestId, destNorm(4)},
                                            {R::kModMatrixSlot1AmountId, amountNorm(0.6)},
                                            {R::kModMatrixSlot2SourceId, srcNorm(ModSource::SampleHold)},
                                            {R::kModMatrixSlot2DestId, destNorm(5)},
                                            {R::kModMatrixSlot2AmountId, amountNorm(0.7)},
                                            {R::kModMatrixSlot3SourceId, srcNorm(ModSource::Random)},
                                            {R::kModMatrixSlot3DestId, destNorm(2)},
                                            {R::kModMatrixSlot3AmountId, amountNorm(0.3)}})));
        // stochastic: ChaosModSource, dsp/include/krate/dsp/processors/chaos_mod_source.h (control-rate: T9.34 / T9.35)
        s.lasting(3.0).note(0.05, kA3, 0.8f, 2.6).isStochastic();
    } else if (key == "pitch-bend") {
        // Bend range 2 st: full bend up at 0.8 s, back to centre at 1.6 s (through the IMidiMapping).
        s.state(stateFor(basePatch()));
        s.lasting(2.4)
            .note(0.1, kA3, 0.8f, 2.0)
            .midiController(0.8013, kBend, 1.0)
            .midiController(1.6007, kBend, 0.5)
            .pitchWindow(0.3, 0.78, hz(kA3))
            .pitchWindow(1.05, 1.58, hz(kA3 + 2))
            .pitchWindow(1.85, 2.05, hz(kA3));
    } else if (key == "mono-legato") {
        // Mono, legato, portamento 150 ms (Always): A2 -> E3 overlapping at 0.7 s.
        s.state(stateFor(with(basePatch(), {{R::kVoiceModeId, 1.0},
                                            {R::kMonoLegatoId, 1.0},
                                            {R::kMonoPortamentoTimeId, portaNorm(150.0)},
                                            {R::kMonoPortaModeId, 0.0}})));
        s.lasting(2.3)
            .note(0.1, 45, 0.8f, 1.0)
            .note(0.7, 52, 0.8f, 1.0)
            .pitchWindow(0.35, 0.68, hz(45))
            .pitchWindow(1.0, 1.65, hz(52));
    } else if (key == "fx-delay-digital") {
        // Digital delay 300 ms, feedback 0.45, staccato notes: the echo times.
        s.state(stateFor(with(basePatch(), delayPatch(0))));
        s.lasting(2.5);
        staccato(s);
        s.withEchoes();
    } else if (key == "sidechain") {
        // Sidechain bus fed with tone bursts: EnvFollower -> global cutoff, Transient -> all-voice cutoff,
        // PitchFollower -> all-voice spectral tilt, under a held note.
        s.state(stateFor(with(basePatch(), {{R::kGlobalFilterEnabledId, 1.0},
                                            {R::kGlobalFilterCutoffId, cutoffNorm(400.0)},
                                            {R::kModMatrixSlot0SourceId, srcNorm(ModSource::EnvFollower)},
                                            {R::kModMatrixSlot0DestId, destNorm(0)},
                                            {R::kModMatrixSlot0AmountId, amountNorm(1.0)},
                                            {R::kModMatrixSlot1SourceId, srcNorm(ModSource::Transient)},
                                            {R::kModMatrixSlot1DestId, destNorm(4)},
                                            {R::kModMatrixSlot1AmountId, amountNorm(0.6)},
                                            {R::kModMatrixSlot2SourceId, srcNorm(ModSource::PitchFollower)},
                                            {R::kModMatrixSlot2DestId, destNorm(7)},
                                            {R::kModMatrixSlot2AmountId, amountNorm(0.5)}})));
        const auto b1 = T::ProbeSignals::toneBurst(440.0, 0.2, 0.3, 0.5);
        const auto b2 = T::ProbeSignals::toneBurst(1000.0, 0.9, 0.25, 0.5);
        const auto b3 = T::ProbeSignals::toneBurst(220.0, 1.5, 0.4, 0.5);
        s.lasting(2.6)
            .note(0.05, kA3, 0.8f, 2.2)
            .input([b1, b2, b3](int bus, int ch, double t) { return b1(bus, ch, t) + b2(bus, ch, t) + b3(bus, ch, t); },
                   1.9);
    } else if (key.rfind("inv-", 0) == 0) {
        // The sections of the replaced block_size_invariance_test.cpp (see the header comment).
        const auto make = [&s](const Patch& patch) {
            s.state(stateFor(patch));
            invNotes(s);
        };
        if (key == "inv-dry-bends") {
            make(basePatch());
            s.midiController(10000.0 / 48000.0, kBend, 1.0)
                .midiController(25000.0 / 48000.0, kBend, 0.5)
                .midiController(45001.0 / 48000.0, kBend, 0.0);
        } else if (key == "inv-lfo-cutoff") {
            make(with(basePatch(), {{R::kGlobalFilterEnabledId, 1.0},
                                    {R::kGlobalFilterCutoffId, 0.6},
                                    {R::kLFO1RateId, 0.622},
                                    {R::kLFO1DepthId, 1.0},
                                    {R::kLFO1SyncId, 0.0},
                                    {R::kModMatrixSlot0SourceId, srcNorm(ModSource::LFO1)},
                                    {R::kModMatrixSlot0DestId, destNorm(0)},
                                    {R::kModMatrixSlot0AmountId, 0.9},
                                    {R::kModMatrixSlot1SourceId, srcNorm(ModSource::LFO1)},
                                    {R::kModMatrixSlot1DestId, destNorm(4)},
                                    {R::kModMatrixSlot1AmountId, 0.8}}));
        } else if (key == "inv-mono-porta") {
            make(with(basePatch(), {{R::kVoiceModeId, 1.0},
                                    {R::kMonoLegatoId, 1.0},
                                    {R::kMonoPortamentoTimeId, std::cbrt(150.0 / 5000.0)}}));
        } else if (key == "inv-delay-digital") {
            make(invDelayPatch(0));
        } else if (key == "inv-delay-tape") {
            make(invDelayPatch(1));
        } else if (key == "inv-delay-pingpong") {
            make(invDelayPatch(2));
        } else if (key == "inv-delay-granular") {
            make(invDelayPatch(3));
        } else if (key == "inv-delay-spectral") {
            make(invDelayPatch(4));
        } else if (key == "inv-reverb-plate") {
            make(invReverbPatch(0));
        } else if (key == "inv-reverb-hall") {
            make(invReverbPatch(1));
        } else if (key == "inv-envfollower") {
            make(with(basePatch(), {{R::kGlobalFilterEnabledId, 1.0},
                                    {R::kGlobalFilterCutoffId, 0.4},
                                    {R::kModMatrixSlot0SourceId, srcNorm(ModSource::EnvFollower)},
                                    {R::kModMatrixSlot0DestId, destNorm(0)},
                                    {R::kModMatrixSlot0AmountId, 1.0}}));
        } else {
            FAIL("unknown scenario " << key);
        }
    } else if (key.rfind("vmod-", 0) == 0) {
        // Per-voice mod routes (BR-033): the voice's block-rate values (OSC pitch, distortion drive, trance-gate
        // depth, the Spectral Morph inputs) update on the engine's 64-sample cell, never at a host-block cut. The
        // note stream of the inv-* scenarios (none on a 64-sample grid line).
        using VS = Krate::DSP::VoiceModSource;
        const double lfo5Hz = lfoRateNorm(5.0);
        if (key == "vmod-lfo-pitch") {
            // Voice LFO 5 Hz sine -> OSC A pitch, +-1 semitone (24 st full scale).
            s.state(stateForWithVoiceRoutes(with(basePatch(), {{R::kVoiceLfoRateId, lfo5Hz}}),
                                            {{VS::VoiceLFO, 5, 1.0 / 24.0}}));
        } else if (key == "vmod-env-drive") {
            // Tape distortion at drive 0.3; ENV 3 (300 ms attack, 500 ms decay to 0.2) -> drive, +0.6.
            s.state(stateForWithVoiceRoutes(with(basePatch(), {{R::kDistortionTypeId, idx(5, R::kDistortionTypeCount)},
                                                               {R::kDistortionDriveId, 0.3},
                                                               {R::kDistortionMixId, 1.0},
                                                               {R::kModEnvAttackId, envNorm(300)},
                                                               {R::kModEnvDecayId, envNorm(500)},
                                                               {R::kModEnvSustainId, 0.2}}),
                                            {{VS::Env3, 3, 0.6}}));
        } else if (key == "vmod-lfo-gate") {
            // Free trance gate at 6 Hz, alternating steps, depth 0.5; Voice LFO 5 Hz -> gate depth, +-0.5.
            s.state(stateForWithVoiceRoutes(with(with(basePatch(), {{R::kTranceGateEnabledId, 1.0},
                                                                    {R::kTranceGateTempoSyncId, 0.0},
                                                                    {R::kTranceGateRateId, gateRateNorm(6.0)},
                                                                    {R::kTranceGateDepthId, 0.5},
                                                                    {R::kVoiceLfoRateId, lfo5Hz}}),
                                                 alternatingGateSteps()),
                                            {{VS::VoiceLFO, 4, 0.5}}));
        } else if (key == "vmod-spectral-routes") {
            // Spectral Morph mixer (saw / square) at position 0.5; Voice LFO 5 Hz -> morph position (+-0.4) and
            // Velocity -> spectral tilt (UI 7; OSC A level is not a voice-tab destination).
            s.state(stateForWithVoiceRoutes(with(basePatch(), {{R::kOscBLevelId, 1.0},
                                                               {R::kOscBTypeId, 0.0},
                                                               {R::kOscBWaveformId, idx(2, R::kOscWaveformCount)},
                                                               {R::kOscBTuneId, 0.5},
                                                               {R::kOscBFineId, 0.5},
                                                               {R::kMixerModeId, 1.0},
                                                               {R::kMixerPositionId, 0.5},
                                                               {R::kVoiceLfoRateId, lfo5Hz}}),
                                            {{VS::VoiceLFO, 2, 0.4}, {VS::Velocity, 7, 0.5}}));
        } else if (key == "vmod-gate-morph") {
            // Crossfade mixer (saw / square) at 0.3; free trance gate at 6 Hz, alternating steps, full depth; the
            // gate's output -> morph position, +0.5 (Rhythmic/Trance_Gate_Pad's route).
            s.state(stateForWithVoiceRoutes(with(with(basePatch(), {{R::kOscBLevelId, 1.0},
                                                                    {R::kOscBWaveformId, idx(2, R::kOscWaveformCount)},
                                                                    {R::kMixerPositionId, 0.3},
                                                                    {R::kTranceGateEnabledId, 1.0},
                                                                    {R::kTranceGateTempoSyncId, 0.0},
                                                                    {R::kTranceGateRateId, gateRateNorm(6.0)},
                                                                    {R::kTranceGateDepthId, 1.0}}),
                                                 alternatingGateSteps()),
                                            {{VS::GateOutput, 2, 0.5}}));
        } else {
            FAIL("unknown scenario " << key);
        }
        invNotes(s);
    } else if (key.rfind("osc-", 0) == 0) {
        // OSC A type families (PolyBLEP is the base patch).
        s.broad();
        int type = -1;
        for (int i = 0; i < R::kOscTypeCount && i < 10; ++i)
            if (key == std::string("osc-") + kOscNames[i]) type = i;
        INFO("oscillator scenario " << key);
        REQUIRE(type >= 0);
        Patch p = with(basePatch(), {{R::kOscATypeId, idx(type, R::kOscTypeCount)}});
        // Sync: the slave runs at the master x ratio, so an integer ratio of 2 (the default) is a 440 Hz saw with no
        // 220 Hz fundamental (BR-184). A ratio of 1.5 leaves the master's fundamental.
        if (type == 3) p = with(std::move(p), {{R::kOscASyncRatioId, (1.5 - 1.0) / 7.0}});
        s.state(stateFor(p));
        s.lasting(2.0);
        sustained(s);
        if (type == 9) s.isStochastic();  // stochastic: NoiseOscillator, dsp/include/krate/dsp/primitives/noise_oscillator.h
        // stochastic: ChaosOscillator, dsp/include/krate/dsp/processors/chaos_oscillator.h (control-rate: T9.34 / T9.35)
        else if (type == 5) s.isStochastic();
        // stochastic: ParticleOscillator, dsp/include/krate/dsp/processors/particle_oscillator.h (control-rate: T9.34 / T9.35)
        else if (type == 6) s.isStochastic();
        else if (type != 8) s.pitchedAt(hz(kA3));                           // spectral freeze: no defined pitch
    } else if (key.rfind("filter-", 0) == 0) {
        s.broad();
        int type = -1;
        if (key == "filter-ladder") type = 4;
        if (key == "filter-formant") type = 5;
        if (key == "filter-comb") type = 6;
        if (key == "filter-envfilter") type = 11;
        if (key == "filter-selfosc") type = 12;
        INFO("filter scenario " << key);
        REQUIRE(type >= 0);
        s.state(stateFor(with(basePatch(), {{R::kFilterTypeId, idx(type, R::kFilterTypeCount)},
                                            {R::kFilterResonanceId, 0.4}})));
        s.lasting(2.0);
        sustained(s);
    } else if (key.rfind("dist-", 0) == 0) {
        s.broad();
        int type = -1;
        for (int i = 1; i < 7; ++i)
            if (key == std::string("dist-") + kDistNames[i]) type = i;
        INFO("distortion scenario " << key);
        REQUIRE(type >= 0);
        s.state(stateFor(with(basePatch(), {{R::kDistortionTypeId, idx(type, R::kDistortionTypeCount)},
                                            {R::kDistortionDriveId, 0.7},
                                            {R::kDistortionMixId, 1.0}})));
        s.lasting(2.0);
        sustained(s);
        // stochastic: GranularDistortion, dsp/include/krate/dsp/processors/granular_distortion.h (control-rate: T9.34 / T9.35)
        if (type == 3) s.isStochastic();
    } else if (key.rfind("fx-delay-", 0) == 0) {
        s.broad();
        int type = -1;
        if (key == "fx-delay-tape") type = 1;
        if (key == "fx-delay-pingpong") type = 2;
        if (key == "fx-delay-granular") type = 3;
        if (key == "fx-delay-spectral") type = 4;
        INFO("delay scenario " << key);
        REQUIRE(type >= 0);
        s.state(stateFor(with(basePatch(), delayPatch(type))));
        s.lasting(2.5);
        staccato(s);
        // stochastic: GranularDelay, dsp/include/krate/dsp/effects/granular_delay.h (control-rate: T9.34 / T9.35)
        if (type == 3) s.isStochastic();
        else s.withEchoes();
    } else if (key == "fx-reverb-plate" || key == "fx-reverb-hall") {
        s.broad();
        s.state(stateFor(with(basePatch(), {{R::kReverbEnabledId, 1.0},
                                            {R::kReverbTypeId, key == "fx-reverb-hall" ? 1.0 : 0.0},
                                            {R::kReverbMixId, 0.4}})));
        s.lasting(3.0);
        staccato(s);
    } else if (key == "fx-phaser" || key == "fx-flanger" || key == "fx-chorus") {
        s.broad();
        const int type = key == "fx-phaser" ? 1 : key == "fx-flanger" ? 2 : 3;
        s.state(stateFor(with(basePatch(), {{R::kModulationTypeId, idx(type, 4)}})));
        s.lasting(2.0);
        sustained(s, 1.5);
    } else if (key.rfind("fx-harmonizer-", 0) == 0) {
        // Harmonizer, one voice a fifth up (chromatic), each pitch-shift mode.
        s.broad();
        int mode = -1;
        if (key == "fx-harmonizer-simple") mode = 0;
        if (key == "fx-harmonizer-granular") mode = 1;
        if (key == "fx-harmonizer-phasevocoder") mode = 2;
        if (key == "fx-harmonizer-pitchsync") mode = 3;
        INFO("harmonizer scenario " << key);
        REQUIRE(mode >= 0);
        s.state(stateFor(with(basePatch(), {{R::kHarmonizerEnabledId, 1.0},
                                            {R::kHarmonizerHarmonyModeId, 0.0},
                                            {R::kHarmonizerPitchShiftModeId, idx(mode, R::kHarmonizerPitchModeCount)},
                                            {R::kHarmonizerNumVoicesId, 0.0},
                                            {R::kHarmonizerVoice1IntervalId, idx(24 + 7, R::kHarmonizerIntervalCount)},
                                            {R::kHarmonizerVoice1LevelId, 60.0 / 66.0}})));
        s.lasting(2.0);
        sustained(s);
    } else if (key == "voice-steal-soft") {
        // 4 voices, Soft steal, eight overlapping notes.
        s.broad();
        s.state(stateFor(with(basePatch(), {{R::kPolyphonyId, polyNorm(4)}, {R::kSettingsVoiceStealModeId, 1.0}})));
        s.lasting(2.0);
        for (int k = 0; k < 8; ++k) s.note(0.1 + 0.0731 * k, 48 + 3 * k, 0.7f, 0.9);
    } else if (key == "trance-gate-free") {
        // Free-running trance gate at 6 Hz, alternating step levels.
        s.broad();
        s.state(stateFor(with(with(basePatch(), {{R::kTranceGateEnabledId, 1.0},
                                                 {R::kTranceGateTempoSyncId, 0.0},
                                                 {R::kTranceGateRateId, gateRateNorm(6.0)},
                                                 {R::kTranceGateDepthId, 1.0}}),
                              alternatingGateSteps())));
        s.lasting(2.0);
        sustained(s, 1.6);
        s.isModulated(0.0, 0.3, 1.6);
    } else {
        FAIL("unknown scenario " << key);
    }
    return s;
}

std::vector<T::ProbeScenario> scenarios(const std::vector<std::string>& keys) {
    std::vector<T::ProbeScenario> out;
    for (const auto& k : keys) out.push_back(scenario(k));
    return out;
}

bool usesSidechain(const std::string& key) { return key == "sidechain"; }

// ---- Scenario groups ----
const std::vector<std::string> kInvKeys = {"inv-dry-bends", "inv-lfo-cutoff", "inv-mono-porta", "inv-delay-digital",
                                           "inv-delay-tape", "inv-delay-pingpong", "inv-delay-granular",
                                           "inv-delay-spectral", "inv-reverb-plate", "inv-reverb-hall",
                                           "inv-envfollower"};
const std::vector<std::string> kVoiceRouteKeys = {"vmod-lfo-pitch", "vmod-env-drive", "vmod-lfo-gate",
                                                  "vmod-spectral-routes", "vmod-gate-morph"};
const std::vector<std::string> kFullKeys = {"default", "automation", "dense-events", "transport", "arp-sync",
                                            "mixer-spectral", "modmatrix-lfo", "modmatrix-chaos", "pitch-bend",
                                            "mono-legato", "fx-delay-digital", "sidechain"};
const std::vector<std::string> kOscGroup0 = {"osc-wavetable", "osc-phasedist", "osc-sync"};
const std::vector<std::string> kOscGroup1 = {"osc-additive", "osc-chaos", "osc-particle"};
const std::vector<std::string> kOscGroup2 = {"osc-formant", "osc-spectralfreeze", "osc-noise"};
const std::vector<std::string> kFilterGroup = {"filter-ladder", "filter-formant", "filter-comb", "filter-envfilter",
                                               "filter-selfosc"};
const std::vector<std::string> kDistGroup0 = {"dist-chaos", "dist-spectral", "dist-granular"};
const std::vector<std::string> kDistGroup1 = {"dist-wavefolder", "dist-tape", "dist-ringmod"};
const std::vector<std::string> kDelayGroup = {"fx-delay-tape", "fx-delay-pingpong", "fx-delay-granular",
                                              "fx-delay-spectral"};
const std::vector<std::string> kReverbModGroup = {"fx-reverb-plate", "fx-reverb-hall", "fx-phaser", "fx-flanger",
                                                  "fx-chorus"};
const std::vector<std::string> kHarmonizerGroup = {"fx-harmonizer-simple", "fx-harmonizer-granular",
                                                   "fx-harmonizer-phasevocoder", "fx-harmonizer-pitchsync"};
const std::vector<std::string> kMiscGroup = {"arp-free", "arp-mod", "voice-steal-soft", "trance-gate-free"};

std::vector<std::string> broadKeys() {
    std::vector<std::string> keys;
    for (const auto* g : {&kOscGroup0, &kOscGroup1, &kOscGroup2, &kFilterGroup, &kDistGroup0, &kDistGroup1, &kDelayGroup,
                          &kReverbModGroup, &kHarmonizerGroup, &kMiscGroup})
        keys.insert(keys.end(), g->begin(), g->end());
    return keys;
}

// ---- One group of checks through the shared entry point ----
void run(const std::string& caseName, T::BlockRateCheck check, const std::vector<std::string>& keys,
         T::ProbeSlice slice = {}) {
    const Hooks hooks = makeHooks(keys.size() == 1 && usesSidechain(keys.front()));
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check, .scenarios = scenarios(keys), .name = caseName,
                                                        .slice = slice});
}

constexpr std::size_t kPresetBatches = 16;
void runPresets(const std::string& caseName, T::BlockRateCheck check, std::size_t batch, std::size_t batches) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check,
                                                        .scenarios = T::factoryPresetScenarios(hooks, batch, batches),
                                                        .name = caseName});
}

}  // namespace

// One TEST_CASE per line (Catch2 names its functions by line). `name` is the case name of every baseline key.
#define BR_CASE(name, tags, ...)                                       \
    TEST_CASE("Ruinae_BlockRate_" name, "[block-rate][ruinae]" tags) { \
        const std::string caseName = "Ruinae_BlockRate_" name;        \
        __VA_ARGS__;                                                   \
    }

// The hidden reference fingerprint: every scenario and every factory preset at 44.1 kHz / 512.
TEST_CASE("Ruinae_BlockRate_ReferenceFingerprint", "[.][block-rate][fingerprint]") {
    const Hooks hooks = makeHooks(true);  // the sidechain bus active for the sidechain scenario
    std::vector<std::string> keys = kFullKeys;
    keys.push_back("arp-dense");
    keys.insert(keys.end(), kInvKeys.begin(), kInvKeys.end());
    keys.insert(keys.end(), kVoiceRouteKeys.begin(), kVoiceRouteKeys.end());
    for (const auto& k : broadKeys()) keys.push_back(k);
    std::vector<T::ProbeScenario> all = scenarios(keys);
    for (auto& p : T::factoryPresetScenarios(hooks, 0, 1)) all.push_back(std::move(p));
    T::writeReferenceFingerprint(hooks, all);
}

// ---- block-null (B1): every block plan against 512; events at their sample offsets ----
BR_CASE("Null_default_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"default"}, {0, 3}))
BR_CASE("Null_default_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"default"}, {1, 3}))
BR_CASE("Null_default_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"default"}, {2, 3}))
BR_CASE("Null_automation_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {0, 3}))
BR_CASE("Null_automation_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {1, 3}))
BR_CASE("Null_automation_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {2, 3}))
BR_CASE("Null_dense-events_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {0, 3}))
BR_CASE("Null_dense-events_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {1, 3}))
BR_CASE("Null_dense-events_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {2, 3}))
BR_CASE("Null_transport_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"transport"}, {0, 3}))
BR_CASE("Null_transport_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"transport"}, {1, 3}))
BR_CASE("Null_transport_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"transport"}, {2, 3}))
BR_CASE("Null_arp-sync_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"arp-sync"}, {0, 3}))
BR_CASE("Null_arp-sync_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"arp-sync"}, {1, 3}))
BR_CASE("Null_arp-sync_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"arp-sync"}, {2, 3}))
BR_CASE("Null_mixer-spectral_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"mixer-spectral"}, {0, 3}))
BR_CASE("Null_mixer-spectral_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"mixer-spectral"}, {1, 3}))
BR_CASE("Null_mixer-spectral_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"mixer-spectral"}, {2, 3}))
BR_CASE("Null_modmatrix-lfo_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"modmatrix-lfo"}, {0, 3}))
BR_CASE("Null_modmatrix-lfo_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"modmatrix-lfo"}, {1, 3}))
BR_CASE("Null_modmatrix-lfo_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"modmatrix-lfo"}, {2, 3}))
BR_CASE("Null_modmatrix-chaos_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"modmatrix-chaos"}, {0, 3}))
BR_CASE("Null_modmatrix-chaos_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"modmatrix-chaos"}, {1, 3}))
BR_CASE("Null_modmatrix-chaos_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"modmatrix-chaos"}, {2, 3}))
BR_CASE("Null_pitch-bend_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"pitch-bend"}, {0, 3}))
BR_CASE("Null_pitch-bend_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"pitch-bend"}, {1, 3}))
BR_CASE("Null_pitch-bend_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"pitch-bend"}, {2, 3}))
BR_CASE("Null_mono-legato_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"mono-legato"}, {0, 3}))
BR_CASE("Null_mono-legato_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"mono-legato"}, {1, 3}))
BR_CASE("Null_mono-legato_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"mono-legato"}, {2, 3}))
BR_CASE("Null_fx-delay-digital_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"fx-delay-digital"}, {0, 3}))
BR_CASE("Null_fx-delay-digital_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"fx-delay-digital"}, {1, 3}))
BR_CASE("Null_fx-delay-digital_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"fx-delay-digital"}, {2, 3}))
BR_CASE("Null_sidechain_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"sidechain"}, {0, 3}))
BR_CASE("Null_sidechain_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"sidechain"}, {1, 3}))
BR_CASE("Null_sidechain_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"sidechain"}, {2, 3}))
BR_CASE("Null_arp-dense_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"arp-dense"}, {0, 3}))
BR_CASE("Null_arp-dense_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"arp-dense"}, {1, 3}))
BR_CASE("Null_arp-dense_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"arp-dense"}, {2, 3}))
BR_CASE("Null_inv-dry-bends_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-dry-bends"}, {0, 3}))
BR_CASE("Null_inv-dry-bends_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-dry-bends"}, {1, 3}))
BR_CASE("Null_inv-dry-bends_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-dry-bends"}, {2, 3}))
BR_CASE("Null_inv-lfo-cutoff_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-lfo-cutoff"}, {0, 3}))
BR_CASE("Null_inv-lfo-cutoff_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-lfo-cutoff"}, {1, 3}))
BR_CASE("Null_inv-lfo-cutoff_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-lfo-cutoff"}, {2, 3}))
BR_CASE("Null_inv-mono-porta_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-mono-porta"}, {0, 3}))
BR_CASE("Null_inv-mono-porta_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-mono-porta"}, {1, 3}))
BR_CASE("Null_inv-mono-porta_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-mono-porta"}, {2, 3}))
BR_CASE("Null_inv-delay-digital_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-digital"}, {0, 3}))
BR_CASE("Null_inv-delay-digital_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-digital"}, {1, 3}))
BR_CASE("Null_inv-delay-digital_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-digital"}, {2, 3}))
BR_CASE("Null_inv-delay-tape_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-tape"}, {0, 3}))
BR_CASE("Null_inv-delay-tape_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-tape"}, {1, 3}))
BR_CASE("Null_inv-delay-tape_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-tape"}, {2, 3}))
BR_CASE("Null_inv-delay-pingpong_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-pingpong"}, {0, 3}))
BR_CASE("Null_inv-delay-pingpong_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-pingpong"}, {1, 3}))
BR_CASE("Null_inv-delay-pingpong_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-pingpong"}, {2, 3}))
BR_CASE("Null_inv-delay-granular_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-granular"}, {0, 3}))
BR_CASE("Null_inv-delay-granular_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-granular"}, {1, 3}))
BR_CASE("Null_inv-delay-granular_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-granular"}, {2, 3}))
BR_CASE("Null_inv-delay-spectral_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-spectral"}, {0, 3}))
BR_CASE("Null_inv-delay-spectral_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-spectral"}, {1, 3}))
BR_CASE("Null_inv-delay-spectral_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-delay-spectral"}, {2, 3}))
BR_CASE("Null_inv-reverb-plate_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-reverb-plate"}, {0, 3}))
BR_CASE("Null_inv-reverb-plate_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-reverb-plate"}, {1, 3}))
BR_CASE("Null_inv-reverb-plate_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-reverb-plate"}, {2, 3}))
BR_CASE("Null_inv-reverb-hall_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-reverb-hall"}, {0, 3}))
BR_CASE("Null_inv-reverb-hall_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-reverb-hall"}, {1, 3}))
BR_CASE("Null_inv-reverb-hall_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-reverb-hall"}, {2, 3}))
BR_CASE("Null_inv-envfollower_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-envfollower"}, {0, 3}))
BR_CASE("Null_inv-envfollower_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-envfollower"}, {1, 3}))
BR_CASE("Null_inv-envfollower_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"inv-envfollower"}, {2, 3}))
BR_CASE("Null_vmod-lfo-pitch_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-lfo-pitch"}, {0, 3}))
BR_CASE("Null_vmod-lfo-pitch_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-lfo-pitch"}, {1, 3}))
BR_CASE("Null_vmod-lfo-pitch_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-lfo-pitch"}, {2, 3}))
BR_CASE("Null_vmod-env-drive_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-env-drive"}, {0, 3}))
BR_CASE("Null_vmod-env-drive_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-env-drive"}, {1, 3}))
BR_CASE("Null_vmod-env-drive_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-env-drive"}, {2, 3}))
BR_CASE("Null_vmod-lfo-gate_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-lfo-gate"}, {0, 3}))
BR_CASE("Null_vmod-lfo-gate_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-lfo-gate"}, {1, 3}))
BR_CASE("Null_vmod-lfo-gate_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-lfo-gate"}, {2, 3}))
BR_CASE("Null_vmod-spectral-routes_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-spectral-routes"}, {0, 3}))
BR_CASE("Null_vmod-spectral-routes_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-spectral-routes"}, {1, 3}))
BR_CASE("Null_vmod-spectral-routes_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-spectral-routes"}, {2, 3}))
BR_CASE("Null_vmod-gate-morph_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-gate-morph"}, {0, 3}))
BR_CASE("Null_vmod-gate-morph_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-gate-morph"}, {1, 3}))
BR_CASE("Null_vmod-gate-morph_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"vmod-gate-morph"}, {2, 3}))

// ---- event output of the arp (exactly equal at every plan) ----
BR_CASE("EventOut_arp-sync_0", "", run(caseName, T::BlockRateCheck::EventOut, {"arp-sync"}, {0, 2}))
BR_CASE("EventOut_arp-sync_1", "", run(caseName, T::BlockRateCheck::EventOut, {"arp-sync"}, {1, 2}))
BR_CASE("EventOut_arp-free", "", run(caseName, T::BlockRateCheck::EventOut, {"arp-free"}))
BR_CASE("EventOut_arp-dense_0", "", run(caseName, T::BlockRateCheck::EventOut, {"arp-dense"}, {0, 2}))
BR_CASE("EventOut_arp-dense_1", "", run(caseName, T::BlockRateCheck::EventOut, {"arp-dense"}, {1, 2}))

// ---- contract (B4): every rate x block, zero-length blocks ----
BR_CASE("Contract_default_0", "", run(caseName, T::BlockRateCheck::Contract, {"default"}, {0, 3}))
BR_CASE("Contract_default_1", "", run(caseName, T::BlockRateCheck::Contract, {"default"}, {1, 3}))
BR_CASE("Contract_default_2", "", run(caseName, T::BlockRateCheck::Contract, {"default"}, {2, 3}))
BR_CASE("Contract_automation_0", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {0, 3}))
BR_CASE("Contract_automation_1", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {1, 3}))
BR_CASE("Contract_automation_2", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {2, 3}))
BR_CASE("Contract_dense-events_0", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {0, 3}))
BR_CASE("Contract_dense-events_1", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {1, 3}))
BR_CASE("Contract_dense-events_2", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {2, 3}))
BR_CASE("Contract_transport_0", "", run(caseName, T::BlockRateCheck::Contract, {"transport"}, {0, 3}))
BR_CASE("Contract_transport_1", "", run(caseName, T::BlockRateCheck::Contract, {"transport"}, {1, 3}))
BR_CASE("Contract_transport_2", "", run(caseName, T::BlockRateCheck::Contract, {"transport"}, {2, 3}))
BR_CASE("Contract_arp-sync_0", "", run(caseName, T::BlockRateCheck::Contract, {"arp-sync"}, {0, 2}))
BR_CASE("Contract_arp-sync_1", "", run(caseName, T::BlockRateCheck::Contract, {"arp-sync"}, {1, 2}))
BR_CASE("Contract_mixer-spectral_0", "", run(caseName, T::BlockRateCheck::Contract, {"mixer-spectral"}, {0, 2}))
BR_CASE("Contract_mixer-spectral_1", "", run(caseName, T::BlockRateCheck::Contract, {"mixer-spectral"}, {1, 2}))
BR_CASE("Contract_modmatrix-lfo", "", run(caseName, T::BlockRateCheck::Contract, {"modmatrix-lfo"}))
BR_CASE("Contract_modmatrix-chaos", "", run(caseName, T::BlockRateCheck::Contract, {"modmatrix-chaos"}))
BR_CASE("Contract_pitch-bend", "", run(caseName, T::BlockRateCheck::Contract, {"pitch-bend"}))
BR_CASE("Contract_mono-legato", "", run(caseName, T::BlockRateCheck::Contract, {"mono-legato"}))
BR_CASE("Contract_fx-delay-digital_0", "", run(caseName, T::BlockRateCheck::Contract, {"fx-delay-digital"}, {0, 2}))
BR_CASE("Contract_fx-delay-digital_1", "", run(caseName, T::BlockRateCheck::Contract, {"fx-delay-digital"}, {1, 2}))
BR_CASE("Contract_sidechain_0", "", run(caseName, T::BlockRateCheck::Contract, {"sidechain"}, {0, 2}))
BR_CASE("Contract_sidechain_1", "", run(caseName, T::BlockRateCheck::Contract, {"sidechain"}, {1, 2}))
BR_CASE("Contract_arp-dense_0", "", run(caseName, T::BlockRateCheck::Contract, {"arp-dense"}, {0, 2}))
BR_CASE("Contract_arp-dense_1", "", run(caseName, T::BlockRateCheck::Contract, {"arp-dense"}, {1, 2}))

// ---- live re-configuration and state ----
BR_CASE("Reconfigure_default", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"default"}))
BR_CASE("Reconfigure_automation", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"automation"}))
BR_CASE("Reconfigure_dense-events", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"dense-events"}))
BR_CASE("Reconfigure_transport", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"transport"}))
BR_CASE("Reconfigure_arp-sync", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"arp-sync"}))
BR_CASE("Reconfigure_mixer-spectral", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"mixer-spectral"}))
BR_CASE("Reconfigure_modmatrix-lfo", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"modmatrix-lfo"}))
BR_CASE("Reconfigure_modmatrix-chaos", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"modmatrix-chaos"}))
BR_CASE("Reconfigure_pitch-bend", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"pitch-bend"}))
BR_CASE("Reconfigure_mono-legato", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"mono-legato"}))
BR_CASE("Reconfigure_fx-delay-digital", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"fx-delay-digital"}))
BR_CASE("Reconfigure_sidechain", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"sidechain"}))
BR_CASE("Reconfigure_arp-dense", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"arp-dense"}))
BR_CASE("Reconfigure_broad-state", "", run(caseName, T::BlockRateCheck::ReconfigureState, broadKeys()))

// ---- rates (B2, B3): 48 and 192 kHz per push, 88.2, 96 and 176.4 kHz [long] ----
BR_CASE("Rate_default_48k", "", run(caseName, T::BlockRateCheck::Rate, {"default"}, {0, 5}))
BR_CASE("Rate_default_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"default"}, {1, 5}))
BR_CASE("Rate_default_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"default"}, {2, 5}))
BR_CASE("Rate_default_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"default"}, {3, 5}))
BR_CASE("Rate_default_192k", "", run(caseName, T::BlockRateCheck::Rate, {"default"}, {4, 5}))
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
BR_CASE("Rate_transport_48k", "", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {0, 5}))
BR_CASE("Rate_transport_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {1, 5}))
BR_CASE("Rate_transport_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {2, 5}))
BR_CASE("Rate_transport_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {3, 5}))
BR_CASE("Rate_transport_192k", "", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {4, 5}))
BR_CASE("Rate_arp-sync_48k", "", run(caseName, T::BlockRateCheck::Rate, {"arp-sync"}, {0, 5}))
BR_CASE("Rate_arp-sync_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"arp-sync"}, {1, 5}))
BR_CASE("Rate_arp-sync_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"arp-sync"}, {2, 5}))
BR_CASE("Rate_arp-sync_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"arp-sync"}, {3, 5}))
BR_CASE("Rate_arp-sync_192k", "", run(caseName, T::BlockRateCheck::Rate, {"arp-sync"}, {4, 5}))
BR_CASE("Rate_mixer-spectral_48k", "", run(caseName, T::BlockRateCheck::Rate, {"mixer-spectral"}, {0, 5}))
BR_CASE("Rate_mixer-spectral_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"mixer-spectral"}, {1, 5}))
BR_CASE("Rate_mixer-spectral_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"mixer-spectral"}, {2, 5}))
BR_CASE("Rate_mixer-spectral_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"mixer-spectral"}, {3, 5}))
BR_CASE("Rate_mixer-spectral_192k", "", run(caseName, T::BlockRateCheck::Rate, {"mixer-spectral"}, {4, 5}))
BR_CASE("Rate_modmatrix-lfo_48k", "", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-lfo"}, {0, 5}))
BR_CASE("Rate_modmatrix-lfo_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-lfo"}, {1, 5}))
BR_CASE("Rate_modmatrix-lfo_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-lfo"}, {2, 5}))
BR_CASE("Rate_modmatrix-lfo_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-lfo"}, {3, 5}))
BR_CASE("Rate_modmatrix-lfo_192k", "", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-lfo"}, {4, 5}))
BR_CASE("Rate_modmatrix-chaos_48k", "", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-chaos"}, {0, 5}))
BR_CASE("Rate_modmatrix-chaos_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-chaos"}, {1, 5}))
BR_CASE("Rate_modmatrix-chaos_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-chaos"}, {2, 5}))
BR_CASE("Rate_modmatrix-chaos_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-chaos"}, {3, 5}))
BR_CASE("Rate_modmatrix-chaos_192k", "", run(caseName, T::BlockRateCheck::Rate, {"modmatrix-chaos"}, {4, 5}))
BR_CASE("Rate_pitch-bend_48k", "", run(caseName, T::BlockRateCheck::Rate, {"pitch-bend"}, {0, 5}))
BR_CASE("Rate_pitch-bend_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pitch-bend"}, {1, 5}))
BR_CASE("Rate_pitch-bend_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pitch-bend"}, {2, 5}))
BR_CASE("Rate_pitch-bend_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pitch-bend"}, {3, 5}))
BR_CASE("Rate_pitch-bend_192k", "", run(caseName, T::BlockRateCheck::Rate, {"pitch-bend"}, {4, 5}))
BR_CASE("Rate_mono-legato_48k", "", run(caseName, T::BlockRateCheck::Rate, {"mono-legato"}, {0, 5}))
BR_CASE("Rate_mono-legato_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"mono-legato"}, {1, 5}))
BR_CASE("Rate_mono-legato_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"mono-legato"}, {2, 5}))
BR_CASE("Rate_mono-legato_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"mono-legato"}, {3, 5}))
BR_CASE("Rate_mono-legato_192k", "", run(caseName, T::BlockRateCheck::Rate, {"mono-legato"}, {4, 5}))
BR_CASE("Rate_fx-delay-digital_48k", "", run(caseName, T::BlockRateCheck::Rate, {"fx-delay-digital"}, {0, 5}))
BR_CASE("Rate_fx-delay-digital_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"fx-delay-digital"}, {1, 5}))
BR_CASE("Rate_fx-delay-digital_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"fx-delay-digital"}, {2, 5}))
BR_CASE("Rate_fx-delay-digital_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"fx-delay-digital"}, {3, 5}))
BR_CASE("Rate_fx-delay-digital_192k", "", run(caseName, T::BlockRateCheck::Rate, {"fx-delay-digital"}, {4, 5}))
BR_CASE("Rate_sidechain_48k", "", run(caseName, T::BlockRateCheck::Rate, {"sidechain"}, {0, 5}))
BR_CASE("Rate_sidechain_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sidechain"}, {1, 5}))
BR_CASE("Rate_sidechain_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sidechain"}, {2, 5}))
BR_CASE("Rate_sidechain_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sidechain"}, {3, 5}))
BR_CASE("Rate_sidechain_192k", "", run(caseName, T::BlockRateCheck::Rate, {"sidechain"}, {4, 5}))

// ---- BROAD groups ----
BR_CASE("Null_osc-0", "", run(caseName, T::BlockRateCheck::BlockNull, kOscGroup0))
BR_CASE("Null_osc-1", "", run(caseName, T::BlockRateCheck::BlockNull, kOscGroup1))
BR_CASE("Null_osc-2", "", run(caseName, T::BlockRateCheck::BlockNull, kOscGroup2))
BR_CASE("Null_filter", "", run(caseName, T::BlockRateCheck::BlockNull, kFilterGroup))
BR_CASE("Null_dist-0", "", run(caseName, T::BlockRateCheck::BlockNull, kDistGroup0))
BR_CASE("Null_dist-1", "", run(caseName, T::BlockRateCheck::BlockNull, kDistGroup1))
BR_CASE("Null_fx-delay", "", run(caseName, T::BlockRateCheck::BlockNull, kDelayGroup))
BR_CASE("Null_fx-reverb-mod", "", run(caseName, T::BlockRateCheck::BlockNull, kReverbModGroup))
BR_CASE("Null_fx-harmonizer", "", run(caseName, T::BlockRateCheck::BlockNull, kHarmonizerGroup))
BR_CASE("Null_misc", "", run(caseName, T::BlockRateCheck::BlockNull, kMiscGroup))
BR_CASE("Rate_osc-0_48k", "", run(caseName, T::BlockRateCheck::Rate, kOscGroup0, {0, 3}))
BR_CASE("Rate_osc-0_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kOscGroup0, {1, 3}))
BR_CASE("Rate_osc-0_192k", "", run(caseName, T::BlockRateCheck::Rate, kOscGroup0, {2, 3}))
BR_CASE("Rate_osc-1_48k", "", run(caseName, T::BlockRateCheck::Rate, kOscGroup1, {0, 3}))
BR_CASE("Rate_osc-1_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kOscGroup1, {1, 3}))
BR_CASE("Rate_osc-1_192k", "", run(caseName, T::BlockRateCheck::Rate, kOscGroup1, {2, 3}))
BR_CASE("Rate_osc-2_48k", "", run(caseName, T::BlockRateCheck::Rate, kOscGroup2, {0, 3}))
BR_CASE("Rate_osc-2_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kOscGroup2, {1, 3}))
BR_CASE("Rate_osc-2_192k", "", run(caseName, T::BlockRateCheck::Rate, kOscGroup2, {2, 3}))
BR_CASE("Rate_filter_48k", "", run(caseName, T::BlockRateCheck::Rate, kFilterGroup, {0, 3}))
BR_CASE("Rate_filter_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kFilterGroup, {1, 3}))
BR_CASE("Rate_filter_192k", "", run(caseName, T::BlockRateCheck::Rate, kFilterGroup, {2, 3}))
BR_CASE("Rate_dist-0_48k", "", run(caseName, T::BlockRateCheck::Rate, kDistGroup0, {0, 3}))
BR_CASE("Rate_dist-0_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kDistGroup0, {1, 3}))
BR_CASE("Rate_dist-0_192k", "", run(caseName, T::BlockRateCheck::Rate, kDistGroup0, {2, 3}))
BR_CASE("Rate_dist-1_48k", "", run(caseName, T::BlockRateCheck::Rate, kDistGroup1, {0, 3}))
BR_CASE("Rate_dist-1_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kDistGroup1, {1, 3}))
BR_CASE("Rate_dist-1_192k", "", run(caseName, T::BlockRateCheck::Rate, kDistGroup1, {2, 3}))
BR_CASE("Rate_fx-delay_48k", "", run(caseName, T::BlockRateCheck::Rate, kDelayGroup, {0, 3}))
BR_CASE("Rate_fx-delay_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kDelayGroup, {1, 3}))
BR_CASE("Rate_fx-delay_192k", "", run(caseName, T::BlockRateCheck::Rate, kDelayGroup, {2, 3}))
BR_CASE("Rate_fx-reverb-mod_48k", "", run(caseName, T::BlockRateCheck::Rate, kReverbModGroup, {0, 3}))
BR_CASE("Rate_fx-reverb-mod_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kReverbModGroup, {1, 3}))
BR_CASE("Rate_fx-reverb-mod_192k", "", run(caseName, T::BlockRateCheck::Rate, kReverbModGroup, {2, 3}))
BR_CASE("Rate_fx-harmonizer_48k", "", run(caseName, T::BlockRateCheck::Rate, kHarmonizerGroup, {0, 3}))
BR_CASE("Rate_fx-harmonizer_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kHarmonizerGroup, {1, 3}))
BR_CASE("Rate_fx-harmonizer_192k", "", run(caseName, T::BlockRateCheck::Rate, kHarmonizerGroup, {2, 3}))
BR_CASE("Rate_misc_48k", "", run(caseName, T::BlockRateCheck::Rate, kMiscGroup, {0, 3}))
BR_CASE("Rate_misc_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kMiscGroup, {1, 3}))
BR_CASE("Rate_misc_192k", "", run(caseName, T::BlockRateCheck::Rate, kMiscGroup, {2, 3}))

// ---- every factory preset (BROAD), [long] ----
BR_CASE("Presets_Null_0", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 0, kPresetBatches))
BR_CASE("Presets_Null_1", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 1, kPresetBatches))
BR_CASE("Presets_Null_2", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 2, kPresetBatches))
BR_CASE("Presets_Null_3", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 3, kPresetBatches))
BR_CASE("Presets_Null_4", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 4, kPresetBatches))
BR_CASE("Presets_Null_5", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 5, kPresetBatches))
BR_CASE("Presets_Null_6", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 6, kPresetBatches))
BR_CASE("Presets_Null_7", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 7, kPresetBatches))
BR_CASE("Presets_Null_8", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 8, kPresetBatches))
BR_CASE("Presets_Null_9", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 9, kPresetBatches))
BR_CASE("Presets_Null_10", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 10, kPresetBatches))
BR_CASE("Presets_Null_11", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 11, kPresetBatches))
BR_CASE("Presets_Null_12", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 12, kPresetBatches))
BR_CASE("Presets_Null_13", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 13, kPresetBatches))
BR_CASE("Presets_Null_14", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 14, kPresetBatches))
BR_CASE("Presets_Null_15", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 15, kPresetBatches))
BR_CASE("Presets_Rate_0", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 0, kPresetBatches))
BR_CASE("Presets_Rate_1", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 1, kPresetBatches))
BR_CASE("Presets_Rate_2", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 2, kPresetBatches))
BR_CASE("Presets_Rate_3", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 3, kPresetBatches))
BR_CASE("Presets_Rate_4", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 4, kPresetBatches))
BR_CASE("Presets_Rate_5", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 5, kPresetBatches))
BR_CASE("Presets_Rate_6", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 6, kPresetBatches))
BR_CASE("Presets_Rate_7", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 7, kPresetBatches))
BR_CASE("Presets_Rate_8", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 8, kPresetBatches))
BR_CASE("Presets_Rate_9", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 9, kPresetBatches))
BR_CASE("Presets_Rate_10", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 10, kPresetBatches))
BR_CASE("Presets_Rate_11", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 11, kPresetBatches))
BR_CASE("Presets_Rate_12", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 12, kPresetBatches))
BR_CASE("Presets_Rate_13", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 13, kPresetBatches))
BR_CASE("Presets_Rate_14", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 14, kPresetBatches))
BR_CASE("Presets_Rate_15", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 15, kPresetBatches))
BR_CASE("Presets_State", "[long]", runPresets(caseName, T::BlockRateCheck::ReconfigureState, 0, 1))
