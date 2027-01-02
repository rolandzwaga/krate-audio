#pragma once

// ==============================================================================
// ArpeggiatorParams: Atomic parameter storage for the arpeggiator (FR-004)
// ==============================================================================
// Follows trance_gate_params.h pattern exactly.
// Struct + 6 inline functions for parameter handling.
// ==============================================================================

#include "plugin_ids.h"
#include "parameters/note_value_ui.h"
#include "parameters/dropdown_mappings.h"
#include "controller/parameter_helpers.h"

// Shared arp save serialization (Gradus + Ruinae), from plugins/shared/src.
#include "parameters/arp_params_common.h"

#include <krate/dsp/core/note_value.h>

#include <cmath>

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include "../ui/speed_curve_data.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <span>

namespace Gradus {

// =============================================================================
// ArpeggiatorParams: Atomic parameter storage (FR-004)
// =============================================================================
// Thread-safe bridge between UI/host thread (writes normalized values via
// processParameterChanges) and the audio thread (reads plain values in
// applyParamsToEngine).

// Arp operating mode: determines how arp interacts with MIDI and mod engine
// Unscoped on purpose: the modes are compared with and stored as plain ints (parameter values).
enum ArpOperatingMode : std::uint8_t {  // NOLINT(cppcoreguidelines-use-enum-class)
    kArpOff = 0,      // Arp disabled, MIDI goes direct to engine
    kArpMIDI = 1,     // Arp enabled, events dispatched to engine (classic behavior)
    kArpMod = 2,      // Arp runs as modulation source only, MIDI goes direct to engine
    kArpMIDIMod = 3   // Arp dispatches notes AND outputs pitch as mod source
};

// Per-lane speed multiplier values (fixed discrete set), shared with Ruinae.
using Krate::Shared::kLaneSpeedValues;
using Krate::Shared::kLaneSpeedCount;
using Krate::Shared::kLaneSpeedDefault;

/// Maximum speed-curve control points the state stream carries per lane.
/// The reader has always clamped to this; the writer must honour the same
/// bound or the point count and the point payload disagree and every
/// subsequent field in the stream shifts.
static constexpr int kMaxSpeedCurvePoints = 64;

/// @brief Snap a stored lane-speed multiplier to its normalized dropdown
/// position (the lane speed control is StringList-style, not continuous).
///
/// Single home for what used to be three near-identical copies of this loop in
/// the load paths, which had drifted on their (dead) search seeds -- 99.0f vs
/// 999.0f, literal 3 vs kLaneSpeedDefault -- and on whether they clamped first.
/// Clamping is behaviour-neutral here: an out-of-range value snaps to the same
/// extreme entry with or without it, and clamping makes the seed provably
/// unreachable.
[[nodiscard]] inline double speedValueToNormalized(float speed) noexcept
{
    const float clamped = std::clamp(speed, kLaneSpeedValues[0],
                                     kLaneSpeedValues[kLaneSpeedCount - 1]);
    int bestIdx = kLaneSpeedDefault;
    float bestDist = std::abs(kLaneSpeedValues[0] - clamped);
    bestIdx = 0;
    for (int i = 1; i < kLaneSpeedCount; ++i) {
        const float dist = std::abs(kLaneSpeedValues[i] - clamped);
        if (dist < bestDist) { bestDist = dist; bestIdx = i; }
    }
    return static_cast<double>(bestIdx) / static_cast<double>(kLaneSpeedCount - 1);
}

/// The lane speed a parameter holds for a stored `speed`: what the lane speed
/// handlers store for speedValueToNormalized(speed). setState snaps a loaded
/// speed to it, so the processor holds the value the controller's mirror of the
/// load can send (R-206).
[[nodiscard]] inline float snapLaneSpeed(float speed) noexcept
{
    const auto idx = static_cast<int>(
        std::lround(speedValueToNormalized(speed) * (kLaneSpeedCount - 1)));
    return kLaneSpeedValues[std::clamp(idx, 0, kLaneSpeedCount - 1)];
}

/// Ratchet Shuffle positions: Even, Triplet, Dotted (percent).
inline constexpr float kRatchetShuffleValues[3] = {50.0f, 66.6667f, 75.0f};

/// Gradus's names for the shared arp templates in arp_params_common.h.
struct ArpSharedScope {
    using enum ParameterIds;
    static constexpr const std::array<int, 16>& kScaleDisplayOrder = kArpScaleDisplayOrder;
};

/// Gradus's side of the deliberate differences in the shared arp ID span:
/// 12 arp modes and the 3-position Ratchet Shuffle.
inline constexpr Krate::Shared::ArpSharedParamConfig kArpSharedConfig{
    .modeCount = 12,
    .ratchetSwingPositions = kRatchetShuffleValues,
    .ratchetSwingPositionCount = 3};

/// Position (0-2) of the Ratchet Shuffle entry nearest a stored percentage.
/// Old presets store any value in 50-75 %; the parameter has three positions.
[[nodiscard]] inline int ratchetShuffleIndex(float percent) noexcept
{
    const float clamped = std::clamp(percent, 50.0f, 75.0f);
    if (clamped < 58.33f) return 0;  // < midpoint between 50 and 66.67
    if (clamped < 70.83f) return 1;  // < midpoint between 66.67 and 75
    return 2;
}

struct ArpeggiatorParams {
    // Base arp params (Phase 3)
    std::atomic<int>   operatingMode{kArpOff};  // ArpOperatingMode (0-3)
    std::atomic<int>   mode{0};              // 0=Up..9=Chord
    std::atomic<int>   octaveRange{1};       // 1-4
    std::atomic<int>   octaveMode{0};        // 0=Sequential, 1=Interleaved
    std::atomic<bool>  tempoSync{true};
    std::atomic<int>   noteValue{Parameters::kNoteValueDefaultIndex}; // index 10 = 1/8 note
    std::atomic<float> freeRate{4.0f};       // 0.5-50 Hz
    std::atomic<float> gateLength{80.0f};    // 1-200%
    std::atomic<float> swing{0.0f};          // 0-75%
    std::atomic<int>   latchMode{0};         // 0=Off, 1=Hold, 2=Add
    std::atomic<int>   retrigger{0};         // 0=Off, 1=Note, 2=Beat

    // Velocity lane (072-independent-lanes, US1)
    std::atomic<int>   velocityLaneLength{16};  // 1-32
    std::array<std::atomic<float>, 32> velocityLaneSteps{};

    // Gate lane (072-independent-lanes, US2)
    std::atomic<int>   gateLaneLength{16};      // 1-32
    std::array<std::atomic<float>, 32> gateLaneSteps{};

    // Pitch lane (072-independent-lanes, US3)
    std::atomic<int>   pitchLaneLength{16};     // 1-32
    std::array<std::atomic<int>, 32> pitchLaneSteps{};  // -24 to +24 (int for lock-free guarantee)

    // --- Modifier Lane (073-per-step-mods) ---
    std::atomic<int>   modifierLaneLength{16};     // 1-32
    std::array<std::atomic<int>, 32> modifierLaneSteps{};  // uint8_t bitmask stored as int (lock-free)

    // Modifier configuration
    std::atomic<int>   accentVelocity{30};         // 0-127
    std::atomic<float> slideTime{60.0f};           // 0-500 ms

    // --- Ratchet Lane (074-ratcheting) ---
    std::atomic<int>   ratchetLaneLength{16};      // 1-32
    std::array<std::atomic<int>, 32> ratchetLaneSteps{};  // 1-4 (int for lock-free guarantee)

    // --- Euclidean Timing (075-euclidean-timing) ---
    std::atomic<bool> euclideanEnabled{false};    // default off
    std::atomic<int>  euclideanHits{4};           // default 4
    std::atomic<int>  euclideanSteps{8};          // default 8
    std::atomic<int>  euclideanRotation{0};       // default 0

    // --- Condition Lane (076-conditional-trigs) ---
    std::atomic<int>   conditionLaneLength{16};      // 1-32
    std::array<std::atomic<int>, 32> conditionLaneSteps{};  // 0-17 (TrigCondition, int for lock-free)
    std::atomic<bool>  fillToggle{false};            // Fill mode toggle

    // --- Spice/Dice & Humanize (077-spice-dice-humanize) ---
    std::atomic<float> spice{0.0f};
    std::atomic<bool>  diceTrigger{false};
    std::atomic<float> humanize{0.0f};

    // --- Ratchet Swing (078-ratchet-swing) ---
    std::atomic<float> ratchetSwing{50.0f};    // 50-75%

    // --- Scale Mode (084-arp-scale-mode) ---
    std::atomic<int>  scaleType{8};               // ScaleType enum value (0-15, default 8 = Chromatic)
    std::atomic<int>  rootNote{0};                // 0=C, 1=C#, ..., 11=B (default 0 = C)
    std::atomic<bool> scaleQuantizeInput{false};  // Snap incoming notes to scale (default OFF)

    // --- MIDI Output ---
    std::atomic<bool> midiOut{false};              // Output arp notes as MIDI (default OFF)

    // --- Chord Lane (arp-chord-lane) ---
    std::atomic<int>   chordLaneLength{1};         // 1-32 (default 1)
    std::array<std::atomic<int>, 32> chordLaneSteps{};  // 0-4 (ChordType, int for lock-free)

    // --- Inversion Lane (arp-chord-lane) ---
    std::atomic<int>   inversionLaneLength{1};     // 1-32 (default 1)
    std::array<std::atomic<int>, 32> inversionLaneSteps{};  // 0-3 (InversionType, int for lock-free)

    // --- Voicing Mode (arp-chord-lane) ---
    std::atomic<int>   voicingMode{0};             // 0-3 (VoicingMode, default 0=Close)

    // --- Per-Lane Speed Multipliers ---
    std::atomic<float> velocityLaneSpeed{1.0f};
    std::atomic<float> gateLaneSpeed{1.0f};
    std::atomic<float> pitchLaneSpeed{1.0f};
    std::atomic<float> modifierLaneSpeed{1.0f};
    std::atomic<float> ratchetLaneSpeed{1.0f};
    std::atomic<float> conditionLaneSpeed{1.0f};
    std::atomic<float> chordLaneSpeed{1.0f};
    std::atomic<float> inversionLaneSpeed{1.0f};

    // --- v1.5 Features ---
    // Ratchet velocity decay (0-100%, 0 = flat, 100 = rapid exponential falloff)
    std::atomic<float> ratchetDecay{0.0f};

    // Strum mode for chords
    std::atomic<float> strumTime{0.0f};       // 0-100ms
    std::atomic<int>   strumDirection{0};     // 0=Up, 1=Down, 2=Random, 3=Alternate

    // Per-lane swing (0-75%, mirrors per-lane speed)
    std::atomic<float> velocityLaneSwing{0.0f};
    std::atomic<float> gateLaneSwing{0.0f};
    std::atomic<float> pitchLaneSwing{0.0f};
    std::atomic<float> modifierLaneSwing{0.0f};
    std::atomic<float> ratchetLaneSwing{0.0f};
    std::atomic<float> conditionLaneSwing{0.0f};
    std::atomic<float> chordLaneSwing{0.0f};
    std::atomic<float> inversionLaneSwing{0.0f};

    // --- v1.5 Part 2 ---
    std::atomic<int>   velocityCurveType{0};     // 0=Linear, 1=Exp, 2=Log, 3=S
    std::atomic<float> velocityCurveAmount{0.0f}; // 0-100%
    std::atomic<int>   transpose{0};             // -24 to +24 semitones (scale-quantized)

    // Per-lane length jitter (0-4 steps)
    std::atomic<int>   velocityLaneJitter{0};
    std::atomic<int>   gateLaneJitter{0};
    std::atomic<int>   pitchLaneJitter{0};
    std::atomic<int>   modifierLaneJitter{0};
    std::atomic<int>   ratchetLaneJitter{0};
    std::atomic<int>   conditionLaneJitter{0};
    std::atomic<int>   chordLaneJitter{0};
    std::atomic<int>   inversionLaneJitter{0};

    // --- v1.5 Part 3: Note Range Mapping (global) ---
    std::atomic<int>   rangeLow{0};     // MIDI 0-127, default 0 (no low clamp)
    std::atomic<int>   rangeHigh{127};  // MIDI 0-127, default 127 (no high clamp)
    std::atomic<int>   rangeMode{1};    // 0=Wrap, 1=Clamp, 2=Skip (default Clamp)

    // --- v1.5 Part 3: Step Pinning ---
    std::atomic<int>   pinNote{60};   // MIDI 0-127, default C4
    std::array<std::atomic<int>, 32> pinFlags{};  // 0/1 per step

    // --- Markov Chain Mode ---
    std::atomic<int>   markovPreset{0};  // 0=Uniform..4=Classical, 5=Custom
    // 7x7 row-major matrix. Each cell is 0.0-1.0. Rows are auto-normalized at
    // sample time in NoteSelector::advanceMarkov, so users can edit freely.
    std::array<std::atomic<float>, 49> markovMatrix{};

    // --- Per-Lane Speed Curve Depth ---
    std::atomic<float> velocityLaneSpeedCurveDepth{0.5f};
    std::atomic<float> gateLaneSpeedCurveDepth{0.5f};
    std::atomic<float> pitchLaneSpeedCurveDepth{0.5f};
    std::atomic<float> modifierLaneSpeedCurveDepth{0.5f};
    std::atomic<float> ratchetLaneSpeedCurveDepth{0.5f};
    std::atomic<float> conditionLaneSpeedCurveDepth{0.5f};
    std::atomic<float> chordLaneSpeedCurveDepth{0.5f};
    std::atomic<float> inversionLaneSpeedCurveDepth{0.5f};

    // --- MIDI Delay Lane ---
    std::atomic<int>   midiDelayLaneLength{16};     // 1-32
    std::array<std::atomic<int>, 32> midiDelayTimeModeSteps{};    // 0=Free, 1=Synced (default Synced)
    std::array<std::atomic<float>, 32> midiDelayTimeSteps{};      // Free: 10-2000ms, Synced: note value idx 0-29
    std::array<std::atomic<int>, 32> midiDelayFeedbackSteps{};    // 0-16 repeats (default 0 = off)
    std::array<std::atomic<float>, 32> midiDelayVelDecaySteps{};  // 0-100% (default 50%)
    std::array<std::atomic<int>, 32> midiDelayPitchShiftSteps{};  // -24..+24 semitones (default 0)
    std::array<std::atomic<float>, 32> midiDelayGateScaleSteps{}; // 10-200% (default 100%)
    std::array<std::atomic<int>, 32> midiDelayActiveSteps{};      // 0=inactive, 1=active (default 0)

    // MIDI delay lane metadata
    std::atomic<float> midiDelayLaneSpeed{1.0f};
    std::atomic<float> midiDelayLaneSwing{0.0f};
    std::atomic<int>   midiDelayLaneJitter{0};
    std::atomic<float> midiDelayLaneSpeedCurveDepth{0.5f};

    // --- Sequencer Note Lane (spec 142: piano-roll-sequencer) ---
    // Storage for the new top-level source toggle + the 10th lane that hosts
    // the piano-roll-driven pattern. See contracts/param-ids.md and
    // data-model.md Entity 2 for the defaults.
    std::atomic<int>   sourceMode{0};               // 0=Live, 1=Sequencer
    std::atomic<int>   seqNoteLaneLength{16};       // 1-32
    std::array<std::atomic<int>, 32> seqNoteLanePitches{};    // 0-127, default 60
    std::array<std::atomic<int>, 32> seqNoteLaneRestFlags{};  // 0/1, default 1 (rest)
    std::atomic<float> seqNoteLaneSpeed{1.0f};      // 0.25..4.0 (snapped)
    std::atomic<float> seqNoteLaneSwing{0.0f};      // 0..75 %
    std::atomic<int>   seqNoteLaneJitter{0};        // 0..4 steps
    std::atomic<float> seqNoteLaneSpeedCurveDepth{0.0f};  // 0..1

    /// The seed of the instance's random choices (ArpeggiatorCore::setRandomSeed), saved with the project; 0: the choices
    /// every instance made before it had one (GRA-066).
    std::atomic<std::uint32_t> randomSeed{0};

    // Per-lane speed curve data (serialized in state, not automatable).
    // Protected by speedCurveMutex_ for thread-safe access during
    // save/load (audio thread) and IMessage handling (message thread).
    mutable std::mutex speedCurveMutex_;
    std::array<SpeedCurveData, kSpeedCurveLaneCount> speedCurves;

    // Baked curve tables + enabled flags. Written by IMessage notify() on the
    // message thread, consumed by applyParamsToEngine on the audio thread.
    // Uses ArpeggiatorCore's staging buffer pattern (atomic dirty flags).
    // Also updated directly by the processor from speedCurves[] on state load.
    std::array<std::atomic<bool>, kSpeedCurveLaneCount> speedCurveEnabledFlags{};

