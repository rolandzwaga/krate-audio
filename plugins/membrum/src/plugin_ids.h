#pragma once

// ==============================================================================
// Plugin Identifiers -- Membrum (Synthesized Drum Machine)
// ==============================================================================
// GUIDs uniquely identify the plugin components.
// IMPORTANT: Once published, NEVER change these IDs or hosts will not
// recognize saved projects using your plugin.
// ==============================================================================

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "dsp/pad_config.h"

#include <algorithm>
#include <cstdint>

namespace Membrum {

/// Index a stepped parameter shows for a normalized value, with the SDK's
/// convention (Steinberg::FromNormalized, public.sdk futils.h:96): the value
/// floors into numSteps + 1 equal bins, so the host's display and the DSP
/// agree at every intermediate automation value (T2.30, MB-080).
[[nodiscard]] constexpr int stepFromNormalized(double norm, int numSteps) noexcept
{
    const double clamped = std::clamp(norm, 0.0, 1.0);
    const int idx = static_cast<int>(clamped * (numSteps + 1));
    return std::min(idx, numSteps);
}

// Processor Component ID
static const Steinberg::FUID kProcessorUID(0x4D656D62, 0x72756D50, 0x726F6331, 0x00000136);

// Controller Component ID
static const Steinberg::FUID kControllerUID(0x4D656D62, 0x72756D43, 0x74726C31, 0x00000136);

// The preset kinds of the shared preset state transport (Krate::Plugins::PresetLoadKind / PresetSaveKind;
// specs/state-path-audit T3). The processor writes and applies both itself:
// - kit preset: save arg = the UI mode to store (0 Simple, 1 Advanced); a load keeps the selected pad (FR-052).
// - pad preset: arg = the pad; a load applies its sound fields only (FR-061).
inline constexpr int64_t kKitPresetKind = 1;
inline constexpr int64_t kPadPresetKind = 2;

// VST3 subcategories: Instrument|Drum
static constexpr auto kSubCategories = "Instrument|Drum";

// State version for serialization. Writers write this version; readers also
// accept every version a released build wrote -- 1 (v0.9.0, v0.9.1), 2
// (v0.10.1, v0.10.2) and 5 (v0.12.0 - v0.12.5) -- and the unreleased 6 that
// development builds wrote before the strike ceiling, and map it into the
// current layout (state/state_codec.h); 3 and 4 were never released and are
// rejected.
// Phase 10 bumped this from 1 to 2 to accompany the per-pad sound-slot widening (52 -> 56).
// M-9 bumped 2 -> 3 to accompany the per-pad pan slot (56 -> 57) and the
// per-pad param-stride widening (64 -> 128). snare-body bumped 3 -> 4 for the
// per-pad noiseLayerGain slot (57 -> 58). wire-coupling bumped 4 -> 5 for the
// per-pad wireCoupling slot (58 -> 59). Fix plan T1.22 bumped 5 -> 6 with the
// same layout: a pad's sound fields are now base values that its macros
// offset; a version-5 state (released v0.12.0 - v0.12.5) is read and mapped
// (state/state_codec.h). Fix plan T4.7 appended the per-pad Kettle slot
// (59 -> 60) to the unreleased version-6 layout; older states load it as 0.
// Fix plan T4.36 bumped 6 -> 7 with the per-pad Body Trim slot (60 -> 61): a
// state saved before the strike ceiling (T4.25; versions 1, 2, 5 and the
// unreleased 6) loads with the trim that keeps each pad's old body level.
// Fix plan T4.11 appended the per-pad Noise Cloud slot (61 -> 62) to the
// unreleased version-7 layout (no release wrote 7); older states load it as
// Sparse, the cloud they played.
// Fix plan T4.20 appended the per-pad Head Coupling slot (62 -> 63) the same
// way; older states load it as 0, no head pair.
constexpr Steinberg::int32 kCurrentStateVersion = 7;

// Number of new globals introduced by Phase 6 (kUiModeId, kOutputBusId).
constexpr int kPhase6GlobalCount = 2;

// ==============================================================================
// Parameter IDs
// ==============================================================================
// Phase 1 parameter range: 100-199 (integer values 100-104 are FROZEN)
// Phase 2 parameter range: 200-249 (Exciter/Body selectors, Tone Shaper,
//                                   Unnatural Zone, Material Morph)
// Phase 3 parameter range: 250-259 (Polyphony, Voice Stealing, Choke Groups)
// ==============================================================================

// Unscoped and ParamID-based on purpose: hosts, IMessage and the parameter tables all use these IDs as plain ParamIDs.
// NOLINTNEXTLINE(cppcoreguidelines-use-enum-class,performance-enum-size)
enum ParameterIds : Steinberg::Vst::ParamID
{
    // ====== Phase 1 (frozen) ======
    kMaterialId       = 100,  // 0.0 woody -- 1.0 metallic
    kSizeId           = 101,  // 0.0 small(500Hz) -- 1.0 large(50Hz)
    kDecayId          = 102,  // 0.0 short -- 1.0 long
    kStrikePositionId = 103,  // 0.0 center -- 1.0 edge
    kLevelId          = 104,  // 0.0 silent -- 1.0 full

