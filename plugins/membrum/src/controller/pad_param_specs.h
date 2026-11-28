#pragma once

// ==============================================================================
// Per-pad parameter specs (controller side)
// ==============================================================================
// One row per active pad offset: the name ("Pad NN <name>"), the step count of
// a stepped offset or the entries of a list. The default is not a column: it
// is the normalised encoding of the PadConfig{} field (padParamDefaultNorm),
// so a fresh pad, the per-pad registration and its selected-pad proxy
// (proxy_mappings.h) agree by construction (fix plan T6.3, MB-079 / MB-111).
// ==============================================================================

#include "dsp/body_model_type.h"
#include "dsp/exciter_type.h"
#include "dsp/pad_config.h"
#include "dsp/pad_field_table.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <span>

namespace Membrum {

inline constexpr const char* kExciterTypeNames[] = {
    "Impulse", "Mallet", "NoiseBurst", "Friction", "FMImpulse", "Feedback", "Clap",
};
static_assert(std::size(kExciterTypeNames) == static_cast<std::size_t>(ExciterType::kCount));

inline constexpr const char* kBodyModelNames[] = {
    "Membrane", "Plate", "Shell", "String", "Bell", "NoiseBody",
};
static_assert(std::size(kBodyModelNames) == static_cast<std::size_t>(BodyModelType::kCount));

struct PadParamSpec
{
    int                          offset = 0;
    const char*                  name   = nullptr;
    int                          steps  = 0;  ///< stepped offsets: RangeParameter 0..steps
    std::span<const char* const> list  = {};  ///< list offsets: StringListParameter entries
};

/// The registered step count: entries - 1 for a list, else `steps`.
[[nodiscard]] constexpr int padParamStepCount(const PadParamSpec& spec) noexcept
{
    return spec.list.empty() ? spec.steps : static_cast<int>(spec.list.size()) - 1;
}

inline constexpr PadParamSpec kPadParamSpecs[] = {
    {.offset = kPadExciterType,        .name = "Exciter Type",       .list = kExciterTypeNames },
    {.offset = kPadBodyModel,          .name = "Body Model",         .list = kBodyModelNames },
    {.offset = kPadMaterial,           .name = "Material" },
    {.offset = kPadSize,               .name = "Size" },
    {.offset = kPadDecay,              .name = "Decay" },
    {.offset = kPadStrikePosition,     .name = "Strike Position" },
    {.offset = kPadLevel,              .name = "Level" },
    {.offset = kPadTSFilterType,       .name = "Filter Type",        .steps = 2 },
    {.offset = kPadTSFilterCutoff,     .name = "Filter Cutoff" },
    {.offset = kPadTSFilterResonance,  .name = "Filter Resonance" },
    {.offset = kPadTSFilterEnvAmount,  .name = "Filter Env Amount" },
    {.offset = kPadTSDriveAmount,      .name = "Drive Amount" },
    {.offset = kPadTSFoldAmount,       .name = "Fold Amount" },
    {.offset = kPadTSPitchEnvStart,    .name = "PitchEnv Start" },
    {.offset = kPadTSPitchEnvEnd,      .name = "PitchEnv End" },
    {.offset = kPadTSPitchEnvTime,     .name = "PitchEnv Time" },
    {.offset = kPadTSPitchEnvCurve,    .name = "PitchEnv Curve" },
    {.offset = kPadTSFilterEnvAttack,  .name = "Filter Env Atk" },
    {.offset = kPadTSFilterEnvDecay,   .name = "Filter Env Dec" },
    {.offset = kPadTSFilterEnvSustain, .name = "Filter Env Sus" },
    {.offset = kPadTSFilterEnvRelease, .name = "Filter Env Rel" },
    {.offset = kPadModeStretch,        .name = "Mode Stretch" },
    {.offset = kPadDecaySkew,          .name = "Decay Skew" },
    {.offset = kPadModeInjectAmount,   .name = "Mode Inject" },
    {.offset = kPadNonlinearCoupling,  .name = "Nonlinear Coupling" },
    {.offset = kPadMorphEnabled,       .name = "Morph Enabled",      .steps = 1 },
    {.offset = kPadMorphStart,         .name = "Morph Start" },
    {.offset = kPadMorphEnd,           .name = "Morph End" },
    {.offset = kPadMorphDuration,      .name = "Morph Duration" },
    {.offset = kPadMorphCurve,         .name = "Morph Curve",        .steps = 1 },
    {.offset = kPadChokeGroup,         .name = "Choke Group",        .steps = 8 },
    {.offset = kPadOutputBus,          .name = "Output Bus",         .steps = 15 },
    {.offset = kPadFMRatio,            .name = "FM Ratio" },
    {.offset = kPadFeedbackAmount,     .name = "Feedback Amount" },
    {.offset = kPadNoiseBurstDuration, .name = "NoiseBurst Duration" },
    {.offset = kPadFrictionPressure,   .name = "Friction Pressure" },
    // Phase 6 (US4 / T044): per-pad coupling amount (offset 36)
    {.offset = kPadCouplingAmount,     .name = "Coupling Amount" },
    // Phase 6 (US1 / T026): per-pad macros (offsets 37-41), FR-072 naming
    {.offset = kPadMacroTightness,     .name = "Tightness" },
    {.offset = kPadMacroBrightness,    .name = "Brightness" },
    {.offset = kPadMacroBodySize,      .name = "Body Size" },
    {.offset = kPadMacroPunch,         .name = "Punch" },
    {.offset = kPadMacroComplexity,    .name = "Complexity" },
    // Phase 7 (parallel noise layer + always-on click transient)
    {.offset = kPadNoiseLayerMix,        .name = "Noise Mix" },
    {.offset = kPadNoiseLayerCutoff,     .name = "Noise Cutoff" },
    {.offset = kPadNoiseLayerResonance,  .name = "Noise Resonance" },
    {.offset = kPadNoiseLayerDecay,      .name = "Noise Decay" },
    {.offset = kPadNoiseLayerColor,      .name = "Noise Color" },
    {.offset = kPadClickLayerMix,        .name = "Click Mix" },
    {.offset = kPadClickLayerContactMs,  .name = "Click Contact" },
    {.offset = kPadClickLayerBrightness, .name = "Click Brightness" },
    // Phase 8A: per-mode damping law, relative to the law the body derives
    // from Decay / Material / Size (fix plan T1.23; the encoding is defined in
    // dsp/bodies/membrane_mapper.h). The default kBodyDampingDerived (0.5)
    // plays the derived law exactly; b1 scales it (x1/64 .. x64), b3 offsets
    // it (-2.5e-3 .. +2.5e-3 s, then scaled by Decay).
    {.offset = kPadBodyDampingB1,        .name = "Body Damping b1" },
    {.offset = kPadBodyDampingB3,        .name = "Body Damping b3" },
    // Phase 8C (air-loading + per-mode scatter).
    {.offset = kPadAirLoading,           .name = "Air Loading" },
    {.offset = kPadModeScatter,          .name = "Mode Scatter" },
    // Phase 8D (head <-> shell coupling).
    {.offset = kPadCouplingStrength,     .name = "Coupling Strength" },
    {.offset = kPadSecondaryEnabled,     .name = "Secondary Enabled",  .steps = 1 },
    {.offset = kPadSecondarySize,        .name = "Secondary Size" },
    {.offset = kPadSecondaryMaterial,    .name = "Secondary Material" },
    // Phase 8E (nonlinear tension modulation / pitch glide).
    {.offset = kPadTensionModAmt,        .name = "Tension Mod" },
    // Phase 8F (per-pad enable toggle).
    {.offset = kPadEnabled,              .name = "Pad Enabled",        .steps = 1 },
    // Phase 10 (three-point pitch envelope extension).
    {.offset = kPadTSPitchEnvKneeEnabled,.name = "PitchEnv Knee",      .steps = 1 },
    {.offset = kPadTSPitchEnvMidPitch,   .name = "PitchEnv Mid" },
    {.offset = kPadTSPitchEnvMidFraction,.name = "PitchEnv Mid Frac" },
    {.offset = kPadTSPitchEnvCurve2,     .name = "PitchEnv Curve2" },
    // M-9: per-pad pan (offset 64). 0.5 = center.
    {.offset = kPadPan,                  .name = "Pan" },
    // Wire coupling (offset 65). 0 = legacy independent buzz.
    {.offset = kPadWireCoupling,         .name = "Wire Coupling" },
    // Fix plan T4.7: Kettle (offset 66). 0 = no radiation damping term.
    {.offset = kPadKettle,               .name = "Kettle" },
    // Fix plan T4.36: Body Trim (offset 67), -30..+30 dB; 0.5 = 0 dB.
    {.offset = kPadBodyTrim,             .name = "Body Trim" },
    // Fix plan T4.11: Noise Cloud (offset 68), 0 = Sparse, 1 = Dense.
    {.offset = kPadNoiseCloud,           .name = "Noise Cloud",        .steps = 1 },
    // Fix plan T4.20: Head Coupling (offset 69). 0 = no head pair.
    {.offset = kPadHeadCoupling,         .name = "Head Coupling" },
};

static_assert(std::size(kPadParamSpecs) == static_cast<std::size_t>(kPadActiveParamCountV16),
              "Pad param specs must match active param count (70 after Head Coupling)");

/// The spec row of a pad offset, or nullptr.
[[nodiscard]] constexpr const PadParamSpec* padParamSpecForOffset(int offset) noexcept
{
    for (const auto& spec : kPadParamSpecs)
    {
        if (spec.offset == offset)
            return &spec;
    }
    return nullptr;
}

namespace PadParamSpecDetail {

[[nodiscard]] constexpr bool everyOffsetOnce() noexcept
{
    std::array<int, kPadActiveParamCountV16> seen{};
    for (const auto& spec : kPadParamSpecs)
    {
        if (spec.offset < 0 || spec.offset >= kPadActiveParamCountV16)
            return false;
        ++seen[static_cast<std::size_t>(spec.offset)];
    }
    return std::ranges::all_of(seen, [](int n) { return n == 1; });
}

} // namespace PadParamSpecDetail

static_assert(PadParamSpecDetail::everyOffsetOnce(), "every active pad offset has one spec row");

/// The registered default of a pad offset: the normalised encoding of the
/// PadConfig{} field (a float field is its member value, choke group g is
/// g / 8, bus b is b / 15, a list selector is index / (entries - 1)).
[[nodiscard]] inline double padParamDefaultNorm(int offset) noexcept
{
    const PadConfig cfg{};
    if (offset == kPadExciterType)
        return static_cast<double>(cfg.exciterType)
             / static_cast<double>(padParamStepCount(*padParamSpecForOffset(kPadExciterType)));
    if (offset == kPadBodyModel)
        return static_cast<double>(cfg.bodyModel)
             / static_cast<double>(padParamStepCount(*padParamSpecForOffset(kPadBodyModel)));
    const auto* field = padFieldForOffset(offset);
    if (field == nullptr)
        return 0.0;
    switch (field->storage)
    {
    case PadFieldStorage::ChokeMirror:
        return static_cast<double>(cfg.chokeGroup) / static_cast<double>(field->hi);
    case PadFieldStorage::BusMirror:
        return static_cast<double>(cfg.outputBus) / static_cast<double>(field->hi);
    default:
        return static_cast<double>(cfg.*(field->member));
    }
}

} // namespace Membrum
