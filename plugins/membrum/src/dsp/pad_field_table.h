#pragma once

// ==============================================================================
// Pad field table -- one row per per-pad field: its parameter offset
// (PadParamOffset), its sound slot (dsp/sound_slots.h), the PadConfig member
// that holds it, its clamp and whether a pad preset applies it (FR-061).
//
// Fix plan T6.1 (MB-092, MB-146, MB-164): the kit codec (State::toPadSnapshot,
// applyPadSnapshot, applyPadPresetSnapshot), the controller codec
// (ControllerState::buildPadSnapshotFromParams, applyPadSnapshotToParams,
// applyPadPresetSnapshotToParams) and VoicePool::setPadConfigField all loop
// over these rows, so a field is added in one place. The selectors (offsets 0
// and 1) are not rows: they are enums, applied by setPadConfigSelector.
// ==============================================================================

#include "pad_config.h"
#include "sound_slots.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace Membrum {

/// Where a row's value lives in a PadSnapshot.
enum class PadFieldStorage : std::uint8_t
{
    Sound,           ///< sound[soundSlot], the float PadConfig::*member
    ChokeMirror,     ///< sound[soundSlot] mirrors the uint8 PadConfig::chokeGroup
    BusMirror,       ///< sound[soundSlot] mirrors the uint8 PadConfig::outputBus
    CouplingAmount,  ///< PadSnapshot::couplingAmount (no sound slot)
    Macro,           ///< PadSnapshot::macros[macroIndex] (no sound slot)
};

/// How a value is brought into range on load and on a parameter write.
enum class PadFieldClamp : std::uint8_t
{
    Range,  ///< std::clamp to [lo, hi]
    Step,   ///< uint8 step 0..hi: a parameter write rounds the normalised
            ///< value (stepFromNormalized), a blob value above hi loads as 0
};

struct PadFieldDesc
{
    int padOffset;            ///< PadParamOffset, or -1 for "no parameter"
    int soundSlot;            ///< SoundSlot, or -1 for "not in sound[]"
    PadFieldStorage storage;
    float PadConfig::* member;  ///< nullptr for the uint8 choke / bus rows
    PadFieldClamp clamp;
    float lo;
    float hi;
    bool padPresetSkips;      ///< FR-061: a pad preset carries but never applies it
    int macroIndex;           ///< Macro rows: index into PadSnapshot::macros; else -1
};

/// The row's clamp applied to a float value (Range rows).
[[nodiscard]] inline float clampPadField(const PadFieldDesc& f, float value) noexcept
{
    return std::clamp(value, f.lo, f.hi);
}

namespace PadFieldDetail {

[[nodiscard]] constexpr PadFieldDesc unit(SoundSlot slot, int offset, float PadConfig::* member,
                                          bool padPresetSkips = false) noexcept
{
    return {.padOffset = offset, .soundSlot = slot, .storage = PadFieldStorage::Sound,
            .member = member, .clamp = PadFieldClamp::Range, .lo = 0.0f, .hi = 1.0f,
            .padPresetSkips = padPresetSkips, .macroIndex = -1};
}

[[nodiscard]] constexpr PadFieldDesc macro(int offset, float PadConfig::* member, int index) noexcept
{
    return {.padOffset = offset, .soundSlot = -1, .storage = PadFieldStorage::Macro,
            .member = member, .clamp = PadFieldClamp::Range, .lo = 0.0f, .hi = 1.0f,
            .padPresetSkips = true, .macroIndex = index};
}

} // namespace PadFieldDetail