    // ====== Phase 2 ======

    // 200-209: Exciter + Body selectors and secondary exciter params
    kExciterTypeId               = 200,  // StringListParameter, 7 choices (Impulse .. Clap)
    kBodyModelId                 = 201,  // StringListParameter, 6 choices
    kExciterFMRatioId            = 202,  // FM Impulse carrier:mod ratio (1.0..4.0, default 1.4)
    kExciterFeedbackAmountId     = 203,  // Feedback exciter drive amount (0..1)
    kExciterNoiseBurstDurationId = 204,  // Noise Burst duration ms (2..15, default 8.5)
    kExciterFrictionPressureId   = 205,  // Friction bow pressure (0..1, default 0.0)

    // 210-219: Tone Shaper (filter + drive + fold + pitch env)
    kToneShaperFilterTypeId       = 210,  // StringListParameter: LP/HP/BP
    kToneShaperFilterCutoffId     = 211,  // 20..20000 Hz, default 20000
    kToneShaperFilterResonanceId  = 212,  // 0..1, default 0
    kToneShaperFilterEnvAmountId  = 213,  // -1..1, default 0
    kToneShaperDriveAmountId      = 214,  // 0..1, default 0
    kToneShaperFoldAmountId       = 215,  // 0..1, default 0
    kToneShaperPitchEnvStartId    = 216,  // 20..2000 Hz, default 160
    kToneShaperPitchEnvEndId      = 217,  // 20..2000 Hz, default 50
    kToneShaperPitchEnvTimeId     = 218,  // 0..500 ms, default 0 (disabled)
    kToneShaperPitchEnvCurveId    = 219,  // continuous RangeParameter 0..1: 0.5 = linear, 0 = fast initial drop, 1 = slow start; default 0 (PadConfig)

    // 220-229: Tone Shaper filter envelope sub-parameters
    kToneShaperFilterEnvAttackId  = 220,
    kToneShaperFilterEnvDecayId   = 221,
    kToneShaperFilterEnvSustainId = 222,
    kToneShaperFilterEnvReleaseId = 223,

    // 230-239: Unnatural Zone
    kUnnaturalModeStretchId       = 230,  // 0.5..2.0, default 1.0
    kUnnaturalDecaySkewId         = 231,  // -1..1, default 0
    kUnnaturalModeInjectAmountId  = 232,  // 0..1, default 0
    kUnnaturalNonlinearCouplingId = 233,  // 0..1, default 0

    // 240-249: Material Morph
    kMorphEnabledId               = 240,
    kMorphStartId                 = 241,  // 0..1, default 1 (current Material)
    kMorphEndId                   = 242,  // 0..1, default 0
    kMorphDurationMsId            = 243,  // 10..2000 ms, default 200
    kMorphCurveId                 = 244,  // StringListParameter: Lin/Exp

    // ====== Phase 3 ======

    // 250-259: Polyphony / Voice Stealing / Choke Groups
    kMaxPolyphonyId               = 250,  // RangeParameter stepped [4,16], default 8
    kVoiceStealingId              = 251,  // StringListParameter {Oldest,Quietest,Priority}
    kChokeGroupId                 = 252,  // StringListParameter {None,CG1..CG8} (9 steps), default None

