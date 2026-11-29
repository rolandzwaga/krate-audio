// ==============================================================================
// Controller-side KitSnapshot bridge -- implementation.
// ==============================================================================
// Single source of truth for translating between `Membrum::State::KitSnapshot`
// and the controller's VST3 parameter values. See `controller_state_codec.h`
// for the full design rationale; this file holds the per-pad loops over the
// field table and the global-decode/encode logic that previously lived inline
// (and divergently) inside three separate entry points in `controller.cpp`.
// ==============================================================================

#include "controller_state_codec.h"

#include "plugin_ids.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "dsp/pad_config.h"
#include "dsp/pad_field_table.h"

#include <algorithm>
#include <array>

namespace Membrum::ControllerState {

using Steinberg::Vst::ParamID;
using Steinberg::Vst::EditControllerEx1;

namespace {

// Fix plan T6.1 (MB-092, MB-164): the offset <-> slot map is the field table
// (dsp/pad_field_table.h), shared with the kit codec and VoicePool.

// VST3 API does not declare `getParamNormalized` const, but it is logically
// a read. Wrap the const_cast in one place so the rest of the file can stay
// const-correct.
double readParam(const EditControllerEx1& ctrl, ParamID id) noexcept
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): SDK API limitation.
    return const_cast<EditControllerEx1&>(ctrl).getParamNormalized(id);
}

[[nodiscard]] ParamID padId(int pad, int offset) noexcept
{
    return static_cast<ParamID>(padParamId(pad, offset));
}

[[nodiscard]] std::size_t slotOf(const PadFieldDesc& f) noexcept
{
    return static_cast<std::size_t>(f.soundSlot);
}

/// The normalised parameter value of a non-macro row of `snap`. Choke group
/// and output bus come from the authoritative uint8 values (the float64
/// mirrors in sound[] are write-only and discarded on load by design).
[[nodiscard]] double paramValueOf(const PadFieldDesc& f,
                                  const Membrum::State::PadSnapshot& snap) noexcept
{
    switch (f.storage)
    {
    case PadFieldStorage::ChokeMirror:
        return static_cast<double>(snap.chokeGroup) / static_cast<double>(f.hi);
    case PadFieldStorage::BusMirror:
        return static_cast<double>(snap.outputBus) / static_cast<double>(f.hi);
    case PadFieldStorage::CouplingAmount:
        return snap.couplingAmount;
    case PadFieldStorage::Macro:
        return snap.macros[static_cast<std::size_t>(f.macroIndex)];
    case PadFieldStorage::Sound:
        break;
    }
    return snap.sound[slotOf(f)];
}

} // namespace

// ==============================================================================
// Per-pad bridging
// ==============================================================================

PadParamlessFields paramlessFieldsFromSnapshot(
    const std::array<double, kSoundSlotCount>& sound) noexcept
{
    PadParamlessFields fields;
    fields.noiseLayerGain = sound[kSlotNoiseLayerGain];
    return fields;
}

