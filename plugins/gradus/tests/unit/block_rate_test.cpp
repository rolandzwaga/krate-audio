// ==============================================================================
// Gradus: block size and sample rate (B1..B4 of specs/block-rate-audit/)
// ==============================================================================
// Gradus's permanent block-size and sample-rate test, built on the shared probe (tests/test_helpers/block_rate_probe.h):
// the render at any block size 1..8192 and at varying sizes nulls against the 512-sample render (B1); 44.1, 48, 88.2, 96,
// 176.4 and 192 kHz do the same thing in physical units (B2, B3: 44.1 kHz is the voicing reference); no crash, NaN,
// allocation or silence at any rate x block, zero-length blocks and live re-configuration work (B4). Rows that fail today
// are listed in plugins/gradus/tests/block_rate_baseline.txt (a failing row that is not listed fails the case, and so
// does a listed row that now passes: a fix deletes its rows).
//
// Gradus (step arpeggiator): 1 event input, 1 event output ("MIDI Output"), 1 stereo audio output carrying the
// audition voice pool (8 voices). The EVENT OUTPUT IS THE PRODUCT: the event-out check compares it with the 512-sample
// render exactly (count, type, pitch, velocity, absolute sample position). The audition voice is the audio the null,
// rate and contract checks hear. The audition is OFF by default and session-only (never in the state, processor.cpp), so
// every scenario switches it on with a step at t = 0 and starts every audition parameter from the same value (a live
// instance keeps the host's values across a reconfigure, a fresh one has the defaults: BR-203). No scenario
// uses midiController(): unit/processor/midi_controllers_test.cpp plays the MIDI controllers at several block sizes.
//
// Scenarios (FULL): default, automation, dense-events, transport, sequencer, ev-modes, ev-groove, ev-echoes,
// ev-chord-change, ev-cap, ev-free-rate, audition (each pitch window inside ONE sounding arp note: BR-202),
// retrigger-128 (128 BPM, Retrigger Beat, 1/16, swing 50 %: the bar line is 3.5 samples short per bar, BR-079) and
// strum-140 (140 BPM, Chord mode with a 100 ms strum). Every factory preset as a BROAD scenario (a 4 s phrase, so the
// presets that open with tie steps on a 1/4 grid sound).
//
// Cases: Gradus_BlockRate_<group>_<k>, tags [block-rate][gradus]. Per push: block-null, event-out, contract,
// reconfigure and state of the hand-written scenarios, and the rate check at 48 and 192 kHz. [long]: the preset sweeps
// and the remaining rates (88.2, 96, 176.4 kHz). Hidden: Gradus_BlockRate_ReferenceFingerprint
// ([.][block-rate][fingerprint]), every scenario and every factory preset at 44.1 kHz / 512, into
// $BLOCK_RATE_FINGERPRINT_DIR/gradus-fingerprint.csv.
// ==============================================================================

// Set by plugins/gradus/tests/CMakeLists.txt; the fallback lets a bare compile (tools/check-portability.js) parse the TU.
#ifndef GRADUS_BLOCK_RATE_BASELINE
#define GRADUS_BLOCK_RATE_BASELINE "block_rate_baseline.txt"
#endif

#include "controller/controller.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace G = Gradus;
namespace T = Krate::TestSupport;
namespace S = Krate::Shared;
using Hooks = T::BlockRateHooks<G::Controller, G::Processor>;
using Steinberg::Vst::ParamID;

/// One 44.1 kHz / 512 host block, in seconds: notes placed at k * kBlk sit exactly on a block boundary of the
/// reference plan.
constexpr double kBlk = 512.0 / 44100.0;

// Arp Mode list indices (held_note_buffer.h ArpMode; Gradus registers 12 entries, arpeggiator_params.h:111).
constexpr int kModeCount = 12;
constexpr int kDown = 1;
constexpr int kUpDown = 2;
constexpr int kConverge = 4;
constexpr int kRandom = 6;
constexpr int kWalk = 7;
constexpr int kAsPlayed = 8;
constexpr int kChord = 9;
constexpr int kGravity = 10;
constexpr int kMarkov = 11;
// Note value dropdown (dsp/include/krate/dsp/core/note_value.h): 30 entries.
constexpr int kNoteValueCount = 30;

double hz(int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); }

/// A list parameter: index -> normalized, the inverse of the handler's round(value * (count - 1))
/// (arp_params_common.h:107-109, processor.cpp:656).
double listN(int index, int count) { return static_cast<double>(index) / static_cast<double>(count - 1); }

/// A lane length 1..32: the inverse of 1 + round(value * 31) (arp_params_common.h:111-113).
double laneLenN(int length) { return static_cast<double>(length - 1) / 31.0; }

/// Step k of a per-step parameter block.
ParamID pid(ParamID base, int offset) { return static_cast<ParamID>(base + static_cast<ParamID>(offset)); }

double gateN(double percent) { return S::arpContinuousToNormalized(S::kArpGateLengthRange, percent); }
double swingN(double percent) { return S::arpContinuousToNormalized(S::kArpSwingRange, percent); }
double freeRateN(double rateHz) { return S::arpContinuousToNormalized(S::kArpFreeRateRange, rateHz); }
/// Audition decay: 10 + value * 1990 ms (processor.cpp:660).
double auditionDecayN(double ms) { return (ms - G::kAuditionDecayMinMs) / G::kAuditionDecayRangeMs; }
/// MIDI-delay Free time: 10 + value * 1990 ms (processor.cpp:930).
double delayFreeTimeN(double ms) { return (ms - 10.0) / 1990.0; }
/// MIDI-delay Synced time: value * 29 = note value index (processor.cpp:933).
double delaySyncedN(int noteIndex) { return static_cast<double>(noteIndex) / 29.0; }
/// Pitch steps -24..+24 (arp_params_common.h:212), MIDI-delay pitch shift (arpeggiator_params.h:527).
double semitoneN(int semitones) { return static_cast<double>(semitones + 24) / 48.0; }

