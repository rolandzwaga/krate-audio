#pragma once

// ==============================================================================
// Plugin Identifiers
// ==============================================================================
// These GUIDs uniquely identify the plugin components.
// Generate new GUIDs for your plugin at: https://www.guidgenerator.com/
//
// IMPORTANT: Once published, NEVER change these IDs or hosts will not
// recognize saved projects using your plugin.
// ==============================================================================

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"
#include <cstdint>

namespace Innexus {

// Processor Component ID
// The audio processing component (runs on audio thread)
static const Steinberg::FUID kProcessorUID(0xE1F2A3B4, 0x5C6D7E8F, 0x9A0B1C2D, 0x3E4F5A6B);

// Controller Component ID
// The edit controller component (runs on UI thread)
static const Steinberg::FUID kControllerUID(0xB4A3F2E1, 0x8F7E6D5C, 0x2D1C0B9A, 0x6B5A4F3E);

// VST3 subcategories: Instrument with sidechain capability
static constexpr auto kSubCategories = "Instrument|Synth";

// The state version writeComponentState writes (state/component_state.h). Version 3 stores every field in the
// processor's own units (state-path Phase 5, T9.8); versions 1 and 2 are migrated by readComponentState.
// Version 4 has version 3's layout; Body Size and Body Material act from version 4 (block-rate audit BR-059, ruling
// R23 (b)): an older stream loads them at their defaults, the sound it had.
inline constexpr Steinberg::int32 kCurrentStateVersion = 4;

// The state versions Processor::setState, Controller::setComponentState and the preset browser's load accept
// (state-path-audit T7.2: one gate, so the two components never disagree on a stream). Every later block is
// EOF-tolerant, so an older stream loads with the newer fields at their defaults.
[[nodiscard]] constexpr bool isLoadableStateVersion(Steinberg::int32 version) noexcept
{
    return version >= 1 && version <= kCurrentStateVersion;
}

// ==============================================================================
// Parameter IDs
// ==============================================================================
// Define all automatable parameters here.
// All parameter values MUST be normalized (0.0 to 1.0)
//
// ID Range Allocation (100-ID gaps for future expansion):
//   0-99:      Global parameters (Master Gain, etc.)
//   100-199:   Analysis parameters (Source mode, window size, etc.)
//   200-299:   Oscillator bank (Inharmonicity, partial count, etc.)
//   300-399:   Musical control (Freeze, morph, harmonic filter, etc.)
//   400-499:   Residual model (Mix, brightness, transient emphasis)
//   500-599:   Sidechain / Live Analysis (M3)
//   600-699:   Modulators (LFO targets, evolution engine)
//   700-799:   Output (Stereo spread, voice management)
// ==============================================================================

// Unscoped and ParamID-based on purpose: hosts, IMessage and the parameter tables all use these IDs as plain ParamIDs.
// NOLINTNEXTLINE(cppcoreguidelines-use-enum-class,performance-enum-size)
enum ParameterIds : Steinberg::Vst::ParamID
{
    // Global
    kBypassId = 0,
    kMasterGainId = 1,

    // Oscillator Bank (200-299)
    kReleaseTimeId = 200,          // 20-5000ms, default 100ms
    kInharmonicityAmountId = 201,  // 0-100%, default 100%
    kPartialCountId = 202,         // StringListParameter: "48"/"64"/"80"/"96", default 0 (48)

    // Residual Model (400-499) -- M2
    kHarmonicLevelId = 400,        // plain 0.0-2.0, normalized 0.0-1.0, default plain 1.0 (normalized 0.5)
    kResidualLevelId = 401,        // plain 0.0-2.0, normalized 0.0-1.0, default plain 0.3 (normalized 0.15)
    kResidualBrightnessId = 402,   // plain -1.0 to +1.0, normalized 0.0-1.0, default plain 0.0 (normalized 0.5)
    kTransientEmphasisId = 403,    // plain 0.0-2.0, normalized 0.0-1.0, default plain 0.0 (normalized 0.0)

    // Musical Control (300-399) -- M4
    kFreezeId = 300,               // 0.0 = off, 1.0 = on (toggle)
    kMorphPositionId = 301,        // 0.0 to 1.0, default 0.0
    kHarmonicFilterTypeId = 302,   // StringListParameter: 5 presets
    kResponsivenessId = 303,       // 0.0 to 1.0, default 0.5