Membrum::State::PadSnapshot
buildPadSnapshotFromParams(const EditControllerEx1& ctrl, int pad,
                           const PadParamlessFields& paramless) noexcept
{
    Membrum::State::PadSnapshot snap;

    // Discrete selectors -- map normalised values to their integer enum.
    const double excNorm = readParam(ctrl, padId(pad, kPadExciterType));
    const int excI = std::clamp(
        static_cast<int>(excNorm * static_cast<double>(ExciterType::kCount)),
        0, static_cast<int>(ExciterType::kCount) - 1);
    snap.exciterType = static_cast<ExciterType>(excI);

    const double bodyNorm = readParam(ctrl, padId(pad, kPadBodyModel));
    const int bodyI = std::clamp(
        static_cast<int>(bodyNorm * static_cast<double>(BodyModelType::kCount)),
        0, static_cast<int>(BodyModelType::kCount) - 1);
    snap.bodyModel = static_cast<BodyModelType>(bodyI);

    for (const auto& f : kPadFields)
    {
        if (f.padOffset < 0)
            continue;  // no parameter: the paramless mirror below
        const double norm = readParam(ctrl, padId(pad, f.padOffset));
        const int steps = static_cast<int>(f.hi);
        switch (f.storage)
        {
        case PadFieldStorage::Sound:
            snap.sound[slotOf(f)] = norm;
            break;
        case PadFieldStorage::ChokeMirror:
            // float64 mirror (denormalised) + authoritative uint8 (quantised).
            snap.sound[slotOf(f)] = norm * static_cast<double>(f.hi);
            snap.chokeGroup = static_cast<std::uint8_t>(stepFromNormalized(norm, steps));
            break;
        case PadFieldStorage::BusMirror:
            snap.sound[slotOf(f)] = norm * static_cast<double>(f.hi);
            snap.outputBus = static_cast<std::uint8_t>(stepFromNormalized(norm, steps));
            break;
        case PadFieldStorage::CouplingAmount:
            snap.couplingAmount = norm;
            break;
        case PadFieldStorage::Macro:
            snap.macros[static_cast<std::size_t>(f.macroIndex)] = norm;
            break;
        }
    }

    // The field no parameter holds (MB-087): noiseLayerGain.
    snap.sound[kSlotNoiseLayerGain] = paramless.noiseLayerGain;

    return snap;
}

void applyPadSnapshotToParams(
    int pad,
    const Membrum::State::PadSnapshot& snap,
    const ParamSetter& setter) noexcept
{
    // Discrete selectors are encoded as (index + 0.5) / count so the
    // round-trip lands exactly on the integer when the controller decodes.
    setter(padId(pad, kPadExciterType),
           (static_cast<double>(snap.exciterType) + 0.5) /
               static_cast<double>(ExciterType::kCount));
    setter(padId(pad, kPadBodyModel),
           (static_cast<double>(snap.bodyModel) + 0.5) /
               static_cast<double>(BodyModelType::kCount));

    // Phase 8G ORDERING: macros FIRST. Since fix plan T1.22 a macro is an
    // offset on the stored base fields and never writes them, so the order no
    // longer matters; it is kept. Every caller passes the plain
    // setParamNormalized (the processor applies loads itself, MB-152).
    for (const auto& f : kPadFields)
    {
        if (f.storage == PadFieldStorage::Macro)
            setter(padId(pad, f.padOffset), paramValueOf(f, snap));
    }

    // Every other row with a parameter. Without the late (Phase 7+) rows the
    // controller-side mirror would silently drop noiseLayer / clickLayer /
    // bodyDamping / airLoading / secondary coupling / tensionModAmt / enabled
    // on every kit load -- the on-wire blob carries them, but the UI / global
    // proxies would stay at PadConfig defaults until the user touched a knob.
    // Body damping b1 / b3 are written like every other slot: since fix plan
    // T1.23 they are relative to the derived law (0.5 = derived), with no
    // sentinel.
    for (const auto& f : kPadFields)
    {
        if (f.storage == PadFieldStorage::Macro || f.padOffset < 0)
            continue;
        setter(padId(pad, f.padOffset), paramValueOf(f, snap));
    }
}

void applyPadPresetSnapshotToParams(
    int pad,
    const Membrum::State::PadPresetSnapshot& preset,
    const ParamSetter& setter) noexcept
{
    // Selectors.
    setter(padId(pad, kPadExciterType),
           (static_cast<double>(preset.exciterType) + 0.5) /
               static_cast<double>(ExciterType::kCount));
    setter(padId(pad, kPadBodyModel),
           (static_cast<double>(preset.bodyModel) + 0.5) /
               static_cast<double>(BodyModelType::kCount));

    // The sound rows `State::applyPadPresetSnapshot` applies, and nothing it
    // skips (FR-061, the rows' padPresetSkips flag): not the choke / bus
    // mirrors (kit-level routing), kPadEnabled or kPadPan (the target pad
    // keeps its on/off state and position), kPadCouplingAmount or the macros.
    for (const auto& f : kPadFields)
    {
        if (f.padPresetSkips || f.storage != PadFieldStorage::Sound || f.padOffset < 0)
            continue;
        setter(padId(pad, f.padOffset), preset.sound[slotOf(f)]);
    }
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