    ArpeggiatorParams() {
        for (auto& step : velocityLaneSteps) {
            step.store(1.0f, std::memory_order_relaxed);
        }
        for (auto& step : gateLaneSteps) {
            step.store(1.0f, std::memory_order_relaxed);
        }
        // pitchLaneSteps default to 0 via value-initialization -- correct identity for pitch
        // modifierLaneSteps default to 1 (kStepActive) -- active, no modifiers
        for (auto& step : modifierLaneSteps) {
            step.store(1, std::memory_order_relaxed);  // kStepActive = 0x01
        }
        // ratchetLaneSteps default to 1 (no ratcheting) -- 074-ratcheting (FR-031)
        for (auto& step : ratchetLaneSteps) {
            step.store(1, std::memory_order_relaxed);
        }
        // conditionLaneSteps default to 0 (TrigCondition::Always) via value-initialization -- correct

        // Markov: initialize matrix to Uniform (1/7 per cell)
        constexpr float kUniformCell = 1.0f / 7.0f;
        for (auto& cell : markovMatrix) {
            cell.store(kUniformCell, std::memory_order_relaxed);
        }

        // MIDI delay lane defaults
        for (auto& step : midiDelayTimeModeSteps) {
            step.store(1, std::memory_order_relaxed);  // 1 = Synced
        }
        for (auto& step : midiDelayTimeSteps) {
            step.store(10.0f / 29.0f, std::memory_order_relaxed);  // Normalized: 10/29 ≈ 0.345 → index 10 (1/8 note)
        }
        // midiDelayFeedbackSteps default to 3 repeats
        for (auto& step : midiDelayFeedbackSteps) {
            step.store(3, std::memory_order_relaxed);
        }
        // midiDelayActiveSteps default to 0 (inactive) via value-initialization
        for (auto& step : midiDelayVelDecaySteps) {
            step.store(0.5f, std::memory_order_relaxed);  // 50% decay
        }
        // midiDelayPitchShiftSteps default to 0 via value-initialization
        for (auto& step : midiDelayGateScaleSteps) {
            step.store(1.0f, std::memory_order_relaxed);  // 100% gate scaling
        }

        // --- Sequencer Note Lane defaults (spec 142, data-model.md Entity 2) ---
        // Pitches default to MIDI 60 (C4) so an empty pattern produces a
        // recognizable note when rests are cleared.
        for (auto& step : seqNoteLanePitches) {
            step.store(60, std::memory_order_relaxed);
        }
        // Rest flags default to 1 (rest). An untouched pattern emits no notes,
        // which is the safe default for backward-compatible v2 preset loads.
        for (auto& step : seqNoteLaneRestFlags) {
            step.store(1, std::memory_order_relaxed);
        }
    }
};

// =============================================================================
// handleArpParamChange: Denormalize VST 0-1 -> plain values (FR-005)
// =============================================================================
// Called on audio thread from processParameterChanges().
// Must match ranges in registerArpParams() exactly.

inline void handleArpParamChange(
    ArpeggiatorParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue value)
{
    // The span shared with Ruinae (3000-3387) is handled once, in plugins/shared.
    if (Krate::Shared::handleArpParamChangeShared<ArpSharedScope>(params, id, value, kArpSharedConfig)) {
        return;
    }

    // Gradus-only IDs
    // v1.5: Ratchet Decay (0-100%)
    if (id == kArpRatchetDecayId) {
        params.ratchetDecay.store(
            std::clamp(static_cast<float>(value * 100.0), 0.0f, 100.0f),
            std::memory_order_relaxed);
    }
    // v1.5: Strum Time (0-100ms)
    else if (id == kArpStrumTimeId) {
        params.strumTime.store(
            std::clamp(static_cast<float>(value * 100.0), 0.0f, 100.0f),
            std::memory_order_relaxed);
    }
    // v1.5: Strum Direction (0-3)
    else if (id == kArpStrumDirectionId) {
        params.strumDirection.store(
            std::clamp(static_cast<int>(std::round(value * 3.0)), 0, 3),
            std::memory_order_relaxed);
    }
    // v1.5: Per-lane swing (3391-3398)
    else if (id >= kArpVelocityLaneSwingId && id <= kArpInversionLaneSwingId) {
        float swing = std::clamp(static_cast<float>(value * 75.0), 0.0f, 75.0f);
        switch (id) {
            case kArpVelocityLaneSwingId:  params.velocityLaneSwing.store(swing, std::memory_order_relaxed); break;
            case kArpGateLaneSwingId:      params.gateLaneSwing.store(swing, std::memory_order_relaxed); break;
            case kArpPitchLaneSwingId:     params.pitchLaneSwing.store(swing, std::memory_order_relaxed); break;
            case kArpModifierLaneSwingId:  params.modifierLaneSwing.store(swing, std::memory_order_relaxed); break;
            case kArpRatchetLaneSwingId:   params.ratchetLaneSwing.store(swing, std::memory_order_relaxed); break;
            case kArpConditionLaneSwingId: params.conditionLaneSwing.store(swing, std::memory_order_relaxed); break;
            case kArpChordLaneSwingId:     params.chordLaneSwing.store(swing, std::memory_order_relaxed); break;
            case kArpInversionLaneSwingId: params.inversionLaneSwing.store(swing, std::memory_order_relaxed); break;
            default: break;
        }
    }
    // v1.5 Part 2: Velocity Curve Type (0-3)
    else if (id == kArpVelocityCurveTypeId) {
        params.velocityCurveType.store(
            std::clamp(static_cast<int>(std::round(value * 3.0)), 0, 3),
            std::memory_order_relaxed);
    }
    // v1.5 Part 2: Velocity Curve Amount (0-100%)
    else if (id == kArpVelocityCurveAmountId) {
        params.velocityCurveAmount.store(
            std::clamp(static_cast<float>(value * 100.0), 0.0f, 100.0f),
            std::memory_order_relaxed);
    }
    // v1.5 Part 2: Transpose (-24 to +24)
    else if (id == kArpTransposeId) {
        params.transpose.store(
            std::clamp(static_cast<int>(std::round(value * 48.0 - 24.0)), -24, 24),
            std::memory_order_relaxed);
    }
    // v1.5 Part 3: Note Range Mapping (3410-3412)
    else if (id == kArpRangeLowId) {
        params.rangeLow.store(
            std::clamp(static_cast<int>(std::round(value * 127.0)), 0, 127),
            std::memory_order_relaxed);
    }
    else if (id == kArpRangeHighId) {
        params.rangeHigh.store(
            std::clamp(static_cast<int>(std::round(value * 127.0)), 0, 127),
            std::memory_order_relaxed);
    }
    else if (id == kArpRangeModeId) {
        params.rangeMode.store(
            std::clamp(static_cast<int>(std::round(value * 2.0)), 0, 2),
            std::memory_order_relaxed);
    }
    // v1.5 Part 3: Step Pinning
    else if (id == kArpPinNoteId) {
        params.pinNote.store(
            std::clamp(static_cast<int>(std::round(value * 127.0)), 0, 127),
            std::memory_order_relaxed);
    }
    else if (id >= kArpPinFlagStep0Id && id <= kArpPinFlagStep31Id) {
        int stepIdx = static_cast<int>(id - kArpPinFlagStep0Id);
        params.pinFlags[stepIdx].store(
            value >= 0.5 ? 1 : 0, std::memory_order_relaxed);
    }
    // Markov Chain mode
    else if (id == kArpMarkovPresetId) {
        // StringListParameter: 0-1 -> 0-5 (6 entries, stepCount=5)
        params.markovPreset.store(
            std::clamp(static_cast<int>(std::round(value * 5.0)), 0, 5),
            std::memory_order_relaxed);
    }
    else if (id >= kArpMarkovCell00Id && id <= kArpMarkovCell66Id) {
        int cellIdx = static_cast<int>(id - kArpMarkovCell00Id);
        params.markovMatrix[static_cast<size_t>(cellIdx)].store(
            std::clamp(static_cast<float>(value), 0.0f, 1.0f),
            std::memory_order_relaxed);
    }
    // v1.5 Part 2: Per-lane Length Jitter (3402-3409)
    else if (id >= kArpVelocityLaneJitterId && id <= kArpInversionLaneJitterId) {
        int jitter = std::clamp(static_cast<int>(std::round(value * 4.0)), 0, 4);
        switch (id) {
            case kArpVelocityLaneJitterId:  params.velocityLaneJitter.store(jitter, std::memory_order_relaxed); break;
            case kArpGateLaneJitterId:      params.gateLaneJitter.store(jitter, std::memory_order_relaxed); break;
            case kArpPitchLaneJitterId:     params.pitchLaneJitter.store(jitter, std::memory_order_relaxed); break;
            case kArpModifierLaneJitterId:  params.modifierLaneJitter.store(jitter, std::memory_order_relaxed); break;
            case kArpRatchetLaneJitterId:   params.ratchetLaneJitter.store(jitter, std::memory_order_relaxed); break;
            case kArpConditionLaneJitterId: params.conditionLaneJitter.store(jitter, std::memory_order_relaxed); break;
            case kArpChordLaneJitterId:     params.chordLaneJitter.store(jitter, std::memory_order_relaxed); break;
            case kArpInversionLaneJitterId: params.inversionLaneJitter.store(jitter, std::memory_order_relaxed); break;
            default: break;
        }
    }
    // --- MIDI Delay Lane (3510-3707) ---
    else if (id == kArpMidiDelayLaneLengthId) {
        params.midiDelayLaneLength.store(
            std::clamp(static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32),
            std::memory_order_relaxed);
    }
    else if (id >= kArpMidiDelayTimeModeStep0Id && id <= kArpMidiDelayTimeModeStep31Id) {
        int stepIdx = static_cast<int>(id - kArpMidiDelayTimeModeStep0Id);
        params.midiDelayTimeModeSteps[stepIdx].store(
            value >= 0.5 ? 1 : 0, std::memory_order_relaxed);
    }
    else if (id >= kArpMidiDelayTimeStep0Id && id <= kArpMidiDelayTimeStep31Id) {
        int stepIdx = static_cast<int>(id - kArpMidiDelayTimeStep0Id);
        // Stored raw 0-1 normalized; processor interprets based on time mode:
        // Free: 10 + value * 1990 = 10-2000ms
        // Synced: value * 29 = note value index 0-29
        params.midiDelayTimeSteps[stepIdx].store(
            std::clamp(static_cast<float>(value), 0.0f, 1.0f),
            std::memory_order_relaxed);
    }
    else if (id >= kArpMidiDelayFeedbackStep0Id && id <= kArpMidiDelayFeedbackStep31Id) {
        int stepIdx = static_cast<int>(id - kArpMidiDelayFeedbackStep0Id);
        params.midiDelayFeedbackSteps[stepIdx].store(
            std::clamp(static_cast<int>(std::round(value * 16.0)), 0, 16),
            std::memory_order_relaxed);
    }
    else if (id >= kArpMidiDelayVelDecayStep0Id && id <= kArpMidiDelayVelDecayStep31Id) {
        int stepIdx = static_cast<int>(id - kArpMidiDelayVelDecayStep0Id);
        params.midiDelayVelDecaySteps[stepIdx].store(
            std::clamp(static_cast<float>(value), 0.0f, 1.0f),
            std::memory_order_relaxed);
    }
    else if (id >= kArpMidiDelayPitchShiftStep0Id && id <= kArpMidiDelayPitchShiftStep31Id) {
        int stepIdx = static_cast<int>(id - kArpMidiDelayPitchShiftStep0Id);
        params.midiDelayPitchShiftSteps[stepIdx].store(
            std::clamp(static_cast<int>(std::round(value * 48.0 - 24.0)), -24, 24),
            std::memory_order_relaxed);
    }
    else if (id >= kArpMidiDelayGateScaleStep0Id && id <= kArpMidiDelayGateScaleStep31Id) {
        int stepIdx = static_cast<int>(id - kArpMidiDelayGateScaleStep0Id);
        // 0-1 → 10-200%: value * 190 + 10, stored as fraction: 0.1-2.0
        float scale = std::clamp(static_cast<float>(0.1 + value * 1.9), 0.1f, 2.0f);
        params.midiDelayGateScaleSteps[stepIdx].store(
            scale, std::memory_order_relaxed);
    }
    else if (id >= kArpMidiDelayActiveStep0Id && id <= kArpMidiDelayActiveStep31Id) {
        int stepIdx = static_cast<int>(id - kArpMidiDelayActiveStep0Id);
        params.midiDelayActiveSteps[stepIdx].store(
            value >= 0.5 ? 1 : 0, std::memory_order_relaxed);
    }
    else if (id == kArpMidiDelayLaneSpeedId) {
        int idx = std::clamp(static_cast<int>(std::round(value * (kLaneSpeedCount - 1))),
            0, kLaneSpeedCount - 1);
        params.midiDelayLaneSpeed.store(kLaneSpeedValues[idx], std::memory_order_relaxed);
    }
    else if (id == kArpMidiDelayLaneSwingId) {
        float swing = std::clamp(static_cast<float>(value * 75.0), 0.0f, 75.0f);
        params.midiDelayLaneSwing.store(swing, std::memory_order_relaxed);
    }
    else if (id == kArpMidiDelayLaneJitterId) {
        int jitter = std::clamp(static_cast<int>(std::round(value * 4.0)), 0, 4);
        params.midiDelayLaneJitter.store(jitter, std::memory_order_relaxed);
    }
    else if (id == kArpMidiDelayLaneSpeedCurveDepthId) {
        float depth = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
        params.midiDelayLaneSpeedCurveDepth.store(depth, std::memory_order_relaxed);
    }
    // v1.6: Per-lane Speed Curve Depth (3500-3507)
    else if (id >= kArpVelocityLaneSpeedCurveDepthId &&
             id <= kArpInversionLaneSpeedCurveDepthId) {
        float depth = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
        switch (id) {
            case kArpVelocityLaneSpeedCurveDepthId:  params.velocityLaneSpeedCurveDepth.store(depth, std::memory_order_relaxed); break;
            case kArpGateLaneSpeedCurveDepthId:      params.gateLaneSpeedCurveDepth.store(depth, std::memory_order_relaxed); break;
            case kArpPitchLaneSpeedCurveDepthId:     params.pitchLaneSpeedCurveDepth.store(depth, std::memory_order_relaxed); break;
            case kArpModifierLaneSpeedCurveDepthId:  params.modifierLaneSpeedCurveDepth.store(depth, std::memory_order_relaxed); break;
            case kArpRatchetLaneSpeedCurveDepthId:   params.ratchetLaneSpeedCurveDepth.store(depth, std::memory_order_relaxed); break;
            case kArpConditionLaneSpeedCurveDepthId: params.conditionLaneSpeedCurveDepth.store(depth, std::memory_order_relaxed); break;
            case kArpChordLaneSpeedCurveDepthId:     params.chordLaneSpeedCurveDepth.store(depth, std::memory_order_relaxed); break;
            case kArpInversionLaneSpeedCurveDepthId: params.inversionLaneSpeedCurveDepth.store(depth, std::memory_order_relaxed); break;
            default: break;
        }
    }
    // --- Sequencer Note Lane (3741-3811, spec 142) ---
    // Source mode toggle: StringList (Live=0, Sequencer=1)
    else if (id == kArpSourceModeId) {
        params.sourceMode.store(
            std::clamp(static_cast<int>(std::round(value)), 0, 1),
            std::memory_order_relaxed);
    }
    // Lane length (1-32, stepCount=31)
    else if (id == kArpSequencerNoteLaneLengthId) {
        params.seqNoteLaneLength.store(
            std::clamp(static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32),
            std::memory_order_relaxed);
    }
    // Per-step pitches (3743..3774): 0-127, stepCount=127
    else if (id >= kArpSequencerNoteLaneStep0Id &&
             id <= kArpSequencerNoteLaneStep31Id) {
        int stepIdx = static_cast<int>(id - kArpSequencerNoteLaneStep0Id);
        int pitch = std::clamp(
            static_cast<int>(std::round(value * 127.0)), 0, 127);
        params.seqNoteLanePitches[stepIdx].store(
            pitch, std::memory_order_relaxed);
    }
    // Per-step rest flags (3775..3806): 0/1 toggle
    else if (id >= kArpSequencerNoteLaneRestStep0Id &&
             id <= kArpSequencerNoteLaneRestStep31Id) {
        int stepIdx = static_cast<int>(id - kArpSequencerNoteLaneRestStep0Id);
        params.seqNoteLaneRestFlags[stepIdx].store(
            value >= 0.5 ? 1 : 0, std::memory_order_relaxed);
    }
    // Lane speed (3807): snapped 0.25..4.0x
    else if (id == kArpSequencerNoteLaneSpeedId) {
        int idx = std::clamp(
            static_cast<int>(std::round(value * (kLaneSpeedCount - 1))),
            0, kLaneSpeedCount - 1);
        params.seqNoteLaneSpeed.store(
            kLaneSpeedValues[idx], std::memory_order_relaxed);
    }
    // Lane swing (3808): 0..75 %
    else if (id == kArpSequencerNoteLaneSwingId) {
        float swing = std::clamp(static_cast<float>(value * 75.0), 0.0f, 75.0f);
        params.seqNoteLaneSwing.store(swing, std::memory_order_relaxed);
    }
    // Lane jitter (3809): 0..4 steps
    else if (id == kArpSequencerNoteLaneJitterId) {
        int jitter = std::clamp(
            static_cast<int>(std::round(value * 4.0)), 0, 4);
        params.seqNoteLaneJitter.store(jitter, std::memory_order_relaxed);
    }
    // Lane speed curve depth (3810): 0..1
    else if (id == kArpSequencerNoteLaneSpeedCurveDepthId) {
        float depth = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
        params.seqNoteLaneSpeedCurveDepth.store(
            depth, std::memory_order_relaxed);
    }
    // Playhead (3811): read-only — writes from processParameterChanges
    // are a no-op. The processor writes the playhead by pushing values
    // back through the parameter container, not via this path.
    else if (id == kArpSequencerNoteLanePlayheadId) {
        // intentional no-op (FR-034a contract: playhead is output-only)
    }
}

// =============================================================================
// registerArpParams: Register 11 parameters with host (FR-002)
// =============================================================================
// Called on UI thread from Controller::initialize().
// All parameters have kCanAutomate flag.

inline void registerArpParams(
    Steinberg::Vst::ParameterContainer& parameters)
{
    using namespace Steinberg::Vst;

    // Arp Operating Mode: StringListParameter (4 entries), default 0 (Off). Gradus always runs the arp: hidden, kept for
    // the state it shares with Ruinae (GRA-080).
    auto* operatingMode = createDropdownParameter(
        STR16("Arp Operating Mode"), kArpOperatingModeId,
        {STR16("Off"), STR16("MIDI"), STR16("Mod"), STR16("MIDI+Mod")});
    operatingMode->getInfo().flags = ParameterInfo::kIsList | ParameterInfo::kIsHidden;
    parameters.addParameter(operatingMode);

    // Arp Mode: StringListParameter (12 entries), default 0 (Up)
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Mode"), kArpModeId,
        {STR16("Up"), STR16("Down"), STR16("UpDown"), STR16("DownUp"),
         STR16("Converge"), STR16("Diverge"), STR16("Random"),
         STR16("Walk"), STR16("AsPlayed"), STR16("Chord"),
         STR16("Gravity"), STR16("Markov Chain")}));

    // Arp Octave Range: RangeParameter 1-4, default 1, stepCount 3
    parameters.addParameter(
        new RangeParameter(STR16("Arp Octave Range"), kArpOctaveRangeId,
                          STR16(""), 1, 4, 1, 3,
                          ParameterInfo::kCanAutomate));

    // Arp Octave Mode: StringListParameter (2 entries), default 0 (Sequential)
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Octave Mode"), kArpOctaveModeId,
        {STR16("Sequential"), STR16("Interleaved")}));

    // Arp Tempo Sync: Toggle (0 or 1), default on
    parameters.addParameter(STR16("Arp Tempo Sync"), STR16(""), 1, 1.0,
        ParameterInfo::kCanAutomate, kArpTempoSyncId);

    // Arp Note Value: StringListParameter (21 entries), default index 10 (1/8)
    parameters.addParameter(createNoteValueDropdown(
        STR16("Arp Note Value"), kArpNoteValueId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex));

    // Arp Free Rate: Continuous 0-1, default maps to 4.0 Hz
    // Normalized default: (4.0 - 0.5) / 49.5 = 3.5 / 49.5 ~= 0.0707
    parameters.addParameter(STR16("Arp Free Rate"), STR16("Hz"), 0,
        static_cast<double>((4.0f - 0.5f) / 49.5f),
        ParameterInfo::kCanAutomate, kArpFreeRateId);

    // Arp Gate Length: Continuous 0-1, default maps to 80%
    // Normalized default: (80.0 - 1.0) / 199.0 = 79.0 / 199.0 ~= 0.3970
    parameters.addParameter(STR16("Arp Gate Length"), STR16("%"), 0,
        static_cast<double>((80.0f - 1.0f) / 199.0f),
        ParameterInfo::kCanAutomate, kArpGateLengthId);

    // Arp Swing: Continuous, 0-75 %. A RangeParameter, so that a typed percentage is read as one (GRA-068).
    parameters.addParameter(new RangeParameter(STR16("Arp Swing"), kArpSwingId, STR16("%"),
        Krate::Shared::kArpSwingRange.min, Krate::Shared::kArpSwingRange.max, 0.0, 0,
        ParameterInfo::kCanAutomate));

    // Arp Latch Mode: StringListParameter (3 entries), default 0 (Off)
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Latch Mode"), kArpLatchModeId,
        {STR16("Off"), STR16("Hold"), STR16("Add")}));

    // Arp Retrigger: StringListParameter (3 entries), default 0 (Off)
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Retrigger"), kArpRetriggerId,
        {STR16("Off"), STR16("Note"), STR16("Beat")}));

    // --- Velocity Lane (072-independent-lanes, US1) ---

    // Velocity lane length: RangeParameter 1-32, default 16, stepCount 31
    parameters.addParameter(
        new RangeParameter(STR16("Arp Vel Lane Len"), kArpVelocityLaneLengthId,
                          STR16(""), 1, 32, 16, 31,
                          ParameterInfo::kCanAutomate));

    // Velocity lane steps: loop 0-31, RangeParameter 0.0-1.0, default 1.0
    for (int i = 0; i < 32; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "Arp Vel Step %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(name);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpVelocityLaneStep0Id + i),
                STR16(""), 0.0, 1.0, 1.0, 0,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // --- Gate Lane (072-independent-lanes, US2) ---

    // Gate lane length: RangeParameter 1-32, default 16, stepCount 31
    parameters.addParameter(
        new RangeParameter(STR16("Arp Gate Lane Len"), kArpGateLaneLengthId,
                          STR16(""), 1, 32, 16, 31,
                          ParameterInfo::kCanAutomate));

    // Gate lane steps: loop 0-31, RangeParameter 0.01-2.0, default 1.0
    for (int i = 0; i < 32; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "Arp Gate Step %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(name);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpGateLaneStep0Id + i),
                STR16(""), 0.01, 2.0, 1.0, 0,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // --- Pitch Lane (072-independent-lanes, US3) ---

    // Pitch lane length: RangeParameter 1-32, default 16, stepCount 31
    parameters.addParameter(
        new RangeParameter(STR16("Arp Pitch Lane Len"), kArpPitchLaneLengthId,
                          STR16(""), 1, 32, 16, 31,
                          ParameterInfo::kCanAutomate));

    // Pitch lane steps: loop 0-31, RangeParameter -24 to +24, default 0, stepCount 48
    for (int i = 0; i < 32; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "Arp Pitch Step %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(name);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpPitchLaneStep0Id + i),
                STR16("st"), -24, 24, 0, 48,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // --- Modifier Lane (073-per-step-mods) ---

    // Modifier lane length: RangeParameter 1-32, default 16, stepCount 31
    parameters.addParameter(
        new RangeParameter(STR16("Arp Mod Lane Len"), kArpModifierLaneLengthId,
                          STR16(""), 1, 32, 16, 31,
                          ParameterInfo::kCanAutomate));

    // Modifier lane steps: loop 0-31, RangeParameter 0-255, default 1 (kStepActive), stepCount 255
    for (int i = 0; i < 32; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "Arp Mod Step %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(name);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpModifierLaneStep0Id + i),
                STR16(""), 0, 255, 1, 255,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // Accent velocity: RangeParameter 0-127, default 30, stepCount 127
    parameters.addParameter(
        new RangeParameter(STR16("Arp Accent Vel"), kArpAccentVelocityId,
                          STR16(""), 0, 127, 30, 127,
                          ParameterInfo::kCanAutomate));

    // Slide time: Continuous Parameter 0-1, default 0.12 (maps to 60ms)
    parameters.addParameter(STR16("Arp Slide Time"), STR16("ms"), 0,
        0.12,
        ParameterInfo::kCanAutomate, kArpSlideTimeId);

    // --- Ratchet Lane (074-ratcheting) ---

    // Ratchet lane length: RangeParameter 1-32, default 16, stepCount 31
    parameters.addParameter(
        new RangeParameter(STR16("Arp Ratchet Lane Len"), kArpRatchetLaneLengthId,
                          STR16(""), 1, 32, 16, 31,
                          ParameterInfo::kCanAutomate));

    // Ratchet lane steps: loop 0-31, RangeParameter 1-4, default 1, stepCount 3
    for (int i = 0; i < 32; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "Arp Ratchet Step %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(name);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpRatchetLaneStep0Id + i),
                STR16(""), 1, 4, 1, 3,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // --- Euclidean Timing (075-euclidean-timing) ---

    // Euclidean enabled: Toggle (0 or 1), default off
    parameters.addParameter(STR16("Arp Euclidean"), STR16(""), 1, 0.0,
        ParameterInfo::kCanAutomate, kArpEuclideanEnabledId);

    // Euclidean hits: RangeParameter 0-32, default 4, stepCount 32
    parameters.addParameter(
        new RangeParameter(STR16("Arp Euclidean Hits"), kArpEuclideanHitsId,
                          STR16(""), 0, 32, 4, 32,
                          ParameterInfo::kCanAutomate));

    // Euclidean steps: RangeParameter 2-32, default 8, stepCount 30
    parameters.addParameter(
        new RangeParameter(STR16("Arp Euclidean Steps"), kArpEuclideanStepsId,
                          STR16(""), 2, 32, 8, 30,
                          ParameterInfo::kCanAutomate));

    // Euclidean rotation: RangeParameter 0-31, default 0, stepCount 31
    parameters.addParameter(
        new RangeParameter(STR16("Arp Euclidean Rotation"), kArpEuclideanRotationId,
                          STR16(""), 0, 31, 0, 31,
                          ParameterInfo::kCanAutomate));

    // --- Condition Lane (076-conditional-trigs) ---

    // Condition lane length: RangeParameter 1-32, default 16, stepCount 31
    parameters.addParameter(
        new RangeParameter(STR16("Arp Cond Lane Len"), kArpConditionLaneLengthId,
                          STR16(""), 1, 32, 16, 31,
                          ParameterInfo::kCanAutomate));

    // Condition lane steps: loop 0-31, RangeParameter 0-17, default 0 (Always), stepCount 17
    for (int i = 0; i < 32; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "Arp Cond Step %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(name);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpConditionLaneStep0Id + i),
                STR16(""), 0, 17, 0, 17,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // Fill toggle: Toggle (0 or 1), default off
    parameters.addParameter(STR16("Arp Fill"), STR16(""), 1, 0.0,
        ParameterInfo::kCanAutomate, kArpFillToggleId);

    // --- Spice/Dice & Humanize (077-spice-dice-humanize) ---

    // Spice amount: Continuous 0-1, default 0.0 (0%)
    parameters.addParameter(STR16("Arp Spice"), STR16("%"), 0, 0.0,
        ParameterInfo::kCanAutomate, kArpSpiceId);

    // Dice trigger: Discrete 2-step (0 = idle, 1 = trigger), default 0
    parameters.addParameter(STR16("Arp Dice"), STR16(""), 1, 0.0,
        ParameterInfo::kCanAutomate, kArpDiceTriggerId);

    // Humanize amount: Continuous 0-1, default 0.0 (0%)
    parameters.addParameter(STR16("Arp Humanize"), STR16("%"), 0, 0.0,
        ParameterInfo::kCanAutomate, kArpHumanizeId);

    // --- Ratchet Shuffle (078-ratchet-swing, snapped to 3 positions) ---
    // 3 discrete values: Even (50%), Triplet (~66.67%), Dotted (75%)
    // Default = 0 (Even). StringListParameter gives automatic snapping.
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Ratchet Shuffle"), kArpRatchetSwingId,
        {STR16("Even"), STR16("Triplet"), STR16("Dotted")}));

    // --- Scale Mode (084-arp-scale-mode) ---

    // Scale Type: StringListParameter (16 entries), default index 0 = Chromatic
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Scale Type"), kArpScaleTypeId,
        {STR16("Chromatic"), STR16("Major"), STR16("Natural Minor"),
         STR16("Harmonic Minor"), STR16("Melodic Minor"),
         STR16("Dorian"), STR16("Phrygian"), STR16("Lydian"),
         STR16("Mixolydian"), STR16("Locrian"),
         STR16("Major Pentatonic"), STR16("Minor Pentatonic"),
         STR16("Blues"), STR16("Whole Tone"),
         STR16("Diminished (W-H)"), STR16("Diminished (H-W)")}));

    // Root Note: StringListParameter (12 entries), default index 0 = C
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Root Note"), kArpRootNoteId,
        {STR16("C"), STR16("C#"), STR16("D"), STR16("D#"),
         STR16("E"), STR16("F"), STR16("F#"), STR16("G"),
         STR16("G#"), STR16("A"), STR16("A#"), STR16("B")}));

    // Scale Quantize Input: Toggle (0 or 1), default off
    parameters.addParameter(STR16("Arp Scale Quantize"), STR16(""), 1, 0.0,
        ParameterInfo::kCanAutomate, kArpScaleQuantizeInputId);

    // --- MIDI Output ---
    // Toggle (0 or 1), default off. Gradus always sends its MIDI: hidden, as Arp Operating Mode (GRA-080).
    parameters.addParameter(STR16("Arp MIDI Out"), STR16(""), 1, 0.0,
        ParameterInfo::kIsHidden, kArpMidiOutId);

    // --- Playhead Parameters (079-layout-framework + 080-specialized-lane-types) ---
    // Hidden, non-automatable. Written by processor, polled by controller.
    // NOT saved to preset state (transient playback position only).
    parameters.addParameter(STR16("Arp Vel Playhead"), STR16(""), 0, 1.0,
        ParameterInfo::kIsHidden | ParameterInfo::kIsReadOnly, kArpVelocityPlayheadId);
    parameters.addParameter(STR16("Arp Gate Playhead"), STR16(""), 0, 1.0,
        ParameterInfo::kIsHidden | ParameterInfo::kIsReadOnly, kArpGatePlayheadId);
    parameters.addParameter(STR16("Arp Pitch Playhead"), STR16(""), 0, 1.0,
        ParameterInfo::kIsHidden | ParameterInfo::kIsReadOnly, kArpPitchPlayheadId);
    parameters.addParameter(STR16("Arp Ratchet Playhead"), STR16(""), 0, 1.0,
        ParameterInfo::kIsHidden | ParameterInfo::kIsReadOnly, kArpRatchetPlayheadId);
    parameters.addParameter(STR16("Arp Modifier Playhead"), STR16(""), 0, 1.0,
        ParameterInfo::kIsHidden | ParameterInfo::kIsReadOnly, kArpModifierPlayheadId);
    parameters.addParameter(STR16("Arp Condition Playhead"), STR16(""), 0, 1.0,
        ParameterInfo::kIsHidden | ParameterInfo::kIsReadOnly, kArpConditionPlayheadId);

    // --- Chord Lane (arp-chord-lane) ---

    // Chord lane length: RangeParameter 1-32, default 1, stepCount 31
    parameters.addParameter(
        new RangeParameter(STR16("Arp Chord Lane Len"), kArpChordLaneLengthId,
                          STR16(""), 1, 32, 1, 31,
                          ParameterInfo::kCanAutomate));

    // Chord lane steps: RangeParameter 0-4, default 0 (None)
    for (int i = 0; i < 32; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "Arp Chord Step %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(name);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpChordLaneStep0Id + i),
                STR16(""), 0, 4, 0, 4,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // --- Inversion Lane (arp-chord-lane) ---

    // Inversion lane length: RangeParameter 1-32, default 1, stepCount 31
    parameters.addParameter(
        new RangeParameter(STR16("Arp Inv Lane Len"), kArpInversionLaneLengthId,
                          STR16(""), 1, 32, 1, 31,
                          ParameterInfo::kCanAutomate));

    // Inversion lane steps: RangeParameter 0-3, default 0 (Root)
    for (int i = 0; i < 32; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "Arp Inv Step %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(name);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpInversionLaneStep0Id + i),
                STR16(""), 0, 3, 0, 3,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // Voicing Mode: StringListParameter (4 entries), default 0 (Close)
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Voicing"), kArpVoicingModeId,
        {STR16("Close"), STR16("Drop-2"), STR16("Spread"), STR16("Random")}));

    // Chord/Inversion playhead parameters (hidden, non-automatable)
    parameters.addParameter(STR16("Arp Chord Playhead"), STR16(""), 0, 0.0,
        ParameterInfo::kIsHidden | ParameterInfo::kIsReadOnly, kArpChordPlayheadId);
    parameters.addParameter(STR16("Arp Inversion Playhead"), STR16(""), 0, 0.0,
        ParameterInfo::kIsHidden | ParameterInfo::kIsReadOnly, kArpInversionPlayheadId);

    // --- Per-Lane Speed Multipliers ---
    {
        static const char* const kLaneNames[] = {
            "Arp Velocity Lane Speed", "Arp Gate Lane Speed",
            "Arp Pitch Lane Speed", "Arp Modifier Lane Speed",
            "Arp Ratchet Lane Speed", "Arp Condition Lane Speed",
            "Arp Chord Lane Speed", "Arp Inversion Lane Speed"
        };
        static constexpr ParamID kSpeedIds[] = {
            kArpVelocityLaneSpeedId, kArpGateLaneSpeedId,
            kArpPitchLaneSpeedId, kArpModifierLaneSpeedId,
            kArpRatchetLaneSpeedId, kArpConditionLaneSpeedId,
            kArpChordLaneSpeedId, kArpInversionLaneSpeedId
        };
        for (int i = 0; i < 8; ++i) {
            Steinberg::Vst::String128 name16;
            Steinberg::UString(name16, 128).fromAscii(kLaneNames[i]);
            // A stepped RangeParameter takes its default as a step index, not as a normalized value.
            parameters.addParameter(
                new RangeParameter(name16, kSpeedIds[i],
                    STR16("x"), 0, 1, static_cast<double>(kLaneSpeedDefault),
                    kLaneSpeedCount - 1,
                    ParameterInfo::kCanAutomate));
        }
    }

    // --- v1.5 Features: Ratchet Decay, Strum, Per-Lane Swing ---

    // Ratchet Velocity Decay: 0-100%, default 0
    parameters.addParameter(
        new RangeParameter(STR16("Arp Ratchet Decay"), kArpRatchetDecayId,
            STR16("%"), 0.0, 100.0, 0.0,
            0, ParameterInfo::kCanAutomate));

    // Strum Time: 0-100ms, default 0
    parameters.addParameter(
        new RangeParameter(STR16("Arp Strum Time"), kArpStrumTimeId,
            STR16("ms"), 0.0, 100.0, 0.0,
            0, ParameterInfo::kCanAutomate));

    // Strum Direction: StringListParameter (4 entries), default 0 (Up)
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Strum Direction"), kArpStrumDirectionId,
        {STR16("Up"), STR16("Down"), STR16("Random"), STR16("Alternate")}));

    // Per-lane swing (8 parameters, 0-75%)
    {
        static const char* const kSwingNames[] = {
            "Arp Velocity Lane Swing", "Arp Gate Lane Swing",
            "Arp Pitch Lane Swing", "Arp Modifier Lane Swing",
            "Arp Ratchet Lane Swing", "Arp Condition Lane Swing",
            "Arp Chord Lane Swing", "Arp Inversion Lane Swing"
        };
        static constexpr ParamID kSwingIds[] = {
            kArpVelocityLaneSwingId, kArpGateLaneSwingId,
            kArpPitchLaneSwingId, kArpModifierLaneSwingId,
            kArpRatchetLaneSwingId, kArpConditionLaneSwingId,
            kArpChordLaneSwingId, kArpInversionLaneSwingId
        };
        for (int i = 0; i < 8; ++i) {
            Steinberg::Vst::String128 name16;
            Steinberg::UString(name16, 128).fromAscii(kSwingNames[i]);
            parameters.addParameter(
                new RangeParameter(name16, kSwingIds[i],
                    STR16("%"), 0.0, 75.0, 0.0,
                    0, ParameterInfo::kCanAutomate));
        }
    }

    // --- v1.5 Part 2: Velocity Curve, Transpose, Length Jitter ---

    // Velocity Curve Type: StringListParameter (4 entries), default 0 (Linear)
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Velocity Curve Type"), kArpVelocityCurveTypeId,
        {STR16("Linear"), STR16("Exponential"), STR16("Logarithmic"), STR16("S-Curve")}));

    // Velocity Curve Amount: 0-100%, default 0
    parameters.addParameter(
        new RangeParameter(STR16("Arp Velocity Curve Amount"), kArpVelocityCurveAmountId,
            STR16("%"), 0.0, 100.0, 0.0,
            0, ParameterInfo::kCanAutomate));

    // Transpose: -24 to +24 semitones (scale-quantized), default 0
    // Normalized default: (0 - (-24)) / 48 = 0.5
    parameters.addParameter(
        new RangeParameter(STR16("Arp Transpose"), kArpTransposeId,
            STR16("steps"), -24.0, 24.0, 0.0,
            48, ParameterInfo::kCanAutomate));

    // Per-lane Length Jitter: 0-4 steps per lane, default 0
    {
        static const char* const kJitterNames[] = {
            "Arp Velocity Lane Jitter", "Arp Gate Lane Jitter",
            "Arp Pitch Lane Jitter", "Arp Modifier Lane Jitter",
            "Arp Ratchet Lane Jitter", "Arp Condition Lane Jitter",
            "Arp Chord Lane Jitter", "Arp Inversion Lane Jitter"
        };
        static constexpr ParamID kJitterIds[] = {
            kArpVelocityLaneJitterId, kArpGateLaneJitterId,
            kArpPitchLaneJitterId, kArpModifierLaneJitterId,
            kArpRatchetLaneJitterId, kArpConditionLaneJitterId,
            kArpChordLaneJitterId, kArpInversionLaneJitterId
        };
        for (int i = 0; i < 8; ++i) {
            Steinberg::Vst::String128 name16;
            Steinberg::UString(name16, 128).fromAscii(kJitterNames[i]);
            parameters.addParameter(
                new RangeParameter(name16, kJitterIds[i],
                    STR16("steps"), 0.0, 4.0, 0.0,
                    4, ParameterInfo::kCanAutomate));
        }
    }

    // --- v1.5 Part 3: Note Range Mapping ---

    // Range Low: 0-127, default 0
    parameters.addParameter(
        new RangeParameter(STR16("Arp Range Low"), kArpRangeLowId,
            STR16(""), 0.0, 127.0, 0.0,
            127, ParameterInfo::kCanAutomate));

    // Range High: 0-127, default 127
    parameters.addParameter(
        new RangeParameter(STR16("Arp Range High"), kArpRangeHighId,
            STR16(""), 0.0, 127.0, 127.0,
            127, ParameterInfo::kCanAutomate));

    // Range Mode: StringListParameter (3 entries), default 1 (Clamp)
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Range Mode"), kArpRangeModeId,
        {STR16("Wrap"), STR16("Clamp"), STR16("Skip")}));

    // --- v1.5 Part 3: Step Pinning ---

    // Pin Note (global, MIDI 0-127, default 60 = C4)
    parameters.addParameter(
        new RangeParameter(STR16("Arp Pin Note"), kArpPinNoteId,
            STR16(""), 0.0, 127.0, 60.0,
            127, ParameterInfo::kCanAutomate));

    // Pin Flags (32 steps, binary 0/1)
    for (int i = 0; i < 32; ++i) {
        char nameBuf[32];
        snprintf(nameBuf, sizeof(nameBuf), "Arp Pin Step %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(nameBuf);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpPinFlagStep0Id + i),
                STR16(""), 0.0, 1.0, 0.0,
                1, ParameterInfo::kCanAutomate));
    }

    // --- Markov Chain Mode ---

    // Markov Preset: StringListParameter (6 entries), default 0 (Uniform).
    // Not automatable (user ruling 2026-11-30): a pick is the editor's action
    // that writes the 49 cells, and automation never fans out. Same ID, type
    // and range as before; only kCanAutomate is cleared.
    auto* markovPreset = createDropdownParameter(
        STR16("Arp Markov Preset"), kArpMarkovPresetId,
        {STR16("Uniform"), STR16("Jazz"), STR16("Minimal"),
         STR16("Ambient"), STR16("Classical"), STR16("Custom")});
    markovPreset->getInfo().flags &= ~ParameterInfo::kCanAutomate;
    parameters.addParameter(markovPreset);

    // Markov Cells: 49 RangeParams (0.0-1.0). Default to Uniform (1/7) so that
    // the matrix is usable out-of-the-box before any preset is loaded.
    constexpr double kUniformCell = 1.0 / 7.0;
    for (int row = 0; row < 7; ++row) {
        for (int col = 0; col < 7; ++col) {
            const int idx = row * 7 + col;
            char nameBuf[48];
            snprintf(nameBuf, sizeof(nameBuf),
                     "Arp Markov Cell %d-%d", row, col);
            Steinberg::Vst::String128 name16;
            Steinberg::UString(name16, 128).fromAscii(nameBuf);
            parameters.addParameter(
                new RangeParameter(name16,
                    static_cast<ParamID>(kArpMarkovCell00Id + idx),
                    STR16(""), 0.0, 1.0, kUniformCell,
                    0, ParameterInfo::kCanAutomate));
        }
    }

    // v1.6: Per-lane Speed Curve Depth (0.0-1.0, default 0.0 = off)
    static constexpr struct {
        const Steinberg::char16* name;
        ParamID id;
    } kSpeedCurveDepthParams[] = {
        {.name = STR16("Velocity Speed Curve Depth"), .id = kArpVelocityLaneSpeedCurveDepthId},
        {.name = STR16("Gate Speed Curve Depth"),     .id = kArpGateLaneSpeedCurveDepthId},
        {.name = STR16("Pitch Speed Curve Depth"),    .id = kArpPitchLaneSpeedCurveDepthId},
        {.name = STR16("Modifier Speed Curve Depth"), .id = kArpModifierLaneSpeedCurveDepthId},
        {.name = STR16("Ratchet Speed Curve Depth"),  .id = kArpRatchetLaneSpeedCurveDepthId},
        {.name = STR16("Condition Speed Curve Depth"),.id = kArpConditionLaneSpeedCurveDepthId},
        {.name = STR16("Chord Speed Curve Depth"),    .id = kArpChordLaneSpeedCurveDepthId},
        {.name = STR16("Inversion Speed Curve Depth"),.id = kArpInversionLaneSpeedCurveDepthId},
    };
    for (const auto& p : kSpeedCurveDepthParams) {
        parameters.addParameter(
            new RangeParameter(p.name, p.id,
                STR16("%"), 0.0, 1.0, 0.5,
                0, ParameterInfo::kCanAutomate));
    }

    // =========================================================================
    // MIDI Delay Lane Parameters (3510-3707) — Gradus-specific
    // =========================================================================

    // Lane length (1-32, default 16)
    parameters.addParameter(
        new RangeParameter(STR16("MIDI Delay Lane Length"),
            kArpMidiDelayLaneLengthId, STR16(""),
            1.0, 32.0, 16.0, 31, ParameterInfo::kCanAutomate));

    // Per-step parameters (32 steps each)
    for (int step = 0; step < 32; ++step) {
        char nameBuf[64];
        Steinberg::Vst::String128 name16;
        auto toStr16 = [&](const char* ascii) {
            Steinberg::UString(name16, 128).fromAscii(ascii);
            return name16;
        };

        // Time Mode: toggle (0=Free, 1=Synced), default Synced
        snprintf(nameBuf, sizeof(nameBuf), "Delay Time Mode %d", step + 1);
        parameters.addParameter(
            new RangeParameter(toStr16(nameBuf),
                static_cast<ParamID>(kArpMidiDelayTimeModeStep0Id + step),
                STR16(""), 0.0, 1.0, 1.0, 1, ParameterInfo::kCanAutomate));

        // Delay Time: normalized 0-1 (processor interprets per time mode)
        // Default 10/29 ≈ 0.345 which maps to note value index 10 (1/8 note)
        snprintf(nameBuf, sizeof(nameBuf), "Delay Time %d", step + 1);
        parameters.addParameter(
            new RangeParameter(toStr16(nameBuf),
                static_cast<ParamID>(kArpMidiDelayTimeStep0Id + step),
                STR16(""), 0.0, 1.0, 10.0 / 29.0, 0, ParameterInfo::kCanAutomate));

        // Feedback: 0-16 repeats, default 3
        snprintf(nameBuf, sizeof(nameBuf), "Delay Feedback %d", step + 1);
        parameters.addParameter(
            new RangeParameter(toStr16(nameBuf),
                static_cast<ParamID>(kArpMidiDelayFeedbackStep0Id + step),
                STR16(""), 0.0, 16.0, 3.0, 16, ParameterInfo::kCanAutomate));

        // Velocity Decay: 0-100%, default 50%
        snprintf(nameBuf, sizeof(nameBuf), "Delay Vel Decay %d", step + 1);
        parameters.addParameter(
            new RangeParameter(toStr16(nameBuf),
                static_cast<ParamID>(kArpMidiDelayVelDecayStep0Id + step),
                STR16("%"), 0.0, 1.0, 0.5, 0, ParameterInfo::kCanAutomate));

        // Pitch Shift: -24 to +24 semitones, default 0
        snprintf(nameBuf, sizeof(nameBuf), "Delay Pitch Shift %d", step + 1);
        parameters.addParameter(
            new RangeParameter(toStr16(nameBuf),
                static_cast<ParamID>(kArpMidiDelayPitchShiftStep0Id + step),
                STR16("st"), -24.0, 24.0, 0.0, 48, ParameterInfo::kCanAutomate));

        // Gate Scaling: 10-200%, default 100% (normalized: (1.0-0.1)/1.9 ≈ 0.474)
        snprintf(nameBuf, sizeof(nameBuf), "Delay Gate Scale %d", step + 1);
        parameters.addParameter(
            new RangeParameter(toStr16(nameBuf),
                static_cast<ParamID>(kArpMidiDelayGateScaleStep0Id + step),
                STR16("%"), 0.0, 1.0, (1.0 - 0.1) / 1.9, 0, ParameterInfo::kCanAutomate));

        // Active toggle: 0=inactive (default), 1=active
        snprintf(nameBuf, sizeof(nameBuf), "Delay Active %d", step + 1);
        parameters.addParameter(
            new RangeParameter(toStr16(nameBuf),
                static_cast<ParamID>(kArpMidiDelayActiveStep0Id + step),
                STR16(""), 0.0, 1.0, 0.0, 1, ParameterInfo::kCanAutomate));
    }

    // Lane speed multiplier
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("MIDI Delay Lane Speed"), kArpMidiDelayLaneSpeedId,
        kLaneSpeedDefault,
        {STR16("0.25x"), STR16("0.5x"), STR16("0.75x"), STR16("1x"),
         STR16("1.25x"), STR16("1.5x"), STR16("1.75x"), STR16("2x"),
         STR16("3x"), STR16("4x")}));

    // Lane swing (0-75%)
    parameters.addParameter(
        new RangeParameter(STR16("MIDI Delay Lane Swing"),
            kArpMidiDelayLaneSwingId, STR16("%"),
            0.0, 75.0, 0.0, 0, ParameterInfo::kCanAutomate));

    // Lane jitter (0-4 steps)
    parameters.addParameter(
        new RangeParameter(STR16("MIDI Delay Lane Jitter"),
            kArpMidiDelayLaneJitterId, STR16(""),
            0.0, 4.0, 0.0, 4, ParameterInfo::kCanAutomate));

    // Speed curve depth (0-100%)
    parameters.addParameter(
        new RangeParameter(STR16("MIDI Delay Speed Curve Depth"),
            kArpMidiDelayLaneSpeedCurveDepthId, STR16("%"),
            0.0, 1.0, 0.5, 0, ParameterInfo::kCanAutomate));

    // Playhead (hidden, output-only)
    auto* delayPlayhead = new RangeParameter(
        STR16("MIDI Delay Playhead"), kArpMidiDelayPlayheadId,
        STR16(""), 0.0, 1.0, 0.0, 0, ParameterInfo::kIsReadOnly);
    parameters.addParameter(delayPlayhead);
}

