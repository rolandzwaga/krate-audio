#pragma once

// ==============================================================================
// Innexus factory preset definitions: the data, never the bytes
// ==============================================================================
// The Innexus preset generator describes each factory preset with this struct,
// in the state stream's units, the same as Innexus::ComponentState (field for
// field). It writes no state itself: tools/innexus_preset_generator.cpp copies a
// definition into a ComponentState, encodes it with the processor's own writer
// (Innexus::writeComponentState), loads that into the real Processor and saves
// what Processor::getState returns (state-path audit T4, route C).
// ==============================================================================

#include <vector>
#include <cstdint>
#include <array>
#include <string>

namespace InnexusFormat {

// ==============================================================================
// Preset State (v2 — includes all physical modelling & voice parameters)
// ==============================================================================

struct InnexusPresetState {
    // --- M1 parameters ---
    float releaseTimeMs = 100.0f;       // 20-5000ms
    float inharmonicityAmount = 1.0f;   // normalized 0-1, default 1.0
    float masterGain = 0.8f;            // normalized 0-1, default 0.8
    float bypass = 0.0f;               // 0 or 1

    // --- File path (empty for factory presets) ---
    std::string filePath;

    // --- M2 parameters (stored as plain values) ---
    float harmonicLevelPlain = 1.0f;    // plain 0.0-2.0, default 1.0
    float residualLevelPlain = 0.3f;    // plain 0.0-2.0, default 0.3
    float brightnessPlain = 0.0f;       // plain -1.0 to +1.0, default 0.0
    float transientEmphasisPlain = 0.0f; // plain 0.0-2.0, default 0.0

    // --- M3 parameters ---
    int32_t inputSource = 0;            // 0=Sample, 1=Sidechain
    int32_t latencyMode = 0;            // 0=LowLatency, 1=HighPrecision

    // --- M4 parameters ---
    int8_t freeze = 0;                  // 0=off, 1=on
    float morphPosition = 0.0f;         // 0.0-1.0
    int32_t harmonicFilterType = 0;     // 0-4 (AllPass/OddOnly/EvenOnly/LowPartials/HighPartials)
    float responsiveness = 0.5f;        // 0.0-1.0

    // --- M5 parameters ---
    int32_t selectedSlot = 0;           // 0-7

    // --- M6 parameters (all normalized 0.0-1.0) ---
    float stereoSpread = 0.0f;
    float evolutionEnable = 0.0f;       // 0 or 1
    float evolutionSpeed = 0.0f;        // normalized
    float evolutionDepth = 0.5f;
    float evolutionMode = 0.0f;         // 0=Cycle, 0.5=PingPong, 1.0=RandomWalk
    float mod1Enable = 0.0f;
    float mod1Waveform = 0.0f;          // 0=Sine, 0.25=Tri, 0.5=Sq, 0.75=Saw, 1.0=RSH
    float mod1Rate = 0.0f;              // normalized
    float mod1Depth = 0.0f;
    float mod1RangeStart = 0.0f;        // normalized (1-96 -> 0-1)
    float mod1RangeEnd = 1.0f;
    float mod1Target = 0.0f;            // 0=Amplitude, 0.5=Frequency, 1.0=Pan
    float mod2Enable = 0.0f;
    float mod2Waveform = 0.0f;
    float mod2Rate = 0.0f;
    float mod2Depth = 0.0f;
    float mod2RangeStart = 0.0f;
    float mod2RangeEnd = 1.0f;
    float mod2Target = 0.0f;
    float detuneSpread = 0.0f;
    float blendEnable = 0.0f;
    float blendSlotWeights[8] = {};
    float blendLiveWeight = 0.0f;

    // --- Spec A: Harmonic Physics ---
    float warmth = 0.0f;               // 0.0-1.0
    float coupling = 0.0f;             // 0.0-1.0
    float stability = 0.0f;            // 0.0-1.0
    float entropy = 0.0f;              // 0.0-1.0

    // --- Spec B: Analysis Feedback Loop ---
    float feedbackAmount = 0.0f;        // 0.0-1.0
    float feedbackDecay = 0.2f;         // 0.0-1.0

    // --- ADSR Envelope Detection ---
    float adsrAttackMs = 10.0f;         // 1-5000ms
    float adsrDecayMs = 100.0f;         // 1-5000ms
    float adsrSustainLevel = 1.0f;      // 0-1
    float adsrReleaseMs = 100.0f;       // 1-5000ms
    float adsrAmount = 0.0f;            // 0-1
    float adsrTimeScale = 1.0f;         // 0.25-4.0
    float adsrAttackCurve = 0.0f;       // -1 to +1
    float adsrDecayCurve = 0.0f;        // -1 to +1
    float adsrReleaseCurve = 0.0f;      // -1 to +1

    // --- Partial Count ---
    float partialCount = 0.0f;          // normalized: 0=48, 1/3=64, 2/3=80, 1=96

    // --- Modulator Tempo Sync ---
    float mod1RateSync = 1.0f;          // 0=off, 1=on (default on)
    float mod1NoteValue = 0.5f;         // normalized (21 note values, default 1/8)
    float mod2RateSync = 1.0f;
    float mod2NoteValue = 0.5f;

    // --- Voice Mode ---
    float voiceMode = 0.0f;             // 0=Mono, 0.5=4Voices, 1.0=8Voices

    // --- Physical Modelling: Modal Resonator (Spec 127) ---
    float physModelMix = 0.0f;          // 0-1: blend residual vs physical model
    float resonanceDecay = 0.5f;        // plain seconds (0.01-5), the processor's default
    float resonanceBrightness = 0.5f;   // 0-1
    float resonanceStretch = 0.0f;      // 0-1
    float resonanceScatter = 0.0f;      // 0-1

    // --- Impact Exciter (Spec 128) ---
    float exciterType = 0.0f;           // 0=Residual, 0.5=Impact, 1.0=Bow
    float impactHardness = 0.5f;        // 0-1
    float impactMass = 0.3f;            // 0-1
    float impactBrightness = 0.5f;      // normalized (0.5 = neutral, maps to 0.0 plain)
    float impactPosition = 0.13f;       // 0-1

    // --- Waveguide String (Spec 129) ---
    float resonanceType = 0.0f;         // 0=Modal, 1=Waveguide
    float waveguideStiffness = 0.0f;    // 0-1
    float waveguidePickPosition = 0.13f; // 0-1

    // --- Bow Exciter (Spec 130) ---
    float bowPressure = 0.3f;           // 0-1
    float bowSpeed = 0.5f;              // 0-1
    float bowPosition = 0.13f;          // 0-1
    float bowOversampling = 0.0f;       // 0=off, 1=on

    // --- Body Resonance (Spec 131) ---
    float bodySize = 0.5f;              // 0-1
    float bodyMaterial = 0.5f;          // 0-1
    float bodyMix = 0.0f;               // 0-1

    // --- Sympathetic Resonance (Spec 132) ---
    float sympatheticAmount = 0.0f;     // 0-1
    float sympatheticDecay = 0.5f;      // 0-1
};

} // namespace InnexusFormat
