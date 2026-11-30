#pragma once

// ==============================================================================
// Ruinae factory preset definitions: the data, never the bytes
// ==============================================================================
// The Ruinae preset generator describes each factory preset with these structs,
// in the state stream's units, member for member the same names as the
// processor's parameter packs. It writes no state itself:
// tools/ruinae_preset_generator.cpp copies a definition into the packs
// (copyDefinition, below), encodes them with the processor's own writer
// (Ruinae::writeStatePacks), loads that into the real Processor and saves what
// Processor::getState returns (state-path audit T4, route C).
//
// A field added to the processor's state needs its member here (same name),
// in copyDefinition and in plugins/ruinae/tests/unit/preset_definition_fields.h;
// plugins/ruinae/tests/unit/preset_format_compat_test.cpp fails until it is.
// ==============================================================================

#include "parameters/arpeggiator_params.h"  // plugins/ruinae/src
#include "parameters/state_packs.h"
#include "ui/mod_matrix_types.h"           // plugins/shared/src

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <type_traits>

namespace RuinaeFormat {

// ==============================================================================
// Constants
// ==============================================================================

// Note value default index (1/8 note = index 10)
static constexpr int kNoteValueDefaultIndex = 10;

// Arp step flags
static constexpr int kStepActive = 0x01;
static constexpr int kStepTie    = 0x02;
static constexpr int kStepSlide  = 0x04;
static constexpr int kStepAccent = 0x08;

// ==============================================================================
// Preset State Sub-Structs (defaults match *Params struct constructors)
// ==============================================================================

struct GlobalState {
    float masterGain = 1.0f;
    int32_t voiceMode = 0;
    int32_t polyphony = 8;
    int32_t softLimit = 1; // true
    float width = 1.0f;
    float spread = 0.0f;
};

struct OscState {
    // Existing fields
    int32_t type = 0;
    float tuneSemitones = 0.0f;
    float fineCents = 0.0f;
    float level = 1.0f;
    float phase = 0.0f;
    // PolyBLEP / Wavetable
    int32_t waveform = 1; // Sawtooth
    float pulseWidth = 0.5f;
    float phaseMod = 0.0f;
    float freqMod = 0.0f;
    // Phase Distortion
    int32_t pdWaveform = 0;
    float pdDistortion = 0.0f;
    // Sync
    float syncRatio = 2.0f;
    int32_t syncWaveform = 1;
    int32_t syncMode = 0;
    float syncAmount = 1.0f;
    float syncPulseWidth = 0.5f;
    // Additive
    int32_t additivePartials = 16;
    float additiveTilt = 0.0f;
    float additiveInharm = 0.0f;
    // Chaos
    int32_t chaosAttractor = 0;
    float chaosAmount = 0.5f;
    float chaosCoupling = 0.0f;
    int32_t chaosOutput = 0;
    // Particle
    float particleScatter = 3.0f;
    float particleDensity = 16.0f;
    float particleLifetime = 200.0f;
    int32_t particleSpawnMode = 0;
    int32_t particleEnvType = 0;
    float particleDrift = 0.0f;
    // Formant
    int32_t formantVowel = 0;
    float formantMorph = 0.0f;
    // Spectral Freeze
    float spectralPitch = 0.0f;
    float spectralTilt = 0.0f;
    float spectralFormant = 0.0f;
    // Noise
    int32_t noiseColor = 0;
};

struct MixerState {
    int32_t mode = 0;
    float position = 0.5f;
    float tilt = 0.0f;
    float shift = 0.5f; // 0.5 = no shift (Spectral Shift is audible from state v9)
};

struct FilterState {
    int32_t type = 0;
    float cutoffHz = 20000.0f;
    float resonance = 0.707f;  // Butterworth; matches GlobalFilterState
    float envAmount = 0.0f;
    float keyTrack = 0.0f;
    int32_t ladderSlope = 4;
    float ladderDrive = 0.0f;
    float formantMorph = 0.0f;
    float formantGender = 0.0f;
    float combDamping = 0.0f;
    int32_t svfSlope = 1;
    float svfDrive = 0.0f;
    float svfGain = 0.0f;
    int32_t envSubType = 0;
    float envSensitivity = 0.0f;
    float envDepth = 1.0f;
    float envAttack = 10.0f;
    float envRelease = 100.0f;
    int32_t envDirection = 0;
    float selfOscGlide = 0.0f;
    float selfOscExtMix = 0.5f;
    float selfOscShape = 0.0f;
    float selfOscRelease = 500.0f;
};

struct DistortionState {
    int32_t type = 0;
    float drive = 0.0f;
    float character = 0.5f;
    float mix = 1.0f;
    int32_t chaosModel = 0;
    float chaosSpeed = 0.5f;
    float chaosCoupling = 0.0f;
    int32_t spectralMode = 0;
    int32_t spectralCurve = 0;
    float spectralBits = 1.0f;
    float grainSize = 0.47f;
    float grainDensity = 0.43f;
    float grainVariation = 0.0f;
    float grainJitter = 0.0f;
    int32_t foldType = 0;
    int32_t tapeModel = 0;
    float tapeSaturation = 0.5f;
    float tapeBias = 0.5f;
    // Ring Modulator
    float ringFreq = 0.6882f;         // normalized log-mapped to 440 Hz
    int32_t ringFreqMode = 1;         // 0=Free, 1=NoteTrack
    float ringRatio = 0.1111f;        // normalized linear-mapped to 2.0
    int32_t ringWaveform = 0;         // 0-4 (Sine/Tri/Saw/Sq/Noise)
    float ringStereoSpread = 0.0f;    // 0-1
};

struct TranceGateState {
    int32_t enabled = 0; // false
    int32_t numSteps = 16;
    float rateHz = 4.0f;
    float depth = 1.0f;
    float attackMs = 2.0f;
    float releaseMs = 10.0f;
    int32_t tempoSync = 1; // true
    int32_t noteValue = kNoteValueDefaultIndex;
    // v2 fields
    int32_t euclideanEnabled = 0;
    int32_t euclideanHits = 4;
    int32_t euclideanRotation = 0;
    float phaseOffset = 0.0f;
    // 32 step levels (default 1.0)
    float stepLevels[32]{};
    // Retrigger depth (v2 addition)
    float retriggerDepth = 0.0f;