// =============================================================================
// registerSequencerNoteLaneParams: Register 71 new params (spec 142)
// =============================================================================
// Called on UI thread from Controller::initialize() alongside registerArpParams.
// All persisted params get kCanAutomate. The Playhead is read-only (no
// kCanAutomate flag) — see FR-034a, contracts/param-ids.md.

inline void registerSequencerNoteLaneParams(
    Steinberg::Vst::ParameterContainer& parameters)
{
    using namespace Steinberg::Vst;

    // Source mode (3741): StringList (Live=0, Sequencer=1), visible,
    // host-automatable. FR-003 REQUIRES kCanAutomate on this param.
    parameters.addParameter(createDropdownParameter(
        STR16("Arp Source Mode"), kArpSourceModeId,
        {STR16("Live"), STR16("Sequencer")}));

    // Lane length (3742): 1-32 steps, visible, default 16.
    parameters.addParameter(
        new RangeParameter(STR16("Seq Note Lane Length"),
            kArpSequencerNoteLaneLengthId, STR16(""),
            1, 32, 16, 31,
            ParameterInfo::kCanAutomate));

    // Per-step pitches (3743..3774): 32 params, 0-127, default 60 (C4),
    // hidden (managed via piano-roll view), automatable.
    for (int i = 0; i < 32; ++i) {
        char nameBuf[48];
        snprintf(nameBuf, sizeof(nameBuf), "Seq Note Pitch %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(nameBuf);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpSequencerNoteLaneStep0Id + i),
                STR16(""), 0, 127, 60, 127,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // Per-step rest flags (3775..3806): 32 toggles, default 1 (rest),
    // hidden, automatable.
    for (int i = 0; i < 32; ++i) {
        char nameBuf[48];
        snprintf(nameBuf, sizeof(nameBuf), "Seq Note Rest %d", i + 1);
        Steinberg::Vst::String128 name16;
        Steinberg::UString(name16, 128).fromAscii(nameBuf);
        parameters.addParameter(
            new RangeParameter(name16,
                static_cast<ParamID>(kArpSequencerNoteLaneRestStep0Id + i),
                STR16(""), 0, 1, 1, 1,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden));
    }

    // Lane speed (3807): snapped dropdown across kLaneSpeedValues, default
    // index kLaneSpeedDefault (1.0x).
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Seq Note Lane Speed"), kArpSequencerNoteLaneSpeedId,
        kLaneSpeedDefault,
        {STR16("0.25x"), STR16("0.5x"), STR16("0.75x"), STR16("1x"),
         STR16("1.25x"), STR16("1.5x"), STR16("1.75x"), STR16("2x"),
         STR16("3x"), STR16("4x")}));

    // Lane swing (3808): 0-75 %, default 0.
    parameters.addParameter(
        new RangeParameter(STR16("Seq Note Lane Swing"),
            kArpSequencerNoteLaneSwingId, STR16("%"),
            0.0, 75.0, 0.0, 0, ParameterInfo::kCanAutomate));

    // Lane jitter (3809): 0-4 steps, default 0.
    parameters.addParameter(
        new RangeParameter(STR16("Seq Note Lane Jitter"),
            kArpSequencerNoteLaneJitterId, STR16("steps"),
            0.0, 4.0, 0.0, 4, ParameterInfo::kCanAutomate));

    // Lane speed-curve depth (3810): 0-1, default 0 (curve off).
    parameters.addParameter(
        new RangeParameter(STR16("Seq Note Speed Curve Depth"),
            kArpSequencerNoteLaneSpeedCurveDepthId, STR16(""),
            0.0, 1.0, 0.0, 0, ParameterInfo::kCanAutomate));

    // Playhead (3811): hidden, output-only. Driven by processor; UI reads it
    // to render the playhead cursor on the piano roll. NOT persisted —
    // saveSequencerNoteLaneParams skips it. Flags per contract param-ids.md
    // requirement 7 (kCanAutomate) and task T011 (kCanAutomate | kIsHidden):
    // automation-flagged so the host can deliver the processor-driven value
    // back to the UI via the standard parameter-change pipeline.
    auto* seqPlayhead = new RangeParameter(
        STR16("Seq Note Playhead"), kArpSequencerNoteLanePlayheadId,
        STR16(""), 0.0, 1.0, 0.0, 0,
        ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden);
    parameters.addParameter(seqPlayhead);
}