    // ====== Phase 4 ======

    // 260: Selected pad proxy selector
    kSelectedPadId                = 260,  // RangeParameter stepped [0,31], default 0

    // ====== Phase 5 ======

    // 270-279: Cross-Pad Coupling (Sympathetic Resonance)
    kGlobalCouplingId             = 270,  // RangeParameter 0..100 %, default 0
    kSnareBuzzId                  = 271,  // RangeParameter 0..100 %, default 0
    kTomResonanceId               = 272,  // RangeParameter 0..100 %, default 0
    kCouplingDelayId              = 273,  // RangeParameter [0.5, 2.0] ms, default 1.0

    // ====== Phase 6 ======

    // 280: Session-scoped UI parameter (NOT persisted in processor state;
    // persisted in kit preset via codec hasSession flag).
    kUiModeId                     = 280,  // StringListParameter {Simple, Advanced}

    // FR-065 (spec 141, Phase 8): Output Bus selector for the Selected-Pad Panel.
    // Acts as a Phase 4 selected-pad proxy -- forwarding writes to
    // kPadOutputBus of the currently selected pad. Registered as a 16-entry
    // StringListParameter (Main, Aux 1..Aux 15).
    kOutputBusId                  = 282,

    // ====== Phase 7: parallel noise layer + always-on click transient ======
    // Selected-pad proxies forwarding to kPadNoiseLayer* / kPadClickLayer*
    // for the currently selected pad.
    kNoiseLayerMixId              = 290,
    kNoiseLayerCutoffId           = 291,
    kNoiseLayerResonanceId        = 292,
    kNoiseLayerDecayId            = 293,
    kNoiseLayerColorId            = 294,
    kClickLayerMixId              = 295,
    kClickLayerContactMsId        = 296,
    kClickLayerBrightnessId       = 297,

    // ====== Phase 8A: per-mode damping law ======
    // Selected-pad proxies for the b1/b3 overrides on kPadBodyDampingB1/B3.
    kBodyDampingB1Id              = 300,
    kBodyDampingB3Id              = 301,

    // ====== Phase 8C: air-loading + per-mode scatter ======
    kAirLoadingId                 = 302,
    kModeScatterId                = 303,

    // ====== Phase 8D: head <-> shell coupling ======
    kCouplingStrengthId           = 304,
    kSecondaryEnabledId           = 305,
    kSecondarySizeId              = 306,
    kSecondaryMaterialId          = 307,

    // ====== Phase 8E: nonlinear tension modulation ======
    kTensionModAmtId              = 308,

    // ====== Phase 8F: per-pad enable toggle ======
    // Selected-pad proxy for kPadEnabled (per-pad offset 59). Discrete
    // float-as-bool; default 1.0 (enabled).
    kPadEnabledId                 = 309,

    // ====== Phase 9: global master output gain ======
    // RangeParameter [-24, +12] dB, default -6 dB. Applied to the main output
    // bus (L/R) only -- aux buses are pre-master sends.
    kMasterGainId                 = 320,

    // ====== Phase 10: three-point pitch envelope ======
    // Selected-pad proxies for the Phase 10 knee / mid / curve2 fields.
    // The existing kToneShaperPitchEnvCurveId (219) is repurposed in Phase 10
    // as the continuous segment-1 curve amount (was 2-step Exp/Lin StringList);
    // norm 0.5 = linear, 0 = strong log/fast-drop, 1 = strong exp/slow-start.
    kPitchEnvKneeEnabledId        = 321,  // float-as-bool, default 0 (OFF)
    kPitchEnvMidPitchId           = 322,  // 0..1 -> 20..2000 Hz log (matches Start/End)
    kPitchEnvMidFractionId        = 323,  // 0..1 fraction of total time
    kPitchEnvCurve2Id             = 324,  // 0..1 -> -1..+1 power, default 0.5 (linear)

