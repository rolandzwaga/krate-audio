// ==============================================================================
// Controller-side KitSnapshot bridge -- implementation.
// ==============================================================================
// Single source of truth for translating between `Membrum::State::KitSnapshot`
// and the controller's VST3 parameter values. See `controller_state_codec.h`
// for the full design rationale; this file holds the offset tables and the
// global-decode/encode logic that previously lived inline (and divergently)
// inside three separate entry points in `controller.cpp`.
// ==============================================================================

#include "controller_state_codec.h"

#include "plugin_ids.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "dsp/pad_config.h"

#include <algorithm>
#include <array>

namespace Membrum::ControllerState {

using Steinberg::Vst::ParamID;
using Steinberg::Vst::EditControllerEx1;

namespace {

// PadParamOffsets whose snapshot indices are 0..27 (Phase 1..6 contiguous
// block: material, size, decay, ..., morphCurve). The order MUST match the
// `PadSnapshot::sound` documentation in `state_codec.h`.
constexpr std::array<int, 28> kContiguousOffsets = {
    kPadMaterial, kPadSize, kPadDecay, kPadStrikePosition, kPadLevel,
    kPadTSFilterType, kPadTSFilterCutoff, kPadTSFilterResonance,
    kPadTSFilterEnvAmount, kPadTSDriveAmount, kPadTSFoldAmount,
    kPadTSPitchEnvStart, kPadTSPitchEnvEnd, kPadTSPitchEnvTime,
    kPadTSPitchEnvCurve,
    kPadTSFilterEnvAttack, kPadTSFilterEnvDecay,
    kPadTSFilterEnvSustain, kPadTSFilterEnvRelease,
    kPadModeStretch, kPadDecaySkew, kPadModeInjectAmount,
    kPadNonlinearCoupling,
    kPadMorphEnabled, kPadMorphStart, kPadMorphEnd,
    kPadMorphDuration, kPadMorphCurve,
};

// Exciter secondary block at sound indices 30..33 -> offsets 32..35.
constexpr std::array<int, 4> kExciterSecOffsets = {
    kPadFMRatio, kPadFeedbackAmount,
    kPadNoiseBurstDuration, kPadFrictionPressure,
};

// Phase 7+ "late" slots: each entry pairs a per-pad offset with its index
// in `PadSnapshot::sound`. Adding a new phase = appending one row here +
// one slot count in `state_codec.h`.
struct LateSlot {
    int         offset;
    std::size_t snapIndex;
};
constexpr std::array<LateSlot, 28> kLateSlots = {{
    // Phase 7 noise layer (sound[34..38] -> offsets 42..46).
    {.offset = kPadNoiseLayerMix,        .snapIndex = 34},
    {.offset = kPadNoiseLayerCutoff,     .snapIndex = 35},
    {.offset = kPadNoiseLayerResonance,  .snapIndex = 36},
    {.offset = kPadNoiseLayerDecay,      .snapIndex = 37},
    {.offset = kPadNoiseLayerColor,      .snapIndex = 38},
    // Phase 7 click layer (sound[39..41] -> offsets 47..49).
    {.offset = kPadClickLayerMix,        .snapIndex = 39},
    {.offset = kPadClickLayerContactMs,  .snapIndex = 40},
    {.offset = kPadClickLayerBrightness, .snapIndex = 41},
    // Phase 8A body damping (sound[42..43] -> offsets 50..51).
    {.offset = kPadBodyDampingB1,        .snapIndex = 42},
    {.offset = kPadBodyDampingB3,        .snapIndex = 43},
    // Phase 8C air-loading + scatter (sound[44..45] -> offsets 52..53).
    {.offset = kPadAirLoading,           .snapIndex = 44},
    {.offset = kPadModeScatter,          .snapIndex = 45},
    // Phase 8D head/shell coupling (sound[46..49] -> offsets 54..57).
    {.offset = kPadCouplingStrength,     .snapIndex = 46},
    {.offset = kPadSecondaryEnabled,     .snapIndex = 47},
    {.offset = kPadSecondarySize,        .snapIndex = 48},
    {.offset = kPadSecondaryMaterial,    .snapIndex = 49},
    // Phase 8E tension modulation (sound[50] -> offset 58).
    {.offset = kPadTensionModAmt,        .snapIndex = 50},
    // Phase 8F per-pad enable toggle (sound[51] -> offset 59).
    {.offset = kPadEnabled,              .snapIndex = 51},
    // Phase 10 three-point pitch envelope extension (sound[52..55] -> offsets 60..63).
    {.offset = kPadTSPitchEnvKneeEnabled,  .snapIndex = 52},
    {.offset = kPadTSPitchEnvMidPitch,     .snapIndex = 53},
    {.offset = kPadTSPitchEnvMidFraction,  .snapIndex = 54},
    {.offset = kPadTSPitchEnvCurve2,       .snapIndex = 55},
    // M-9 per-pad pan (sound[56] -> offset 64).
    {.offset = kPadPan,                    .snapIndex = 56},
    // Wire coupling (sound[58] -> offset 65). snapIndex 57 = noiseLayerGain.
    {.offset = kPadWireCoupling,           .snapIndex = 58},
    // Fix plan T4.7 Kettle (sound[59] -> offset 66).
    {.offset = kPadKettle,                 .snapIndex = 59},
    // Fix plan T4.36 Body Trim (sound[60] -> offset 67).
    {.offset = kPadBodyTrim,               .snapIndex = 60},
    // Fix plan T4.11 Noise Cloud (sound[61] -> offset 68).
    {.offset = kPadNoiseCloud,             .snapIndex = 61},
    // Fix plan T4.20 Head Coupling (sound[62] -> offset 69).
    {.offset = kPadHeadCoupling,           .snapIndex = 62},
}};

// Macro block (Phase 6): 5 normalised values, one per macro.
constexpr std::array<int, 5> kMacroOffsets = {
    kPadMacroTightness, kPadMacroBrightness, kPadMacroBodySize,
    kPadMacroPunch,     kPadMacroComplexity,
};

// VST3 API does not declare `getParamNormalized` const, but it is logically
// a read. Wrap the const_cast in one place so the rest of the file can stay
// const-correct.
double readParam(const EditControllerEx1& ctrl, ParamID id) noexcept
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): SDK API limitation.
    return const_cast<EditControllerEx1&>(ctrl).getParamNormalized(id);
}

} // namespace