// =============================================================================
// One speed curve in the state stream
// =============================================================================

/// How many speed curves the arp block holds. Those of the later lanes, MIDI Delay and Sequencer Note, end the state
/// (saveLateSpeedCurves), because what was released keeps its place.
inline constexpr size_t kArpBlockSpeedCurveCount = 8;

inline void saveSpeedCurve(const SpeedCurveData& curve, Steinberg::IBStreamer& streamer)
{
    streamer.writeInt32(curve.enabled ? 1 : 0);
    streamer.writeInt32(curve.presetIndex);
    // Honour the same bound the reader clamps to. Writing the full
    // (uncapped) size while the reader consumed only 64 points left the
    // surplus points unread and shifted every following field in the
    // stream -- the remaining lanes' curves, the whole MIDI Delay Lane
    // block and the sequencer appendix. The curve editor inserts points
    // without a cap, so >64 is reachable from normal use.
    const size_t pointCount = std::min(curve.points.size(),
        static_cast<size_t>(kMaxSpeedCurvePoints));
    streamer.writeInt32(static_cast<Steinberg::int32>(pointCount));
    for (size_t p = 0; p < pointCount; ++p) {
        const auto& pt = curve.points[p];
        streamer.writeFloat(pt.x);
        streamer.writeFloat(pt.y);
        streamer.writeFloat(pt.cpLeftX);
        streamer.writeFloat(pt.cpLeftY);
        streamer.writeFloat(pt.cpRightX);
        streamer.writeFloat(pt.cpRightY);
    }
}

