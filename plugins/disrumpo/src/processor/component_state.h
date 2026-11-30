#pragma once

// ==============================================================================
// Disrumpo component state: the one writer and its snapshot
// ==============================================================================
// ComponentState is everything Processor::getState saves and setState restores,
// in the setters' units. writeComponentState is the only code that writes the
// Disrumpo component-state layout: Processor::getState calls it, and so does the
// factory preset generator (tools/disrumpo_preset_generator.cpp), which loads the
// bytes into the real Processor and saves what getState returns (state-path audit
// T4, route C). Moved out of Processor unchanged.
// ==============================================================================

#include "dsp/band_state.h"
#include "dsp/custom_curve.h"
#include "dsp/distortion_types.h"
#include "dsp/morph_node.h"
#include "dsp/sweep_types.h"
#include "plugin_ids.h"

#include <krate/dsp/systems/modulation_engine.h>

#include "base/source/fstreamer.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Disrumpo {

/// @brief Magic marker for instanceId in state stream
inline constexpr Steinberg::int32 kInstanceIdMarker = 0x4B524154; // "KRAT"
/// Tags the MorphPad node positions that follow the instance ID in the state
inline constexpr Steinberg::int32 kNodePositionsMarker = 0x4E504F53; // "NPOS"

/// @brief Per-band morph node cache for incremental parameter updates.
/// When a single node parameter changes, the Processor updates the
/// cached node and pushes the entire array to BandProcessor.
struct BandMorphCache {
    std::array<MorphNode, kMaxMorphNodes> nodes;
    int activeNodeCount = kDefaultActiveNodes;
    float morphX = 0.5f;
    float morphY = 0.5f;
    MorphMode morphMode = MorphMode::Linear1D;
    float morphSmoothingMs = 0.0f;
    /// Per-node per-type shadow storage for shape slot isolation
    std::array<ShapeShadowStorage, kMaxMorphNodes> shapeShadow;
};

/// @brief One modulation-engine LFO, in its setters' units.
struct ModLfoState {
    float rateHz = 1.0f;
    Krate::DSP::Waveform waveform = Krate::DSP::Waveform::Sine;
    float phaseDeg = 0.0f;
    bool tempoSync = false;
    Krate::DSP::NoteValue noteValue = Krate::DSP::NoteValue::Eighth;
    Krate::DSP::NoteModifier noteModifier = Krate::DSP::NoteModifier::None;
    bool unipolar = false;
    bool retrigger = true;
};

/// @brief Everything getState saves and setState restores, in the setters'
/// units. setState seeds it from the current state, so fields an older or
/// truncated stream lacks keep their values, then overwrites what it reads.
struct ComponentState {
    // Stream sections the load carried; applyPendingState() runs only these
    // sections' setters, as setState always did. A load that overwrites one
    // not yet applied keeps the earlier one's flags (they are still owed).
    bool hasBands = false;  ///< v2+: band count, band states, crossovers
    std::array<bool, kMaxBands - 1> hasCrossover{};
    bool hasSweep = false;       ///< v4+: sweep, sweep LFO/envelope, custom curve
    bool hasModulation = false;  ///< v5+: mod sources, macros, routings
    bool hasRungler = false;     ///< v11+
    bool hasMorph = false;       ///< v6+: morph caches, link modes

    float inputGain = 0.5f;
    float outputGain = 0.5f;
    float globalMix = 1.0f;
    int bandCount = kDefaultBands;
    std::array<BandState, kMaxBands> bandStates{};
    std::array<float, kMaxBands - 1> crossoverHz{};

    bool sweepEnabled = false;
    float sweepFrequencyHz = 1000.0f;
    float sweepWidthNorm = 0.286f;
    float sweepIntensityNorm = 0.25f;
    SweepFalloff sweepFalloff = SweepFalloff::Smooth;
    MorphLinkMode sweepMorphLink = MorphLinkMode::None;
    bool sweepLfoEnabled = false;
    float sweepLfoRateHz = 1.0f;
    Krate::DSP::Waveform sweepLfoWaveform = Krate::DSP::Waveform::Sine;
    float sweepLfoDepth = 0.0f;
    bool sweepLfoSync = false;
    Krate::DSP::NoteValue sweepLfoNoteValue = Krate::DSP::NoteValue::Eighth;
    Krate::DSP::NoteModifier sweepLfoNoteModifier = Krate::DSP::NoteModifier::None;
    bool sweepEnvEnabled = false;
    float sweepEnvAttackMs = 10.0f;
    float sweepEnvReleaseMs = 100.0f;
    float sweepEnvSensitivity = 0.5f;
    CustomCurve customCurve;

    ModLfoState lfo1;
    ModLfoState lfo2;
    float envFollowerAttackMs = 10.0f;
    float envFollowerReleaseMs = 100.0f;
    float envFollowerSensitivity = 0.5f;
    Krate::DSP::EnvFollowerSourceType envFollowerSource{};
    float randomRateHz = 1.0f;
    float randomSmoothness = 0.0f;
    bool randomTempoSync = false;
    Krate::DSP::ChaosModel chaosModel{};
    float chaosSpeed = 1.0f;
    float chaosCoupling = 0.0f;
    Krate::DSP::SampleHoldInputType sampleHoldSource{};
    float sampleHoldRateHz = 1.0f;
    float sampleHoldSlewMs = 0.0f;
    float pitchFollowerMinHz = 80.0f;
    float pitchFollowerMaxHz = 2000.0f;
    float pitchFollowerConfidence = 0.5f;
    float pitchFollowerTrackingMs = 50.0f;
    float transientSensitivity = 0.5f;
    float transientAttackMs = 2.0f;
    float transientDecayMs = 50.0f;
    float runglerRateHz = 2.0f;
    float runglerDepth = 0.5f;
    std::size_t runglerBits = 8;
    bool runglerLoop = false;
    std::array<Krate::DSP::MacroConfig, Krate::DSP::kMaxMacros> macros{};
    std::array<Krate::DSP::ModRouting, Krate::DSP::kMaxModRoutings> routings{};

    std::array<BandMorphCache, kMaxBands> morph{};
};

/// @brief Snapshot -> stream, in the layout getState has always written. The stream
/// ends with the instance-ID trailer (kInstanceIdMarker + @p instanceId, 12 bytes).
Steinberg::tresult writeComponentState(const ComponentState& s, std::uint64_t instanceId,
                                       Steinberg::IBStreamer& streamer);

}  // namespace Disrumpo
