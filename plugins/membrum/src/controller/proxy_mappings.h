#pragma once

// ==============================================================================
// Selected-pad proxy table
// ==============================================================================
// Maps each selected-pad proxy parameter ID (a global ID below kPadBaseId that
// the editor binds) to the per-pad offset it stands for. The controller sends a
// gesture on a proxy to the host on the selected pad's per-pad ID and mirrors
// the selected pad's values into the proxies; the editor reachability test
// reads the same table.
//
// Fix plan T6.3 (MB-079 / MB-111): Controller::initialize registers every
// proxy from this table, in its row order (the host-visible parameter order).
// A row carries only what the host sees differently from the per-pad twin:
// the title, the unit and, for a proxy the editor shows as a menu, the list
// entries. Default and step count always come from the per-pad row
// (pad_param_specs.h), so the proxy's reset value is the per-pad registration
// default, the PadConfig{} encoding.
// ==============================================================================

#include "plugin_ids.h"
#include "dsp/pad_config.h"
#include "pad_param_specs.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <span>

namespace Membrum {

struct ProxyMapping
{
    Steinberg::Vst::ParamID      globalId  = 0;
    int                          padOffset = 0;
    const char*                  title = nullptr;  ///< nullptr: the per-pad row's name
    const char*                  unit  = nullptr;
    std::span<const char* const> list  = {};       ///< a StringListParameter's entries
};

inline constexpr const char* kMorphCurveNames[]  = {"Linear", "Exponential"};
inline constexpr const char* kFilterTypeNames[]  = {"Lowpass", "Highpass", "Bandpass"};
inline constexpr const char* kOffOnNames[]       = {"Off", "On"};
inline constexpr const char* kNoiseCloudNames[]  = {"Sparse", "Dense"};
inline constexpr const char* kChokeGroupNames[]  = {
    "None", "CG1", "CG2", "CG3", "CG4", "CG5", "CG6", "CG7", "CG8",
};
inline constexpr const char* kOutputBusNames[] = {
    "Main",   "Aux 1",  "Aux 2",  "Aux 3",  "Aux 4",  "Aux 5",  "Aux 6",  "Aux 7",
    "Aux 8",  "Aux 9",  "Aux 10", "Aux 11", "Aux 12", "Aux 13", "Aux 14", "Aux 15",
};
static_assert(std::size(kOutputBusNames) == static_cast<std::size_t>(kMaxOutputBuses));

inline constexpr ProxyMapping kProxyMappings[] = {
    // Phase 1. kDecayId's "Resonance" and kStrikePositionId's "Strike Point"
    // are pinned on purpose (unit/vst/membrum_vst_tests.cpp).
    {.globalId = kMaterialId,                   .padOffset = kPadMaterial },
    {.globalId = kSizeId,                       .padOffset = kPadSize },
    {.globalId = kDecayId,                      .padOffset = kPadDecay,              .title = "Resonance" },
    {.globalId = kStrikePositionId,             .padOffset = kPadStrikePosition,     .title = "Strike Point" },
    {.globalId = kLevelId,                      .padOffset = kPadLevel,              .unit = "dB" },
    // Phase 2 selectors and continuous parameters.
    {.globalId = kExciterTypeId,                .padOffset = kPadExciterType,        .list = kExciterTypeNames },
    {.globalId = kBodyModelId,                  .padOffset = kPadBodyModel,          .list = kBodyModelNames },
    {.globalId = kExciterFMRatioId,             .padOffset = kPadFMRatio,            .title = "Exciter FM Ratio" },
    {.globalId = kExciterFeedbackAmountId,      .padOffset = kPadFeedbackAmount,     .title = "Exciter Feedback Amount" },
    {.globalId = kExciterNoiseBurstDurationId,  .padOffset = kPadNoiseBurstDuration, .title = "Exciter NoiseBurst Duration", .unit = "ms" },
    {.globalId = kExciterFrictionPressureId,    .padOffset = kPadFrictionPressure,   .title = "Exciter Friction Pressure" },
    {.globalId = kToneShaperFilterCutoffId,     .padOffset = kPadTSFilterCutoff,     .title = "Tone Shaper Filter Cutoff", .unit = "Hz" },
    {.globalId = kToneShaperFilterResonanceId,  .padOffset = kPadTSFilterResonance,  .title = "Tone Shaper Filter Resonance" },
    {.globalId = kToneShaperFilterEnvAmountId,  .padOffset = kPadTSFilterEnvAmount,  .title = "Tone Shaper Filter Env Amt" },
    {.globalId = kToneShaperDriveAmountId,      .padOffset = kPadTSDriveAmount,      .title = "Tone Shaper Drive" },
    {.globalId = kToneShaperFoldAmountId,       .padOffset = kPadTSFoldAmount,       .title = "Tone Shaper Fold" },
    {.globalId = kToneShaperPitchEnvStartId,    .padOffset = kPadTSPitchEnvStart,    .title = "Tone Shaper PitchEnv Start", .unit = "Hz" },
    {.globalId = kToneShaperPitchEnvEndId,      .padOffset = kPadTSPitchEnvEnd,      .title = "Tone Shaper PitchEnv End", .unit = "Hz" },
    {.globalId = kToneShaperPitchEnvTimeId,     .padOffset = kPadTSPitchEnvTime,     .title = "Tone Shaper PitchEnv Time", .unit = "ms" },
    {.globalId = kToneShaperFilterEnvAttackId,  .padOffset = kPadTSFilterEnvAttack,  .title = "Tone Shaper Filter Atk", .unit = "ms" },
    {.globalId = kToneShaperFilterEnvDecayId,   .padOffset = kPadTSFilterEnvDecay,   .title = "Tone Shaper Filter Dec", .unit = "ms" },
    {.globalId = kToneShaperFilterEnvSustainId, .padOffset = kPadTSFilterEnvSustain, .title = "Tone Shaper Filter Sus" },
    {.globalId = kToneShaperFilterEnvReleaseId, .padOffset = kPadTSFilterEnvRelease, .title = "Tone Shaper Filter Rel", .unit = "ms" },
    {.globalId = kUnnaturalModeStretchId,       .padOffset = kPadModeStretch },
    {.globalId = kUnnaturalDecaySkewId,         .padOffset = kPadDecaySkew },
    {.globalId = kUnnaturalModeInjectAmountId,  .padOffset = kPadModeInjectAmount },
    {.globalId = kUnnaturalNonlinearCouplingId, .padOffset = kPadNonlinearCoupling },
    {.globalId = kMorphStartId,                 .padOffset = kPadMorphStart },
    {.globalId = kMorphEndId,                   .padOffset = kPadMorphEnd },
    {.globalId = kMorphDurationMsId,            .padOffset = kPadMorphDuration,      .unit = "ms" },
    // Audit finding 11: a boolean toggle, a stepped RangeParameter (stepCount
    // 1) like its per-pad twin.
    {.globalId = kMorphEnabledId,               .padOffset = kPadMorphEnabled },
    // The proxies the editor binds to a COptionMenu are StringListParameters
    // while their per-pad twins stay stepped RangeParameters (same step count,
    // bit-identical normalised mapping). Swapping the type of 32 registered
    // per-pad IDs would disturb hosts that cache parameter metadata (audit
    // findings 17 and 19): do not unify the types.
    {.globalId = kMorphCurveId,                 .padOffset = kPadMorphCurve,         .list = kMorphCurveNames },
    {.globalId = kToneShaperFilterTypeId,       .padOffset = kPadTSFilterType,       .title = "Tone Shaper Filter Type", .list = kFilterTypeNames },
    // Phase 10: segment-1 curve amount (norm 0.5 = linear, 0 = fast drop).
    {.globalId = kToneShaperPitchEnvCurveId,    .padOffset = kPadTSPitchEnvCurve,    .title = "Tone Shaper PitchEnv Curve" },
    // Phase 10: three-point pitch envelope.
    {.globalId = kPitchEnvKneeEnabledId,        .padOffset = kPadTSPitchEnvKneeEnabled, .list = kOffOnNames },
    {.globalId = kPitchEnvMidPitchId,           .padOffset = kPadTSPitchEnvMidPitch, .unit = "Hz" },
    {.globalId = kPitchEnvMidFractionId,        .padOffset = kPadTSPitchEnvMidFraction, .title = "PitchEnv Mid Fraction" },
    {.globalId = kPitchEnvCurve2Id,             .padOffset = kPadTSPitchEnvCurve2,   .title = "PitchEnv Curve 2" },
    // Registered after Max Polyphony and Voice Stealing.
    {.globalId = kChokeGroupId,                 .padOffset = kPadChokeGroup,         .list = kChokeGroupNames },
    // Registered after Selected Pad, the coupling globals, Master Gain and UI
    // Mode. Phase 8 (US7 / FR-065): Output Bus selector proxy.
    {.globalId = kOutputBusId,                  .padOffset = kPadOutputBus,          .list = kOutputBusNames },
    // Phase 7: parallel noise layer + always-on click transient
    {.globalId = kNoiseLayerMixId,              .padOffset = kPadNoiseLayerMix },
    {.globalId = kNoiseLayerCutoffId,           .padOffset = kPadNoiseLayerCutoff,   .unit = "Hz" },
    {.globalId = kNoiseLayerResonanceId,        .padOffset = kPadNoiseLayerResonance },
    {.globalId = kNoiseLayerDecayId,            .padOffset = kPadNoiseLayerDecay,    .unit = "ms" },
    {.globalId = kNoiseLayerColorId,            .padOffset = kPadNoiseLayerColor },
    {.globalId = kClickLayerMixId,              .padOffset = kPadClickLayerMix },
    {.globalId = kClickLayerContactMsId,        .padOffset = kPadClickLayerContactMs, .unit = "ms" },
    {.globalId = kClickLayerBrightnessId,       .padOffset = kPadClickLayerBrightness },
    // Phase 8A: per-mode damping law overrides (offsets 50, 51).
    {.globalId = kBodyDampingB1Id,              .padOffset = kPadBodyDampingB1 },
    {.globalId = kBodyDampingB3Id,              .padOffset = kPadBodyDampingB3 },
    // Phase 8C: air-loading + per-mode scatter (offsets 52, 53).
    {.globalId = kAirLoadingId,                 .padOffset = kPadAirLoading },
    {.globalId = kModeScatterId,                .padOffset = kPadModeScatter },
    // Phase 8D: head <-> shell coupling (offsets 54-57).
    {.globalId = kCouplingStrengthId,           .padOffset = kPadCouplingStrength },
    {.globalId = kSecondaryEnabledId,           .padOffset = kPadSecondaryEnabled },
    {.globalId = kSecondarySizeId,              .padOffset = kPadSecondarySize },
    {.globalId = kSecondaryMaterialId,          .padOffset = kPadSecondaryMaterial },
    // Phase 8E: nonlinear tension modulation (offset 58).
    {.globalId = kTensionModAmtId,              .padOffset = kPadTensionModAmt },
    // Phase 8F: per-pad enable toggle (offset 59).
    {.globalId = kPadEnabledId,                 .padOffset = kPadEnabled },
    // M-9: per-pad pan (offset 64).
    {.globalId = kPadPanId,                     .padOffset = kPadPan },
    // Wire coupling (offset 65).
    {.globalId = kWireCouplingId,               .padOffset = kPadWireCoupling },
    // Fix plan T4.7: Kettle (offset 66).
    {.globalId = kKettleId,                     .padOffset = kPadKettle },
    // Fix plan T4.36: Body Trim (offset 67).
    {.globalId = kBodyTrimId,                   .padOffset = kPadBodyTrim },
    // Fix plan T4.11: Noise Cloud (offset 68).
    {.globalId = kNoiseCloudId,                 .padOffset = kPadNoiseCloud,         .list = kNoiseCloudNames },
    // Fix plan T4.20: Head Coupling (offset 69).
    {.globalId = kHeadCouplingId,               .padOffset = kPadHeadCoupling },
    // MB-071: Coupling Amount (offset 36) and the five macros (offsets 37-41).
    {.globalId = kCouplingAmountId,             .padOffset = kPadCouplingAmount },
    {.globalId = kMacroTightnessId,             .padOffset = kPadMacroTightness },
    {.globalId = kMacroBrightnessId,            .padOffset = kPadMacroBrightness },
    {.globalId = kMacroBodySizeId,              .padOffset = kPadMacroBodySize },
    {.globalId = kMacroPunchId,                 .padOffset = kPadMacroPunch },
    {.globalId = kMacroComplexityId,            .padOffset = kPadMacroComplexity },
};

/// Row of a proxy ID in kProxyMappings, or -1.
[[nodiscard]] constexpr int proxyMappingRow(Steinberg::Vst::ParamID globalId) noexcept
{
    for (std::size_t row = 0; row < std::size(kProxyMappings); ++row)
    {
        if (kProxyMappings[row].globalId == globalId)
            return static_cast<int>(row);
    }
    return -1;
}

namespace ProxyMappingDetail {

/// Every row names a per-pad spec; a list proxy has its per-pad twin's step
/// count, and a proxy without a list never stands for a list offset.
/// Searches the rows, never a null check on padParamSpecForOffset(): GCC cannot
/// fold `&kPadParamSpecs[i] == nullptr` under -fsanitize=undefined, so the
/// static_assert below did not compile in the sanitizer nightly (2026-12-29).
[[nodiscard]] constexpr bool rowsMatchPerPadSpecs() noexcept
{
    return std::ranges::all_of(kProxyMappings, [](const ProxyMapping& m) {
        return std::ranges::any_of(kPadParamSpecs, [&m](const PadParamSpec& spec) {
            if (spec.offset != m.padOffset)
                return false;
            if (m.list.empty())
                return spec.list.empty();
            return static_cast<int>(m.list.size()) - 1 == padParamStepCount(spec);
        });
    });
}

} // namespace ProxyMappingDetail

static_assert(ProxyMappingDetail::rowsMatchPerPadSpecs(),
              "a proxy's step count is its per-pad twin's");
// Controller::initialize registers the rows before Choke Group, then Max
// Polyphony and Voice Stealing, Choke Group, the non-proxy globals, and the
// rows from Output Bus on.
static_assert(proxyMappingRow(kOutputBusId) == proxyMappingRow(kChokeGroupId) + 1,
              "Output Bus follows Choke Group in the registration order");

} // namespace Membrum