enum class SpeedCurveRead : std::uint8_t {
    Complete,
    Absent,  ///< the stream ended before the curve, which is as it was
    Cut      ///< the stream ended inside the curve
};

inline SpeedCurveRead loadSpeedCurve(SpeedCurveData& curve, Steinberg::IBStreamer& streamer)
{
    Steinberg::int32 enabledInt = 0;
    if (!streamer.readInt32(enabledInt)) return SpeedCurveRead::Absent;
    curve.enabled = (enabledInt != 0);

    Steinberg::int32 presetIdx = 0;
    if (!streamer.readInt32(presetIdx)) return SpeedCurveRead::Cut;
    curve.presetIndex = presetIdx;

    Steinberg::int32 numPoints = 0;
    if (!streamer.readInt32(numPoints)) return SpeedCurveRead::Cut;
    numPoints = std::clamp(numPoints, Steinberg::int32{0},
                           Steinberg::int32{kMaxSpeedCurvePoints});

    curve.points.clear();
    curve.points.reserve(static_cast<size_t>(numPoints));
    for (Steinberg::int32 p = 0; p < numPoints; ++p) {
        SpeedCurvePoint pt;
        for (float* const value : {&pt.x, &pt.y, &pt.cpLeftX, &pt.cpLeftY, &pt.cpRightX, &pt.cpRightY}) {
            if (!streamer.readFloat(*value)) return SpeedCurveRead::Cut;
        }
        curve.points.push_back(pt);
    }
    return SpeedCurveRead::Complete;
}

// =============================================================================
// formatArpParam: Human-readable value display (FR-003)
// =============================================================================
// Called from Controller::getParamStringByValue().

inline Steinberg::tresult formatArpParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue value,
    Steinberg::Vst::String128 string)
{
    using namespace Steinberg;
    // The span shared with Ruinae (3000-3387) is formatted once, in plugins/shared.
    if (Krate::Shared::formatArpParamShared<ArpSharedScope>(id, value, string)) {
        return kResultOk;
    }

    switch (id) {
        // --- Ratchet Shuffle — StringListParameter handles display ---
        case kArpRatchetSwingId:
            return kResultFalse;

        // --- v1.5 Features ---
        case kArpRatchetDecayId: {
            char8 text[32];
            snprintf(text, sizeof(text), "%.0f%%", value * 100.0);
            UString(string, 128).fromAscii(text);
            return kResultOk;
        }
        case kArpStrumTimeId: {
            char8 text[32];
            snprintf(text, sizeof(text), "%.0f ms", value * 100.0);
            UString(string, 128).fromAscii(text);
            return kResultOk;
        }
        case kArpStrumDirectionId:
        // --- v1.5 Part 2 ---
        case kArpVelocityCurveTypeId:
            return kResultFalse; // StringListParameter handles
        case kArpVelocityCurveAmountId: {
            char8 text[32];
            snprintf(text, sizeof(text), "%.0f%%", value * 100.0);
            UString(string, 128).fromAscii(text);
            return kResultOk;
        }
        case kArpTransposeId: {
            // Steps of the scale: semitones only in Chromatic (GRA-067)
            char8 text[32];
            const int steps = static_cast<int>(std::round(value * 48.0 - 24.0));
            snprintf(text, sizeof(text), "%+d %s", steps, std::abs(steps) == 1 ? "step" : "steps");
            UString(string, 128).fromAscii(text);
            return kResultOk;
        }
        case kArpVelocityLaneJitterId:
        case kArpGateLaneJitterId:
        case kArpPitchLaneJitterId:
        case kArpModifierLaneJitterId:
        case kArpRatchetLaneJitterId:
        case kArpConditionLaneJitterId:
        case kArpChordLaneJitterId:
        case kArpInversionLaneJitterId: {
            char8 text[32];
            int steps = static_cast<int>(std::round(value * 4.0));
            snprintf(text, sizeof(text), "%d step%s", steps, steps == 1 ? "" : "s");
            UString(string, 128).fromAscii(text);
            return kResultOk;
        }

        // --- v1.5 Part 3: Note Range ---
        case kArpRangeLowId:
        case kArpRangeHighId: {
            char8 text[32];
            int midi = static_cast<int>(std::round(value * 127.0));
            // Format as note name: C-1, C0, ..., G9
            static const char* const kNoteNames[] = {
                "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
            };
            int octave = (midi / 12) - 1;
            snprintf(text, sizeof(text), "%s%d", kNoteNames[midi % 12], octave);
            UString(string, 128).fromAscii(text);
            return kResultOk;
        }
        case kArpRangeModeId:
            return kResultFalse; // StringListParameter handles

        // --- v1.5 Part 3: Step Pinning ---
        case kArpPinNoteId: {
            char8 text[32];
            int midi = static_cast<int>(std::round(value * 127.0));
            static const char* const kNoteNames[] = {
                "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
            };
            int octave = (midi / 12) - 1;
            snprintf(text, sizeof(text), "%s%d", kNoteNames[midi % 12], octave);
            UString(string, 128).fromAscii(text);
            return kResultOk;
        }

        // Speed Curve Depth: display as 0-100%
        case kArpVelocityLaneSpeedCurveDepthId:
        case kArpGateLaneSpeedCurveDepthId:
        case kArpPitchLaneSpeedCurveDepthId:
        case kArpModifierLaneSpeedCurveDepthId:
        case kArpRatchetLaneSpeedCurveDepthId:
        case kArpConditionLaneSpeedCurveDepthId:
        case kArpChordLaneSpeedCurveDepthId:
        case kArpInversionLaneSpeedCurveDepthId: {
            char8 text[32];
            snprintf(text, sizeof(text), "%d%%", static_cast<int>(std::round(value * 100.0)));
            UString(string, 128).fromAscii(text);
            return kResultOk;
        }

        default:
            // Every other list parameter (Operating Mode, Mode, Octave Mode, Note
            // Value, Latch, Retrigger, Scale Type, Root Note, Scale Quantize, MIDI
            // Out, Voicing, Markov preset): StringListParameter::toString reads the
            // list registered in registerArpParams(), so a new StringList param only
            // needs that ONE source of truth.
            break;
    }
    return kResultFalse;
}

// =============================================================================
// saveArpParams: Serialize to stream (FR-012)
// =============================================================================