    TranceGateState() {
        for (auto& level : stepLevels)
            level = 1.0f;
    }
};

struct EnvelopeState {
    float attackMs;
    float decayMs;
    float sustain;
    float releaseMs;
    float attackCurve = 0.0f;
    float decayCurve = 0.0f;
    float releaseCurve = 0.0f;
    float bezierEnabled = 0.0f;
    float bezierAttackCp1X = 0.33f;
    float bezierAttackCp1Y = 0.33f;
    float bezierAttackCp2X = 0.67f;
    float bezierAttackCp2Y = 0.67f;
    float bezierDecayCp1X = 0.33f;
    float bezierDecayCp1Y = 0.67f;
    float bezierDecayCp2X = 0.67f;
    float bezierDecayCp2Y = 0.33f;
    float bezierReleaseCp1X = 0.33f;
    float bezierReleaseCp1Y = 0.67f;
    float bezierReleaseCp2X = 0.67f;
    float bezierReleaseCp2Y = 0.33f;
};

// AmpEnvParams: attack=10, decay=100, sustain=0.8, release=200
struct AmpEnvState : EnvelopeState {
    AmpEnvState() {
        attackMs = 10.0f;
        decayMs = 100.0f;
        sustain = 0.8f;
        releaseMs = 200.0f;
        // AmpEnv bezier defaults differ: attack cp1Y=0.33, cp2Y=0.67
        bezierAttackCp1Y = 0.33f;
        bezierAttackCp2Y = 0.67f;
    }
};

// FilterEnvParams: attack=10, decay=200, sustain=0.5, release=300
struct FilterEnvState : EnvelopeState {
    FilterEnvState() {
        attackMs = 10.0f;
        decayMs = 200.0f;
        sustain = 0.5f;
        releaseMs = 300.0f;
    }
};

// ModEnvParams: attack=10, decay=300, sustain=0.5, release=500
struct ModEnvState : EnvelopeState {
    ModEnvState() {
        attackMs = 10.0f;
        decayMs = 300.0f;
        sustain = 0.5f;
        releaseMs = 500.0f;
    }
};

struct LFOBaseState {
    float rateHz = 1.0f;
    int32_t shape = 0;
    float depth = 1.0f;
    int32_t sync = 1; // true
};

struct LFOExtState {
    float phaseOffset = 0.0f;
    int32_t retrigger = 1; // true
    int32_t noteValue = kNoteValueDefaultIndex;
    int32_t unipolar = 0; // false
    float fadeInMs = 0.0f;
    float symmetry = 0.5f;
    int32_t quantizeSteps = 0;
};

struct ChaosModState {
    float rateHz = 1.0f;
    int32_t type = 0;
    float depth = 1.0f;
    int32_t sync = 0; // false
    int32_t noteValue = kNoteValueDefaultIndex;
};

struct ModMatrixSlotState {
    int32_t source = 0;
    int32_t dest = 0;
    float amount = 0.0f;
    int32_t curve = 0;
    float smoothMs = 0.0f;
    int32_t scale = 2;
    int32_t bypass = 0;
};

struct ModMatrixState {
    std::array<ModMatrixSlotState, 8> slots;
};

struct GlobalFilterState {
    int32_t enabled = 0; // false
    int32_t type = 0;
    float cutoffHz = 1000.0f;
    float resonance = 0.707f;
};

struct DelayState {
    // Common
    int32_t type = 0;
    float timeMs = 500.0f;
    float feedback = 0.4f;
    float mix = 0.5f;
    int32_t sync = 1; // true
    int32_t noteValue = kNoteValueDefaultIndex;
    // Digital
    int32_t digitalEra = 0;
    float digitalAge = 0.0f;
    int32_t digitalLimiter = 0;
    float digitalModDepth = 0.0f;
    float digitalModRateHz = 1.0f;
    int32_t digitalModWaveform = 0;
    float digitalWidth = 100.0f;
    float digitalWavefoldAmt = 0.0f;
    int32_t digitalWavefoldModel = 0;
    float digitalWavefoldSym = 0.0f;
    // Tape
    float tapeInertiaMs = 300.0f;
    float tapeWear = 0.0f;
    float tapeSaturation = 0.5f;
    float tapeAge = 0.0f;
    int32_t tapeSpliceEnabled = 0; // false
    float tapeSpliceIntensity = 0.0f;
    int32_t tapeHead1Enabled = 1; // true
    float tapeHead1Level = 0.0f;
    float tapeHead1Pan = 0.0f;
    int32_t tapeHead2Enabled = 1; // true
    float tapeHead2Level = 0.0f;
    float tapeHead2Pan = 0.0f;
    int32_t tapeHead3Enabled = 1; // true
    float tapeHead3Level = 0.0f;
    float tapeHead3Pan = 0.0f;
    // Granular
    float granularSizeMs = 100.0f;
    float granularDensity = 10.0f;
    float granularPitch = 0.0f;
    float granularPitchSpray = 0.0f;
    int32_t granularPitchQuant = 0;
    float granularPosSpray = 0.0f;
    float granularReverseProb = 0.0f;
    float granularPanSpray = 0.0f;
    float granularJitter = 0.0f;
    float granularTexture = 0.0f;
    float granularWidth = 1.0f;
    int32_t granularEnvelope = 0;
    int32_t granularFreeze = 0; // false
    // Spectral
    int32_t spectralFFTSize = 1;
    float spectralSpreadMs = 0.0f;
    int32_t spectralDirection = 0;
    int32_t spectralCurve = 0;
    float spectralTilt = 0.0f;
    float spectralDiffusion = 0.0f;
    float spectralWidth = 0.0f;
    int32_t spectralFreeze = 0; // false
    // PingPong
    int32_t pingPongRatio = 0;
    float pingPongCrossFeed = 1.0f;
    float pingPongWidth = 100.0f;
    float pingPongModDepth = 0.0f;
    float pingPongModRateHz = 1.0f;
};

struct ReverbState {
    float size = 0.5f;
    float damping = 0.5f;
    float width = 1.0f;
    float mix = 0.5f;
    float preDelayMs = 0.0f;
    float diffusion = 0.7f;
    int32_t freeze = 0; // false
    float modRateHz = 0.5f;
    float modDepth = 0.0f;
};

struct MonoModeState {
    int32_t priority = 0;
    int32_t legato = 0; // false
    float portamentoTimeMs = 0.0f;
    int32_t portaMode = 0;
};

struct VoiceRouteState {
    int8_t source = 0;
    int8_t destination = 0;
    float amount = 0.0f;
    int8_t curve = 0;
    float smoothMs = 0.0f;
    int8_t scale = 2;
    int8_t bypass = 0;
    int8_t active = 0;
};

struct PhaserState {
    float rateHz = 0.5f;
    float depth = 0.5f;
    float feedback = 0.5f;
    float mix = 0.5f;
    int32_t stages = 1;
    float centerFreqHz = 1000.0f;
    float stereoSpread = 0.0f;
    int32_t waveform = 0;
    int32_t sync = 0; // false
    int32_t noteValue = kNoteValueDefaultIndex;
};

struct FlangerState {
    float rateHz = 0.5f;
    float depth = 0.5f;
    float feedback = 0.0f;
    float mix = 0.5f;
    float stereoSpread = 90.0f;
    int32_t waveform = 1; // Triangle
    int32_t sync = 0; // false
    int32_t noteValue = kNoteValueDefaultIndex;
};

struct ChorusState {
    float rateHz = 0.5f;
    float depth = 0.5f;
    float feedback = 0.0f;
    float mix = 0.5f;
    float stereoSpread = 180.0f;
    int32_t voices = 2;
    int32_t waveform = 1; // Triangle
    int32_t sync = 0; // false
    int32_t noteValue = kNoteValueDefaultIndex;
};

struct MacroState {
    float values[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

struct RunglerState {
    float osc1FreqHz = 2.0f;
    float osc2FreqHz = 3.0f;
    float depth = 0.0f;
    float filter = 0.0f;
    int32_t bits = 8;
    int32_t loopMode = 0; // false
};

struct SettingsState {
    float pitchBendRangeSemitones = 2.0f;
    int32_t velocityCurve = 0;
    float tuningReferenceHz = 440.0f;
    int32_t voiceAllocMode = 1; // Oldest
    int32_t voiceStealMode = 0; // Hard
    int32_t gainCompensation = 1; // true
};

struct EnvFollowerState {
    float sensitivity = 0.5f;
    float attackMs = 10.0f;
    float releaseMs = 100.0f;
};

struct SampleHoldState {
    float rateHz = 4.0f;
    int32_t sync = 0; // false
    int32_t noteValue = kNoteValueDefaultIndex;
    float slewMs = 0.0f;
};

struct RandomState {
    float rateHz = 4.0f;
    int32_t sync = 0; // false
    int32_t noteValue = kNoteValueDefaultIndex;
    float smoothness = 0.0f;
};

struct PitchFollowerState {
    float minHz = 80.0f;
    float maxHz = 2000.0f;
    float confidence = 0.5f;
    float speedMs = 50.0f;
};

struct TransientState {
    float sensitivity = 0.5f;
    float attackMs = 2.0f;
    float decayMs = 50.0f;
};

// Voice LFO (version 9+, appended after the arp pack)
struct VoiceLfoState {
    float rateHz = 1.0f;  // 0.01-50 Hz
    int32_t shape = 0;    // Waveform: 0=Sine
};

struct HarmonizerState {
    int32_t harmonyMode = 0;
    int32_t key = 0;
    int32_t scale = 0;
    int32_t pitchShiftMode = 0;
    int32_t formantPreserve = 0; // false
    int32_t numVoices = 4;
    float dryLevelDb = 0.0f;
    float wetLevelDb = -6.0f;
    // Per-voice (4 voices)
    int32_t voiceInterval[4] = {0, 0, 0, 0};
    float voiceLevelDb[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float voicePan[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float voiceDelayMs[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float voiceDetuneCents[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

struct ArpState {
    // Base params (11 values)
    int32_t operatingMode = 0; // 0=Off, 1=MIDI, 2=Mod, 3=MIDI+Mod
    int32_t mode = 0; // Up
    int32_t octaveRange = 1;
    int32_t octaveMode = 0; // Sequential
    int32_t tempoSync = 1; // true
    int32_t noteValue = kNoteValueDefaultIndex; // 1/8 note
    float freeRate = 4.0f;
    float gateLength = 80.0f;
    float swing = 0.0f;
    int32_t latchMode = 0; // Off
    int32_t retrigger = 0; // Off

    // Velocity lane
    int32_t velocityLaneLength = 16;
    float velocityLaneSteps[32]{};

    // Gate lane
    int32_t gateLaneLength = 16;
    float gateLaneSteps[32]{};

    // Pitch lane
    int32_t pitchLaneLength = 16;
    int32_t pitchLaneSteps[32]{}; // all 0

    // Modifier lane
    int32_t modifierLaneLength = 16;
    int32_t modifierLaneSteps[32]{};
    int32_t accentVelocity = 30;
    float slideTime = 60.0f;

    // Ratchet lane
    int32_t ratchetLaneLength = 16;
    int32_t ratchetLaneSteps[32]{};

    // Euclidean
    int32_t euclideanEnabled = 0;
    int32_t euclideanHits = 4;
    int32_t euclideanSteps = 8;
    int32_t euclideanRotation = 0;

    // Condition lane
    int32_t conditionLaneLength = 16;
    int32_t conditionLaneSteps[32]{}; // all 0 = Always
    int32_t fillToggle = 0;

    // Spice/Humanize
    float spice = 0.0f;
    float humanize = 0.0f;

    // Ratchet swing
    float ratchetSwing = 50.0f;

    // Scale mode (ARP scale mode, commit 17ef2af)
    int32_t scaleType = 8;          // 0-15, default 8 = Chromatic
    int32_t rootNote = 0;           // 0=C, 1=C#, ..., 11=B
    int32_t scaleQuantizeInput = 0; // bool as int32

    // MIDI output
    int32_t midiOut = 0;            // bool as int32, default off

    // Chord lane (version 4+)
    int32_t chordLaneLength = 1;
    int32_t chordLaneSteps[32]{};   // all 0 = None

    // Inversion lane (version 4+)
    int32_t inversionLaneLength = 1;
    int32_t inversionLaneSteps[32]{}; // all 0 = Root

    // Voicing mode (version 4+)
    int32_t voicingMode = 0;        // 0=Close

    // Per-lane speed multipliers (version 8+)
    float velocityLaneSpeed = 1.0f;
    float gateLaneSpeed = 1.0f;
    float pitchLaneSpeed = 1.0f;
    float modifierLaneSpeed = 1.0f;
    float ratchetLaneSpeed = 1.0f;
    float conditionLaneSpeed = 1.0f;
    float chordLaneSpeed = 1.0f;
    float inversionLaneSpeed = 1.0f;

    ArpState() {
        // Velocity defaults to 1.0
        for (auto& step : velocityLaneSteps)
            step = 1.0f;
        // Gate defaults to 1.0
        for (auto& step : gateLaneSteps)
            step = 1.0f;
        // Pitch defaults to 0 (via zero-init)
        // Modifier defaults to kStepActive (0x01)
        for (auto& step : modifierLaneSteps)
            step = kStepActive;
        // Ratchet defaults to 1
        for (auto& step : ratchetLaneSteps)
            step = 1;
        // Condition defaults to 0 (Always) via zero-init
    }
};

// ==============================================================================
// Complete Ruinae Preset State
// ==============================================================================

struct RuinaePresetState {
    GlobalState global;
    OscState oscA;
    OscState oscB;
    MixerState mixer;
    FilterState filter;
    DistortionState distortion;
    TranceGateState tranceGate;
    AmpEnvState ampEnv;
    FilterEnvState filterEnv;
    ModEnvState modEnv;
    LFOBaseState lfo1;
    LFOBaseState lfo2;
    ChaosModState chaosMod;
    ModMatrixState modMatrix;
    GlobalFilterState globalFilter;
    DelayState delay;
    ReverbState reverb;
    int32_t reverbType = 0; // 0=Plate, 1=Hall (125-dual-reverb)
    MonoModeState monoMode;

    // Voice routes (16 slots, inline in processor.cpp)
    std::array<VoiceRouteState, 16> voiceRoutes;

    // FX enable flags (inline in processor.cpp)
    int8_t delayEnabled = 0; // false
    int8_t reverbEnabled = 0; // false

    // Phaser + modulation type (was phaserEnabled in v5)
    PhaserState phaser;
    int8_t modulationType = 0; // 0=None, 1=Phaser, 2=Flanger, 3=Chorus

    // Flanger params (v6+)
    FlangerState flanger;

    // Chorus params (v7+)
    ChorusState chorus;

    // Extended LFO params
    LFOExtState lfo1Ext;
    LFOExtState lfo2Ext;

    // Macro and Rungler
    MacroState macros;
    RunglerState rungler;

    // Settings
    SettingsState settings;

    // Mod source params
    EnvFollowerState envFollower;
    SampleHoldState sampleHold;
    RandomState random;
    PitchFollowerState pitchFollower;
    TransientState transient;

    // Harmonizer + enable
    HarmonizerState harmonizer;
    int8_t harmonizerEnabled = 0; // false

    // Arpeggiator
    ArpState arp;

    // Voice LFO (v9+)
    VoiceLfoState voiceLfo;

    // Velocity > Amp [0, 1] (v9+, after the voice LFO)
    float ampVelocityAmount = 1.0f;
};

// ==============================================================================
// The definition -> the processor's state packs (state-path audit T4, route C)
// ==============================================================================
// Ruinae::writeStatePacks, the writer Processor::getState calls, encodes these packs; the generator loads that
// into the real Processor and saves what getState returns. Every member is stored into the pack member of the
// same name, unconverted and unclamped (the processor clamps on load). Generated from the member declarations
// above; plugins/ruinae/tests/unit/preset_format_compat_test.cpp checks it field by field.

/// The definition's 16 voice routes, read by writeStatePacks through loadAll() as the Processor's
/// VoiceRouteTable is.
struct DefinitionVoiceRoutes {
    std::array<Krate::Plugins::VoiceModRoute, Krate::Plugins::kMaxVoiceRoutes> routes{};
    [[nodiscard]] std::array<Krate::Plugins::VoiceModRoute, Krate::Plugins::kMaxVoiceRoutes> loadAll() const noexcept {
        return routes;
    }
};

using DefinitionPacks = Ruinae::StatePackSet<DefinitionVoiceRoutes>;

namespace detail {

template <typename T, typename U>
void put(std::atomic<T>& to, const U& from) {
    if constexpr (std::is_same_v<T, bool>) {
        static_assert(std::is_integral_v<U>);
        to.store(from != 0, std::memory_order_relaxed);
    } else {
        static_assert(std::is_floating_point_v<T> == std::is_floating_point_v<U>, "unit mismatch");
        to.store(static_cast<T>(from), std::memory_order_relaxed);
    }
}

template <typename T, typename U>
void put(T& to, const U& from) {  // a plain member (the voice routes)
    static_assert(std::is_floating_point_v<T> == std::is_floating_point_v<U>, "unit mismatch");
    to = static_cast<T>(from);
}

template <typename To, typename From>
void putArray(To& to, const From& from) {
    if (std::size(to) != std::size(from)) throw std::logic_error("array length differs from the pack");
    for (size_t i = 0; i < std::size(from); ++i) put(to[i], from[i]);
}

} // namespace detail

/// Stores every definition field into \p p and \p a (the arp pack, saved separately by writeStatePacks).
inline void copyDefinition(const RuinaePresetState& d, DefinitionPacks& p, Ruinae::ArpeggiatorParams& a) {
    using detail::put;
    using detail::putArray;
    put(p.globalParams_.masterGain, d.global.masterGain);
    put(p.globalParams_.voiceMode, d.global.voiceMode);
    put(p.globalParams_.polyphony, d.global.polyphony);
    put(p.globalParams_.softLimit, d.global.softLimit);
    put(p.globalParams_.width, d.global.width);
    put(p.globalParams_.spread, d.global.spread);
    put(p.oscAParams_.type, d.oscA.type);
    put(p.oscAParams_.tuneSemitones, d.oscA.tuneSemitones);
    put(p.oscAParams_.fineCents, d.oscA.fineCents);
    put(p.oscAParams_.level, d.oscA.level);
    put(p.oscAParams_.phase, d.oscA.phase);
    put(p.oscAParams_.waveform, d.oscA.waveform);
    put(p.oscAParams_.pulseWidth, d.oscA.pulseWidth);
    put(p.oscAParams_.phaseMod, d.oscA.phaseMod);
    put(p.oscAParams_.freqMod, d.oscA.freqMod);
    put(p.oscAParams_.pdWaveform, d.oscA.pdWaveform);
    put(p.oscAParams_.pdDistortion, d.oscA.pdDistortion);
    put(p.oscAParams_.syncRatio, d.oscA.syncRatio);
    put(p.oscAParams_.syncWaveform, d.oscA.syncWaveform);
    put(p.oscAParams_.syncMode, d.oscA.syncMode);
    put(p.oscAParams_.syncAmount, d.oscA.syncAmount);
    put(p.oscAParams_.syncPulseWidth, d.oscA.syncPulseWidth);
    put(p.oscAParams_.additivePartials, d.oscA.additivePartials);
    put(p.oscAParams_.additiveTilt, d.oscA.additiveTilt);
    put(p.oscAParams_.additiveInharm, d.oscA.additiveInharm);
    put(p.oscAParams_.chaosAttractor, d.oscA.chaosAttractor);
    put(p.oscAParams_.chaosAmount, d.oscA.chaosAmount);
    put(p.oscAParams_.chaosCoupling, d.oscA.chaosCoupling);
    put(p.oscAParams_.chaosOutput, d.oscA.chaosOutput);
    put(p.oscAParams_.particleScatter, d.oscA.particleScatter);
    put(p.oscAParams_.particleDensity, d.oscA.particleDensity);
    put(p.oscAParams_.particleLifetime, d.oscA.particleLifetime);
    put(p.oscAParams_.particleSpawnMode, d.oscA.particleSpawnMode);
    put(p.oscAParams_.particleEnvType, d.oscA.particleEnvType);
    put(p.oscAParams_.particleDrift, d.oscA.particleDrift);
    put(p.oscAParams_.formantVowel, d.oscA.formantVowel);
    put(p.oscAParams_.formantMorph, d.oscA.formantMorph);
    put(p.oscAParams_.spectralPitch, d.oscA.spectralPitch);
    put(p.oscAParams_.spectralTilt, d.oscA.spectralTilt);
    put(p.oscAParams_.spectralFormant, d.oscA.spectralFormant);
    put(p.oscAParams_.noiseColor, d.oscA.noiseColor);
    put(p.oscBParams_.type, d.oscB.type);
    put(p.oscBParams_.tuneSemitones, d.oscB.tuneSemitones);
    put(p.oscBParams_.fineCents, d.oscB.fineCents);
    put(p.oscBParams_.level, d.oscB.level);
    put(p.oscBParams_.phase, d.oscB.phase);
    put(p.oscBParams_.waveform, d.oscB.waveform);
    put(p.oscBParams_.pulseWidth, d.oscB.pulseWidth);
    put(p.oscBParams_.phaseMod, d.oscB.phaseMod);
    put(p.oscBParams_.freqMod, d.oscB.freqMod);
    put(p.oscBParams_.pdWaveform, d.oscB.pdWaveform);
    put(p.oscBParams_.pdDistortion, d.oscB.pdDistortion);
    put(p.oscBParams_.syncRatio, d.oscB.syncRatio);
    put(p.oscBParams_.syncWaveform, d.oscB.syncWaveform);
    put(p.oscBParams_.syncMode, d.oscB.syncMode);
    put(p.oscBParams_.syncAmount, d.oscB.syncAmount);
    put(p.oscBParams_.syncPulseWidth, d.oscB.syncPulseWidth);
    put(p.oscBParams_.additivePartials, d.oscB.additivePartials);
    put(p.oscBParams_.additiveTilt, d.oscB.additiveTilt);
    put(p.oscBParams_.additiveInharm, d.oscB.additiveInharm);
    put(p.oscBParams_.chaosAttractor, d.oscB.chaosAttractor);
    put(p.oscBParams_.chaosAmount, d.oscB.chaosAmount);
    put(p.oscBParams_.chaosCoupling, d.oscB.chaosCoupling);
    put(p.oscBParams_.chaosOutput, d.oscB.chaosOutput);
    put(p.oscBParams_.particleScatter, d.oscB.particleScatter);
    put(p.oscBParams_.particleDensity, d.oscB.particleDensity);
    put(p.oscBParams_.particleLifetime, d.oscB.particleLifetime);
    put(p.oscBParams_.particleSpawnMode, d.oscB.particleSpawnMode);
    put(p.oscBParams_.particleEnvType, d.oscB.particleEnvType);
    put(p.oscBParams_.particleDrift, d.oscB.particleDrift);
    put(p.oscBParams_.formantVowel, d.oscB.formantVowel);
    put(p.oscBParams_.formantMorph, d.oscB.formantMorph);
    put(p.oscBParams_.spectralPitch, d.oscB.spectralPitch);
    put(p.oscBParams_.spectralTilt, d.oscB.spectralTilt);
    put(p.oscBParams_.spectralFormant, d.oscB.spectralFormant);
    put(p.oscBParams_.noiseColor, d.oscB.noiseColor);
    put(p.mixerParams_.mode, d.mixer.mode);
    put(p.mixerParams_.position, d.mixer.position);
    put(p.mixerParams_.tilt, d.mixer.tilt);
    put(p.mixerParams_.shift, d.mixer.shift);
    put(p.filterParams_.type, d.filter.type);
    put(p.filterParams_.cutoffHz, d.filter.cutoffHz);
    put(p.filterParams_.resonance, d.filter.resonance);
    put(p.filterParams_.envAmount, d.filter.envAmount);
    put(p.filterParams_.keyTrack, d.filter.keyTrack);
    put(p.filterParams_.ladderSlope, d.filter.ladderSlope);
    put(p.filterParams_.ladderDrive, d.filter.ladderDrive);
    put(p.filterParams_.formantMorph, d.filter.formantMorph);
    put(p.filterParams_.formantGender, d.filter.formantGender);
    put(p.filterParams_.combDamping, d.filter.combDamping);
    put(p.filterParams_.svfSlope, d.filter.svfSlope);
    put(p.filterParams_.svfDrive, d.filter.svfDrive);
    put(p.filterParams_.svfGain, d.filter.svfGain);
    put(p.filterParams_.envSubType, d.filter.envSubType);
    put(p.filterParams_.envSensitivity, d.filter.envSensitivity);
    put(p.filterParams_.envDepth, d.filter.envDepth);
    put(p.filterParams_.envAttack, d.filter.envAttack);
    put(p.filterParams_.envRelease, d.filter.envRelease);
    put(p.filterParams_.envDirection, d.filter.envDirection);
    put(p.filterParams_.selfOscGlide, d.filter.selfOscGlide);
    put(p.filterParams_.selfOscExtMix, d.filter.selfOscExtMix);
    put(p.filterParams_.selfOscShape, d.filter.selfOscShape);
    put(p.filterParams_.selfOscRelease, d.filter.selfOscRelease);
    put(p.distortionParams_.type, d.distortion.type);
    put(p.distortionParams_.drive, d.distortion.drive);
    put(p.distortionParams_.character, d.distortion.character);
    put(p.distortionParams_.mix, d.distortion.mix);
    put(p.distortionParams_.chaosModel, d.distortion.chaosModel);
    put(p.distortionParams_.chaosSpeed, d.distortion.chaosSpeed);
    put(p.distortionParams_.chaosCoupling, d.distortion.chaosCoupling);
    put(p.distortionParams_.spectralMode, d.distortion.spectralMode);
    put(p.distortionParams_.spectralCurve, d.distortion.spectralCurve);
    put(p.distortionParams_.spectralBits, d.distortion.spectralBits);
    put(p.distortionParams_.grainSize, d.distortion.grainSize);
    put(p.distortionParams_.grainDensity, d.distortion.grainDensity);
    put(p.distortionParams_.grainVariation, d.distortion.grainVariation);
    put(p.distortionParams_.grainJitter, d.distortion.grainJitter);
    put(p.distortionParams_.foldType, d.distortion.foldType);
    put(p.distortionParams_.tapeModel, d.distortion.tapeModel);
    put(p.distortionParams_.tapeSaturation, d.distortion.tapeSaturation);
    put(p.distortionParams_.tapeBias, d.distortion.tapeBias);
    put(p.distortionParams_.ringFreq, d.distortion.ringFreq);
    put(p.distortionParams_.ringFreqMode, d.distortion.ringFreqMode);
    put(p.distortionParams_.ringRatio, d.distortion.ringRatio);
    put(p.distortionParams_.ringWaveform, d.distortion.ringWaveform);
    put(p.distortionParams_.ringStereoSpread, d.distortion.ringStereoSpread);
    put(p.tranceGateParams_.enabled, d.tranceGate.enabled);
    put(p.tranceGateParams_.numSteps, d.tranceGate.numSteps);
    put(p.tranceGateParams_.rateHz, d.tranceGate.rateHz);
    put(p.tranceGateParams_.depth, d.tranceGate.depth);
    put(p.tranceGateParams_.attackMs, d.tranceGate.attackMs);
    put(p.tranceGateParams_.releaseMs, d.tranceGate.releaseMs);
    put(p.tranceGateParams_.tempoSync, d.tranceGate.tempoSync);
    put(p.tranceGateParams_.noteValue, d.tranceGate.noteValue);
    put(p.tranceGateParams_.euclideanEnabled, d.tranceGate.euclideanEnabled);
    put(p.tranceGateParams_.euclideanHits, d.tranceGate.euclideanHits);
    put(p.tranceGateParams_.euclideanRotation, d.tranceGate.euclideanRotation);
    put(p.tranceGateParams_.phaseOffset, d.tranceGate.phaseOffset);
    putArray(p.tranceGateParams_.stepLevels, d.tranceGate.stepLevels);
    put(p.tranceGateParams_.retriggerDepth, d.tranceGate.retriggerDepth);
    put(p.ampEnvParams_.attackMs, d.ampEnv.attackMs);
    put(p.ampEnvParams_.decayMs, d.ampEnv.decayMs);
    put(p.ampEnvParams_.sustain, d.ampEnv.sustain);
    put(p.ampEnvParams_.releaseMs, d.ampEnv.releaseMs);
    put(p.ampEnvParams_.attackCurve, d.ampEnv.attackCurve);
    put(p.ampEnvParams_.decayCurve, d.ampEnv.decayCurve);
    put(p.ampEnvParams_.releaseCurve, d.ampEnv.releaseCurve);
    put(p.ampEnvParams_.bezierEnabled, d.ampEnv.bezierEnabled);
    put(p.ampEnvParams_.bezierAttackCp1X, d.ampEnv.bezierAttackCp1X);
    put(p.ampEnvParams_.bezierAttackCp1Y, d.ampEnv.bezierAttackCp1Y);
    put(p.ampEnvParams_.bezierAttackCp2X, d.ampEnv.bezierAttackCp2X);
    put(p.ampEnvParams_.bezierAttackCp2Y, d.ampEnv.bezierAttackCp2Y);
    put(p.ampEnvParams_.bezierDecayCp1X, d.ampEnv.bezierDecayCp1X);
    put(p.ampEnvParams_.bezierDecayCp1Y, d.ampEnv.bezierDecayCp1Y);
    put(p.ampEnvParams_.bezierDecayCp2X, d.ampEnv.bezierDecayCp2X);
    put(p.ampEnvParams_.bezierDecayCp2Y, d.ampEnv.bezierDecayCp2Y);
    put(p.ampEnvParams_.bezierReleaseCp1X, d.ampEnv.bezierReleaseCp1X);
    put(p.ampEnvParams_.bezierReleaseCp1Y, d.ampEnv.bezierReleaseCp1Y);
    put(p.ampEnvParams_.bezierReleaseCp2X, d.ampEnv.bezierReleaseCp2X);
    put(p.ampEnvParams_.bezierReleaseCp2Y, d.ampEnv.bezierReleaseCp2Y);
    put(p.filterEnvParams_.attackMs, d.filterEnv.attackMs);
    put(p.filterEnvParams_.decayMs, d.filterEnv.decayMs);
    put(p.filterEnvParams_.sustain, d.filterEnv.sustain);
    put(p.filterEnvParams_.releaseMs, d.filterEnv.releaseMs);
    put(p.filterEnvParams_.attackCurve, d.filterEnv.attackCurve);
    put(p.filterEnvParams_.decayCurve, d.filterEnv.decayCurve);
    put(p.filterEnvParams_.releaseCurve, d.filterEnv.releaseCurve);
    put(p.filterEnvParams_.bezierEnabled, d.filterEnv.bezierEnabled);
    put(p.filterEnvParams_.bezierAttackCp1X, d.filterEnv.bezierAttackCp1X);
    put(p.filterEnvParams_.bezierAttackCp1Y, d.filterEnv.bezierAttackCp1Y);
    put(p.filterEnvParams_.bezierAttackCp2X, d.filterEnv.bezierAttackCp2X);
    put(p.filterEnvParams_.bezierAttackCp2Y, d.filterEnv.bezierAttackCp2Y);
    put(p.filterEnvParams_.bezierDecayCp1X, d.filterEnv.bezierDecayCp1X);
    put(p.filterEnvParams_.bezierDecayCp1Y, d.filterEnv.bezierDecayCp1Y);
    put(p.filterEnvParams_.bezierDecayCp2X, d.filterEnv.bezierDecayCp2X);
    put(p.filterEnvParams_.bezierDecayCp2Y, d.filterEnv.bezierDecayCp2Y);
    put(p.filterEnvParams_.bezierReleaseCp1X, d.filterEnv.bezierReleaseCp1X);
    put(p.filterEnvParams_.bezierReleaseCp1Y, d.filterEnv.bezierReleaseCp1Y);
    put(p.filterEnvParams_.bezierReleaseCp2X, d.filterEnv.bezierReleaseCp2X);
    put(p.filterEnvParams_.bezierReleaseCp2Y, d.filterEnv.bezierReleaseCp2Y);
    put(p.modEnvParams_.attackMs, d.modEnv.attackMs);
    put(p.modEnvParams_.decayMs, d.modEnv.decayMs);
    put(p.modEnvParams_.sustain, d.modEnv.sustain);
    put(p.modEnvParams_.releaseMs, d.modEnv.releaseMs);
    put(p.modEnvParams_.attackCurve, d.modEnv.attackCurve);
    put(p.modEnvParams_.decayCurve, d.modEnv.decayCurve);
    put(p.modEnvParams_.releaseCurve, d.modEnv.releaseCurve);
    put(p.modEnvParams_.bezierEnabled, d.modEnv.bezierEnabled);
    put(p.modEnvParams_.bezierAttackCp1X, d.modEnv.bezierAttackCp1X);
    put(p.modEnvParams_.bezierAttackCp1Y, d.modEnv.bezierAttackCp1Y);
    put(p.modEnvParams_.bezierAttackCp2X, d.modEnv.bezierAttackCp2X);
    put(p.modEnvParams_.bezierAttackCp2Y, d.modEnv.bezierAttackCp2Y);
    put(p.modEnvParams_.bezierDecayCp1X, d.modEnv.bezierDecayCp1X);
    put(p.modEnvParams_.bezierDecayCp1Y, d.modEnv.bezierDecayCp1Y);
    put(p.modEnvParams_.bezierDecayCp2X, d.modEnv.bezierDecayCp2X);
    put(p.modEnvParams_.bezierDecayCp2Y, d.modEnv.bezierDecayCp2Y);
    put(p.modEnvParams_.bezierReleaseCp1X, d.modEnv.bezierReleaseCp1X);
    put(p.modEnvParams_.bezierReleaseCp1Y, d.modEnv.bezierReleaseCp1Y);
    put(p.modEnvParams_.bezierReleaseCp2X, d.modEnv.bezierReleaseCp2X);
    put(p.modEnvParams_.bezierReleaseCp2Y, d.modEnv.bezierReleaseCp2Y);
    put(p.lfo1Params_.rateHz, d.lfo1.rateHz);
    put(p.lfo1Params_.shape, d.lfo1.shape);
    put(p.lfo1Params_.depth, d.lfo1.depth);
    put(p.lfo1Params_.sync, d.lfo1.sync);
    put(p.lfo2Params_.rateHz, d.lfo2.rateHz);
    put(p.lfo2Params_.shape, d.lfo2.shape);
    put(p.lfo2Params_.depth, d.lfo2.depth);
    put(p.lfo2Params_.sync, d.lfo2.sync);
    put(p.chaosModParams_.rateHz, d.chaosMod.rateHz);
    put(p.chaosModParams_.type, d.chaosMod.type);
    put(p.chaosModParams_.depth, d.chaosMod.depth);
    put(p.chaosModParams_.sync, d.chaosMod.sync);
    put(p.chaosModParams_.noteValue, d.chaosMod.noteValue);
    put(p.modMatrixParams_.slots[0].source, d.modMatrix.slots[0].source);
    put(p.modMatrixParams_.slots[0].dest, d.modMatrix.slots[0].dest);
    put(p.modMatrixParams_.slots[0].amount, d.modMatrix.slots[0].amount);
    put(p.modMatrixParams_.slots[0].curve, d.modMatrix.slots[0].curve);
    put(p.modMatrixParams_.slots[0].smoothMs, d.modMatrix.slots[0].smoothMs);
    put(p.modMatrixParams_.slots[0].scale, d.modMatrix.slots[0].scale);
    put(p.modMatrixParams_.slots[0].bypass, d.modMatrix.slots[0].bypass);
    put(p.modMatrixParams_.slots[1].source, d.modMatrix.slots[1].source);
    put(p.modMatrixParams_.slots[1].dest, d.modMatrix.slots[1].dest);
    put(p.modMatrixParams_.slots[1].amount, d.modMatrix.slots[1].amount);
    put(p.modMatrixParams_.slots[1].curve, d.modMatrix.slots[1].curve);
    put(p.modMatrixParams_.slots[1].smoothMs, d.modMatrix.slots[1].smoothMs);
    put(p.modMatrixParams_.slots[1].scale, d.modMatrix.slots[1].scale);
    put(p.modMatrixParams_.slots[1].bypass, d.modMatrix.slots[1].bypass);
    put(p.modMatrixParams_.slots[2].source, d.modMatrix.slots[2].source);
    put(p.modMatrixParams_.slots[2].dest, d.modMatrix.slots[2].dest);
    put(p.modMatrixParams_.slots[2].amount, d.modMatrix.slots[2].amount);
    put(p.modMatrixParams_.slots[2].curve, d.modMatrix.slots[2].curve);
    put(p.modMatrixParams_.slots[2].smoothMs, d.modMatrix.slots[2].smoothMs);
    put(p.modMatrixParams_.slots[2].scale, d.modMatrix.slots[2].scale);
    put(p.modMatrixParams_.slots[2].bypass, d.modMatrix.slots[2].bypass);
    put(p.modMatrixParams_.slots[3].source, d.modMatrix.slots[3].source);
    put(p.modMatrixParams_.slots[3].dest, d.modMatrix.slots[3].dest);
    put(p.modMatrixParams_.slots[3].amount, d.modMatrix.slots[3].amount);
    put(p.modMatrixParams_.slots[3].curve, d.modMatrix.slots[3].curve);
    put(p.modMatrixParams_.slots[3].smoothMs, d.modMatrix.slots[3].smoothMs);
    put(p.modMatrixParams_.slots[3].scale, d.modMatrix.slots[3].scale);
    put(p.modMatrixParams_.slots[3].bypass, d.modMatrix.slots[3].bypass);
    put(p.modMatrixParams_.slots[4].source, d.modMatrix.slots[4].source);
    put(p.modMatrixParams_.slots[4].dest, d.modMatrix.slots[4].dest);
    put(p.modMatrixParams_.slots[4].amount, d.modMatrix.slots[4].amount);
    put(p.modMatrixParams_.slots[4].curve, d.modMatrix.slots[4].curve);
    put(p.modMatrixParams_.slots[4].smoothMs, d.modMatrix.slots[4].smoothMs);
    put(p.modMatrixParams_.slots[4].scale, d.modMatrix.slots[4].scale);
    put(p.modMatrixParams_.slots[4].bypass, d.modMatrix.slots[4].bypass);
    put(p.modMatrixParams_.slots[5].source, d.modMatrix.slots[5].source);
    put(p.modMatrixParams_.slots[5].dest, d.modMatrix.slots[5].dest);
    put(p.modMatrixParams_.slots[5].amount, d.modMatrix.slots[5].amount);
    put(p.modMatrixParams_.slots[5].curve, d.modMatrix.slots[5].curve);
    put(p.modMatrixParams_.slots[5].smoothMs, d.modMatrix.slots[5].smoothMs);
    put(p.modMatrixParams_.slots[5].scale, d.modMatrix.slots[5].scale);
    put(p.modMatrixParams_.slots[5].bypass, d.modMatrix.slots[5].bypass);
    put(p.modMatrixParams_.slots[6].source, d.modMatrix.slots[6].source);
    put(p.modMatrixParams_.slots[6].dest, d.modMatrix.slots[6].dest);
    put(p.modMatrixParams_.slots[6].amount, d.modMatrix.slots[6].amount);
    put(p.modMatrixParams_.slots[6].curve, d.modMatrix.slots[6].curve);
    put(p.modMatrixParams_.slots[6].smoothMs, d.modMatrix.slots[6].smoothMs);
    put(p.modMatrixParams_.slots[6].scale, d.modMatrix.slots[6].scale);
    put(p.modMatrixParams_.slots[6].bypass, d.modMatrix.slots[6].bypass);
    put(p.modMatrixParams_.slots[7].source, d.modMatrix.slots[7].source);
    put(p.modMatrixParams_.slots[7].dest, d.modMatrix.slots[7].dest);
    put(p.modMatrixParams_.slots[7].amount, d.modMatrix.slots[7].amount);
    put(p.modMatrixParams_.slots[7].curve, d.modMatrix.slots[7].curve);
    put(p.modMatrixParams_.slots[7].smoothMs, d.modMatrix.slots[7].smoothMs);
    put(p.modMatrixParams_.slots[7].scale, d.modMatrix.slots[7].scale);
    put(p.modMatrixParams_.slots[7].bypass, d.modMatrix.slots[7].bypass);
    put(p.globalFilterParams_.enabled, d.globalFilter.enabled);
    put(p.globalFilterParams_.type, d.globalFilter.type);
    put(p.globalFilterParams_.cutoffHz, d.globalFilter.cutoffHz);
    put(p.globalFilterParams_.resonance, d.globalFilter.resonance);
    put(p.delayParams_.type, d.delay.type);
    put(p.delayParams_.timeMs, d.delay.timeMs);
    put(p.delayParams_.feedback, d.delay.feedback);
    put(p.delayParams_.mix, d.delay.mix);
    put(p.delayParams_.sync, d.delay.sync);
    put(p.delayParams_.noteValue, d.delay.noteValue);
    put(p.delayParams_.digitalEra, d.delay.digitalEra);
    put(p.delayParams_.digitalAge, d.delay.digitalAge);
    put(p.delayParams_.digitalLimiter, d.delay.digitalLimiter);
    put(p.delayParams_.digitalModDepth, d.delay.digitalModDepth);
    put(p.delayParams_.digitalModRateHz, d.delay.digitalModRateHz);
    put(p.delayParams_.digitalModWaveform, d.delay.digitalModWaveform);
    put(p.delayParams_.digitalWidth, d.delay.digitalWidth);
    put(p.delayParams_.digitalWavefoldAmt, d.delay.digitalWavefoldAmt);
    put(p.delayParams_.digitalWavefoldModel, d.delay.digitalWavefoldModel);
    put(p.delayParams_.digitalWavefoldSym, d.delay.digitalWavefoldSym);
    put(p.delayParams_.tapeInertiaMs, d.delay.tapeInertiaMs);
    put(p.delayParams_.tapeWear, d.delay.tapeWear);
    put(p.delayParams_.tapeSaturation, d.delay.tapeSaturation);
    put(p.delayParams_.tapeAge, d.delay.tapeAge);
    put(p.delayParams_.tapeSpliceEnabled, d.delay.tapeSpliceEnabled);
    put(p.delayParams_.tapeSpliceIntensity, d.delay.tapeSpliceIntensity);
    put(p.delayParams_.tapeHead1Enabled, d.delay.tapeHead1Enabled);
    put(p.delayParams_.tapeHead1Level, d.delay.tapeHead1Level);
    put(p.delayParams_.tapeHead1Pan, d.delay.tapeHead1Pan);
    put(p.delayParams_.tapeHead2Enabled, d.delay.tapeHead2Enabled);
    put(p.delayParams_.tapeHead2Level, d.delay.tapeHead2Level);
    put(p.delayParams_.tapeHead2Pan, d.delay.tapeHead2Pan);
    put(p.delayParams_.tapeHead3Enabled, d.delay.tapeHead3Enabled);
    put(p.delayParams_.tapeHead3Level, d.delay.tapeHead3Level);
    put(p.delayParams_.tapeHead3Pan, d.delay.tapeHead3Pan);
    put(p.delayParams_.granularSizeMs, d.delay.granularSizeMs);
    put(p.delayParams_.granularDensity, d.delay.granularDensity);
    put(p.delayParams_.granularPitch, d.delay.granularPitch);
    put(p.delayParams_.granularPitchSpray, d.delay.granularPitchSpray);
    put(p.delayParams_.granularPitchQuant, d.delay.granularPitchQuant);
    put(p.delayParams_.granularPosSpray, d.delay.granularPosSpray);
    put(p.delayParams_.granularReverseProb, d.delay.granularReverseProb);
    put(p.delayParams_.granularPanSpray, d.delay.granularPanSpray);
    put(p.delayParams_.granularJitter, d.delay.granularJitter);
    put(p.delayParams_.granularTexture, d.delay.granularTexture);
    put(p.delayParams_.granularWidth, d.delay.granularWidth);
    put(p.delayParams_.granularEnvelope, d.delay.granularEnvelope);
    put(p.delayParams_.granularFreeze, d.delay.granularFreeze);
    put(p.delayParams_.spectralFFTSize, d.delay.spectralFFTSize);
    put(p.delayParams_.spectralSpreadMs, d.delay.spectralSpreadMs);
    put(p.delayParams_.spectralDirection, d.delay.spectralDirection);
    put(p.delayParams_.spectralCurve, d.delay.spectralCurve);
    put(p.delayParams_.spectralTilt, d.delay.spectralTilt);
    put(p.delayParams_.spectralDiffusion, d.delay.spectralDiffusion);
    put(p.delayParams_.spectralWidth, d.delay.spectralWidth);
    put(p.delayParams_.spectralFreeze, d.delay.spectralFreeze);
    put(p.delayParams_.pingPongRatio, d.delay.pingPongRatio);
    put(p.delayParams_.pingPongCrossFeed, d.delay.pingPongCrossFeed);
    put(p.delayParams_.pingPongWidth, d.delay.pingPongWidth);
    put(p.delayParams_.pingPongModDepth, d.delay.pingPongModDepth);
    put(p.delayParams_.pingPongModRateHz, d.delay.pingPongModRateHz);
    put(p.reverbParams_.size, d.reverb.size);
    put(p.reverbParams_.damping, d.reverb.damping);
    put(p.reverbParams_.width, d.reverb.width);
    put(p.reverbParams_.mix, d.reverb.mix);
    put(p.reverbParams_.preDelayMs, d.reverb.preDelayMs);
    put(p.reverbParams_.diffusion, d.reverb.diffusion);
    put(p.reverbParams_.freeze, d.reverb.freeze);
    put(p.reverbParams_.modRateHz, d.reverb.modRateHz);
    put(p.reverbParams_.modDepth, d.reverb.modDepth);
    put(p.reverbParams_.reverbType, d.reverbType);
    put(p.monoModeParams_.priority, d.monoMode.priority);
    put(p.monoModeParams_.legato, d.monoMode.legato);
    put(p.monoModeParams_.portamentoTimeMs, d.monoMode.portamentoTimeMs);
    put(p.monoModeParams_.portaMode, d.monoMode.portaMode);
    put(p.voiceRoutes_.routes[0].source, d.voiceRoutes[0].source);
    put(p.voiceRoutes_.routes[0].destination, d.voiceRoutes[0].destination);
    put(p.voiceRoutes_.routes[0].amount, d.voiceRoutes[0].amount);
    put(p.voiceRoutes_.routes[0].curve, d.voiceRoutes[0].curve);
    put(p.voiceRoutes_.routes[0].smoothMs, d.voiceRoutes[0].smoothMs);
    put(p.voiceRoutes_.routes[0].scale, d.voiceRoutes[0].scale);
    put(p.voiceRoutes_.routes[0].bypass, d.voiceRoutes[0].bypass);
    put(p.voiceRoutes_.routes[0].active, d.voiceRoutes[0].active);
    put(p.voiceRoutes_.routes[1].source, d.voiceRoutes[1].source);
    put(p.voiceRoutes_.routes[1].destination, d.voiceRoutes[1].destination);
    put(p.voiceRoutes_.routes[1].amount, d.voiceRoutes[1].amount);
    put(p.voiceRoutes_.routes[1].curve, d.voiceRoutes[1].curve);
    put(p.voiceRoutes_.routes[1].smoothMs, d.voiceRoutes[1].smoothMs);
    put(p.voiceRoutes_.routes[1].scale, d.voiceRoutes[1].scale);
    put(p.voiceRoutes_.routes[1].bypass, d.voiceRoutes[1].bypass);
    put(p.voiceRoutes_.routes[1].active, d.voiceRoutes[1].active);
    put(p.voiceRoutes_.routes[2].source, d.voiceRoutes[2].source);
    put(p.voiceRoutes_.routes[2].destination, d.voiceRoutes[2].destination);
    put(p.voiceRoutes_.routes[2].amount, d.voiceRoutes[2].amount);
    put(p.voiceRoutes_.routes[2].curve, d.voiceRoutes[2].curve);
    put(p.voiceRoutes_.routes[2].smoothMs, d.voiceRoutes[2].smoothMs);
    put(p.voiceRoutes_.routes[2].scale, d.voiceRoutes[2].scale);
    put(p.voiceRoutes_.routes[2].bypass, d.voiceRoutes[2].bypass);
    put(p.voiceRoutes_.routes[2].active, d.voiceRoutes[2].active);
    put(p.voiceRoutes_.routes[3].source, d.voiceRoutes[3].source);
    put(p.voiceRoutes_.routes[3].destination, d.voiceRoutes[3].destination);
    put(p.voiceRoutes_.routes[3].amount, d.voiceRoutes[3].amount);
    put(p.voiceRoutes_.routes[3].curve, d.voiceRoutes[3].curve);
    put(p.voiceRoutes_.routes[3].smoothMs, d.voiceRoutes[3].smoothMs);
    put(p.voiceRoutes_.routes[3].scale, d.voiceRoutes[3].scale);
    put(p.voiceRoutes_.routes[3].bypass, d.voiceRoutes[3].bypass);
    put(p.voiceRoutes_.routes[3].active, d.voiceRoutes[3].active);
    put(p.voiceRoutes_.routes[4].source, d.voiceRoutes[4].source);
    put(p.voiceRoutes_.routes[4].destination, d.voiceRoutes[4].destination);
    put(p.voiceRoutes_.routes[4].amount, d.voiceRoutes[4].amount);
    put(p.voiceRoutes_.routes[4].curve, d.voiceRoutes[4].curve);
    put(p.voiceRoutes_.routes[4].smoothMs, d.voiceRoutes[4].smoothMs);
    put(p.voiceRoutes_.routes[4].scale, d.voiceRoutes[4].scale);
    put(p.voiceRoutes_.routes[4].bypass, d.voiceRoutes[4].bypass);
    put(p.voiceRoutes_.routes[4].active, d.voiceRoutes[4].active);
    put(p.voiceRoutes_.routes[5].source, d.voiceRoutes[5].source);
    put(p.voiceRoutes_.routes[5].destination, d.voiceRoutes[5].destination);
    put(p.voiceRoutes_.routes[5].amount, d.voiceRoutes[5].amount);
    put(p.voiceRoutes_.routes[5].curve, d.voiceRoutes[5].curve);
    put(p.voiceRoutes_.routes[5].smoothMs, d.voiceRoutes[5].smoothMs);
    put(p.voiceRoutes_.routes[5].scale, d.voiceRoutes[5].scale);
    put(p.voiceRoutes_.routes[5].bypass, d.voiceRoutes[5].bypass);
    put(p.voiceRoutes_.routes[5].active, d.voiceRoutes[5].active);
    put(p.voiceRoutes_.routes[6].source, d.voiceRoutes[6].source);
    put(p.voiceRoutes_.routes[6].destination, d.voiceRoutes[6].destination);
    put(p.voiceRoutes_.routes[6].amount, d.voiceRoutes[6].amount);
    put(p.voiceRoutes_.routes[6].curve, d.voiceRoutes[6].curve);
    put(p.voiceRoutes_.routes[6].smoothMs, d.voiceRoutes[6].smoothMs);
    put(p.voiceRoutes_.routes[6].scale, d.voiceRoutes[6].scale);
    put(p.voiceRoutes_.routes[6].bypass, d.voiceRoutes[6].bypass);
    put(p.voiceRoutes_.routes[6].active, d.voiceRoutes[6].active);
    put(p.voiceRoutes_.routes[7].source, d.voiceRoutes[7].source);
    put(p.voiceRoutes_.routes[7].destination, d.voiceRoutes[7].destination);
    put(p.voiceRoutes_.routes[7].amount, d.voiceRoutes[7].amount);
    put(p.voiceRoutes_.routes[7].curve, d.voiceRoutes[7].curve);
    put(p.voiceRoutes_.routes[7].smoothMs, d.voiceRoutes[7].smoothMs);
    put(p.voiceRoutes_.routes[7].scale, d.voiceRoutes[7].scale);
    put(p.voiceRoutes_.routes[7].bypass, d.voiceRoutes[7].bypass);
    put(p.voiceRoutes_.routes[7].active, d.voiceRoutes[7].active);
    put(p.voiceRoutes_.routes[8].source, d.voiceRoutes[8].source);
    put(p.voiceRoutes_.routes[8].destination, d.voiceRoutes[8].destination);
    put(p.voiceRoutes_.routes[8].amount, d.voiceRoutes[8].amount);
    put(p.voiceRoutes_.routes[8].curve, d.voiceRoutes[8].curve);
    put(p.voiceRoutes_.routes[8].smoothMs, d.voiceRoutes[8].smoothMs);
    put(p.voiceRoutes_.routes[8].scale, d.voiceRoutes[8].scale);
    put(p.voiceRoutes_.routes[8].bypass, d.voiceRoutes[8].bypass);
    put(p.voiceRoutes_.routes[8].active, d.voiceRoutes[8].active);
    put(p.voiceRoutes_.routes[9].source, d.voiceRoutes[9].source);
    put(p.voiceRoutes_.routes[9].destination, d.voiceRoutes[9].destination);
    put(p.voiceRoutes_.routes[9].amount, d.voiceRoutes[9].amount);
    put(p.voiceRoutes_.routes[9].curve, d.voiceRoutes[9].curve);
    put(p.voiceRoutes_.routes[9].smoothMs, d.voiceRoutes[9].smoothMs);
    put(p.voiceRoutes_.routes[9].scale, d.voiceRoutes[9].scale);
    put(p.voiceRoutes_.routes[9].bypass, d.voiceRoutes[9].bypass);
    put(p.voiceRoutes_.routes[9].active, d.voiceRoutes[9].active);
    put(p.voiceRoutes_.routes[10].source, d.voiceRoutes[10].source);
    put(p.voiceRoutes_.routes[10].destination, d.voiceRoutes[10].destination);
    put(p.voiceRoutes_.routes[10].amount, d.voiceRoutes[10].amount);
    put(p.voiceRoutes_.routes[10].curve, d.voiceRoutes[10].curve);
    put(p.voiceRoutes_.routes[10].smoothMs, d.voiceRoutes[10].smoothMs);
    put(p.voiceRoutes_.routes[10].scale, d.voiceRoutes[10].scale);
    put(p.voiceRoutes_.routes[10].bypass, d.voiceRoutes[10].bypass);
    put(p.voiceRoutes_.routes[10].active, d.voiceRoutes[10].active);
    put(p.voiceRoutes_.routes[11].source, d.voiceRoutes[11].source);
    put(p.voiceRoutes_.routes[11].destination, d.voiceRoutes[11].destination);
    put(p.voiceRoutes_.routes[11].amount, d.voiceRoutes[11].amount);
    put(p.voiceRoutes_.routes[11].curve, d.voiceRoutes[11].curve);
    put(p.voiceRoutes_.routes[11].smoothMs, d.voiceRoutes[11].smoothMs);
    put(p.voiceRoutes_.routes[11].scale, d.voiceRoutes[11].scale);
    put(p.voiceRoutes_.routes[11].bypass, d.voiceRoutes[11].bypass);
    put(p.voiceRoutes_.routes[11].active, d.voiceRoutes[11].active);
    put(p.voiceRoutes_.routes[12].source, d.voiceRoutes[12].source);
    put(p.voiceRoutes_.routes[12].destination, d.voiceRoutes[12].destination);
    put(p.voiceRoutes_.routes[12].amount, d.voiceRoutes[12].amount);
    put(p.voiceRoutes_.routes[12].curve, d.voiceRoutes[12].curve);
    put(p.voiceRoutes_.routes[12].smoothMs, d.voiceRoutes[12].smoothMs);
    put(p.voiceRoutes_.routes[12].scale, d.voiceRoutes[12].scale);
    put(p.voiceRoutes_.routes[12].bypass, d.voiceRoutes[12].bypass);
    put(p.voiceRoutes_.routes[12].active, d.voiceRoutes[12].active);
    put(p.voiceRoutes_.routes[13].source, d.voiceRoutes[13].source);
    put(p.voiceRoutes_.routes[13].destination, d.voiceRoutes[13].destination);
    put(p.voiceRoutes_.routes[13].amount, d.voiceRoutes[13].amount);
    put(p.voiceRoutes_.routes[13].curve, d.voiceRoutes[13].curve);
    put(p.voiceRoutes_.routes[13].smoothMs, d.voiceRoutes[13].smoothMs);
    put(p.voiceRoutes_.routes[13].scale, d.voiceRoutes[13].scale);
    put(p.voiceRoutes_.routes[13].bypass, d.voiceRoutes[13].bypass);
    put(p.voiceRoutes_.routes[13].active, d.voiceRoutes[13].active);
    put(p.voiceRoutes_.routes[14].source, d.voiceRoutes[14].source);
    put(p.voiceRoutes_.routes[14].destination, d.voiceRoutes[14].destination);
    put(p.voiceRoutes_.routes[14].amount, d.voiceRoutes[14].amount);
    put(p.voiceRoutes_.routes[14].curve, d.voiceRoutes[14].curve);
    put(p.voiceRoutes_.routes[14].smoothMs, d.voiceRoutes[14].smoothMs);
    put(p.voiceRoutes_.routes[14].scale, d.voiceRoutes[14].scale);
    put(p.voiceRoutes_.routes[14].bypass, d.voiceRoutes[14].bypass);
    put(p.voiceRoutes_.routes[14].active, d.voiceRoutes[14].active);
    put(p.voiceRoutes_.routes[15].source, d.voiceRoutes[15].source);
    put(p.voiceRoutes_.routes[15].destination, d.voiceRoutes[15].destination);
    put(p.voiceRoutes_.routes[15].amount, d.voiceRoutes[15].amount);
    put(p.voiceRoutes_.routes[15].curve, d.voiceRoutes[15].curve);
    put(p.voiceRoutes_.routes[15].smoothMs, d.voiceRoutes[15].smoothMs);
    put(p.voiceRoutes_.routes[15].scale, d.voiceRoutes[15].scale);
    put(p.voiceRoutes_.routes[15].bypass, d.voiceRoutes[15].bypass);
    put(p.voiceRoutes_.routes[15].active, d.voiceRoutes[15].active);
    put(p.delayEnabled_, d.delayEnabled);
    put(p.reverbEnabled_, d.reverbEnabled);
    put(p.phaserParams_.rateHz, d.phaser.rateHz);
    put(p.phaserParams_.depth, d.phaser.depth);
    put(p.phaserParams_.feedback, d.phaser.feedback);
    put(p.phaserParams_.mix, d.phaser.mix);
    put(p.phaserParams_.stages, d.phaser.stages);
    put(p.phaserParams_.centerFreqHz, d.phaser.centerFreqHz);
    put(p.phaserParams_.stereoSpread, d.phaser.stereoSpread);
    put(p.phaserParams_.waveform, d.phaser.waveform);
    put(p.phaserParams_.sync, d.phaser.sync);
    put(p.phaserParams_.noteValue, d.phaser.noteValue);
    put(p.modulationType_, d.modulationType);
    put(p.flangerParams_.rateHz, d.flanger.rateHz);
    put(p.flangerParams_.depth, d.flanger.depth);
    put(p.flangerParams_.feedback, d.flanger.feedback);
    put(p.flangerParams_.mix, d.flanger.mix);
    put(p.flangerParams_.stereoSpread, d.flanger.stereoSpread);
    put(p.flangerParams_.waveform, d.flanger.waveform);
    put(p.flangerParams_.sync, d.flanger.sync);
    put(p.flangerParams_.noteValue, d.flanger.noteValue);
    put(p.chorusParams_.rateHz, d.chorus.rateHz);
    put(p.chorusParams_.depth, d.chorus.depth);
    put(p.chorusParams_.feedback, d.chorus.feedback);
    put(p.chorusParams_.mix, d.chorus.mix);
    put(p.chorusParams_.stereoSpread, d.chorus.stereoSpread);
    put(p.chorusParams_.voices, d.chorus.voices);
    put(p.chorusParams_.waveform, d.chorus.waveform);
    put(p.chorusParams_.sync, d.chorus.sync);
    put(p.chorusParams_.noteValue, d.chorus.noteValue);
    put(p.lfo1Params_.phaseOffset, d.lfo1Ext.phaseOffset);
    put(p.lfo1Params_.retrigger, d.lfo1Ext.retrigger);
    put(p.lfo1Params_.noteValue, d.lfo1Ext.noteValue);
    put(p.lfo1Params_.unipolar, d.lfo1Ext.unipolar);
    put(p.lfo1Params_.fadeInMs, d.lfo1Ext.fadeInMs);
    put(p.lfo1Params_.symmetry, d.lfo1Ext.symmetry);
    put(p.lfo1Params_.quantizeSteps, d.lfo1Ext.quantizeSteps);
    put(p.lfo2Params_.phaseOffset, d.lfo2Ext.phaseOffset);
    put(p.lfo2Params_.retrigger, d.lfo2Ext.retrigger);
    put(p.lfo2Params_.noteValue, d.lfo2Ext.noteValue);
    put(p.lfo2Params_.unipolar, d.lfo2Ext.unipolar);
    put(p.lfo2Params_.fadeInMs, d.lfo2Ext.fadeInMs);
    put(p.lfo2Params_.symmetry, d.lfo2Ext.symmetry);
    put(p.lfo2Params_.quantizeSteps, d.lfo2Ext.quantizeSteps);
    putArray(p.macroParams_.values, d.macros.values);
    put(p.runglerParams_.osc1FreqHz, d.rungler.osc1FreqHz);
    put(p.runglerParams_.osc2FreqHz, d.rungler.osc2FreqHz);
    put(p.runglerParams_.depth, d.rungler.depth);
    put(p.runglerParams_.filter, d.rungler.filter);
    put(p.runglerParams_.bits, d.rungler.bits);
    put(p.runglerParams_.loopMode, d.rungler.loopMode);
    put(p.settingsParams_.pitchBendRangeSemitones, d.settings.pitchBendRangeSemitones);
    put(p.settingsParams_.velocityCurve, d.settings.velocityCurve);
    put(p.settingsParams_.tuningReferenceHz, d.settings.tuningReferenceHz);
    put(p.settingsParams_.voiceAllocMode, d.settings.voiceAllocMode);
    put(p.settingsParams_.voiceStealMode, d.settings.voiceStealMode);
    put(p.settingsParams_.gainCompensation, d.settings.gainCompensation);
    put(p.envFollowerParams_.sensitivity, d.envFollower.sensitivity);
    put(p.envFollowerParams_.attackMs, d.envFollower.attackMs);
    put(p.envFollowerParams_.releaseMs, d.envFollower.releaseMs);
    put(p.sampleHoldParams_.rateHz, d.sampleHold.rateHz);
    put(p.sampleHoldParams_.sync, d.sampleHold.sync);
    put(p.sampleHoldParams_.noteValue, d.sampleHold.noteValue);
    put(p.sampleHoldParams_.slewMs, d.sampleHold.slewMs);
    put(p.randomParams_.rateHz, d.random.rateHz);
    put(p.randomParams_.sync, d.random.sync);
    put(p.randomParams_.noteValue, d.random.noteValue);
    put(p.randomParams_.smoothness, d.random.smoothness);
    put(p.pitchFollowerParams_.minHz, d.pitchFollower.minHz);
    put(p.pitchFollowerParams_.maxHz, d.pitchFollower.maxHz);
    put(p.pitchFollowerParams_.confidence, d.pitchFollower.confidence);
    put(p.pitchFollowerParams_.speedMs, d.pitchFollower.speedMs);
    put(p.transientParams_.sensitivity, d.transient.sensitivity);
    put(p.transientParams_.attackMs, d.transient.attackMs);
    put(p.transientParams_.decayMs, d.transient.decayMs);
    put(p.harmonizerParams_.harmonyMode, d.harmonizer.harmonyMode);
    put(p.harmonizerParams_.key, d.harmonizer.key);
    put(p.harmonizerParams_.scale, d.harmonizer.scale);
    put(p.harmonizerParams_.pitchShiftMode, d.harmonizer.pitchShiftMode);
    put(p.harmonizerParams_.formantPreserve, d.harmonizer.formantPreserve);
    put(p.harmonizerParams_.numVoices, d.harmonizer.numVoices);
    put(p.harmonizerParams_.dryLevelDb, d.harmonizer.dryLevelDb);
    put(p.harmonizerParams_.wetLevelDb, d.harmonizer.wetLevelDb);
    putArray(p.harmonizerParams_.voiceInterval, d.harmonizer.voiceInterval);
    putArray(p.harmonizerParams_.voiceLevelDb, d.harmonizer.voiceLevelDb);
    putArray(p.harmonizerParams_.voicePan, d.harmonizer.voicePan);
    putArray(p.harmonizerParams_.voiceDelayMs, d.harmonizer.voiceDelayMs);
    putArray(p.harmonizerParams_.voiceDetuneCents, d.harmonizer.voiceDetuneCents);
    put(p.harmonizerEnabled_, d.harmonizerEnabled);
    put(a.operatingMode, d.arp.operatingMode);
    put(a.mode, d.arp.mode);
    put(a.octaveRange, d.arp.octaveRange);
    put(a.octaveMode, d.arp.octaveMode);
    put(a.tempoSync, d.arp.tempoSync);
    put(a.noteValue, d.arp.noteValue);
    put(a.freeRate, d.arp.freeRate);
    put(a.gateLength, d.arp.gateLength);
    put(a.swing, d.arp.swing);
    put(a.latchMode, d.arp.latchMode);
    put(a.retrigger, d.arp.retrigger);
    put(a.velocityLaneLength, d.arp.velocityLaneLength);
    putArray(a.velocityLaneSteps, d.arp.velocityLaneSteps);
    put(a.gateLaneLength, d.arp.gateLaneLength);
    putArray(a.gateLaneSteps, d.arp.gateLaneSteps);
    put(a.pitchLaneLength, d.arp.pitchLaneLength);
    putArray(a.pitchLaneSteps, d.arp.pitchLaneSteps);
    put(a.modifierLaneLength, d.arp.modifierLaneLength);
    putArray(a.modifierLaneSteps, d.arp.modifierLaneSteps);
    put(a.accentVelocity, d.arp.accentVelocity);
    put(a.slideTime, d.arp.slideTime);
    put(a.ratchetLaneLength, d.arp.ratchetLaneLength);
    putArray(a.ratchetLaneSteps, d.arp.ratchetLaneSteps);
    put(a.euclideanEnabled, d.arp.euclideanEnabled);
    put(a.euclideanHits, d.arp.euclideanHits);
    put(a.euclideanSteps, d.arp.euclideanSteps);
    put(a.euclideanRotation, d.arp.euclideanRotation);
    put(a.conditionLaneLength, d.arp.conditionLaneLength);
    putArray(a.conditionLaneSteps, d.arp.conditionLaneSteps);
    put(a.fillToggle, d.arp.fillToggle);
    put(a.spice, d.arp.spice);
    put(a.humanize, d.arp.humanize);
    put(a.ratchetSwing, d.arp.ratchetSwing);
    put(a.scaleType, d.arp.scaleType);
    put(a.rootNote, d.arp.rootNote);
    put(a.scaleQuantizeInput, d.arp.scaleQuantizeInput);
    put(a.midiOut, d.arp.midiOut);
    put(a.chordLaneLength, d.arp.chordLaneLength);
    putArray(a.chordLaneSteps, d.arp.chordLaneSteps);
    put(a.inversionLaneLength, d.arp.inversionLaneLength);
    putArray(a.inversionLaneSteps, d.arp.inversionLaneSteps);
    put(a.voicingMode, d.arp.voicingMode);
    put(a.velocityLaneSpeed, d.arp.velocityLaneSpeed);
    put(a.gateLaneSpeed, d.arp.gateLaneSpeed);
    put(a.pitchLaneSpeed, d.arp.pitchLaneSpeed);
    put(a.modifierLaneSpeed, d.arp.modifierLaneSpeed);
    put(a.ratchetLaneSpeed, d.arp.ratchetLaneSpeed);
    put(a.conditionLaneSpeed, d.arp.conditionLaneSpeed);
    put(a.chordLaneSpeed, d.arp.chordLaneSpeed);
    put(a.inversionLaneSpeed, d.arp.inversionLaneSpeed);
    put(p.voiceLfoParams_.rateHz, d.voiceLfo.rateHz);
    put(p.voiceLfoParams_.shape, d.voiceLfo.shape);
    put(p.ampEnvParams_.velocityAmount, d.ampVelocityAmount);
}

} // namespace RuinaeFormat