/// Every session-only audition parameter starts from the same value in every scenario (BR-203): the audition is not in
/// the state, so a live instance would keep the host's earlier values across a reconfigure while a fresh one has the
/// defaults. An ID the scenario itself sets at t = 0 keeps its own value (no ID gets two points at offset 0).
void startAuditionFromDefaults(T::ProbeScenario& s) {
    const auto setsAtZero = [&s](ParamID id) {
        return std::any_of(s.steps.begin(), s.steps.end(),
                           [id](const T::ProbeScenario::Step& st) { return st.id == id && st.time == 0.0; });
    };
    if (!setsAtZero(G::kAuditionWaveformId)) s.param(0.0, G::kAuditionWaveformId, 0.0);  // Sine
    if (!setsAtZero(G::kAuditionDecayId)) s.param(0.0, G::kAuditionDecayId, auditionDecayN(200.0));
    if (!setsAtZero(G::kAuditionVolumeId)) s.param(0.0, G::kAuditionVolumeId, 0.7);
}

Hooks makeHooks() {
    Hooks hooks;
    hooks.plugin = "gradus";
    hooks.eventOutput = true;
    hooks.presetDir = GRADUS_RESOURCES_DIR "/presets";
    hooks.baselineFile = GRADUS_BLOCK_RATE_BASELINE;
    hooks.hasFlushParam = true;
    hooks.flushParam = G::kAuditionVolumeId;  // audition volume to 0: the monitor goes silent from the flush on
    hooks.flushValue = 0.0;
    hooks.presetScenario = [](const std::filesystem::path&) {
        // A held triad with odd onsets plus a note added mid-phrase; the audition switched on (it is not in a preset).
        // 4 s: two factory patterns open with tie steps on a 1/4 grid and sound only after the first untied step.
        T::ProbeScenario s;
        s.lasting(4.0)
            .param(0.0, G::kAuditionEnabledId, 1.0)
            .note(0.05, 48, 0.8f, 3.5)
            .note(0.0513, 52, 0.7f, 3.5)
            .note(0.0527, 55, 0.75f, 3.5)
            .note(0.6131, 60, 0.9f, 1.0);
        startAuditionFromDefaults(s);
        return s;
    };
    return hooks;
}