inline void saveArpParams(
    const ArpeggiatorParams& params,
    Steinberg::IBStreamer& streamer)
{
    Krate::Shared::saveArpParamsShared(params, streamer);

    // --- Gradus-specific arp fields (not shared with Ruinae) ---

    // --- v1.5 Features: Ratchet Decay, Strum, Per-Lane Swing ---
    streamer.writeFloat(params.ratchetDecay.load(std::memory_order_relaxed));
    streamer.writeFloat(params.strumTime.load(std::memory_order_relaxed));
    streamer.writeInt32(params.strumDirection.load(std::memory_order_relaxed));
    streamer.writeFloat(params.velocityLaneSwing.load(std::memory_order_relaxed));
    streamer.writeFloat(params.gateLaneSwing.load(std::memory_order_relaxed));
    streamer.writeFloat(params.pitchLaneSwing.load(std::memory_order_relaxed));
    streamer.writeFloat(params.modifierLaneSwing.load(std::memory_order_relaxed));
    streamer.writeFloat(params.ratchetLaneSwing.load(std::memory_order_relaxed));
    streamer.writeFloat(params.conditionLaneSwing.load(std::memory_order_relaxed));
    streamer.writeFloat(params.chordLaneSwing.load(std::memory_order_relaxed));
    streamer.writeFloat(params.inversionLaneSwing.load(std::memory_order_relaxed));

    // --- v1.5 Part 2: Velocity Curve, Transpose, Per-Lane Length Jitter ---
    streamer.writeInt32(params.velocityCurveType.load(std::memory_order_relaxed));
    streamer.writeFloat(params.velocityCurveAmount.load(std::memory_order_relaxed));
    streamer.writeInt32(params.transpose.load(std::memory_order_relaxed));
    streamer.writeInt32(params.velocityLaneJitter.load(std::memory_order_relaxed));
    streamer.writeInt32(params.gateLaneJitter.load(std::memory_order_relaxed));
    streamer.writeInt32(params.pitchLaneJitter.load(std::memory_order_relaxed));
    streamer.writeInt32(params.modifierLaneJitter.load(std::memory_order_relaxed));
    streamer.writeInt32(params.ratchetLaneJitter.load(std::memory_order_relaxed));
    streamer.writeInt32(params.conditionLaneJitter.load(std::memory_order_relaxed));
    streamer.writeInt32(params.chordLaneJitter.load(std::memory_order_relaxed));
    streamer.writeInt32(params.inversionLaneJitter.load(std::memory_order_relaxed));

    // --- v1.5 Part 3: Note Range Mapping ---
    streamer.writeInt32(params.rangeLow.load(std::memory_order_relaxed));
    streamer.writeInt32(params.rangeHigh.load(std::memory_order_relaxed));
    streamer.writeInt32(params.rangeMode.load(std::memory_order_relaxed));

    // --- v1.5 Part 3: Step Pinning ---
    streamer.writeInt32(params.pinNote.load(std::memory_order_relaxed));
    for (int i = 0; i < 32; ++i) {
        streamer.writeInt32(params.pinFlags[i].load(std::memory_order_relaxed));
    }

    // --- Markov Chain Mode ---
    // Preset selector (0..5) + 49 matrix cells (float 0-1, row-major).
    streamer.writeInt32(params.markovPreset.load(std::memory_order_relaxed));
    for (size_t i = 0; i < 49; ++i) {
        streamer.writeFloat(params.markovMatrix[i].load(std::memory_order_relaxed));
    }

    // --- Per-Lane Speed Curve Depth + Curve Data ---
    streamer.writeFloat(params.velocityLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    streamer.writeFloat(params.gateLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    streamer.writeFloat(params.pitchLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    streamer.writeFloat(params.modifierLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    streamer.writeFloat(params.ratchetLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    streamer.writeFloat(params.conditionLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    streamer.writeFloat(params.chordLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    streamer.writeFloat(params.inversionLaneSpeedCurveDepth.load(std::memory_order_relaxed));

    // Per-lane speed curve point data (free-form bezier curves)
    {
        std::scoped_lock lock(params.speedCurveMutex_);
        for (size_t lane = 0; lane < kArpBlockSpeedCurveCount; ++lane)
            saveSpeedCurve(params.speedCurves[lane], streamer);
    }

    // --- MIDI Delay Lane ---
    streamer.writeInt32(params.midiDelayLaneLength.load(std::memory_order_relaxed));
    for (int i = 0; i < 32; ++i) {
        streamer.writeInt32(params.midiDelayTimeModeSteps[i].load(std::memory_order_relaxed));
    }
    for (int i = 0; i < 32; ++i) {
        streamer.writeFloat(params.midiDelayTimeSteps[i].load(std::memory_order_relaxed));
    }
    for (int i = 0; i < 32; ++i) {
        streamer.writeInt32(params.midiDelayFeedbackSteps[i].load(std::memory_order_relaxed));
    }
    for (int i = 0; i < 32; ++i) {
        streamer.writeFloat(params.midiDelayVelDecaySteps[i].load(std::memory_order_relaxed));
    }
    for (int i = 0; i < 32; ++i) {
        streamer.writeInt32(params.midiDelayPitchShiftSteps[i].load(std::memory_order_relaxed));
    }
    for (int i = 0; i < 32; ++i) {
        streamer.writeFloat(params.midiDelayGateScaleSteps[i].load(std::memory_order_relaxed));
    }
    for (int i = 0; i < 32; ++i) {
        streamer.writeInt32(params.midiDelayActiveSteps[i].load(std::memory_order_relaxed));
    }
    streamer.writeFloat(params.midiDelayLaneSpeed.load(std::memory_order_relaxed));
    streamer.writeFloat(params.midiDelayLaneSwing.load(std::memory_order_relaxed));
    streamer.writeInt32(params.midiDelayLaneJitter.load(std::memory_order_relaxed));
    streamer.writeFloat(params.midiDelayLaneSpeedCurveDepth.load(std::memory_order_relaxed));
}

// =============================================================================
// loadArpParams: Deserialize from stream (FR-012)
// =============================================================================
// Returns false without corrupting state when stream ends early
// (backward compatibility with old presets).

inline bool loadArpParams(
    ArpeggiatorParams& params,
    Steinberg::IBStreamer& streamer)
{
    Steinberg::int32 intVal = 0;
    float floatVal = 0.0f;

    if (!streamer.readInt32(intVal)) return false;
    params.operatingMode.store(std::clamp(intVal, 0, 3),
        std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    // 12 entries (0=Up..11=Markov)
    params.mode.store(std::clamp(intVal, 0, 11), std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    params.octaveRange.store(std::clamp(intVal, 1, 4), std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    params.octaveMode.store(std::clamp(intVal, 0, 1), std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    params.tempoSync.store(intVal != 0, std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    params.noteValue.store(std::clamp(intVal, 0, Parameters::kNoteValueDropdownCount - 1),
        std::memory_order_relaxed);

    if (!streamer.readFloat(floatVal)) return false;
    params.freeRate.store(std::clamp(floatVal, 0.5f, 50.0f), std::memory_order_relaxed);

    if (!streamer.readFloat(floatVal)) return false;
    params.gateLength.store(std::clamp(floatVal, 1.0f, 200.0f), std::memory_order_relaxed);

    if (!streamer.readFloat(floatVal)) return false;
    params.swing.store(std::clamp(floatVal, 0.0f, 75.0f), std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    params.latchMode.store(std::clamp(intVal, 0, 2), std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    params.retrigger.store(std::clamp(intVal, 0, 2), std::memory_order_relaxed);

    // --- Velocity Lane (072-independent-lanes, US1) ---
    // EOF-safe: if lane data is missing (Phase 3 preset), keep defaults
    if (!streamer.readInt32(intVal)) return true;  // base params loaded OK
    params.velocityLaneLength.store(std::clamp(intVal, 1, 32), std::memory_order_relaxed);

    for (int i = 0; i < 32; ++i) {
        if (!streamer.readFloat(floatVal)) return false;
        params.velocityLaneSteps[i].store(
            std::clamp(floatVal, 0.0f, 1.0f), std::memory_order_relaxed);
    }

    // --- Gate Lane (072-independent-lanes, US2) ---
    // EOF-safe: if gate lane data is missing (pre-US2 preset), keep defaults
    if (!streamer.readInt32(intVal)) return true;  // velocity lane loaded OK
    params.gateLaneLength.store(std::clamp(intVal, 1, 32), std::memory_order_relaxed);

    for (int i = 0; i < 32; ++i) {
        if (!streamer.readFloat(floatVal)) return false;
        params.gateLaneSteps[i].store(
            std::clamp(floatVal, 0.01f, 2.0f), std::memory_order_relaxed);
    }

    // --- Pitch Lane (072-independent-lanes, US3) ---
    // EOF-safe: if pitch lane data is missing (pre-US3 preset), keep defaults
    if (!streamer.readInt32(intVal)) return true;  // gate lane loaded OK
    params.pitchLaneLength.store(std::clamp(intVal, 1, 32), std::memory_order_relaxed);

    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;
        params.pitchLaneSteps[i].store(
            std::clamp(intVal, -24, 24), std::memory_order_relaxed);
    }

    // --- Modifier Lane (073-per-step-mods) ---
    // EOF-safe: if modifier data is missing entirely (Phase 4 preset), keep defaults.
    // If modifier data is partially present (truncated after length), return false (corrupt).
    if (!streamer.readInt32(intVal)) return true;  // EOF at first modifier field = Phase 4 compat
    params.modifierLaneLength.store(std::clamp(intVal, 1, 32), std::memory_order_relaxed);

    // From here, EOF signals a corrupt stream (length was present but steps are not)
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;  // Corrupt: length present but no step data
        params.modifierLaneSteps[i].store(
            std::clamp(intVal, 0, 255), std::memory_order_relaxed);
    }

    // Accent velocity
    if (!streamer.readInt32(intVal)) return false;  // Corrupt: steps present but no accentVelocity
    params.accentVelocity.store(std::clamp(intVal, 0, 127), std::memory_order_relaxed);

    // Slide time
    if (!streamer.readFloat(floatVal)) return false;  // Corrupt: accentVelocity present but no slideTime
    params.slideTime.store(std::clamp(floatVal, 0.0f, 500.0f), std::memory_order_relaxed);

    // --- Ratchet Lane (074-ratcheting) ---
    // EOF-safe: if ratchet data is missing entirely (Phase 5 preset), keep defaults.
    if (!streamer.readInt32(intVal)) return true;  // EOF at first ratchet field = Phase 5 compat
    params.ratchetLaneLength.store(std::clamp(intVal, 1, 32), std::memory_order_relaxed);

    // From here, EOF signals a corrupt stream (length was present but steps are not)
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;  // Corrupt: length present but no step data
        params.ratchetLaneSteps[i].store(
            std::clamp(intVal, 1, 4), std::memory_order_relaxed);
    }

    // --- Euclidean Timing (075-euclidean-timing) ---
    // EOF-safe: if Euclidean data is missing entirely (Phase 6 preset), keep defaults.
    if (!streamer.readInt32(intVal)) return true;  // EOF at first Euclidean field = Phase 6 compat
    params.euclideanEnabled.store(intVal != 0, std::memory_order_relaxed);

    // From here, EOF signals a corrupt stream (enabled was present but remaining fields are not)
    if (!streamer.readInt32(intVal)) return false;
    params.euclideanHits.store(std::clamp(intVal, 0, 32), std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    params.euclideanSteps.store(std::clamp(intVal, 2, 32), std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    params.euclideanRotation.store(std::clamp(intVal, 0, 31), std::memory_order_relaxed);

    // --- Condition Lane (076-conditional-trigs) ---
    // EOF-safe: if condition data is missing entirely (Phase 7 preset), keep defaults.
    if (!streamer.readInt32(intVal)) return true;  // EOF at first condition field = Phase 7 compat
    params.conditionLaneLength.store(std::clamp(intVal, 1, 32), std::memory_order_relaxed);

    // From here, EOF signals a corrupt stream (length was present but steps are not)
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;  // Corrupt: length present but no step data
        params.conditionLaneSteps[i].store(
            std::clamp(intVal, 0, 17), std::memory_order_relaxed);
    }

    // Fill toggle
    if (!streamer.readInt32(intVal)) return false;  // Corrupt: steps present but no fill toggle
    params.fillToggle.store(intVal != 0, std::memory_order_relaxed);

    // --- Spice/Dice & Humanize (077-spice-dice-humanize) ---
    // EOF-safe: if Spice/Humanize data is missing (Phase 8 preset), keep defaults (FR-038)
    if (!streamer.readFloat(floatVal)) return true;  // EOF at first Spice field = Phase 8 compat
    params.spice.store(std::clamp(floatVal, 0.0f, 1.0f), std::memory_order_relaxed);

    if (!streamer.readFloat(floatVal)) return false;  // Corrupt: spice present but no humanize
    params.humanize.store(std::clamp(floatVal, 0.0f, 1.0f), std::memory_order_relaxed);

    // --- Ratchet Swing (078-ratchet-swing) ---
    // EOF-safe: if ratchet swing data is missing (Phase 9 preset), keep default (50%)
    // Snapped to the parameter's three positions, as the controller loads it.
    if (!streamer.readFloat(floatVal)) return true;
    params.ratchetSwing.store(kRatchetShuffleValues[ratchetShuffleIndex(floatVal)],
        std::memory_order_relaxed);

    // --- Scale Mode (084-arp-scale-mode) ---
    // EOF-safe: if scale data is missing (pre-scale-mode preset), keep defaults
    if (!streamer.readInt32(intVal)) return true;  // Old preset, keep defaults
    params.scaleType.store(std::clamp(intVal, 0, 15), std::memory_order_relaxed);
    if (!streamer.readInt32(intVal)) return true;
    params.rootNote.store(std::clamp(intVal, 0, 11), std::memory_order_relaxed);
    if (!streamer.readInt32(intVal)) return true;
    params.scaleQuantizeInput.store(intVal != 0, std::memory_order_relaxed);

    // --- MIDI Output ---
    if (!streamer.readInt32(intVal)) return true;
    params.midiOut.store(intVal != 0, std::memory_order_relaxed);

    // --- Chord Lane (arp-chord-lane) ---
    if (!streamer.readInt32(intVal)) return true;
    params.chordLaneLength.store(std::clamp(intVal, 1, 32), std::memory_order_relaxed);
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;
        params.chordLaneSteps[i].store(std::clamp(intVal, 0, 4), std::memory_order_relaxed);
    }

    if (!streamer.readInt32(intVal)) return true;
    params.inversionLaneLength.store(std::clamp(intVal, 1, 32), std::memory_order_relaxed);
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;
        params.inversionLaneSteps[i].store(std::clamp(intVal, 0, 3), std::memory_order_relaxed);
    }

    if (!streamer.readInt32(intVal)) return true;
    params.voicingMode.store(std::clamp(intVal, 0, 3), std::memory_order_relaxed);

    // Per-lane speed multipliers (snapped to the parameter's speed set)
    {
        float speed = 1.0f;
        auto loadSpeed = [&](std::atomic<float>& target) {
            if (streamer.readFloat(speed))
                target.store(snapLaneSpeed(speed), std::memory_order_relaxed);
        };
        loadSpeed(params.velocityLaneSpeed);
        loadSpeed(params.gateLaneSpeed);
        loadSpeed(params.pitchLaneSpeed);
        loadSpeed(params.modifierLaneSpeed);
        loadSpeed(params.ratchetLaneSpeed);
        loadSpeed(params.conditionLaneSpeed);
        loadSpeed(params.chordLaneSpeed);
        loadSpeed(params.inversionLaneSpeed);
    }

    // --- v1.5 Features (optional, for backward compatibility) ---
    // Clamped to the parameter ranges, as the controller loads them.
    {
        float f = 0.0f;
        auto loadFloat = [&](std::atomic<float>& target, float lo, float hi) -> bool {
            if (!streamer.readFloat(f)) return false;
            target.store(std::clamp(f, lo, hi), std::memory_order_relaxed);
            return true;
        };

        if (!loadFloat(params.ratchetDecay, 0.0f, 100.0f)) return true;
        if (!loadFloat(params.strumTime, 0.0f, 100.0f)) return true;
        if (!streamer.readInt32(intVal)) return true;
        params.strumDirection.store(std::clamp(intVal, 0, 3), std::memory_order_relaxed);

        if (!loadFloat(params.velocityLaneSwing, 0.0f, 75.0f)) return true;
        if (!loadFloat(params.gateLaneSwing, 0.0f, 75.0f)) return true;
        if (!loadFloat(params.pitchLaneSwing, 0.0f, 75.0f)) return true;
        if (!loadFloat(params.modifierLaneSwing, 0.0f, 75.0f)) return true;
        if (!loadFloat(params.ratchetLaneSwing, 0.0f, 75.0f)) return true;
        if (!loadFloat(params.conditionLaneSwing, 0.0f, 75.0f)) return true;
        if (!loadFloat(params.chordLaneSwing, 0.0f, 75.0f)) return true;
        if (!loadFloat(params.inversionLaneSwing, 0.0f, 75.0f)) return true;
    }

    // --- v1.5 Part 2: Velocity Curve, Transpose, Per-Lane Length Jitter ---
    {
        if (!streamer.readInt32(intVal)) return true;
        params.velocityCurveType.store(std::clamp(intVal, 0, 3), std::memory_order_relaxed);
        if (!streamer.readFloat(floatVal)) return true;
        params.velocityCurveAmount.store(
            std::clamp(floatVal, 0.0f, 100.0f), std::memory_order_relaxed);
        if (!streamer.readInt32(intVal)) return true;
        params.transpose.store(std::clamp(intVal, -24, 24), std::memory_order_relaxed);

        auto loadJitter = [&](std::atomic<int>& target) -> bool {
            if (!streamer.readInt32(intVal)) return false;
            target.store(std::clamp(intVal, 0, 4), std::memory_order_relaxed);
            return true;
        };
        if (!loadJitter(params.velocityLaneJitter)) return true;
        if (!loadJitter(params.gateLaneJitter)) return true;
        if (!loadJitter(params.pitchLaneJitter)) return true;
        if (!loadJitter(params.modifierLaneJitter)) return true;
        if (!loadJitter(params.ratchetLaneJitter)) return true;
        if (!loadJitter(params.conditionLaneJitter)) return true;
        if (!loadJitter(params.chordLaneJitter)) return true;
        if (!loadJitter(params.inversionLaneJitter)) return true;
    }

    // --- v1.5 Part 3: Note Range Mapping ---
    if (!streamer.readInt32(intVal)) return true;
    params.rangeLow.store(std::clamp(intVal, 0, 127), std::memory_order_relaxed);
    if (!streamer.readInt32(intVal)) return true;
    params.rangeHigh.store(std::clamp(intVal, 0, 127), std::memory_order_relaxed);
    if (!streamer.readInt32(intVal)) return true;
    params.rangeMode.store(std::clamp(intVal, 0, 2), std::memory_order_relaxed);

    // --- v1.5 Part 3: Step Pinning ---
    if (!streamer.readInt32(intVal)) return true;
    params.pinNote.store(std::clamp(intVal, 0, 127), std::memory_order_relaxed);
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return true;
        params.pinFlags[i].store(intVal ? 1 : 0, std::memory_order_relaxed);
    }

    // --- Markov Chain Mode ---
    // EOF-safe: if Markov data is missing (pre-v1.6 preset), keep defaults.
    // From here, EOF signals a corrupt stream (preset was present but cells are not).
    if (!streamer.readInt32(intVal)) return true;
    params.markovPreset.store(std::clamp(intVal, 0, 5), std::memory_order_relaxed);
    for (size_t i = 0; i < 49; ++i) {
        if (!streamer.readFloat(floatVal)) return false;
        params.markovMatrix[i].store(
            std::clamp(floatVal, 0.0f, 1.0f), std::memory_order_relaxed);
    }

    // --- Per-Lane Speed Curve Depth ---
    // EOF-safe: pre-v1.6 presets don't have this data — keep defaults.
    {
        auto loadDepth = [&](std::atomic<float>& target) -> bool {
            if (!streamer.readFloat(floatVal)) return false;
            target.store(std::clamp(floatVal, 0.0f, 1.0f), std::memory_order_relaxed);
            return true;
        };
        if (!loadDepth(params.velocityLaneSpeedCurveDepth)) return true;
        if (!loadDepth(params.gateLaneSpeedCurveDepth)) return false;
        if (!loadDepth(params.pitchLaneSpeedCurveDepth)) return false;
        if (!loadDepth(params.modifierLaneSpeedCurveDepth)) return false;
        if (!loadDepth(params.ratchetLaneSpeedCurveDepth)) return false;
        if (!loadDepth(params.conditionLaneSpeedCurveDepth)) return false;
        if (!loadDepth(params.chordLaneSpeedCurveDepth)) return false;
        if (!loadDepth(params.inversionLaneSpeedCurveDepth)) return false;
    }

    // Per-lane speed curve point data
    {
        std::scoped_lock lock(params.speedCurveMutex_);
        for (size_t lane = 0; lane < kArpBlockSpeedCurveCount; ++lane) {
            const SpeedCurveRead read = loadSpeedCurve(params.speedCurves[lane], streamer);
            if (read == SpeedCurveRead::Absent) return true;  // pre-curve preset
            if (read == SpeedCurveRead::Cut) return false;
        }
    }

    // --- MIDI Delay Lane ---
    // EOF-safe: if MIDI delay data is missing (pre-delay preset), keep defaults
    if (!streamer.readInt32(intVal)) return true;
    params.midiDelayLaneLength.store(std::clamp(intVal, 1, 32), std::memory_order_relaxed);

    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;
        params.midiDelayTimeModeSteps[i].store(std::clamp(intVal, 0, 1), std::memory_order_relaxed);
    }
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readFloat(floatVal)) return false;
        params.midiDelayTimeSteps[i].store(std::clamp(floatVal, 0.0f, 1.0f), std::memory_order_relaxed);
    }
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;
        params.midiDelayFeedbackSteps[i].store(std::clamp(intVal, 0, 16), std::memory_order_relaxed);
    }
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readFloat(floatVal)) return false;
        params.midiDelayVelDecaySteps[i].store(std::clamp(floatVal, 0.0f, 1.0f), std::memory_order_relaxed);
    }
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;
        params.midiDelayPitchShiftSteps[i].store(std::clamp(intVal, -24, 24), std::memory_order_relaxed);
    }
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readFloat(floatVal)) return false;
        params.midiDelayGateScaleSteps[i].store(std::clamp(floatVal, 0.1f, 2.0f), std::memory_order_relaxed);
    }
    // Active flags — EOF-safe: if missing (pre-active-flag preset), keep defaults
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return true;
        params.midiDelayActiveSteps[i].store(std::clamp(intVal, 0, 1), std::memory_order_relaxed);
    }
    if (!streamer.readFloat(floatVal)) return false;
    params.midiDelayLaneSpeed.store(snapLaneSpeed(floatVal), std::memory_order_relaxed);
    if (!streamer.readFloat(floatVal)) return false;
    params.midiDelayLaneSwing.store(std::clamp(floatVal, 0.0f, 75.0f), std::memory_order_relaxed);
    if (!streamer.readInt32(intVal)) return false;
    params.midiDelayLaneJitter.store(std::clamp(intVal, 0, 4), std::memory_order_relaxed);
    if (!streamer.readFloat(floatVal)) return false;
    params.midiDelayLaneSpeedCurveDepth.store(std::clamp(floatVal, 0.0f, 1.0f), std::memory_order_relaxed);

    return true;
}