    // ====== M-9: per-pad pan ======
    // Selected-pad proxy for kPadPan (per-pad offset 64). RangeParameter
    // [0, 1], default 0.5 = center. Restores the stereo image (audit M-9).
    kPadPanId                     = 325,

    // ====== Wire coupling ======
    // Selected-pad proxy for kPadWireCoupling (per-pad offset 65).
    // RangeParameter [0, 1], default 0. Buzz-follows-body depth.
    kWireCouplingId               = 326,

    // ====== Fix plan T4.7: Kettle ======
    // Selected-pad proxy for kPadKettle (per-pad offset 66). RangeParameter
    // [0, 1], default 0. Membrane radiation damping keyed by mode order.
    kKettleId                     = 327,

    // ====== Fix plan T4.36: Body Trim ======
    // Selected-pad proxy for kPadBodyTrim (per-pad offset 67). RangeParameter
    // [0, 1] = -30..+30 dB, default 0.5 = 0 dB. Gain on the body path after
    // the strike ceiling (T4.25).
    kBodyTrimId                   = 328,

    // ====== Fix plan T4.11: Noise Cloud ======
    // Selected-pad proxy for kPadNoiseCloud (per-pad offset 68).
    // StringListParameter Sparse / Dense, default Sparse (the 1500 Hz law).
    // NoiseBody's mode cloud; the editor dims it for every other body.
    kNoiseCloudId                 = 329,

    // ====== Selected-pad macro and Coupling Amount proxies (MB-071) ======
    // Selected-pad proxies for kPadCouplingAmount (offset 36) and the five
    // macros kPadMacroTightness..kPadMacroComplexity (offsets 37-41). The
    // editor binds these, so the knobs edit and show the selected pad.
    kCouplingAmountId             = 330,
    kMacroTightnessId             = 331,
    kMacroBrightnessId            = 332,
    kMacroBodySizeId              = 333,
    kMacroPunchId                 = 334,
    kMacroComplexityId            = 335,

