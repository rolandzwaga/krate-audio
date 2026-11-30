#pragma once

// ==============================================================================
// Innexus component state: the one writer and its snapshot
// ==============================================================================
// ComponentState is everything Processor::getState saves, in the state
// stream's own units (v2): Processor::captureState fills it from the live
// processor (doing the processor -> stream conversions) and writeComponentState
// is the only code that writes the Innexus component-state layout. The factory
// preset generator (tools/innexus_preset_generator.cpp) fills a ComponentState
// from its definitions, which are in the same units, loads the bytes into the
// real Processor and saves what getState returns (state-path audit T4, route C).
// A default ComponentState is NOT a fresh processor's state: captureState and
// the generator set every field.
// ==============================================================================

#include "dsp/sample_analysis.h"

#include <krate/dsp/processors/harmonic_snapshot.h>
#include <krate/dsp/processors/residual_types.h>

#include "pluginterfaces/base/ibstream.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Innexus {

/// Tags the instance ID that ends the state stream ("KRAT", SharedDisplayBridge Tier 3 fallback)
inline constexpr Steinberg::int32 kInstanceIdMarker = 0x4B524154;

struct ComponentState {
    // M1
    float releaseTimeMs = 0.0f;
    float inharmonicityAmount = 0.0f;
    float masterGain = 0.0f;
    float bypass = 0.0f;
    std::string filePath;  ///< the analysed sample's path (FR-056)

    // M2, plain (harmonic / residual / transient 0..2, brightness -1..+1)
    float harmonicLevelPlain = 0.0f;
    float residualLevelPlain = 0.0f;
    float brightnessPlain = 0.0f;
    float transientEmphasisPlain = 0.0f;
    std::vector<Krate::DSP::ResidualFrame> residualFrames;  ///< empty: none stored
    std::int32_t analysisFFTSize = 0;
    std::int32_t analysisHopSize = 0;

    // M3 (sidechain)
    std::int32_t inputSource = 0;
    std::int32_t latencyMode = 0;

    // M4 (musical control)
    std::int8_t freeze = 0;
    float morphPosition = 0.0f;
    std::int32_t harmonicFilterType = 0;
    float responsiveness = 0.0f;

    // M5 (harmonic memory)
    std::int32_t selectedSlot = 0;
    std::array<Krate::DSP::MemorySlot, 8> memorySlots{};  ///< snapshot when occupied, and the per-slot ADSR

    // M6 (creative extensions)
    float stereoSpread = 0.0f;
    float evolutionEnable = 0.0f;
    float evolutionSpeed = 0.0f;
    float evolutionDepth = 0.0f;
    float evolutionMode = 0.0f;
    float mod1Enable = 0.0f;
    float mod1Waveform = 0.0f;
    float mod1Rate = 0.0f;
    float mod1Depth = 0.0f;
    float mod1RangeStart = 0.0f;
    float mod1RangeEnd = 0.0f;
    float mod1Target = 0.0f;
    float mod2Enable = 0.0f;
    float mod2Waveform = 0.0f;
    float mod2Rate = 0.0f;
    float mod2Depth = 0.0f;
    float mod2RangeStart = 0.0f;
    float mod2RangeEnd = 0.0f;
    float mod2Target = 0.0f;
    float detuneSpread = 0.0f;
    float blendEnable = 0.0f;
    std::array<float, 8> blendSlotWeights{};
    float blendLiveWeight = 0.0f;

    // Harmonic physics
    float warmth = 0.0f;
    float coupling = 0.0f;
    float stability = 0.0f;
    float entropy = 0.0f;

    // Analysis feedback loop
    float feedbackAmount = 0.0f;
    float feedbackDecay = 0.0f;

    // ADSR envelope detection
    float adsrAttackMs = 0.0f;
    float adsrDecayMs = 0.0f;
    float adsrSustainLevel = 0.0f;
    float adsrReleaseMs = 0.0f;
    float adsrAmount = 0.0f;
    float adsrTimeScale = 0.0f;
    float adsrAttackCurve = 0.0f;
    float adsrDecayCurve = 0.0f;
    float adsrReleaseCurve = 0.0f;

    float partialCount = 0.0f;
    float mod1RateSync = 0.0f;
    float mod1NoteValue = 0.0f;
    float mod2RateSync = 0.0f;
    float mod2NoteValue = 0.0f;
    float voiceMode = 0.0f;

    // Physical modelling (Spec 127-132)
    float physModelMix = 0.0f;
    float resonanceDecay = 0.0f;  ///< plain seconds
    float resonanceBrightness = 0.0f;
    float resonanceStretch = 0.0f;
    float resonanceScatter = 0.0f;
    float exciterType = 0.0f;
    float impactHardness = 0.0f;
    float impactMass = 0.0f;
    float impactBrightness = 0.0f;
    float impactPosition = 0.0f;
    float resonanceType = 0.0f;
    float waveguideStiffness = 0.0f;
    float waveguidePickPosition = 0.0f;
    float bowPressure = 0.0f;
    float bowSpeed = 0.0f;
    float bowPosition = 0.0f;
    float bowOversampling = 0.0f;
    float bodySize = 0.0f;
    float bodyMaterial = 0.0f;
    float bodyMix = 0.0f;
    float sympatheticAmount = 0.0f;
    float sympatheticDecay = 0.0f;
};

/// Writes @p s as an Innexus component state (version 2) into @p state, ending with the instance-ID trailer
/// (kInstanceIdMarker + @p instanceId, 12 bytes).
Steinberg::tresult writeComponentState(const ComponentState& s, std::uint64_t instanceId, Steinberg::IBStream* state);

}  // namespace Innexus