// =============================================================================
// saveSequencerNoteLaneParams: Serialize v3 appendix (spec 142)
// =============================================================================
// Writes the 8 fields of the Sequencer Note lane block in the order defined by
// contracts/state-stream-v3.md. The Playhead (3811) is NOT persisted — it's
// runtime-only output state.

inline void saveSequencerNoteLaneParams(
    const ArpeggiatorParams& params,
    Steinberg::IBStreamer& streamer)
{
    streamer.writeInt32(params.sourceMode.load(std::memory_order_relaxed));
    streamer.writeInt32(params.seqNoteLaneLength.load(std::memory_order_relaxed));
    for (int i = 0; i < 32; ++i) {
        streamer.writeInt32(
            params.seqNoteLanePitches[i].load(std::memory_order_relaxed));
    }
    for (int i = 0; i < 32; ++i) {
        streamer.writeInt32(
            params.seqNoteLaneRestFlags[i].load(std::memory_order_relaxed));
    }
    streamer.writeFloat(params.seqNoteLaneSpeed.load(std::memory_order_relaxed));
    streamer.writeFloat(params.seqNoteLaneSwing.load(std::memory_order_relaxed));
    streamer.writeInt32(params.seqNoteLaneJitter.load(std::memory_order_relaxed));
    streamer.writeFloat(
        params.seqNoteLaneSpeedCurveDepth.load(std::memory_order_relaxed));
}

// =============================================================================
// loadSequencerNoteLaneParams: Deserialize v3 appendix (spec 142)
// =============================================================================
// EOF-safe on the FIRST field (sourceMode) — that's the v2->v3 migration
// pivot. Subsequent fields return false on EOF (treated as a corrupt v3
// stream). All values are range-clamped per the validation rules in
// data-model.md.

inline bool loadSequencerNoteLaneParams(
    ArpeggiatorParams& params,
    Steinberg::IBStreamer& streamer)
{
    Steinberg::int32 intVal = 0;
    float floatVal = 0.0f;

    // EOF on the first field => v2 stream; keep defaults (FR-039a).
    if (!streamer.readInt32(intVal)) return true;
    params.sourceMode.store(std::clamp(intVal, 0, 1),
        std::memory_order_relaxed);

    // From here, EOF signals a corrupt v3 stream.
    if (!streamer.readInt32(intVal)) return false;
    params.seqNoteLaneLength.store(std::clamp(intVal, 1, 32),
        std::memory_order_relaxed);

    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;
        params.seqNoteLanePitches[i].store(std::clamp(intVal, 0, 127),
            std::memory_order_relaxed);
    }
    for (int i = 0; i < 32; ++i) {
        if (!streamer.readInt32(intVal)) return false;
        params.seqNoteLaneRestFlags[i].store(intVal != 0 ? 1 : 0,
            std::memory_order_relaxed);
    }

    if (!streamer.readFloat(floatVal)) return false;
    params.seqNoteLaneSpeed.store(snapLaneSpeed(floatVal), std::memory_order_relaxed);

    if (!streamer.readFloat(floatVal)) return false;
    params.seqNoteLaneSwing.store(std::clamp(floatVal, 0.0f, 75.0f),
        std::memory_order_relaxed);

    if (!streamer.readInt32(intVal)) return false;
    params.seqNoteLaneJitter.store(std::clamp(intVal, 0, 4),
        std::memory_order_relaxed);

    if (!streamer.readFloat(floatVal)) return false;
    params.seqNoteLaneSpeedCurveDepth.store(std::clamp(floatVal, 0.0f, 1.0f),
        std::memory_order_relaxed);

    return true;
}

// =============================================================================
// saveLateSpeedCurves / loadLateSpeedCurves: the curves of the MIDI Delay and Sequencer Note lanes (GRA-044)
// =============================================================================
// Only a state that has one holds them, or one with a seed, which follows them (writeComponentState): one without a seed
// where both are off and flat is, byte for byte, the released layout, as the factory presets are. An older Gradus
// ignores them.

inline void saveLateSpeedCurves(const ArpeggiatorParams& params, Steinberg::IBStreamer& streamer)
{
    std::scoped_lock lock(params.speedCurveMutex_);
    const auto curves = std::span(params.speedCurves).subspan<kArpBlockSpeedCurveCount>();
    if (params.randomSeed.load(std::memory_order_relaxed) == 0
        && std::ranges::all_of(curves, [](const SpeedCurveData& curve) { return curve == SpeedCurveData{}; }))
        return;
    for (const SpeedCurveData& curve : curves)
        saveSpeedCurve(curve, streamer);
}

/// @return false when the stream ends inside the curves. Without them both keep what @p params has.
inline bool loadLateSpeedCurves(ArpeggiatorParams& params, Steinberg::IBStreamer& streamer)
{
    std::scoped_lock lock(params.speedCurveMutex_);
    for (size_t lane = kArpBlockSpeedCurveCount; lane < params.speedCurves.size(); ++lane) {
        const SpeedCurveRead read = loadSpeedCurve(params.speedCurves[lane], streamer);
        if (read == SpeedCurveRead::Absent) return lane == kArpBlockSpeedCurveCount;
        if (read == SpeedCurveRead::Cut) return false;
    }
    return true;
}

// =============================================================================
// applyArpStateToParams: the state -> the controller's normalized parameters
// =============================================================================
// The one mapping of a Gradus state onto its parameters (state-path audit Phase 5). The controller reads a component
// state with readComponentState (component_state.h), the reader Processor::setState uses too, then maps it here;
// it also derives every registered default from ArpeggiatorParams{} (a fresh processor) through this mapping, so the
// two never disagree. Continuous values are normalized in double with the handler's constants, so the processor's
// denormalization (handleArpParamChange) returns the stored float exactly.

template<typename SetParamFunc>
inline void applyArpStateToParams(const ArpeggiatorParams& p, SetParamFunc setParam)
{
    using Steinberg::Vst::ParamID;
    const auto load = [](const auto& atom) { return atom.load(std::memory_order_relaxed); };
    const auto lengthNorm = [](int length) { return static_cast<double>(std::clamp(length, 1, 32) - 1) / 31.0; };
    const auto unit = [](float v) { return static_cast<double>(std::clamp(v, 0.0f, 1.0f)); };
    const auto onOff = [](bool on) { return on ? 1.0 : 0.0; };

    setParam(kArpOperatingModeId, static_cast<double>(std::clamp(load(p.operatingMode), 0, 3)) / 3.0);
    setParam(kArpModeId, static_cast<double>(std::clamp(load(p.mode), 0, 11)) / 11.0);
    setParam(kArpOctaveRangeId, static_cast<double>(std::clamp(load(p.octaveRange), 1, 4) - 1) / 3.0);
    setParam(kArpOctaveModeId, static_cast<double>(std::clamp(load(p.octaveMode), 0, 1)));
    setParam(kArpTempoSyncId, onOff(load(p.tempoSync)));
    setParam(kArpNoteValueId,
        static_cast<double>(std::clamp(load(p.noteValue), 0, Parameters::kNoteValueDropdownCount - 1))
            / (Parameters::kNoteValueDropdownCount - 1));
    setParam(kArpFreeRateId,
        Krate::Shared::arpContinuousToNormalized(Krate::Shared::kArpFreeRateRange, load(p.freeRate)));
    setParam(kArpGateLengthId,
        Krate::Shared::arpContinuousToNormalized(Krate::Shared::kArpGateLengthRange, load(p.gateLength)));
    setParam(kArpSwingId, Krate::Shared::arpContinuousToNormalized(Krate::Shared::kArpSwingRange, load(p.swing)));
    setParam(kArpLatchModeId, static_cast<double>(std::clamp(load(p.latchMode), 0, 2)) / 2.0);
    setParam(kArpRetriggerId, static_cast<double>(std::clamp(load(p.retrigger), 0, 2)) / 2.0);

    // Velocity, Gate and Pitch lanes
    setParam(kArpVelocityLaneLengthId, lengthNorm(load(p.velocityLaneLength)));
    for (int i = 0; i < 32; ++i)
        setParam(static_cast<ParamID>(kArpVelocityLaneStep0Id + i), unit(load(p.velocityLaneSteps[static_cast<size_t>(i)])));
    setParam(kArpGateLaneLengthId, lengthNorm(load(p.gateLaneLength)));
    for (int i = 0; i < 32; ++i)  // [0.01, 2.0] -> (val - 0.01) / 1.99
        setParam(static_cast<ParamID>(kArpGateLaneStep0Id + i),
            (std::clamp(static_cast<double>(load(p.gateLaneSteps[static_cast<size_t>(i)])), 0.01, 2.0) - 0.01) / 1.99);
    setParam(kArpPitchLaneLengthId, lengthNorm(load(p.pitchLaneLength)));
    for (int i = 0; i < 32; ++i)  // [-24, +24] -> (val + 24) / 48
        setParam(static_cast<ParamID>(kArpPitchLaneStep0Id + i),
            static_cast<double>(std::clamp(load(p.pitchLaneSteps[static_cast<size_t>(i)]), -24, 24) + 24) / 48.0);

    // Modifier lane, accent, slide
    setParam(kArpModifierLaneLengthId, lengthNorm(load(p.modifierLaneLength)));
    for (int i = 0; i < 32; ++i)
        setParam(static_cast<ParamID>(kArpModifierLaneStep0Id + i),
            static_cast<double>(std::clamp(load(p.modifierLaneSteps[static_cast<size_t>(i)]), 0, 255)) / 255.0);
    setParam(kArpAccentVelocityId, static_cast<double>(std::clamp(load(p.accentVelocity), 0, 127)) / 127.0);
    setParam(kArpSlideTimeId,
        Krate::Shared::arpContinuousToNormalized(Krate::Shared::kArpSlideTimeRange, load(p.slideTime)));

    // Ratchet lane, Euclidean timing
    setParam(kArpRatchetLaneLengthId, lengthNorm(load(p.ratchetLaneLength)));
    for (int i = 0; i < 32; ++i)
        setParam(static_cast<ParamID>(kArpRatchetLaneStep0Id + i),
            static_cast<double>(std::clamp(load(p.ratchetLaneSteps[static_cast<size_t>(i)]), 1, 4) - 1) / 3.0);
    setParam(kArpEuclideanEnabledId, onOff(load(p.euclideanEnabled)));
    setParam(kArpEuclideanHitsId, static_cast<double>(std::clamp(load(p.euclideanHits), 0, 32)) / 32.0);
    setParam(kArpEuclideanStepsId, static_cast<double>(std::clamp(load(p.euclideanSteps), 2, 32) - 2) / 30.0);
    setParam(kArpEuclideanRotationId, static_cast<double>(std::clamp(load(p.euclideanRotation), 0, 31)) / 31.0);

    // Condition lane, fill, spice / humanize, ratchet shuffle
    setParam(kArpConditionLaneLengthId, lengthNorm(load(p.conditionLaneLength)));
    for (int i = 0; i < 32; ++i)
        setParam(static_cast<ParamID>(kArpConditionLaneStep0Id + i),
            static_cast<double>(std::clamp(load(p.conditionLaneSteps[static_cast<size_t>(i)]), 0, 17)) / 17.0);
    setParam(kArpFillToggleId, onOff(load(p.fillToggle)));
    setParam(kArpSpiceId, unit(load(p.spice)));
    setParam(kArpHumanizeId, unit(load(p.humanize)));
    // diceTrigger is a transient action: never mapped
    setParam(kArpRatchetSwingId, static_cast<double>(ratchetShuffleIndex(load(p.ratchetSwing))) / 2.0);

    // Scale mode (the state holds the ScaleType enum; the parameter lists the display order), MIDI out
    {
        const int enumVal = std::clamp(load(p.scaleType), 0, 15);
        const int uiIndex = kArpScaleEnumToDisplay[static_cast<size_t>(enumVal)];
        setParam(kArpScaleTypeId, static_cast<double>(uiIndex) / (kArpScaleTypeCount - 1));
    }
    setParam(kArpRootNoteId, static_cast<double>(std::clamp(load(p.rootNote), 0, 11)) / (kArpRootNoteCount - 1));
    setParam(kArpScaleQuantizeInputId, onOff(load(p.scaleQuantizeInput)));
    setParam(kArpMidiOutId, onOff(load(p.midiOut)));

    // Chord and inversion lanes, voicing
    setParam(kArpChordLaneLengthId, lengthNorm(load(p.chordLaneLength)));
    for (int i = 0; i < 32; ++i)
        setParam(static_cast<ParamID>(kArpChordLaneStep0Id + i),
            static_cast<double>(std::clamp(load(p.chordLaneSteps[static_cast<size_t>(i)]), 0, 4)) / 4.0);
    setParam(kArpInversionLaneLengthId, lengthNorm(load(p.inversionLaneLength)));
    for (int i = 0; i < 32; ++i)
        setParam(static_cast<ParamID>(kArpInversionLaneStep0Id + i),
            static_cast<double>(std::clamp(load(p.inversionLaneSteps[static_cast<size_t>(i)]), 0, 3)) / 3.0);
    setParam(kArpVoicingModeId, static_cast<double>(std::clamp(load(p.voicingMode), 0, 3)) / 3.0);

    // Per-lane speed, swing, jitter and speed-curve depth (lane order: Vel, Gate, Pitch, Mod, Ratchet, Cond, Chord,
    // Inv)
    const std::array<const std::atomic<float>*, 8> speeds = {
        &p.velocityLaneSpeed, &p.gateLaneSpeed, &p.pitchLaneSpeed, &p.modifierLaneSpeed,
        &p.ratchetLaneSpeed, &p.conditionLaneSpeed, &p.chordLaneSpeed, &p.inversionLaneSpeed};
    const std::array<const std::atomic<float>*, 8> swings = {
        &p.velocityLaneSwing, &p.gateLaneSwing, &p.pitchLaneSwing, &p.modifierLaneSwing,
        &p.ratchetLaneSwing, &p.conditionLaneSwing, &p.chordLaneSwing, &p.inversionLaneSwing};
    const std::array<const std::atomic<int>*, 8> jitters = {
        &p.velocityLaneJitter, &p.gateLaneJitter, &p.pitchLaneJitter, &p.modifierLaneJitter,
        &p.ratchetLaneJitter, &p.conditionLaneJitter, &p.chordLaneJitter, &p.inversionLaneJitter};
    const std::array<const std::atomic<float>*, 8> depths = {
        &p.velocityLaneSpeedCurveDepth, &p.gateLaneSpeedCurveDepth, &p.pitchLaneSpeedCurveDepth,
        &p.modifierLaneSpeedCurveDepth, &p.ratchetLaneSpeedCurveDepth, &p.conditionLaneSpeedCurveDepth,
        &p.chordLaneSpeedCurveDepth, &p.inversionLaneSpeedCurveDepth};
    static constexpr std::array<ParamID, 8> kSpeedIds = {
        kArpVelocityLaneSpeedId, kArpGateLaneSpeedId, kArpPitchLaneSpeedId, kArpModifierLaneSpeedId,
        kArpRatchetLaneSpeedId, kArpConditionLaneSpeedId, kArpChordLaneSpeedId, kArpInversionLaneSpeedId};
    static constexpr std::array<ParamID, 8> kSwingIds = {
        kArpVelocityLaneSwingId, kArpGateLaneSwingId, kArpPitchLaneSwingId, kArpModifierLaneSwingId,
        kArpRatchetLaneSwingId, kArpConditionLaneSwingId, kArpChordLaneSwingId, kArpInversionLaneSwingId};
    static constexpr std::array<ParamID, 8> kJitterIds = {
        kArpVelocityLaneJitterId, kArpGateLaneJitterId, kArpPitchLaneJitterId, kArpModifierLaneJitterId,
        kArpRatchetLaneJitterId, kArpConditionLaneJitterId, kArpChordLaneJitterId, kArpInversionLaneJitterId};
    static constexpr std::array<ParamID, 8> kDepthIds = {
        kArpVelocityLaneSpeedCurveDepthId, kArpGateLaneSpeedCurveDepthId, kArpPitchLaneSpeedCurveDepthId,
        kArpModifierLaneSpeedCurveDepthId, kArpRatchetLaneSpeedCurveDepthId, kArpConditionLaneSpeedCurveDepthId,
        kArpChordLaneSpeedCurveDepthId, kArpInversionLaneSpeedCurveDepthId};
    for (size_t lane = 0; lane < 8; ++lane) {
        setParam(kSpeedIds[lane], speedValueToNormalized(load(*speeds[lane])));
        setParam(kSwingIds[lane], std::clamp(static_cast<double>(load(*swings[lane])), 0.0, 75.0) / 75.0);
        setParam(kJitterIds[lane], static_cast<double>(std::clamp(load(*jitters[lane]), 0, 4)) / 4.0);
        setParam(kDepthIds[lane], unit(load(*depths[lane])));
    }

    // v1.5: ratchet decay, strum, velocity curve, transpose, note range, step pinning
    setParam(kArpRatchetDecayId, std::clamp(static_cast<double>(load(p.ratchetDecay)), 0.0, 100.0) / 100.0);
    setParam(kArpStrumTimeId, std::clamp(static_cast<double>(load(p.strumTime)), 0.0, 100.0) / 100.0);
    setParam(kArpStrumDirectionId, static_cast<double>(std::clamp(load(p.strumDirection), 0, 3)) / 3.0);
    setParam(kArpVelocityCurveTypeId, static_cast<double>(std::clamp(load(p.velocityCurveType), 0, 3)) / 3.0);
    setParam(kArpVelocityCurveAmountId,
        std::clamp(static_cast<double>(load(p.velocityCurveAmount)), 0.0, 100.0) / 100.0);
    setParam(kArpTransposeId, static_cast<double>(std::clamp(load(p.transpose), -24, 24) + 24) / 48.0);
    setParam(kArpRangeLowId, static_cast<double>(std::clamp(load(p.rangeLow), 0, 127)) / 127.0);
    setParam(kArpRangeHighId, static_cast<double>(std::clamp(load(p.rangeHigh), 0, 127)) / 127.0);
    setParam(kArpRangeModeId, static_cast<double>(std::clamp(load(p.rangeMode), 0, 2)) / 2.0);
    setParam(kArpPinNoteId, static_cast<double>(std::clamp(load(p.pinNote), 0, 127)) / 127.0);
    for (int i = 0; i < 32; ++i)
        setParam(static_cast<ParamID>(kArpPinFlagStep0Id + i), onOff(load(p.pinFlags[static_cast<size_t>(i)]) != 0));

    // Markov chain: the preset selector (6 entries over 5 steps) and the 49 cells. setParamNormalized never writes
    // cells from the preset (only the editor's pick does), so the order does not matter.
    setParam(kArpMarkovPresetId, static_cast<double>(std::clamp(load(p.markovPreset), 0, 5)) / 5.0);
    for (int i = 0; i < 49; ++i)
        setParam(static_cast<ParamID>(kArpMarkovCell00Id + i), unit(load(p.markovMatrix[static_cast<size_t>(i)])));

    // MIDI Delay lane
    setParam(kArpMidiDelayLaneLengthId, lengthNorm(load(p.midiDelayLaneLength)));
    for (int i = 0; i < 32; ++i) {
        const auto s = static_cast<size_t>(i);
        setParam(static_cast<ParamID>(kArpMidiDelayTimeModeStep0Id + i), onOff(load(p.midiDelayTimeModeSteps[s]) != 0));
        setParam(static_cast<ParamID>(kArpMidiDelayTimeStep0Id + i), unit(load(p.midiDelayTimeSteps[s])));
        setParam(static_cast<ParamID>(kArpMidiDelayFeedbackStep0Id + i),
            static_cast<double>(std::clamp(load(p.midiDelayFeedbackSteps[s]), 0, 16)) / 16.0);
        setParam(static_cast<ParamID>(kArpMidiDelayVelDecayStep0Id + i), unit(load(p.midiDelayVelDecaySteps[s])));
        setParam(static_cast<ParamID>(kArpMidiDelayPitchShiftStep0Id + i),
            static_cast<double>(std::clamp(load(p.midiDelayPitchShiftSteps[s]), -24, 24) + 24) / 48.0);
        setParam(static_cast<ParamID>(kArpMidiDelayGateScaleStep0Id + i),
            (std::clamp(static_cast<double>(load(p.midiDelayGateScaleSteps[s])), 0.1, 2.0) - 0.1) / 1.9);
        setParam(static_cast<ParamID>(kArpMidiDelayActiveStep0Id + i), onOff(load(p.midiDelayActiveSteps[s]) != 0));
    }
    setParam(kArpMidiDelayLaneSpeedId, speedValueToNormalized(load(p.midiDelayLaneSpeed)));
    setParam(kArpMidiDelayLaneSwingId, std::clamp(static_cast<double>(load(p.midiDelayLaneSwing)), 0.0, 75.0) / 75.0);
    setParam(kArpMidiDelayLaneJitterId, static_cast<double>(std::clamp(load(p.midiDelayLaneJitter), 0, 4)) / 4.0);
    setParam(kArpMidiDelayLaneSpeedCurveDepthId, unit(load(p.midiDelayLaneSpeedCurveDepth)));

    // Sequencer Note lane (spec 142)
    setParam(kArpSourceModeId, std::clamp(load(p.sourceMode), 0, 1) == 1 ? 1.0 : 0.0);
    setParam(kArpSequencerNoteLaneLengthId, lengthNorm(load(p.seqNoteLaneLength)));
    for (int i = 0; i < 32; ++i) {
        const auto s = static_cast<size_t>(i);
        setParam(static_cast<ParamID>(kArpSequencerNoteLaneStep0Id + i),
            static_cast<double>(std::clamp(load(p.seqNoteLanePitches[s]), 0, 127)) / 127.0);
        setParam(static_cast<ParamID>(kArpSequencerNoteLaneRestStep0Id + i), onOff(load(p.seqNoteLaneRestFlags[s]) != 0));
    }
    setParam(kArpSequencerNoteLaneSpeedId, speedValueToNormalized(load(p.seqNoteLaneSpeed)));
    setParam(kArpSequencerNoteLaneSwingId,
        std::clamp(static_cast<double>(load(p.seqNoteLaneSwing)), 0.0, 75.0) / 75.0);
    setParam(kArpSequencerNoteLaneJitterId, static_cast<double>(std::clamp(load(p.seqNoteLaneJitter), 0, 4)) / 4.0);
    setParam(kArpSequencerNoteLaneSpeedCurveDepthId, unit(load(p.seqNoteLaneSpeedCurveDepth)));
}