    // ====== Fix plan T4.20: Head Coupling ======
    // Selected-pad proxy for kPadHeadCoupling (per-pad offset 69).
    // RangeParameter [0, 1], default 0 (no head pair). The Membrane's
    // two-mass (0,1) and (1,1) head pairs; the editor dims it for every
    // other body. 336: the first free ID after kNoiseCloudId (329); 330-335
    // are the macro proxies.
    kHeadCouplingId               = 336,
};

// Compile-time collision guard: Phase 1 IDs (100-104) must not overlap Phase 2
// IDs (200-244). This static_assert keeps future editors honest.
static_assert(kLevelId < kExciterTypeId,
              "Phase 1 and Phase 2 parameter ID ranges must not overlap");
static_assert(kCurrentStateVersion >= 1,
              "State version must be >= 1");

// Phase 3 collision guards (FR-151). kMorphCurveId (244) is the last Phase 2
// ID; kMaxPolyphonyId (250) opens the Phase 3 range. The gap 245..249 is
// reserved for Phase 2 follow-ups.
static_assert(kMorphCurveId < kMaxPolyphonyId,
              "Phase 2 and Phase 3 parameter ID ranges must not overlap");

// ==============================================================================
// Phase 4: Per-Pad Parameter Layout
// ==============================================================================
// Per-pad parameters live at kPadBaseId + padIndex * kPadParamStride + offset.
// Stride 128: pad 0 = 1000-1127, pad 1 = 1128-1255, ..., pad 31 = 4968-5095.
// Offsets 0-69 are active (kPadActiveParamCountV16 = 70), 70-127 reserved.
// Released v0.9.x / v0.10.x used a 64-wide stride, so their per-pad automation
// IDs differ from these.
// ==============================================================================

static_assert(kPadBaseId + (kNumPads - 1) * kPadParamStride + kPadActiveParamCountV16 - 1 == 5037,
              "last active per-pad ID stated above");

// Phase 4 per-pad constants (kPadBaseId, kPadParamStride, kNumPads,
// kMaxOutputBuses, PadConfig, PadParamOffset, helper functions) are
// defined in dsp/pad_config.h, included at the top of this file.

// Phase 4 collision guards. kSelectedPadId (260) is the last Phase 4 global param;
// kPadBaseId (1000) opens the per-pad range. Gap 274..999 is reserved.
static_assert(kSelectedPadId < kGlobalCouplingId,
              "Phase 4 and Phase 5 parameter ID ranges must not overlap (FR-062)");
static_assert(kCouplingDelayId < kPadBaseId,
              "Phase 5 global and per-pad parameter ID ranges must not overlap");

// Phase 6 collision guards (FR-071).
static_assert(kCouplingDelayId < kUiModeId,
              "Phase 5 and Phase 6 parameter ID ranges must not overlap");
static_assert(kUiModeId + kPhase6GlobalCount <= kPadBaseId,
              "Phase 6 global parameters must not collide with per-pad range");
static_assert(kCurrentStateVersion == 7,
              "Codec is pinned at state version 7 (Body Trim after the strike ceiling, T4.36)");

// Phase 7 collision guards: proxy IDs 290..297 must sit below the per-pad base.
static_assert(kClickLayerBrightnessId < kPadBaseId,
              "Phase 7 global proxy IDs must not collide with per-pad range");

// Phase 8A collision guards: proxy IDs 300..301 must sit below the per-pad base.
static_assert(kBodyDampingB3Id < kPadBaseId,
              "Phase 8A global proxy IDs must not collide with per-pad range");

// Phase 8C collision guards: proxy IDs 302..303 must sit below the per-pad base.
static_assert(kModeScatterId < kPadBaseId,
              "Phase 8C global proxy IDs must not collide with per-pad range");

// Phase 8D collision guards: proxy IDs 304..307 must sit below the per-pad base.
static_assert(kSecondaryMaterialId < kPadBaseId,
              "Phase 8D global proxy IDs must not collide with per-pad range");

// Phase 8E collision guard.
static_assert(kTensionModAmtId < kPadBaseId,
              "Phase 8E global proxy IDs must not collide with per-pad range");

// Phase 8F collision guard.
static_assert(kPadEnabledId < kPadBaseId,
              "Phase 8F global proxy ID must not collide with per-pad range");

// Phase 9 collision guard.
static_assert(kMasterGainId < kPadBaseId,
              "Phase 9 master gain ID must not collide with per-pad range");

// Phase 10 collision guard: pitch-env extension proxies sit below per-pad base.
static_assert(kPitchEnvCurve2Id < kPadBaseId,
              "Phase 10 pitch-env IDs must not collide with per-pad range");

// M-9 collision guard: pan proxy ID sits below the per-pad base.
static_assert(kPadPanId < kPadBaseId,
              "M-9 pan proxy ID must not collide with per-pad range");

// Wire-coupling collision guard: proxy ID sits below the per-pad base.
static_assert(kWireCouplingId < kPadBaseId,
              "Wire-coupling proxy ID must not collide with per-pad range");

// Kettle collision guard: proxy ID sits below the macro proxies and the
// per-pad base.
static_assert(kKettleId < kCouplingAmountId && kKettleId < kPadBaseId,
              "Kettle proxy ID must not collide with the macro proxies or the per-pad range");

// Body Trim collision guard (fix plan T4.36): same block as Kettle.
static_assert(kBodyTrimId < kCouplingAmountId && kBodyTrimId < kPadBaseId,
              "Body Trim proxy ID must not collide with the macro proxies or the per-pad range");

// Noise Cloud collision guard (fix plan T4.11): same block as Kettle.
static_assert(kNoiseCloudId < kCouplingAmountId && kNoiseCloudId < kPadBaseId,
              "Noise Cloud proxy ID must not collide with the macro proxies or the per-pad range");

// Head Coupling collision guard (fix plan T4.20): after the macro proxies,
// below the per-pad base.
static_assert(kHeadCouplingId > kMacroComplexityId && kHeadCouplingId < kPadBaseId,
              "Head Coupling proxy ID must not collide with the macro proxies or the per-pad range");

// Macro / Coupling Amount proxy collision guard: IDs 330..335 sit below the
// per-pad base.
static_assert(kMacroComplexityId < kPadBaseId,
              "Macro and Coupling Amount proxy IDs must not collide with per-pad range");

} // namespace Membrum