// ==============================================================================
// Per-pad bridging
// ==============================================================================

PadParamlessFields paramlessFieldsFromSnapshot(
    const std::array<double, 63>& sound) noexcept
{
    PadParamlessFields fields;
    fields.noiseLayerGain = sound[57];
    return fields;
}

Membrum::State::PadSnapshot
buildPadSnapshotFromParams(const EditControllerEx1& ctrl, int pad,
                           const PadParamlessFields& paramless) noexcept
{
    Membrum::State::PadSnapshot snap;

    // Discrete selectors -- map normalised values to their integer enum.
    const double excNorm = readParam(ctrl,
        static_cast<ParamID>(padParamId(pad, kPadExciterType)));
    const int excI = std::clamp(
        static_cast<int>(excNorm * static_cast<double>(ExciterType::kCount)),
        0, static_cast<int>(ExciterType::kCount) - 1);
    snap.exciterType = static_cast<ExciterType>(excI);

    const double bodyNorm = readParam(ctrl,
        static_cast<ParamID>(padParamId(pad, kPadBodyModel)));
    const int bodyI = std::clamp(
        static_cast<int>(bodyNorm * static_cast<double>(BodyModelType::kCount)),
        0, static_cast<int>(BodyModelType::kCount) - 1);
    snap.bodyModel = static_cast<BodyModelType>(bodyI);

    // Phase 1..6 contiguous block.
    for (std::size_t j = 0; j < kContiguousOffsets.size(); ++j)
    {
        snap.sound[j] = readParam(ctrl,
            static_cast<ParamID>(padParamId(pad, kContiguousOffsets[j])));
    }

    // Sound[28..29]: chokeGroup / outputBus float64 mirror (denormalised).
    const double chokeNorm = readParam(ctrl,
        static_cast<ParamID>(padParamId(pad, kPadChokeGroup)));
    const double busNorm = readParam(ctrl,
        static_cast<ParamID>(padParamId(pad, kPadOutputBus)));
    snap.sound[28] = chokeNorm * 8.0;
    snap.sound[29] = busNorm   * 15.0;

    // Sound[30..33]: exciter secondary block.
    for (std::size_t j = 0; j < kExciterSecOffsets.size(); ++j)
    {
        snap.sound[30 + j] = readParam(ctrl,
            static_cast<ParamID>(padParamId(pad, kExciterSecOffsets[j])));
    }

    // Sound[34..56, 58]: Phase 7+ late slots.
    for (const auto& slot : kLateSlots)
    {
        snap.sound[slot.snapIndex] = readParam(ctrl,
            static_cast<ParamID>(padParamId(pad, slot.offset)));
    }

    // The field no parameter holds (MB-087): noiseLayerGain (sound[57]).
    snap.sound[57] = paramless.noiseLayerGain;

    // Authoritative uint8 choke/bus (quantised from normalised).
    snap.chokeGroup = static_cast<std::uint8_t>(stepFromNormalized(chokeNorm, 8));
    snap.outputBus = static_cast<std::uint8_t>(stepFromNormalized(busNorm, 15));

    snap.couplingAmount = readParam(ctrl,
        static_cast<ParamID>(padParamId(pad, kPadCouplingAmount)));

    for (std::size_t j = 0; j < kMacroOffsets.size(); ++j)
    {
        snap.macros[j] = readParam(ctrl,
            static_cast<ParamID>(padParamId(pad, kMacroOffsets[j])));
    }

    return snap;
}