T::ProbeScenario scenario(const std::string& key) {
    T::ProbeScenario s;
    s.named(key);
    // The audition voice is the audio; it is off by default and never in the state.
    s.param(0.0, G::kAuditionEnabledId, 1.0);
    if (key == "default") {
        // One held A3: the arp repeats it on 1/8 notes at 120 BPM (4 Hz), gate 80 %.
        s.lasting(2.0).note(0.1, 57, 0.8f, 1.6).pitchedAt(hz(57)).isModulated(4.0, 0.35, 1.65);
    } else if (key == "automation") {
        // Every way processParameterChanges handles a parameter: continuous (gate, swing, free rate, audition
        // volume / decay), switch (latch), type selector (mode, octave range, note value, waveform), tempo-sync toggle.
        s.lasting(3.0)
            .note(0.05, 60, 0.8f, 2.8)
            .note(0.0517, 64, 0.8f, 2.8)
            .note(0.0531, 67, 0.8f, 2.8)
            .ramp(0.3, 1.3, G::kArpGateLengthId, gateN(80.0), gateN(160.0))
            .param(0.5503, G::kAuditionWaveformId, listN(1, 3))
            .param(0.7731, G::kArpTempoSyncId, 0.0)
            .param(0.9001, G::kAuditionDecayId, auditionDecayN(500.0))
            .param(1.0123, G::kArpFreeRateId, freeRateN(7.3))
            .param(1.2345, G::kArpModeId, listN(kUpDown, kModeCount))
            .ramp(1.4, 2.2, G::kArpSwingId, swingN(0.0), swingN(45.0))
            .param(1.5011, G::kArpOctaveRangeId, listN(1, 4))
            .param(1.9007, G::kArpTempoSyncId, 1.0)
            .param(2.1003, G::kArpNoteValueId, listN(7, kNoteValueCount))
            .ramp(2.3, 2.6, G::kAuditionVolumeId, 0.7, 0.3)
            .param(2.4441, G::kArpLatchModeId, listN(1, 3))
            // Latch back to Off while the keys are still down, so the run ends with no arp note sounding. With Hold
            // left on, the released keys stay latched and the run ends mid-note: the live instance of the reconfigure
            // check then owes those note-offs (it sends them in its first block after re-activation) and, re-activated
            // without setupProcessing, keeps arpeggiating the latched keys. Neither is in the state, so a fresh
            // instance does neither.
            .param(2.6007, G::kArpLatchModeId, listN(0, 3));
    } else if (key == "dense-events") {
        // Odd offsets, notes on 44.1 kHz / 512 block boundaries, note-on and note-off inside one block, then Chord
        // mode over a 10-note chord: more notes than the 8 audition voices.
        s.lasting(1.6)
            .param(0.0, G::kArpNoteValueId, listN(7, kNoteValueCount))
            .param(0.0, G::kArpModeId, listN(kAsPlayed, kModeCount))
            .note(0.0123457, 48, 0.9f, 0.4)
            .note(20 * kBlk, 55, 0.7f, 0.3)
            .note(0.1013, 62, 0.6f, 0.002)
            .note(0.2229, 50, 0.5f, 0.25)
            .note(40 * kBlk, 53, 1.0f, 0.2)
            .note(40 * kBlk + 7.0 / 44100.0, 57, 0.4f, 0.0015)
            .note(0.6, 60, 0.8f, 0.002)
            .note(0.6031, 64, 0.8f, 0.1)
            .param(0.7503, G::kArpModeId, listN(kChord, kModeCount));
        const int chord[10] = {0, 2, 4, 5, 7, 9, 11, 12, 14, 16};
        for (int i = 0; i < 10; ++i) s.note(0.8 + 0.00113 * i, 60 + chord[i], 0.6f + 0.03f * static_cast<float>(i), 0.5);
        s.note(60 * kBlk, 45, 0.3f, 60 * kBlk).note(1.4411, 52, 0.85f, 0.1);
    } else if (key == "transport") {
        // Live mode (free-runs, synced to the host grid while playing): tempo 120 -> 90, stop, play.
        s.lasting(3.5)
            .note(0.05, 57, 0.8f, 3.3)
            .pitchedAt(hz(57))
            .startTempo(120.0)
            .tempo(1.0003, 90.0)
            .stop(2.0001)
            .play(2.2507)
            .isModulated(4.0, 0.2, 0.98);
    } else if (key == "sequencer") {
        // Source = Sequencer (transport-gated, restarts on the play edge): an 8-step pattern, step 3 a rest, a held
        // note as the transposition root for a while, tempo 120 -> 132, stop, play.
        s.lasting(3.5)
            .param(0.0, G::kArpSourceModeId, 1.0)
            .param(0.0, G::kArpSequencerNoteLaneLengthId, laneLenN(8));
        const int pitches[8] = {60, 62, 64, 65, 67, 69, 71, 72};
        for (int i = 0; i < 8; ++i) {
            s.param(0.0, pid(G::kArpSequencerNoteLaneStep0Id, i), static_cast<double>(pitches[i]) / 127.0);
            if (i != 3) s.param(0.0, pid(G::kArpSequencerNoteLaneRestStep0Id, i), 0.0);
        }
        s.note(0.6007, 62, 0.8f, 0.9)
            .startTempo(120.0)
            .tempo(1.2007, 132.0)
            .stop(2.1003)
            .play(2.4011)
            .isModulated(4.0, 0.1, 1.15);
    } else if (key == "ev-modes") {
        // Every note-order mode in turn over a held 5-note chord (Random / Walk / Markov draw from seeded PRNGs),
        // 2 octaves interleaved, 1/16T, a note added and removed mid-pattern.
        s.lasting(3.0)
            .param(0.0, G::kArpOctaveRangeId, listN(1, 4))
            .param(0.0, G::kArpOctaveModeId, 1.0)
            .param(0.0, G::kArpNoteValueId, listN(6, kNoteValueCount))
            .note(0.05, 48, 0.8f, 2.85)
            .note(0.0507, 55, 0.7f, 2.85)
            .note(0.0519, 60, 0.75f, 2.85)
            .note(0.0533, 64, 0.65f, 2.85)
            .note(0.0541, 67, 0.9f, 2.85)
            .note(1.1007, 72, 0.9f, 0.8)
            .param(0.5003, G::kArpModeId, listN(kDown, kModeCount))
            .param(0.9001, G::kArpModeId, listN(kConverge, kModeCount))
            .param(1.3007, G::kArpModeId, listN(kRandom, kModeCount))
            .param(1.7003, G::kArpModeId, listN(kWalk, kModeCount))
            .param(2.1001, G::kArpModeId, listN(kGravity, kModeCount))
            .param(2.5003, G::kArpModeId, listN(kMarkov, kModeCount));
    } else if (key == "ev-groove") {
        // Swing, humanize, spice + dice, ratchets with decay and shuffle, probability / ratio conditions, strum
        // (Random direction), velocity / modifier (accent, slide) / pitch / chord lanes, lane swing and jitter,
        // velocity curve, a transpose change.
        s.lasting(3.0)
            .note(0.05, 60, 0.8f, 2.85)
            .note(0.0511, 64, 0.7f, 2.85)
            .note(0.0523, 67, 0.75f, 2.85)
            .note(0.0537, 71, 0.85f, 2.85)
            .param(0.0, G::kArpSwingId, swingN(33.0))
            .param(0.0, G::kArpHumanizeId, 0.4)
            .param(0.0, G::kArpSpiceId, 0.6)
            .param(0.0, G::kArpRatchetLaneLengthId, laneLenN(4))
            .param(0.0, G::kArpRatchetDecayId, 0.3)
            .param(0.0, G::kArpRatchetSwingId, listN(1, 3))
            .param(0.0, G::kArpConditionLaneLengthId, laneLenN(3))
            .param(0.0, pid(G::kArpConditionLaneStep0Id, 1), listN(3, 18))
            .param(0.0, pid(G::kArpConditionLaneStep0Id, 2), listN(6, 18))
            .param(0.0, G::kArpStrumTimeId, 0.23)
            .param(0.0, G::kArpStrumDirectionId, listN(2, 4))
            .param(0.0, G::kArpChordLaneLengthId, laneLenN(2))
            .param(0.0, pid(G::kArpChordLaneStep0Id, 1), listN(2, 5))
            .param(0.0, G::kArpVelocityLaneLengthId, laneLenN(3))
            .param(0.0, pid(G::kArpVelocityLaneStep0Id, 1), 0.5)
            .param(0.0, pid(G::kArpVelocityLaneStep0Id, 2), 0.75)
            .param(0.0, G::kArpModifierLaneLengthId, laneLenN(4))
            .param(0.0, pid(G::kArpModifierLaneStep0Id, 2), listN(9, 256))  // Active | Accent
            .param(0.0, pid(G::kArpModifierLaneStep0Id, 3), listN(5, 256))  // Active | Slide
            .param(0.0, G::kArpPitchLaneLengthId, laneLenN(5))
            .param(0.0, pid(G::kArpPitchLaneStep0Id, 1), semitoneN(7))
            .param(0.0, pid(G::kArpPitchLaneStep0Id, 2), semitoneN(-5))
            .param(0.0, pid(G::kArpPitchLaneStep0Id, 3), semitoneN(12))
            .param(0.0, G::kArpGateLaneSwingId, 20.0 / 75.0)
            .param(0.0, G::kArpPitchLaneJitterId, 0.5)
            .param(0.0, G::kArpVelocityCurveTypeId, listN(1, 4))
            .param(0.0, G::kArpVelocityCurveAmountId, 0.5)
            .param(0.8007, G::kArpDiceTriggerId, 1.0)
            .param(0.9011, G::kArpDiceTriggerId, 0.0)
            .param(1.5003, G::kArpTransposeId, semitoneN(2))
            .param(2.0003, G::kArpDiceTriggerId, 1.0);
    } else if (key == "ev-echoes") {
        // MidiNoteDelay: a 4-step delay lane; step 0 synced 1/16, step 1 Free 137 ms with 5 repeats, +7 st per repeat
        // and 50 % gate, step 2 inactive, step 3 synced 1/8T with 2 repeats and 30 % velocity decay; tempo 120 -> 97.
        s.lasting(3.0)
            .param(0.0, G::kArpMidiDelayLaneLengthId, laneLenN(4))
            .param(0.0, pid(G::kArpMidiDelayActiveStep0Id, 0), 1.0)
            .param(0.0, pid(G::kArpMidiDelayActiveStep0Id, 1), 1.0)
            .param(0.0, pid(G::kArpMidiDelayActiveStep0Id, 3), 1.0)
            .param(0.0, pid(G::kArpMidiDelayTimeStep0Id, 0), delaySyncedN(7))
            .param(0.0, pid(G::kArpMidiDelayTimeModeStep0Id, 1), 0.0)
            .param(0.0, pid(G::kArpMidiDelayTimeStep0Id, 1), delayFreeTimeN(137.0))
            .param(0.0, pid(G::kArpMidiDelayFeedbackStep0Id, 1), 5.0 / 16.0)
            .param(0.0, pid(G::kArpMidiDelayPitchShiftStep0Id, 1), semitoneN(7))
            .param(0.0, pid(G::kArpMidiDelayGateScaleStep0Id, 1), (0.5 - 0.1) / 1.9)
            .param(0.0, pid(G::kArpMidiDelayTimeStep0Id, 3), delaySyncedN(9))
            .param(0.0, pid(G::kArpMidiDelayFeedbackStep0Id, 3), 2.0 / 16.0)
            .param(0.0, pid(G::kArpMidiDelayVelDecayStep0Id, 3), 0.3)
            .note(0.05, 60, 0.8f, 2.1)
            .note(0.3011, 67, 0.7f, 1.5)
            .startTempo(120.0)
            .tempo(1.5007, 97.0);
    } else if (key == "ev-chord-change") {
        // Held chords changing mid-step: Latch Hold, Retrigger Note, a chord replaced inside a step, Latch Add with a
        // note-on and note-off inside one block, Latch Off, Retrigger Beat.
        s.lasting(3.0)
            .param(0.0, G::kArpLatchModeId, listN(1, 3))
            .param(0.0, G::kArpRetriggerId, listN(1, 3))
            .note(0.05, 48, 0.8f, 0.55)
            .note(0.0509, 52, 0.7f, 0.55)
            .note(0.0517, 55, 0.75f, 0.55)
            .note(0.8013, 50, 0.8f, 0.1)
            .note(0.8021, 53, 0.7f, 0.1)
            .note(0.8029, 57, 0.75f, 0.1)
            .param(1.2003, G::kArpLatchModeId, 1.0)
            .note(1.3011, 60, 0.9f, 0.1)
            .note(1.5003, 64, 0.6f, 0.002)
            .param(2.0007, G::kArpLatchModeId, 0.0)
            .note(2.1009, 47, 0.8f, 0.6)
            .note(2.1017, 50, 0.8f, 0.6)
            .note(2.1023, 55, 0.8f, 0.6)
            .param(2.3001, G::kArpRetriggerId, 1.0);
    } else if (key == "ev-cap") {
        // The fixed event caps (arpEvents_[128], combinedEvents_[512], MidiNoteDelay 1024 echo chains): a 32-note
        // chord in Chord mode at 1/64, gate 150 %, every step echoed 16 times at 1/64 with no velocity decay.
        s.lasting(1.0)
            .param(0.0, G::kArpModeId, listN(kChord, kModeCount))
            .param(0.0, G::kArpNoteValueId, listN(1, kNoteValueCount))
            .param(0.0, G::kArpGateLengthId, gateN(150.0))
            .param(0.0, G::kArpMidiDelayLaneLengthId, laneLenN(1))
            .param(0.0, pid(G::kArpMidiDelayActiveStep0Id, 0), 1.0)
            .param(0.0, pid(G::kArpMidiDelayFeedbackStep0Id, 0), 1.0)
            .param(0.0, pid(G::kArpMidiDelayTimeStep0Id, 0), delaySyncedN(1))
            .param(0.0, pid(G::kArpMidiDelayVelDecayStep0Id, 0), 0.0);
        for (int i = 0; i < 32; ++i) s.note(0.0113 + 0.0001 * i, 40 + i, 0.8f, 0.85);
    } else if (key == "ev-free-rate") {
        // Tempo sync off: free rate 13.7 Hz (a non-integer step length in samples at every rate), UpDown, then a
        // Euclidean 5-of-8 rotated by 1 and a free-rate ramp 13.7 -> 3.1 Hz.
        s.lasting(2.0)
            .param(0.0, G::kArpTempoSyncId, 0.0)
            .param(0.0, G::kArpFreeRateId, freeRateN(13.7))
            .param(0.0, G::kArpModeId, listN(kUpDown, kModeCount))
            .note(0.0731, 55, 0.8f, 1.7)
            .note(0.0743, 59, 0.7f, 1.7)
            .note(0.0757, 62, 0.75f, 1.7)
            .param(0.9503, G::kArpEuclideanEnabledId, 1.0)
            .param(0.9503, G::kArpEuclideanHitsId, listN(5, 33))
            .param(0.9503, G::kArpEuclideanStepsId, listN(8 - 2, 31))
            .param(0.9503, G::kArpEuclideanRotationId, listN(1, 32))
            .ramp(1.0, 1.6, G::kArpFreeRateId, freeRateN(13.7), freeRateN(3.1))
            // Three held notes in UpDown repeat every 2 x (3 - 1) = 4 steps, so the pitch (the centroid) repeats at a
            // quarter of the 13.7 Hz step rate while the level follows the steps.
            .isModulated(13.7, 0.15, 0.9)
            .centroidModulatedAt(13.7 / 4.0);
    } else if (key == "audition") {
        // The audition voice as audio: saw, decay 2000 ms, volume 0.5; a waveform switch to square between two notes.
        // Each pitch window lies inside ONE sounding arp note (BR-202): gate 100 %, Retrigger Note and note value 1/4,
        // so the arp holds one note for 0.5 s instead of re-striking it at 4 Hz. Not 1/1: the first step of a key
        // sounds on the next grid point of the host's musical time, not at the key, so at 120 BPM a 1/1 pattern plays
        // nothing before 2.0 s (key 45 never sounds, and the contract check's first second is silent). Read off the
        // 44.1 kHz / 512 output events: note 45 sounds 0.5-1.0 s (window 0.6-0.95 s), note 52 1.5-2.0 s (1.6-1.95 s).
        s.lasting(2.5)
            .param(0.0, G::kArpNoteValueId, listN(13, kNoteValueCount))
            .param(0.0, G::kArpGateLengthId, gateN(100.0))
            .param(0.0, G::kArpRetriggerId, listN(1, 3))
            .param(0.0, G::kAuditionWaveformId, listN(1, 3))
            .param(0.0, G::kAuditionDecayId, auditionDecayN(2000.0))
            .param(0.0, G::kAuditionVolumeId, 0.5)
            .note(0.05, 45, 0.8f, 1.2)
            .param(1.3011, G::kAuditionWaveformId, 1.0)
            .note(1.4, 52, 0.8f, 0.8)
            .pitchWindow(0.6, 0.95, hz(45))
            .pitchWindow(1.6, 1.95, hz(52));
    } else if (key == "retrigger-128") {
        // BR-079: 128 BPM, Retrigger Beat, 1/16, swing 50 %: a beat is 20671.875 samples at 44.1 kHz, the bar line a
        // few samples short per bar; four bars, a triad held from 0.0513 s.
        s.lasting(8.0)
            .startTempo(128.0)
            .param(0.0, G::kArpRetriggerId, 1.0)  // Beat
            .param(0.0, G::kArpNoteValueId, listN(7, kNoteValueCount))
            .param(0.0, G::kArpSwingId, swingN(50.0))
            .note(0.0513, 60, 0.8f, 7.6)
            .note(0.0527, 64, 0.7f, 7.6)
            .note(0.0541, 67, 0.75f, 7.6);
    } else if (key == "strum-140") {
        // 140 BPM, Chord mode on 1/8 with a 100 ms strum (the parameter is 0..100 ms as value * 100), a 5-note chord.
        s.lasting(3.8)
            .startTempo(140.0)
            .param(0.0, G::kArpModeId, listN(kChord, kModeCount))
            .param(0.0, G::kArpNoteValueId, listN(10, kNoteValueCount))
            .param(0.0, G::kArpStrumTimeId, 1.0)
            .note(0.0731, 48, 0.8f, 3.4)
            .note(0.0743, 55, 0.7f, 3.4)
            .note(0.0757, 60, 0.75f, 3.4)
            .note(0.0769, 64, 0.65f, 3.4)
            .note(0.0781, 67, 0.9f, 3.4);
    } else {
        FAIL("unknown scenario " << key);
    }
    startAuditionFromDefaults(s);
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

const std::vector<std::string> kAllKeys = {"default",         "automation",   "dense-events",  "transport",
                                           "sequencer",       "ev-modes",     "ev-groove",     "ev-echoes",
                                           "ev-chord-change", "ev-cap",       "ev-free-rate",  "audition",
                                           "retrigger-128",   "strum-140"};

}  // namespace

