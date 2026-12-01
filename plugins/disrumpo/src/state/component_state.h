#pragma once

// ==============================================================================
// Disrumpo component state: the one writer, the one reader, and their snapshot
// ==============================================================================
// ComponentState is everything Processor::getState saves and setState restores,
// in the setters' units, which are also the stream's units (v14, one unit per
// field). writeComponentState is the only code that writes the Disrumpo
// component-state layout: Processor::getState calls it, and so does the factory
// preset generator (tools/disrumpo_preset_generator.cpp), which loads the bytes
// into the real Processor and saves what getState returns (state-path audit T4,
// route C). readComponentState is the only code that reads it: Processor::setState
// and Controller::setComponentState (host and preset-browser loads) both call it,
// and every version gate and migration lives in it (state-path audit Phase 5).
// Neutral (no processor or controller type), so both components include it. Its
// initializers are a fresh processor's state (component_state_defaults_test pins
// writeComponentState(ComponentState{}) against a fresh Processor::getState).
// ==============================================================================

#include "dsp/band_state.h"
#include "dsp/custom_curve.h"
#include "dsp/distortion_types.h"
#include "dsp/morph_node.h"
#include "dsp/sweep_types.h"
#include "plugin_ids.h"
#include "state_codec.h"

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

/// @brief The four corner nodes a fresh processor starts every band with: SoftClip, drive 1, mix 1, tone 4 kHz,
/// the corner positions and the Line Pos defaults (moved from the Processor constructor).
[[nodiscard]] inline std::array<MorphNode, kMaxMorphNodes> defaultMorphNodes() noexcept {
    constexpr DistortionCommonParams kDefaultCommon{.drive = 1.0f, .mix = 1.0f, .toneHz = 4000.0f};
    std::array<MorphNode, kMaxMorphNodes> nodes{};
    for (int n = 0; n < kMaxMorphNodes; ++n) {
        auto& node = nodes[static_cast<size_t>(n)];
        node = MorphNode(n, kDefaultNodePosX[n], kDefaultNodePosY[n], DistortionType::SoftClip);
        node.commonParams = kDefaultCommon;
        node.linePos = kDefaultNodeLinePos[n];
    }
    return nodes;
}

/// @brief Per-band morph node cache for incremental parameter updates.
/// When a single node parameter changes, the Processor updates the
/// cached node and pushes the entire array to BandProcessor.
struct BandMorphCache {
    std::array<MorphNode, kMaxMorphNodes> nodes = defaultMorphNodes();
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
    Krate::DSP::NoteValue noteValue = Krate::DSP::NoteValue::Quarter;  // the modulation LFO's default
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
    std::array<float, kMaxBands - 1> crossoverHz{200.0f, 1500.0f, 6000.0f};  // CrossoverNetwork::kInitialFrequencies

    bool sweepEnabled = false;
    float sweepFrequencyHz = 1000.0f;
    float sweepWidthNorm = kSweepWidthDefaultNorm;
    float sweepIntensityNorm = 0.25f;
    SweepFalloff sweepFalloff = SweepFalloff::Smooth;
    MorphLinkMode sweepMorphLink = MorphLinkMode::None;
    bool sweepLfoEnabled = false;
    float sweepLfoRateHz = 1.0f;
    Krate::DSP::Waveform sweepLfoWaveform = Krate::DSP::Waveform::Sine;
    float sweepLfoDepth = 0.5f;  // SweepLFO's default
    bool sweepLfoSync = false;
    Krate::DSP::NoteValue sweepLfoNoteValue = Krate::DSP::NoteValue::Quarter;  // SweepLFO's default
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
    Krate::DSP::EnvFollowerSourceType envFollowerSource = Krate::DSP::EnvFollowerSourceType::InputSum;
    float randomRateHz = 4.0f;
    float randomSmoothness = 0.0f;
    bool randomTempoSync = false;
    Krate::DSP::ChaosModel chaosModel{};
    float chaosSpeed = 1.0f;
    float chaosCoupling = 0.0f;
    Krate::DSP::SampleHoldInputType sampleHoldSource{};
    float sampleHoldRateHz = 4.0f;
    float sampleHoldSlewMs = 0.0f;
    float pitchFollowerMinHz = 80.0f;
    float pitchFollowerMaxHz = 2000.0f;
    float pitchFollowerConfidence = 0.5f;
    float pitchFollowerTrackingMs = 50.0f;
    float transientSensitivity = 0.5f;
    float transientAttackMs = 2.0f;
    float transientDecayMs = 50.0f;
    float runglerRateHz = kRunglerRateHzRange.toPlain(kRunglerRateDefaultNorm);  // the Processor constructor's
    float runglerDepth = 0.0f;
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

/// The same, into @p stream (little-endian), for a caller that holds a stream, not a streamer.
inline Steinberg::tresult writeComponentState(const ComponentState& s, std::uint64_t instanceId,
                                              Steinberg::IBStream* stream) {
    Steinberg::IBStreamer streamer(stream, kLittleEndian);
    return writeComponentState(s, instanceId, streamer);
}

/// How far readComponentState got.
enum class ComponentStateRead : std::uint8_t {
    Refused,      ///< no version word, a version below 1, or no global parameters: nothing was written to the state
    GlobalsOnly,  ///< the stream ended before the band count: only the three globals were read
    Complete,     ///< every section the version carries was read (an unreadable field keeps its seeded value)
};

/// What a stream carries besides the state: the SharedDisplayBridge instance ID of its trailer.
struct ComponentStateTrailer {
    bool hasInstanceId = false;
    std::int64_t instanceId = 0;
};

/// Stream -> snapshot: the one reader of the Disrumpo component state (state-path audit Phase 5). @p s is the seed:
/// every field the stream does not carry (an older version's missing sections, a truncated field) keeps its value,
/// and the section flags say which sections it set. Every version gate and migration lives here, and nowhere else:
/// v13 and older store 20 fields normalized (converted here), v9 and older the old note encoding, v8 and older the
/// pre-Rungler modulation sources, v11 and older 6 modulation destinations per band, v7 and older 8 bands and 7
/// crossovers, v12 and older no morph link modes. A future version is read as the current one.
ComponentStateRead readComponentState(Steinberg::IBStreamer& streamer, ComponentState& s, ComponentStateTrailer& trailer);

/// The same, from @p stream (little-endian).
inline ComponentStateRead readComponentState(Steinberg::IBStream* stream, ComponentState& s, ComponentStateTrailer& trailer) {
    Steinberg::IBStreamer streamer(stream, kLittleEndian);
    return readComponentState(streamer, s, trailer);
}

}  // namespace Disrumpo