// =============================================================================
// assignArpState: a read state -> the processor's live parameters
// =============================================================================
// Processor::setState reads a component state into a fresh ArpeggiatorParams (the defaults: a load is decided by the
// stream alone) and copies it here, field by field, as stored (no normalized round trip). The speed curves are copied
// under @p dst's curve lock; diceTrigger (a transient action) and speedCurveEnabledFlags (setState derives them from
// the curves) are not state.

inline void assignArpState(ArpeggiatorParams& dst, const ArpeggiatorParams& src)
{
    const auto cp = [](auto& to, const auto& from) { to.store(from.load(std::memory_order_relaxed), std::memory_order_relaxed); };
    const auto cpAll = [&cp](auto& to, const auto& from) {
        for (size_t i = 0; i < to.size(); ++i) cp(to[i], from[i]);
    };
    cp(dst.operatingMode, src.operatingMode);
    cp(dst.mode, src.mode);
    cp(dst.octaveRange, src.octaveRange);
    cp(dst.octaveMode, src.octaveMode);
    cp(dst.tempoSync, src.tempoSync);
    cp(dst.noteValue, src.noteValue);
    cp(dst.freeRate, src.freeRate);
    cp(dst.gateLength, src.gateLength);
    cp(dst.swing, src.swing);
    cp(dst.latchMode, src.latchMode);
    cp(dst.retrigger, src.retrigger);
    cp(dst.velocityLaneLength, src.velocityLaneLength);
    cpAll(dst.velocityLaneSteps, src.velocityLaneSteps);
    cp(dst.gateLaneLength, src.gateLaneLength);
    cpAll(dst.gateLaneSteps, src.gateLaneSteps);
    cp(dst.pitchLaneLength, src.pitchLaneLength);
    cpAll(dst.pitchLaneSteps, src.pitchLaneSteps);
    cp(dst.modifierLaneLength, src.modifierLaneLength);
    cpAll(dst.modifierLaneSteps, src.modifierLaneSteps);
    cp(dst.accentVelocity, src.accentVelocity);
    cp(dst.slideTime, src.slideTime);
    cp(dst.ratchetLaneLength, src.ratchetLaneLength);
    cpAll(dst.ratchetLaneSteps, src.ratchetLaneSteps);
    cp(dst.euclideanEnabled, src.euclideanEnabled);
    cp(dst.euclideanHits, src.euclideanHits);
    cp(dst.euclideanSteps, src.euclideanSteps);
    cp(dst.euclideanRotation, src.euclideanRotation);
    cp(dst.conditionLaneLength, src.conditionLaneLength);
    cpAll(dst.conditionLaneSteps, src.conditionLaneSteps);
    cp(dst.fillToggle, src.fillToggle);
    cp(dst.spice, src.spice);
    cp(dst.humanize, src.humanize);
    cp(dst.ratchetSwing, src.ratchetSwing);
    cp(dst.scaleType, src.scaleType);
    cp(dst.rootNote, src.rootNote);
    cp(dst.scaleQuantizeInput, src.scaleQuantizeInput);
    cp(dst.midiOut, src.midiOut);
    cp(dst.chordLaneLength, src.chordLaneLength);
    cpAll(dst.chordLaneSteps, src.chordLaneSteps);
    cp(dst.inversionLaneLength, src.inversionLaneLength);
    cpAll(dst.inversionLaneSteps, src.inversionLaneSteps);
    cp(dst.voicingMode, src.voicingMode);
    cp(dst.velocityLaneSpeed, src.velocityLaneSpeed);
    cp(dst.gateLaneSpeed, src.gateLaneSpeed);
    cp(dst.pitchLaneSpeed, src.pitchLaneSpeed);
    cp(dst.modifierLaneSpeed, src.modifierLaneSpeed);
    cp(dst.ratchetLaneSpeed, src.ratchetLaneSpeed);
    cp(dst.conditionLaneSpeed, src.conditionLaneSpeed);
    cp(dst.chordLaneSpeed, src.chordLaneSpeed);
    cp(dst.inversionLaneSpeed, src.inversionLaneSpeed);
    cp(dst.ratchetDecay, src.ratchetDecay);
    cp(dst.strumTime, src.strumTime);
    cp(dst.strumDirection, src.strumDirection);
    cp(dst.velocityLaneSwing, src.velocityLaneSwing);
    cp(dst.gateLaneSwing, src.gateLaneSwing);
    cp(dst.pitchLaneSwing, src.pitchLaneSwing);
    cp(dst.modifierLaneSwing, src.modifierLaneSwing);
    cp(dst.ratchetLaneSwing, src.ratchetLaneSwing);
    cp(dst.conditionLaneSwing, src.conditionLaneSwing);
    cp(dst.chordLaneSwing, src.chordLaneSwing);
    cp(dst.inversionLaneSwing, src.inversionLaneSwing);
    cp(dst.velocityCurveType, src.velocityCurveType);
    cp(dst.velocityCurveAmount, src.velocityCurveAmount);
    cp(dst.transpose, src.transpose);
    cp(dst.velocityLaneJitter, src.velocityLaneJitter);
    cp(dst.gateLaneJitter, src.gateLaneJitter);
    cp(dst.pitchLaneJitter, src.pitchLaneJitter);
    cp(dst.modifierLaneJitter, src.modifierLaneJitter);
    cp(dst.ratchetLaneJitter, src.ratchetLaneJitter);
    cp(dst.conditionLaneJitter, src.conditionLaneJitter);
    cp(dst.chordLaneJitter, src.chordLaneJitter);
    cp(dst.inversionLaneJitter, src.inversionLaneJitter);
    cp(dst.rangeLow, src.rangeLow);
    cp(dst.rangeHigh, src.rangeHigh);
    cp(dst.rangeMode, src.rangeMode);
    cp(dst.pinNote, src.pinNote);
    cpAll(dst.pinFlags, src.pinFlags);
    cp(dst.markovPreset, src.markovPreset);
    cpAll(dst.markovMatrix, src.markovMatrix);
    cp(dst.velocityLaneSpeedCurveDepth, src.velocityLaneSpeedCurveDepth);
    cp(dst.gateLaneSpeedCurveDepth, src.gateLaneSpeedCurveDepth);
    cp(dst.pitchLaneSpeedCurveDepth, src.pitchLaneSpeedCurveDepth);
    cp(dst.modifierLaneSpeedCurveDepth, src.modifierLaneSpeedCurveDepth);
    cp(dst.ratchetLaneSpeedCurveDepth, src.ratchetLaneSpeedCurveDepth);
    cp(dst.conditionLaneSpeedCurveDepth, src.conditionLaneSpeedCurveDepth);
    cp(dst.chordLaneSpeedCurveDepth, src.chordLaneSpeedCurveDepth);
    cp(dst.inversionLaneSpeedCurveDepth, src.inversionLaneSpeedCurveDepth);
    cp(dst.midiDelayLaneLength, src.midiDelayLaneLength);
    cpAll(dst.midiDelayTimeModeSteps, src.midiDelayTimeModeSteps);
    cpAll(dst.midiDelayTimeSteps, src.midiDelayTimeSteps);
    cpAll(dst.midiDelayFeedbackSteps, src.midiDelayFeedbackSteps);
    cpAll(dst.midiDelayVelDecaySteps, src.midiDelayVelDecaySteps);
    cpAll(dst.midiDelayPitchShiftSteps, src.midiDelayPitchShiftSteps);
    cpAll(dst.midiDelayGateScaleSteps, src.midiDelayGateScaleSteps);
    cpAll(dst.midiDelayActiveSteps, src.midiDelayActiveSteps);
    cp(dst.midiDelayLaneSpeed, src.midiDelayLaneSpeed);
    cp(dst.midiDelayLaneSwing, src.midiDelayLaneSwing);
    cp(dst.midiDelayLaneJitter, src.midiDelayLaneJitter);
    cp(dst.midiDelayLaneSpeedCurveDepth, src.midiDelayLaneSpeedCurveDepth);
    cp(dst.sourceMode, src.sourceMode);
    cp(dst.seqNoteLaneLength, src.seqNoteLaneLength);
    cpAll(dst.seqNoteLanePitches, src.seqNoteLanePitches);
    cpAll(dst.seqNoteLaneRestFlags, src.seqNoteLaneRestFlags);
    cp(dst.seqNoteLaneSpeed, src.seqNoteLaneSpeed);
    cp(dst.seqNoteLaneSwing, src.seqNoteLaneSwing);
    cp(dst.seqNoteLaneJitter, src.seqNoteLaneJitter);
    cp(dst.seqNoteLaneSpeedCurveDepth, src.seqNoteLaneSpeedCurveDepth);
    cp(dst.randomSeed, src.randomSeed);
    {
        std::scoped_lock lock(dst.speedCurveMutex_);
        dst.speedCurves = src.speedCurves;
    }
}

} // namespace Gradus