    // Harmonic Memory (304-399) -- M5
    kMemorySlotId = 304,           // StringListParameter: "Slot 1" through "Slot 8"
    kMemoryCaptureId = 305,        // Momentary trigger (stepCount=1)
    kMemoryRecallId = 306,         // Momentary trigger (stepCount=1)

    // Sidechain / Live Analysis (500-599) -- M3
    kInputSourceId = 500,          // 0 = Sample, 1 = Sidechain (StringListParameter)
    kLatencyModeId = 501,          // 0 = Low Latency, 1 = High Precision (StringListParameter)
    kAnalysisModeId = 502,         // 0 = Mono, 1 = Poly, 2 = Auto (StringListParameter)

    // Creative Extensions (600-699) -- M6
    // ID 600 reserved (was kTimbralBlendId, removed in v2)
    // Stereo Output
    kStereoSpreadId = 601,         // 0.0-1.0, default 0.0
    // Evolution Engine
    kEvolutionEnableId = 602,      // 0/1, default 0
    kEvolutionSpeedId = 603,       // 0.01-10.0 Hz, default 0.1
    kEvolutionDepthId = 604,       // 0.0-1.0, default 0.5
    kEvolutionModeId = 605,        // 0-2 (Cycle/PingPong/RandomWalk), default 0
    // Modulator 1
    kMod1EnableId = 610,           // 0/1, default 0
    kMod1WaveformId = 611,         // 0-4 (Sine/Triangle/Square/Saw/RandomSH), default 0
    kMod1RateId = 612,             // 0.01-20.0 Hz, default 1.0
    kMod1DepthId = 613,            // 0.0-1.0, default 0.0
    kMod1RangeStartId = 614,       // 1-96, default 1
    kMod1RangeEndId = 615,         // 1-96, default 96
    kMod1TargetId = 616,           // 0-2 (Amplitude/Frequency/Pan), default 0
    // Modulator 2
    kMod2EnableId = 620,           // 0/1, default 0
    kMod2WaveformId = 621,         // 0-4, default 0
    kMod2RateId = 622,             // 0.01-20.0 Hz, default 1.0
    kMod2DepthId = 623,            // 0.0-1.0, default 0.0
    kMod2RangeStartId = 624,       // 1-96, default 1
    kMod2RangeEndId = 625,         // 1-96, default 96
    kMod1RateSyncId = 617,         // Bool (stepCount=1), default 1.0 (synced)
    kMod1NoteValueId = 618,        // StringList (21 entries), default index 10 (1/8)
    kMod2TargetId = 626,           // 0-2, default 0
    kMod2RateSyncId = 627,         // Bool (stepCount=1), default 1.0 (synced)
    kMod2NoteValueId = 628,        // StringList (21 entries), default index 10 (1/8)
    // Detune
    kDetuneSpreadId = 630,         // 0.0-1.0, default 0.0
    // Multi-Source Blend
    kBlendEnableId = 640,          // 0/1, default 0
    kBlendSlotWeight1Id = 641,     // 0.0-1.0, default 0.0
    kBlendSlotWeight2Id = 642,
    kBlendSlotWeight3Id = 643,
    kBlendSlotWeight4Id = 644,
    kBlendSlotWeight5Id = 645,
    kBlendSlotWeight6Id = 646,
    kBlendSlotWeight7Id = 647,
    kBlendSlotWeight8Id = 648,
    kBlendLiveWeightId = 649,      // 0.0-1.0, default 0.0

    // Harmonic Physics (700-703) -- Spec A
    kWarmthId = 700,               // 0.0-1.0, default 0.0
    kCouplingId = 701,             // 0.0-1.0, default 0.0
    kStabilityId = 702,            // 0.0-1.0, default 0.0
    kEntropyId = 703,              // 0.0-1.0, default 0.0

    // Analysis Feedback Loop (710-711) -- Spec B
    kAnalysisFeedbackId = 710,     // 0.0-1.0, default 0.0
    kAnalysisFeedbackDecayId = 711, // 0.0-1.0, default 0.2

    // Voice Mode (730) -- MPE Support
    kVoiceModeId = 730,            // StringListParameter: "Mono"/"4 Voices"/"8 Voices", default 0 (Mono)

    // Physical Modelling (800-899) -- Spec 127
    kPhysModelMixId = 800,             // 0.0-1.0, default 0.0
    kResonanceDecayId = 801,           // 0.01-5.0s, log mapping, default 0.5
    kResonanceBrightnessId = 802,      // 0.0-1.0, default 0.5
    kResonanceStretchId = 803,         // 0.0-1.0, default 0.0
    kResonanceScatterId = 804,         // 0.0-1.0, default 0.0