// One TEST_CASE per line (Catch2 names its functions by line). `name` is the case name of every baseline key.
#define BR_CASE(name, tags, ...)                                       \
    TEST_CASE("Gradus_BlockRate_" name, "[block-rate][gradus]" tags) { \
        const std::string caseName = "Gradus_BlockRate_" name;        \
        __VA_ARGS__;                                                   \
    }

// The hidden reference fingerprint: every scenario and every factory preset at 44.1 kHz / 512.
TEST_CASE("Gradus_BlockRate_ReferenceFingerprint", "[.][block-rate][fingerprint]") {
    const Hooks hooks = makeHooks();
    std::vector<T::ProbeScenario> all = scenarios(kAllKeys);
    for (auto& p : T::factoryPresetScenarios(hooks, 0, 1)) all.push_back(std::move(p));
    T::writeReferenceFingerprint(hooks, all);
}

// ---- block-null (B1): every block plan against 512; events at their sample offsets ----
BR_CASE("Null_default_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"default"}, {0, 2}))
BR_CASE("Null_default_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"default"}, {1, 2}))
BR_CASE("Null_automation_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {0, 3}))
BR_CASE("Null_automation_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {1, 3}))
BR_CASE("Null_automation_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {2, 3}))
BR_CASE("Null_dense-events_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {0, 2}))
BR_CASE("Null_dense-events_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {1, 2}))
BR_CASE("Null_transport_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"transport"}, {0, 3}))
BR_CASE("Null_transport_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"transport"}, {1, 3}))
BR_CASE("Null_transport_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"transport"}, {2, 3}))
BR_CASE("Null_sequencer_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"sequencer"}, {0, 3}))
BR_CASE("Null_sequencer_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"sequencer"}, {1, 3}))
BR_CASE("Null_sequencer_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"sequencer"}, {2, 3}))
BR_CASE("Null_ev-modes_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-modes"}, {0, 2}))
BR_CASE("Null_ev-modes_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-modes"}, {1, 2}))
BR_CASE("Null_ev-groove_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-groove"}, {0, 2}))
BR_CASE("Null_ev-groove_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-groove"}, {1, 2}))
BR_CASE("Null_ev-echoes_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-echoes"}, {0, 2}))
BR_CASE("Null_ev-echoes_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-echoes"}, {1, 2}))
BR_CASE("Null_ev-chord-change_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-chord-change"}, {0, 2}))
BR_CASE("Null_ev-chord-change_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-chord-change"}, {1, 2}))
BR_CASE("Null_ev-cap_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-cap"}, {0, 2}))
BR_CASE("Null_ev-cap_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-cap"}, {1, 2}))
BR_CASE("Null_ev-free-rate_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-free-rate"}, {0, 2}))
BR_CASE("Null_ev-free-rate_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"ev-free-rate"}, {1, 2}))
BR_CASE("Null_audition_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"audition"}, {0, 2}))
BR_CASE("Null_audition_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"audition"}, {1, 2}))
BR_CASE("Null_retrigger-128_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"retrigger-128"}, {0, 2}))
BR_CASE("Null_retrigger-128_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"retrigger-128"}, {1, 2}))
BR_CASE("Null_strum-140_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"strum-140"}, {0, 2}))
BR_CASE("Null_strum-140_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"strum-140"}, {1, 2}))

// ---- event output (B1 for the product): the same events at the same absolute samples, exactly ----
BR_CASE("Events_default_0", "", run(caseName, T::BlockRateCheck::EventOut, {"default"}, {0, 2}))
BR_CASE("Events_default_1", "", run(caseName, T::BlockRateCheck::EventOut, {"default"}, {1, 2}))
BR_CASE("Events_automation_0", "", run(caseName, T::BlockRateCheck::EventOut, {"automation"}, {0, 2}))
BR_CASE("Events_automation_1", "", run(caseName, T::BlockRateCheck::EventOut, {"automation"}, {1, 2}))
BR_CASE("Events_dense-events_0", "", run(caseName, T::BlockRateCheck::EventOut, {"dense-events"}, {0, 2}))
BR_CASE("Events_dense-events_1", "", run(caseName, T::BlockRateCheck::EventOut, {"dense-events"}, {1, 2}))
BR_CASE("Events_transport_0", "", run(caseName, T::BlockRateCheck::EventOut, {"transport"}, {0, 2}))
BR_CASE("Events_transport_1", "", run(caseName, T::BlockRateCheck::EventOut, {"transport"}, {1, 2}))
BR_CASE("Events_sequencer_0", "", run(caseName, T::BlockRateCheck::EventOut, {"sequencer"}, {0, 2}))
BR_CASE("Events_sequencer_1", "", run(caseName, T::BlockRateCheck::EventOut, {"sequencer"}, {1, 2}))
BR_CASE("Events_ev-modes_0", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-modes"}, {0, 2}))
BR_CASE("Events_ev-modes_1", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-modes"}, {1, 2}))
BR_CASE("Events_ev-groove_0", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-groove"}, {0, 2}))
BR_CASE("Events_ev-groove_1", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-groove"}, {1, 2}))
BR_CASE("Events_ev-echoes_0", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-echoes"}, {0, 2}))
BR_CASE("Events_ev-echoes_1", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-echoes"}, {1, 2}))
BR_CASE("Events_ev-chord-change_0", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-chord-change"}, {0, 2}))
BR_CASE("Events_ev-chord-change_1", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-chord-change"}, {1, 2}))
BR_CASE("Events_ev-cap_0", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-cap"}, {0, 2}))
BR_CASE("Events_ev-cap_1", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-cap"}, {1, 2}))
BR_CASE("Events_ev-free-rate_0", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-free-rate"}, {0, 2}))
BR_CASE("Events_ev-free-rate_1", "", run(caseName, T::BlockRateCheck::EventOut, {"ev-free-rate"}, {1, 2}))
BR_CASE("Events_audition_0", "", run(caseName, T::BlockRateCheck::EventOut, {"audition"}, {0, 2}))
BR_CASE("Events_audition_1", "", run(caseName, T::BlockRateCheck::EventOut, {"audition"}, {1, 2}))
BR_CASE("Events_retrigger-128_0", "", run(caseName, T::BlockRateCheck::EventOut, {"retrigger-128"}, {0, 2}))
BR_CASE("Events_retrigger-128_1", "", run(caseName, T::BlockRateCheck::EventOut, {"retrigger-128"}, {1, 2}))
BR_CASE("Events_strum-140_0", "", run(caseName, T::BlockRateCheck::EventOut, {"strum-140"}, {0, 2}))
BR_CASE("Events_strum-140_1", "", run(caseName, T::BlockRateCheck::EventOut, {"strum-140"}, {1, 2}))

// ---- contract: zero-length blocks, a flush, varying sizes ----
BR_CASE("Contract_default_0", "", run(caseName, T::BlockRateCheck::Contract, {"default"}, {0, 2}))
BR_CASE("Contract_default_1", "", run(caseName, T::BlockRateCheck::Contract, {"default"}, {1, 2}))
BR_CASE("Contract_automation_0", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {0, 2}))
BR_CASE("Contract_automation_1", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {1, 2}))
BR_CASE("Contract_dense-events_0", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {0, 2}))
BR_CASE("Contract_dense-events_1", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {1, 2}))
BR_CASE("Contract_transport_0", "", run(caseName, T::BlockRateCheck::Contract, {"transport"}, {0, 2}))
BR_CASE("Contract_transport_1", "", run(caseName, T::BlockRateCheck::Contract, {"transport"}, {1, 2}))
BR_CASE("Contract_sequencer_0", "", run(caseName, T::BlockRateCheck::Contract, {"sequencer"}, {0, 2}))
BR_CASE("Contract_sequencer_1", "", run(caseName, T::BlockRateCheck::Contract, {"sequencer"}, {1, 2}))
BR_CASE("Contract_ev-modes_0", "", run(caseName, T::BlockRateCheck::Contract, {"ev-modes"}, {0, 2}))
BR_CASE("Contract_ev-modes_1", "", run(caseName, T::BlockRateCheck::Contract, {"ev-modes"}, {1, 2}))
BR_CASE("Contract_ev-groove_0", "", run(caseName, T::BlockRateCheck::Contract, {"ev-groove"}, {0, 2}))
BR_CASE("Contract_ev-groove_1", "", run(caseName, T::BlockRateCheck::Contract, {"ev-groove"}, {1, 2}))
BR_CASE("Contract_ev-echoes_0", "", run(caseName, T::BlockRateCheck::Contract, {"ev-echoes"}, {0, 2}))
BR_CASE("Contract_ev-echoes_1", "", run(caseName, T::BlockRateCheck::Contract, {"ev-echoes"}, {1, 2}))
BR_CASE("Contract_ev-chord-change_0", "", run(caseName, T::BlockRateCheck::Contract, {"ev-chord-change"}, {0, 2}))
BR_CASE("Contract_ev-chord-change_1", "", run(caseName, T::BlockRateCheck::Contract, {"ev-chord-change"}, {1, 2}))
BR_CASE("Contract_ev-cap_0", "", run(caseName, T::BlockRateCheck::Contract, {"ev-cap"}, {0, 2}))
BR_CASE("Contract_ev-cap_1", "", run(caseName, T::BlockRateCheck::Contract, {"ev-cap"}, {1, 2}))
BR_CASE("Contract_ev-free-rate_0", "", run(caseName, T::BlockRateCheck::Contract, {"ev-free-rate"}, {0, 2}))
BR_CASE("Contract_ev-free-rate_1", "", run(caseName, T::BlockRateCheck::Contract, {"ev-free-rate"}, {1, 2}))
BR_CASE("Contract_audition_0", "", run(caseName, T::BlockRateCheck::Contract, {"audition"}, {0, 2}))
BR_CASE("Contract_audition_1", "", run(caseName, T::BlockRateCheck::Contract, {"audition"}, {1, 2}))
BR_CASE("Contract_retrigger-128_0", "", run(caseName, T::BlockRateCheck::Contract, {"retrigger-128"}, {0, 2}))
BR_CASE("Contract_retrigger-128_1", "", run(caseName, T::BlockRateCheck::Contract, {"retrigger-128"}, {1, 2}))
BR_CASE("Contract_strum-140_0", "", run(caseName, T::BlockRateCheck::Contract, {"strum-140"}, {0, 2}))
BR_CASE("Contract_strum-140_1", "", run(caseName, T::BlockRateCheck::Contract, {"strum-140"}, {1, 2}))

// ---- live re-configuration and state ----
BR_CASE("Reconfigure_default", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"default"}))
BR_CASE("Reconfigure_automation", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"automation"}))
BR_CASE("Reconfigure_dense-events", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"dense-events"}))
BR_CASE("Reconfigure_transport", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"transport"}))
BR_CASE("Reconfigure_sequencer", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"sequencer"}))
BR_CASE("Reconfigure_ev-modes", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"ev-modes"}))
BR_CASE("Reconfigure_ev-groove", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"ev-groove"}))
BR_CASE("Reconfigure_ev-echoes", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"ev-echoes"}))
BR_CASE("Reconfigure_ev-chord-change", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"ev-chord-change"}))
BR_CASE("Reconfigure_ev-cap", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"ev-cap"}))
BR_CASE("Reconfigure_ev-free-rate", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"ev-free-rate"}))
BR_CASE("Reconfigure_audition", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"audition"}))
BR_CASE("Reconfigure_retrigger-128", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"retrigger-128"}))
BR_CASE("Reconfigure_strum-140", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"strum-140"}))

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
BR_CASE("Rate_sequencer_48k", "", run(caseName, T::BlockRateCheck::Rate, {"sequencer"}, {0, 5}))
BR_CASE("Rate_sequencer_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sequencer"}, {1, 5}))
BR_CASE("Rate_sequencer_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sequencer"}, {2, 5}))
BR_CASE("Rate_sequencer_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sequencer"}, {3, 5}))
BR_CASE("Rate_sequencer_192k", "", run(caseName, T::BlockRateCheck::Rate, {"sequencer"}, {4, 5}))
BR_CASE("Rate_ev-modes_48k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-modes"}, {0, 5}))
BR_CASE("Rate_ev-modes_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-modes"}, {1, 5}))
BR_CASE("Rate_ev-modes_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-modes"}, {2, 5}))
BR_CASE("Rate_ev-modes_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-modes"}, {3, 5}))
BR_CASE("Rate_ev-modes_192k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-modes"}, {4, 5}))
BR_CASE("Rate_ev-groove_48k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-groove"}, {0, 5}))
BR_CASE("Rate_ev-groove_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-groove"}, {1, 5}))
BR_CASE("Rate_ev-groove_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-groove"}, {2, 5}))
BR_CASE("Rate_ev-groove_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-groove"}, {3, 5}))
BR_CASE("Rate_ev-groove_192k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-groove"}, {4, 5}))
BR_CASE("Rate_ev-echoes_48k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-echoes"}, {0, 5}))
BR_CASE("Rate_ev-echoes_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-echoes"}, {1, 5}))
BR_CASE("Rate_ev-echoes_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-echoes"}, {2, 5}))
BR_CASE("Rate_ev-echoes_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-echoes"}, {3, 5}))
BR_CASE("Rate_ev-echoes_192k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-echoes"}, {4, 5}))
BR_CASE("Rate_ev-chord-change_48k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-chord-change"}, {0, 5}))
BR_CASE("Rate_ev-chord-change_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-chord-change"}, {1, 5}))
BR_CASE("Rate_ev-chord-change_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-chord-change"}, {2, 5}))
BR_CASE("Rate_ev-chord-change_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-chord-change"}, {3, 5}))
BR_CASE("Rate_ev-chord-change_192k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-chord-change"}, {4, 5}))
BR_CASE("Rate_ev-cap_48k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-cap"}, {0, 5}))
BR_CASE("Rate_ev-cap_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-cap"}, {1, 5}))
BR_CASE("Rate_ev-cap_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-cap"}, {2, 5}))
BR_CASE("Rate_ev-cap_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-cap"}, {3, 5}))
BR_CASE("Rate_ev-cap_192k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-cap"}, {4, 5}))
BR_CASE("Rate_ev-free-rate_48k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-free-rate"}, {0, 5}))
BR_CASE("Rate_ev-free-rate_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-free-rate"}, {1, 5}))
BR_CASE("Rate_ev-free-rate_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-free-rate"}, {2, 5}))
BR_CASE("Rate_ev-free-rate_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"ev-free-rate"}, {3, 5}))
BR_CASE("Rate_ev-free-rate_192k", "", run(caseName, T::BlockRateCheck::Rate, {"ev-free-rate"}, {4, 5}))
BR_CASE("Rate_audition_48k", "", run(caseName, T::BlockRateCheck::Rate, {"audition"}, {0, 5}))
BR_CASE("Rate_audition_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"audition"}, {1, 5}))
BR_CASE("Rate_audition_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"audition"}, {2, 5}))
BR_CASE("Rate_audition_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"audition"}, {3, 5}))
BR_CASE("Rate_audition_192k", "", run(caseName, T::BlockRateCheck::Rate, {"audition"}, {4, 5}))
BR_CASE("Rate_retrigger-128_48k", "", run(caseName, T::BlockRateCheck::Rate, {"retrigger-128"}, {0, 5}))
BR_CASE("Rate_retrigger-128_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"retrigger-128"}, {1, 5}))
BR_CASE("Rate_retrigger-128_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"retrigger-128"}, {2, 5}))
BR_CASE("Rate_retrigger-128_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"retrigger-128"}, {3, 5}))
BR_CASE("Rate_retrigger-128_192k", "", run(caseName, T::BlockRateCheck::Rate, {"retrigger-128"}, {4, 5}))
BR_CASE("Rate_strum-140_48k", "", run(caseName, T::BlockRateCheck::Rate, {"strum-140"}, {0, 5}))
BR_CASE("Rate_strum-140_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"strum-140"}, {1, 5}))
BR_CASE("Rate_strum-140_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"strum-140"}, {2, 5}))
BR_CASE("Rate_strum-140_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"strum-140"}, {3, 5}))
BR_CASE("Rate_strum-140_192k", "", run(caseName, T::BlockRateCheck::Rate, {"strum-140"}, {4, 5}))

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
BR_CASE("Presets_Events_0", "[long]", runPresets(caseName, T::BlockRateCheck::EventOut, 0, 4))
BR_CASE("Presets_Events_1", "[long]", runPresets(caseName, T::BlockRateCheck::EventOut, 1, 4))
BR_CASE("Presets_Events_2", "[long]", runPresets(caseName, T::BlockRateCheck::EventOut, 2, 4))
BR_CASE("Presets_Events_3", "[long]", runPresets(caseName, T::BlockRateCheck::EventOut, 3, 4))
BR_CASE("Presets_State", "", runPresets(caseName, T::BlockRateCheck::ReconfigureState, 0, 1))

// ---- the automation class of every registered parameter (design 2.7, 5.1; T3.23) ----
// Processor::policyOf against the controller's registration: stepCount > 0 is Discrete (Dice, MIDI panic: Trigger), stepCount 0
// Continuous. What the host sends a MIDI controller to acts at the sample of the message, never on the cell.
// No ID keeps the migration policy BlockStart, and none is classed Discrete to keep a test green.
TEST_CASE("Gradus_BlockRate_PolicyFollowsStepCount", "[block-rate][gradus][params]") {
    using Krate::Plugins::AutomationPolicy;
    G::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    const Steinberg::int32 count = controller.getParameterCount();
    REQUIRE(count > 0);
    std::set<ParamID> midiTargets;
    for (Steinberg::Vst::CtrlNumber cc = 0; cc < Steinberg::Vst::kCountCtrlNumber; ++cc) {
        ParamID id = 0;
        if (controller.getMidiControllerAssignment(0, 0, cc, id) == Steinberg::kResultOk) midiTargets.insert(id);
    }
    int discrete = 0;
    int continuous = 0;
    int trigger = 0;
    for (Steinberg::int32 i = 0; i < count; ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        const AutomationPolicy policy = G::Processor::policyOf(info.id);
        INFO("parameter " << info.id << ", stepCount " << info.stepCount << ", policy " << static_cast<int>(policy));
        if (info.id == G::kArpDiceTriggerId || info.id == G::kMidiPanicId) {
            CHECK(policy == AutomationPolicy::Trigger);
            ++trigger;
        } else if (midiTargets.contains(info.id)) {
            CHECK((policy == AutomationPolicy::Discrete || policy == AutomationPolicy::Trigger ||
                   policy == AutomationPolicy::Pedal));
        } else if (info.stepCount > 0) {
            CHECK(policy == AutomationPolicy::Discrete);
            ++discrete;
        } else {
            CHECK(policy == AutomationPolicy::Continuous);
            ++continuous;
        }
    }
    CHECK(discrete > 0);
    CHECK(continuous > 0);
    CHECK(trigger == 2);
    controller.terminate();
}