/// Every per-pad field, ordered by sound slot, then couplingAmount and the
/// five macros. The clamp is what State::applyPadSnapshot applies.
inline constexpr std::array kPadFields{
    PadFieldDetail::unit(kSlotMaterial,              kPadMaterial,              &PadConfig::material),
    PadFieldDetail::unit(kSlotSize,                  kPadSize,                  &PadConfig::size),
    PadFieldDetail::unit(kSlotDecay,                 kPadDecay,                 &PadConfig::decay),
    PadFieldDetail::unit(kSlotStrikePosition,        kPadStrikePosition,        &PadConfig::strikePosition),
    PadFieldDetail::unit(kSlotLevel,                 kPadLevel,                 &PadConfig::level),
    PadFieldDetail::unit(kSlotTSFilterType,          kPadTSFilterType,          &PadConfig::tsFilterType),
    PadFieldDetail::unit(kSlotTSFilterCutoff,        kPadTSFilterCutoff,        &PadConfig::tsFilterCutoff),
    PadFieldDetail::unit(kSlotTSFilterResonance,     kPadTSFilterResonance,     &PadConfig::tsFilterResonance),
    PadFieldDetail::unit(kSlotTSFilterEnvAmount,     kPadTSFilterEnvAmount,     &PadConfig::tsFilterEnvAmount),
    PadFieldDetail::unit(kSlotTSDriveAmount,         kPadTSDriveAmount,         &PadConfig::tsDriveAmount),
    PadFieldDetail::unit(kSlotTSFoldAmount,          kPadTSFoldAmount,          &PadConfig::tsFoldAmount),
    PadFieldDetail::unit(kSlotTSPitchEnvStart,       kPadTSPitchEnvStart,       &PadConfig::tsPitchEnvStart),
    PadFieldDetail::unit(kSlotTSPitchEnvEnd,         kPadTSPitchEnvEnd,         &PadConfig::tsPitchEnvEnd),
    PadFieldDetail::unit(kSlotTSPitchEnvTime,        kPadTSPitchEnvTime,        &PadConfig::tsPitchEnvTime),
    PadFieldDetail::unit(kSlotTSPitchEnvCurve,       kPadTSPitchEnvCurve,       &PadConfig::tsPitchEnvCurve),
    PadFieldDetail::unit(kSlotTSFilterEnvAttack,     kPadTSFilterEnvAttack,     &PadConfig::tsFilterEnvAttack),
    PadFieldDetail::unit(kSlotTSFilterEnvDecay,      kPadTSFilterEnvDecay,      &PadConfig::tsFilterEnvDecay),
    PadFieldDetail::unit(kSlotTSFilterEnvSustain,    kPadTSFilterEnvSustain,    &PadConfig::tsFilterEnvSustain),
    PadFieldDetail::unit(kSlotTSFilterEnvRelease,    kPadTSFilterEnvRelease,    &PadConfig::tsFilterEnvRelease),
    PadFieldDetail::unit(kSlotModeStretch,           kPadModeStretch,           &PadConfig::modeStretch),
    PadFieldDetail::unit(kSlotDecaySkew,             kPadDecaySkew,             &PadConfig::decaySkew),
    PadFieldDetail::unit(kSlotModeInjectAmount,      kPadModeInjectAmount,      &PadConfig::modeInjectAmount),
    PadFieldDetail::unit(kSlotNonlinearCoupling,     kPadNonlinearCoupling,     &PadConfig::nonlinearCoupling),
    PadFieldDetail::unit(kSlotMorphEnabled,          kPadMorphEnabled,          &PadConfig::morphEnabled),
    PadFieldDetail::unit(kSlotMorphStart,            kPadMorphStart,            &PadConfig::morphStart),
    PadFieldDetail::unit(kSlotMorphEnd,              kPadMorphEnd,              &PadConfig::morphEnd),
    PadFieldDetail::unit(kSlotMorphDuration,         kPadMorphDuration,         &PadConfig::morphDuration),
    PadFieldDetail::unit(kSlotMorphCurve,            kPadMorphCurve,            &PadConfig::morphCurve),
    PadFieldDesc{.padOffset = kPadChokeGroup, .soundSlot = kSlotChokeGroup,
                 .storage = PadFieldStorage::ChokeMirror, .member = nullptr,
                 .clamp = PadFieldClamp::Step, .lo = 0.0f, .hi = 8.0f,
                 .padPresetSkips = true, .macroIndex = -1},
    PadFieldDesc{.padOffset = kPadOutputBus, .soundSlot = kSlotOutputBus,
                 .storage = PadFieldStorage::BusMirror, .member = nullptr,
                 .clamp = PadFieldClamp::Step, .lo = 0.0f, .hi = 15.0f,
                 .padPresetSkips = true, .macroIndex = -1},
    PadFieldDetail::unit(kSlotFMRatio,               kPadFMRatio,               &PadConfig::fmRatio),
    PadFieldDetail::unit(kSlotFeedbackAmount,        kPadFeedbackAmount,        &PadConfig::feedbackAmount),
    PadFieldDetail::unit(kSlotNoiseBurstDuration,    kPadNoiseBurstDuration,    &PadConfig::noiseBurstDuration),
    PadFieldDetail::unit(kSlotFrictionPressure,      kPadFrictionPressure,      &PadConfig::frictionPressure),
    PadFieldDetail::unit(kSlotNoiseLayerMix,         kPadNoiseLayerMix,         &PadConfig::noiseLayerMix),
    PadFieldDetail::unit(kSlotNoiseLayerCutoff,      kPadNoiseLayerCutoff,      &PadConfig::noiseLayerCutoff),
    PadFieldDetail::unit(kSlotNoiseLayerResonance,   kPadNoiseLayerResonance,   &PadConfig::noiseLayerResonance),
    PadFieldDetail::unit(kSlotNoiseLayerDecay,       kPadNoiseLayerDecay,       &PadConfig::noiseLayerDecay),
    PadFieldDetail::unit(kSlotNoiseLayerColor,       kPadNoiseLayerColor,       &PadConfig::noiseLayerColor),
    PadFieldDetail::unit(kSlotClickLayerMix,         kPadClickLayerMix,         &PadConfig::clickLayerMix),
    PadFieldDetail::unit(kSlotClickLayerContactMs,   kPadClickLayerContactMs,   &PadConfig::clickLayerContactMs),
    PadFieldDetail::unit(kSlotClickLayerBrightness,  kPadClickLayerBrightness,  &PadConfig::clickLayerBrightness),
    PadFieldDetail::unit(kSlotBodyDampingB1,         kPadBodyDampingB1,         &PadConfig::bodyDampingB1),
    PadFieldDetail::unit(kSlotBodyDampingB3,         kPadBodyDampingB3,         &PadConfig::bodyDampingB3),
    PadFieldDetail::unit(kSlotAirLoading,            kPadAirLoading,            &PadConfig::airLoading),
    PadFieldDetail::unit(kSlotModeScatter,           kPadModeScatter,           &PadConfig::modeScatter),
    PadFieldDetail::unit(kSlotCouplingStrength,      kPadCouplingStrength,      &PadConfig::couplingStrength),
    PadFieldDetail::unit(kSlotSecondaryEnabled,      kPadSecondaryEnabled,      &PadConfig::secondaryEnabled),
    PadFieldDetail::unit(kSlotSecondarySize,         kPadSecondarySize,         &PadConfig::secondarySize),
    PadFieldDetail::unit(kSlotSecondaryMaterial,     kPadSecondaryMaterial,     &PadConfig::secondaryMaterial),
    PadFieldDetail::unit(kSlotTensionModAmt,         kPadTensionModAmt,         &PadConfig::tensionModAmt),
    // FR-061: a pad preset never flips the target pad's enabled state.
    PadFieldDetail::unit(kSlotEnabled,               kPadEnabled,               &PadConfig::enabled, true),
    PadFieldDetail::unit(kSlotTSPitchEnvKneeEnabled, kPadTSPitchEnvKneeEnabled, &PadConfig::tsPitchEnvKneeEnabled),
    PadFieldDetail::unit(kSlotTSPitchEnvMidPitch,    kPadTSPitchEnvMidPitch,    &PadConfig::tsPitchEnvMidPitch),
    PadFieldDetail::unit(kSlotTSPitchEnvMidFraction, kPadTSPitchEnvMidFraction, &PadConfig::tsPitchEnvMidFraction),
    PadFieldDetail::unit(kSlotTSPitchEnvCurve2,      kPadTSPitchEnvCurve2,      &PadConfig::tsPitchEnvCurve2),
    // FR-061: pan is positioning, not sound character.
    PadFieldDetail::unit(kSlotPan,                   kPadPan,                   &PadConfig::pan, true),
    // No parameter holds noiseLayerGain (the controller mirrors it,
    // ControllerState::PadParamlessFields); sanity-clamped to [0.1, 16].
    PadFieldDesc{.padOffset = -1, .soundSlot = kSlotNoiseLayerGain,
                 .storage = PadFieldStorage::Sound, .member = &PadConfig::noiseLayerGain,
                 .clamp = PadFieldClamp::Range, .lo = 0.1f, .hi = 16.0f,
                 .padPresetSkips = false, .macroIndex = -1},
    PadFieldDetail::unit(kSlotWireCoupling,          kPadWireCoupling,          &PadConfig::wireCoupling),
    PadFieldDetail::unit(kSlotKettle,                kPadKettle,                &PadConfig::kettle),
    PadFieldDetail::unit(kSlotBodyTrim,              kPadBodyTrim,              &PadConfig::bodyTrim),
    PadFieldDetail::unit(kSlotNoiseCloud,            kPadNoiseCloud,            &PadConfig::noiseCloud),
    PadFieldDetail::unit(kSlotHeadCoupling,          kPadHeadCoupling,          &PadConfig::headCoupling),
    // Kit-level fields outside sound[] (FR-061: a pad preset carries none).
    PadFieldDesc{.padOffset = kPadCouplingAmount, .soundSlot = -1,
                 .storage = PadFieldStorage::CouplingAmount, .member = &PadConfig::couplingAmount,
                 .clamp = PadFieldClamp::Range, .lo = 0.0f, .hi = 1.0f,
                 .padPresetSkips = true, .macroIndex = -1},
    PadFieldDetail::macro(kPadMacroTightness,  &PadConfig::macroTightness,  0),
    PadFieldDetail::macro(kPadMacroBrightness, &PadConfig::macroBrightness, 1),
    PadFieldDetail::macro(kPadMacroBodySize,   &PadConfig::macroBodySize,   2),
    PadFieldDetail::macro(kPadMacroPunch,      &PadConfig::macroPunch,      3),
    PadFieldDetail::macro(kPadMacroComplexity, &PadConfig::macroComplexity, 4),
};