    // Impact Exciter (805-809) -- Spec 128
    kExciterTypeId = 805,              // StringListParameter: "Residual"/"Impact"/"Bow", default 0
    kImpactHardnessId = 806,           // RangeParameter: 0.0-1.0, default 0.5
    kImpactMassId = 807,               // RangeParameter: 0.0-1.0, default 0.3
    kImpactBrightnessId = 808,         // RangeParameter: plain -1.0 to +1.0, norm 0.0-1.0, default 0.0 (norm 0.5)
    kImpactPositionId = 809,           // RangeParameter: 0.0-1.0, default 0.13

    // Waveguide String Resonance (810-812) -- Spec 129
    kResonanceTypeId = 810,            // StringListParameter: "Modal"/"Waveguide", default 0 (FR-040)
    kWaveguideStiffnessId = 811,       // RangeParameter: 0.0-1.0, default 0.0 (FR-041)
    kWaveguidePickPositionId = 812,    // RangeParameter: 0.0-1.0, default 0.13 (FR-042)

    // Bow Exciter (820-823) -- Spec 130
    kBowPressureId = 820,              // RangeParameter: 0.0-1.0, default 0.3
    kBowSpeedId = 821,                 // RangeParameter: 0.0-1.0, default 0.5
    kBowPositionId = 822,              // RangeParameter: 0.0-1.0, default 0.13
    kBowOversamplingId = 823,          // Bool (stepCount=1), default 0.0 (off)

    // Body Resonance (850-852) -- Spec 131
    kBodySizeId = 850,                 // RangeParameter: 0.0-1.0, default 0.5
    kBodyMaterialId = 851,             // RangeParameter: 0.0-1.0, default 0.5
    kBodyMixId = 852,                  // RangeParameter: 0.0-1.0, default 0.0

    // Sympathetic Resonance (860-861) -- Spec 132
    kSympatheticAmountId = 860,        // RangeParameter: 0.0-1.0, default 0.0
    kSympatheticDecayId = 861,         // RangeParameter: 0.0-1.0, default 0.5

    // ADSR Envelope (720-728) -- Spec 124
    kAdsrAttackId = 720,           // RangeParameter: 1-5000ms, log mapping, default 10ms
    kAdsrDecayId = 721,            // RangeParameter: 1-5000ms, log mapping, default 100ms
    kAdsrSustainId = 722,          // RangeParameter: 0.0-1.0, linear, default 1.0
    kAdsrReleaseId = 723,          // RangeParameter: 1-5000ms, log mapping, default 100ms
    kAdsrAmountId = 724,           // RangeParameter: 0.0-1.0, linear, default 0.0
    kAdsrTimeScaleId = 725,        // RangeParameter: 0.25-4.0, linear, default 1.0
    kAdsrAttackCurveId = 726,      // RangeParameter: -1.0 to +1.0, linear, default 0.0
    kAdsrDecayCurveId = 727,       // RangeParameter: -1.0 to +1.0, linear, default 0.0
    kAdsrReleaseCurveId = 728,     // RangeParameter: -1.0 to +1.0, linear, default 0.0
};

// ==============================================================================
// Input Source Enum (M3: Live Sidechain Mode)
// ==============================================================================
enum class InputSource : std::uint8_t
{
    Sample = 0,
    Sidechain = 1
};

// ==============================================================================
// Latency Mode Enum (M3: Live Sidechain Mode)
// ==============================================================================
enum class LatencyMode : std::uint8_t
{
    LowLatency = 0,
    HighPrecision = 1
};

// ==============================================================================
// Harmonic Filter Type Enum (M4: Musical Control Layer)
// ==============================================================================
enum class HarmonicFilterType : std::uint8_t
{
    AllPass = 0,
    OddOnly = 1,
    EvenOnly = 2,
    LowHarmonics = 3,
    HighHarmonics = 4
};

// ==============================================================================
// Exciter Type Enum (Spec 128: Impact Exciter)
// ==============================================================================
enum class ExciterType : std::uint8_t
{
    Residual = 0,
    Impact = 1,
    Bow = 2       // Reserved for Phase 4
};

// EvolutionMode enum is defined in dsp/evolution_engine.h (FR-017)

// ModulatorWaveform and ModulatorTarget enums are defined in dsp/harmonic_modulator.h (FR-024)

} // namespace Innexus