void applyPadSnapshotToParams(
    int pad,
    const Membrum::State::PadSnapshot& snap,
    const ParamSetter& setter) noexcept
{
    // Discrete selectors are encoded as (index + 0.5) / count so the
    // round-trip lands exactly on the integer when the controller decodes.
    setter(static_cast<ParamID>(padParamId(pad, kPadExciterType)),
           (static_cast<double>(snap.exciterType) + 0.5) /
               static_cast<double>(ExciterType::kCount));
    setter(static_cast<ParamID>(padParamId(pad, kPadBodyModel)),
           (static_cast<double>(snap.bodyModel) + 0.5) /
               static_cast<double>(BodyModelType::kCount));

    // Phase 8G ORDERING: macros FIRST. Since fix plan T1.22 a macro is an
    // offset on the stored base fields and never writes them, so the order no
    // longer matters; it is kept. Every caller passes the plain
    // setParamNormalized (the processor applies loads itself, MB-152).
    for (std::size_t j = 0; j < kMacroOffsets.size(); ++j)
    {
        setter(static_cast<ParamID>(padParamId(pad, kMacroOffsets[j])),
               snap.macros[j]);
    }

    // Phase 1..6 contiguous block.
    for (std::size_t j = 0; j < kContiguousOffsets.size(); ++j)
    {
        setter(static_cast<ParamID>(padParamId(pad, kContiguousOffsets[j])),
               snap.sound[j]);
    }

    // Choke group / output bus: write from the authoritative uint8 values
    // (the float64 mirrors at sound[28..29] are write-only and discarded
    // on load by design).
    setter(static_cast<ParamID>(padParamId(pad, kPadChokeGroup)),
           static_cast<double>(snap.chokeGroup) / 8.0);
    setter(static_cast<ParamID>(padParamId(pad, kPadOutputBus)),
           static_cast<double>(snap.outputBus) / 15.0);

    // Exciter secondary block (sound[30..33]).
    for (std::size_t j = 0; j < kExciterSecOffsets.size(); ++j)
    {
        setter(static_cast<ParamID>(padParamId(pad, kExciterSecOffsets[j])),
               snap.sound[30 + j]);
    }

    setter(static_cast<ParamID>(padParamId(pad, kPadCouplingAmount)),
           snap.couplingAmount);

    // Phase 7+ late slots. Without this the controller-side mirror would
    // silently drop noiseLayer / clickLayer / bodyDamping / airLoading /
    // secondary coupling / tensionModAmt / enabled on every kit load --
    // the on-wire blob carries them, but the UI / global proxies would
    // stay at PadConfig defaults until the user touched a knob. Body damping
    // b1 / b3 are written like every other slot: since fix plan T1.23 they
    // are relative to the derived law (0.5 = derived), with no sentinel.
    for (const auto& slot : kLateSlots)
    {
        setter(static_cast<ParamID>(padParamId(pad, slot.offset)),
               snap.sound[slot.snapIndex]);
    }
}

