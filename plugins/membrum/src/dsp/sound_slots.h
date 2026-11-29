#pragma once

// ==============================================================================
// Sound slots -- the index of each per-pad field in PadSnapshot::sound and
// PadPresetSnapshot::sound (state/state_codec.h), the on-wire order of a pad's
// float64 block. Fix plan T6.1 (MB-092, MB-164): every route names a slot by
// these constants instead of a literal index.
//
// The layout is append-only: a released blob is a prefix of it (version 1
// stored slots 0-51, version 2 slots 0-55, version 5 slots 0-58). A new field
// takes the next slot and a row in dsp/pad_field_table.h. Dependency-free so
// the kit generator (tools/membrum_preset_generator.cpp) can include it.
// ==============================================================================

#include <cstddef>
#include <cstdint>

namespace Membrum {

// Unscoped on purpose: a slot indexes a std::array.
enum SoundSlot : std::uint8_t  // NOLINT(cppcoreguidelines-use-enum-class)
{
    kSlotMaterial              = 0,
    kSlotSize                  = 1,
    kSlotDecay                 = 2,
    kSlotStrikePosition        = 3,
    kSlotLevel                 = 4,
    kSlotTSFilterType          = 5,
    kSlotTSFilterCutoff        = 6,
    kSlotTSFilterResonance     = 7,
    kSlotTSFilterEnvAmount     = 8,
    kSlotTSDriveAmount         = 9,
    kSlotTSFoldAmount          = 10,
    kSlotTSPitchEnvStart       = 11,
    kSlotTSPitchEnvEnd         = 12,
    kSlotTSPitchEnvTime        = 13,
    kSlotTSPitchEnvCurve       = 14,
    kSlotTSFilterEnvAttack     = 15,
    kSlotTSFilterEnvDecay      = 16,
    kSlotTSFilterEnvSustain    = 17,
    kSlotTSFilterEnvRelease    = 18,
    kSlotModeStretch           = 19,
    kSlotDecaySkew             = 20,
    kSlotModeInjectAmount      = 21,
    kSlotNonlinearCoupling     = 22,
    kSlotMorphEnabled          = 23,
    kSlotMorphStart            = 24,
    kSlotMorphEnd              = 25,
    kSlotMorphDuration         = 26,
    kSlotMorphCurve            = 27,
    kSlotChokeGroup            = 28,  ///< float64 mirror; the uint8 field is authoritative
    kSlotOutputBus             = 29,  ///< float64 mirror; the uint8 field is authoritative
    kSlotFMRatio               = 30,
    kSlotFeedbackAmount        = 31,
    kSlotNoiseBurstDuration    = 32,
    kSlotFrictionPressure      = 33,
    kSlotNoiseLayerMix         = 34,  // Phase 7
    kSlotNoiseLayerCutoff      = 35,
    kSlotNoiseLayerResonance   = 36,
    kSlotNoiseLayerDecay       = 37,
    kSlotNoiseLayerColor       = 38,
    kSlotClickLayerMix         = 39,
    kSlotClickLayerContactMs   = 40,
    kSlotClickLayerBrightness  = 41,
    kSlotBodyDampingB1         = 42,  // Phase 8A
    kSlotBodyDampingB3         = 43,
    kSlotAirLoading            = 44,  // Phase 8C
    kSlotModeScatter           = 45,
    kSlotCouplingStrength      = 46,  // Phase 8D
    kSlotSecondaryEnabled      = 47,
    kSlotSecondarySize         = 48,
    kSlotSecondaryMaterial     = 49,
    kSlotTensionModAmt         = 50,  // Phase 8E
    kSlotEnabled               = 51,  // Phase 8F
    kSlotTSPitchEnvKneeEnabled = 52,  // Phase 10
    kSlotTSPitchEnvMidPitch    = 53,
    kSlotTSPitchEnvMidFraction = 54,
    kSlotTSPitchEnvCurve2      = 55,
    kSlotPan                   = 56,  // M-9
    kSlotNoiseLayerGain        = 57,  ///< no parameter (0.1..16)
    kSlotWireCoupling          = 58,
    kSlotKettle                = 59,  // fix plan T4.7
    kSlotBodyTrim              = 60,  // fix plan T4.36
    kSlotNoiseCloud            = 61,  // fix plan T4.11
    kSlotHeadCoupling          = 62,  // fix plan T4.20
};

/// Sound slots per pad in the current (version-7) layout.
inline constexpr std::size_t kSoundSlotCount = 63;

} // namespace Membrum