namespace PadFieldDetail {

/// Row index per pad offset (-1: no row), built once at compile time.
[[nodiscard]] constexpr std::array<std::int16_t, kPadParamStride> buildOffsetIndex() noexcept
{
    std::array<std::int16_t, kPadParamStride> index{};
    index.fill(-1);
    for (std::size_t i = 0; i < kPadFields.size(); ++i)
        if (kPadFields[i].padOffset >= 0)
            index[static_cast<std::size_t>(kPadFields[i].padOffset)] = static_cast<std::int16_t>(i);
    return index;
}

/// Row index per sound slot (-1: no row).
[[nodiscard]] constexpr std::array<std::int16_t, kSoundSlotCount> buildSlotIndex() noexcept
{
    std::array<std::int16_t, kSoundSlotCount> index{};
    index.fill(-1);
    for (std::size_t i = 0; i < kPadFields.size(); ++i)
        if (kPadFields[i].soundSlot >= 0)
            index[static_cast<std::size_t>(kPadFields[i].soundSlot)] = static_cast<std::int16_t>(i);
    return index;
}

inline constexpr auto kRowByOffset = buildOffsetIndex();
inline constexpr auto kRowBySlot   = buildSlotIndex();

/// True when every slot has exactly one row and every row's slot is in range.
[[nodiscard]] constexpr bool everySlotOnce() noexcept
{
    std::array<int, kSoundSlotCount> seen{};
    for (const auto& f : kPadFields)
    {
        if (f.soundSlot < -1 || std::cmp_greater_equal(f.soundSlot, kSoundSlotCount))
            return false;
        if (f.soundSlot >= 0)
            ++seen[static_cast<std::size_t>(f.soundSlot)];
    }
    return std::all_of(seen.begin(), seen.end(), [](int n) { return n == 1; });
}

/// True when every active offset after the selectors has exactly one row and
/// no row names a selector or a reserved offset.
[[nodiscard]] constexpr bool everyOffsetOnce() noexcept
{
    std::array<int, kPadParamStride> seen{};
    for (const auto& f : kPadFields)
    {
        if (f.padOffset == -1)
            continue;
        if (f.padOffset < kPadMaterial || f.padOffset >= kPadActiveParamCountV16)
            return false;
        ++seen[static_cast<std::size_t>(f.padOffset)];
    }
    for (int o = kPadMaterial; o < kPadActiveParamCountV16; ++o)
        if (seen[static_cast<std::size_t>(o)] != 1)
            return false;
    return true;
}

} // namespace PadFieldDetail

static_assert(PadFieldDetail::everySlotOnce(), "every sound slot has exactly one kPadFields row");
static_assert(PadFieldDetail::everyOffsetOnce(),
              "every active pad offset from 2 up has exactly one kPadFields row");

/// The row of a pad parameter offset, or nullptr (a selector, a reserved
/// offset). Real-time safe: a table lookup.
[[nodiscard]] constexpr const PadFieldDesc* padFieldForOffset(int offset) noexcept
{
    if (offset < 0 || offset >= kPadParamStride)
        return nullptr;
    const int row = PadFieldDetail::kRowByOffset[static_cast<std::size_t>(offset)];
    return row < 0 ? nullptr : &kPadFields[static_cast<std::size_t>(row)];
}

/// The row of a sound slot, or nullptr.
[[nodiscard]] constexpr const PadFieldDesc* padFieldForSlot(int slot) noexcept
{
    if (slot < 0 || std::cmp_greater_equal(slot, kSoundSlotCount))
        return nullptr;
    const int row = PadFieldDetail::kRowBySlot[static_cast<std::size_t>(slot)];
    return row < 0 ? nullptr : &kPadFields[static_cast<std::size_t>(row)];
}

} // namespace Membrum