void applyPadPresetSnapshotToParams(
    int pad,
    const Membrum::State::PadPresetSnapshot& preset,
    const ParamSetter& setter) noexcept
{
    // Selectors.
    setter(static_cast<ParamID>(padParamId(pad, kPadExciterType)),
           (static_cast<double>(preset.exciterType) + 0.5) /
               static_cast<double>(ExciterType::kCount));
    setter(static_cast<ParamID>(padParamId(pad, kPadBodyModel)),
           (static_cast<double>(preset.bodyModel) + 0.5) /
               static_cast<double>(BodyModelType::kCount));

    // Phase 1..6 contiguous block (sound[0..27]).
    for (std::size_t j = 0; j < kContiguousOffsets.size(); ++j)
    {
        setter(static_cast<ParamID>(padParamId(pad, kContiguousOffsets[j])),
               preset.sound[j]);
    }

    // sound[28..29] (chokeGroup/outputBus float64 mirrors) intentionally
    // skipped per FR-061 -- per-pad presets MUST NOT overwrite kit-level
    // routing.

    // Exciter secondary block (sound[30..33]).
    for (std::size_t j = 0; j < kExciterSecOffsets.size(); ++j)
    {
        setter(static_cast<ParamID>(padParamId(pad, kExciterSecOffsets[j])),
               preset.sound[30 + j]);
    }

    // Phase 7+ late slots. The preset blob carries all 63 sound slots, but
    // the target pad's enable flag (51) and pan (56) are kept (FR-061), the
    // same slots `State::applyPadPresetSnapshot` skips.
    for (const auto& slot : kLateSlots)
    {
        if (slot.offset == kPadEnabled || slot.offset == kPadPan)
            continue;
        setter(static_cast<ParamID>(padParamId(pad, slot.offset)),
               preset.sound[slot.snapIndex]);
    }

    // FR-061 exemptions: kPadCouplingAmount, kPadMacro*, kPadEnabled and
    // kPadPan are NOT written.
}

// ==============================================================================
// Kit-level bridging
// ==============================================================================

Membrum::State::KitSnapshot
buildSnapshot(const EditControllerEx1& ctrl, int selectedPadIndex,
              const std::array<PadParamlessFields, kNumPads>& paramless) noexcept
{
    Membrum::State::KitSnapshot kit;

    // Polyphony: stored as normalised over [4, 16].
    const double maxPolyNorm = readParam(ctrl, kMaxPolyphonyId);
    kit.maxPolyphony = 4 + stepFromNormalized(maxPolyNorm, 12);

    const double stealNorm = readParam(ctrl, kVoiceStealingId);
    kit.voiceStealingPolicy = std::clamp(
        static_cast<int>(stealNorm * 3.0), 0, 2);

    // Phase 5 globals.
    kit.globalCoupling = readParam(ctrl, kGlobalCouplingId);
    kit.snareBuzz      = readParam(ctrl, kSnareBuzzId);
    kit.tomResonance   = readParam(ctrl, kTomResonanceId);
    // Coupling delay: param is normalised [0, 1] over [0.5, 2.0] ms range.
    {
        const double cdNorm = readParam(ctrl, kCouplingDelayId);
        kit.couplingDelayMs = std::clamp(0.5 + cdNorm * 1.5, 0.5, 2.0);
    }

    // Phase 9: master gain stored as raw normalized [0, 1] over [-24, +12] dB.
    kit.masterGainNorm = readParam(ctrl, kMasterGainId);

    kit.selectedPadIndex = selectedPadIndex;

    for (int pad = 0; pad < kNumPads; ++pad)
    {
        kit.pads[static_cast<std::size_t>(pad)] = buildPadSnapshotFromParams(
            ctrl, pad, paramless[static_cast<std::size_t>(pad)]);
    }

    return kit;
}

void applySnapshot(const Membrum::State::KitSnapshot& kit,
                   const ParamSetter& setter,
                   const ApplyOptions& opts) noexcept
{
    // Polyphony / stealing.
    setter(kMaxPolyphonyId,
           static_cast<double>(kit.maxPolyphony - 4) / 12.0);
    setter(kVoiceStealingId,
           (static_cast<double>(kit.voiceStealingPolicy) + 0.5) / 3.0);

    // Phase 5 globals.
    setter(kGlobalCouplingId, kit.globalCoupling);
    setter(kSnareBuzzId,      kit.snareBuzz);
    setter(kTomResonanceId,   kit.tomResonance);
    setter(kCouplingDelayId,
           std::clamp((kit.couplingDelayMs - 0.5) / 1.5, 0.0, 1.0));

    // Phase 9: master gain.
    setter(kMasterGainId, std::clamp(kit.masterGainNorm, 0.0, 1.0));

    // Per-pad parameter blocks.
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        applyPadSnapshotToParams(
            pad, kit.pads[static_cast<std::size_t>(pad)], setter);
    }

    if (opts.applySelectedPad)
    {
        setter(kSelectedPadId,
               std::clamp(static_cast<double>(kit.selectedPadIndex) / 31.0,
                          0.0, 1.0));
    }
}

} // namespace Membrum::ControllerState
