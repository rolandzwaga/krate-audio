#pragma once

// ==============================================================================
// Membrum state codec -- ONE on-wire format for kit/state save & load.
//
// This header is the single source of truth for the Membrum plugin's
// persisted state layout. Both Processor::getState/setState and the
// Controller kit/pad preset providers route through the same write/read
// helpers to eliminate the previous 4-6x duplication of the pad-sound-
// parameter serialisation block.
//
// Current version: 6 (kBlobVersion). PadSnapshot::sound carries 60 slots.
// Released builds wrote 1 (v0.9.0, v0.9.1; 52 slots), 2 (v0.10.1, v0.10.2;
// 56 slots) and 5 (v0.12.0 - v0.12.5; 59 slots); all three are read and mapped
// into the current meaning. 3 and 4 were never released and are rejected.
// ==============================================================================

#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "dsp/pad_config.h"

#include "pluginterfaces/base/ftypes.h"
#include "pluginterfaces/base/ibstream.h"

#include <array>
#include <cstdint>
#include <vector>

namespace Membrum::State {

// ============================================================================
// Data-only snapshots. These POD types decouple the on-wire layout from the
// runtime Processor / Controller classes.
// ============================================================================

/// Per-pad snapshot matching the on-wire layout. 44 float64 sound params
/// cover offsets 2-35, 42-49 and 50-51 from PadConfig (chokeGroup and
/// outputBus at indices 28-29 are redundantly expressed as float64 -- the
/// authoritative uint8 values below are the ones applied on load).
struct PadSnapshot
{
    ExciterType   exciterType{};
    BodyModelType bodyModel{};

    // indices 0-27   -> offsets 2-29  (material..morphCurve)
    // indices 28-29  -> offsets 30-31 (chokeGroup, outputBus as float64)
    // indices 30-33  -> offsets 32-35 (fmRatio, feedbackAmount,
    //                                  noiseBurstDuration, frictionPressure)
    // indices 34-38  -> offsets 42-46 (noiseLayer{Mix,Cutoff,Resonance,
    //                                              Decay,Color})
    // indices 39-41  -> offsets 47-49 (clickLayer{Mix,ContactMs,Brightness})
    // indices 42-43  -> offsets 50-51 (bodyDamping{B1,B3})  [Phase 8A]
    // indices 44-45  -> offsets 52-53 (airLoading, modeScatter)  [Phase 8C]
    // indices 46-49  -> offsets 54-57 (coupling + secondary)  [Phase 8D]
    // index 50       -> offset 58     (tensionModAmt)         [Phase 8E]
    // index 51       -> offset 59     (enabled)               [Phase 8F]
    // indices 52-55  -> offsets 60-63 (pitchEnv knee/mid/midFraction/curve2) [Phase 10]
    // index 56       -> offset 64     (pan)                   [M-9]
    // index 57       -> noiseLayerGain (per-pad wire-buzz level) [snare-body fix]
    // index 58       -> wireCoupling (buzz-follows-body depth)   [wire-coupling]
    // index 59       -> offset 66     (kettle)                [fix plan T4.7]
    std::array<double, 60> sound{};

    std::uint8_t chokeGroup{0};       ///< Authoritative (uint8) on load.
    std::uint8_t outputBus{0};        ///< Authoritative (uint8) on load.
    double       couplingAmount{0.5}; ///< Phase 5 offset 36.
    std::array<double, 5> macros{0.5, 0.5, 0.5, 0.5, 0.5}; ///< Phase 6 offsets 37-41.
};

/// Full kit / state snapshot.
struct KitSnapshot
{
    int                              maxPolyphony{8};
    int                              voiceStealingPolicy{0};
    std::array<PadSnapshot, 32>      pads{};
    double                           globalCoupling{0.0};
    double                           snareBuzz{0.0};
    double                           tomResonance{0.0};
    double                           couplingDelayMs{1.0};
    int                              selectedPadIndex{0};

    // Global master output gain, normalised [0..1] mapping linearly to
    // [-24..+12] dB. Default 0.5 (= -6 dB).
    double                           masterGainNorm{0.5};

    // Session-scoped (kit-preset only; NOT written to processor IBStream
    // state). uiMode: 0=Acoustic, 1=Extended. Kit authors may design for a
    // specific UI mode, so uiMode persists in the kit preset.
    int                              uiMode{0};

    // When true on write: uiMode is emitted.
    // When true on read: uiMode was present in the blob.
    bool                             hasSession{false};
};

/// Per-pad preset snapshot. Narrower slice than PadSnapshot -- excludes
/// chokeGroup, outputBus, couplingAmount, and macros (FR-061).
struct PadPresetSnapshot
{
    ExciterType   exciterType{};
    BodyModelType bodyModel{};
    std::array<double, 60> sound{}; ///< Same layout as PadSnapshot::sound (M-9: index 56 = pan; index 57 = noiseLayerGain; index 58 = wireCoupling; index 59 = kettle). Indices 28-29 (chokeGroup/outputBus float64) and index 51 (kit-level enabled flag) are written but ignored on load -- per-pad presets must not carry routing or per-pad-mute data.
};

// ============================================================================
// On-wire version constants. Writers write the current version; a version a
// released build wrote is read and mapped into the current meaning, any other
// version is rejected.
//   1: 52-slot sound array, pad presets 51 slots (released v0.9.0, v0.9.1).
//   2: 56-slot sound array (released v0.10.1, v0.10.2).
//      readKitBlob and readPadPresetBlob map a version-1 or -2 pad onto the
//      version-5 meaning (fix plan T2.8): the slots it lacks get the value
//      that reproduces the old build (knee off, pan centre, noiseLayerGain 1,
//      wireCoupling 0), version 1's pitch-envelope curve (Exp / Lin) and
//      linear filter-envelope times are converted, and FM Ratio, Feedback
//      Amount and Friction Pressure, which those builds never applied, are
//      set to what they played (ratio 1.4, 0, 0). The version-5 migration
//      below then applies.
//   3, 4: never released; rejected.
//   5: wire-coupling, 59-slot sound array (released v0.12.0 - v0.12.5). A
//      pad's macro-target sound fields hold what the pad played: the macro
//      deltas already baked in.
//   6: same layout (fix plan T1.22); a pad's sound fields are BASE values and
//      its macros are offsets on them (dsp/macro_offsets.h). readKitBlob maps
//      a version-5 kit's fields to bases with baseFromEffective, so it keeps
//      its macro positions and its sound. Pad presets carry no macros.
//      Body damping b1 / b3 (sound[42] / sound[43], fix plan T1.23) are
//      relative to the pad's derived law (0.5 = derived); version 5 stored
//      them absolute (b1 = 0.2 + n * 49.8 s^-1, b3 = n * 1e-3 s, -1 = derive),
//      so readKitBlob and readPadPresetBlob re-encode a version-5 blob's two
//      slots against the fields the pad played.
//      Fix plan T4.7 appended slot 59 (Kettle, the Membrane's radiation
//      damping amount) to this unreleased layout: 60 slots. A version-1, -2
//      or -5 blob loads it as 0, the value that plays the old damping law.
// ============================================================================

constexpr Steinberg::int32 kBlobVersion    = 6;
constexpr Steinberg::int32 kPadBlobVersion = 6;

// ============================================================================
// Blob codec -- one format for full kit/state.
// Layout (little-endian as produced by IBStream::write):
//   [int32 version == kBlobVersion]
//   [int32 maxPolyphony]
//   [int32 voiceStealingPolicy]
//   Per pad (32 times):
//     [int32 exciterType]
//     [int32 bodyModel]
//     [60 x float64 sound (see PadSnapshot); 52 in version 1, 56 in 2, 59 in 5]
//     [uint8 chokeGroup]
//     [uint8 outputBus]
//   [int32 selectedPadIndex]
//   [4 x float64 global coupling (gc, sb, tr, cd)]
//   [32 x float64 per-pad couplingAmount]
//   [160 x float64 macros pad-major: pad0.m0..pad0.m4, pad1.m0..pad1.m4, ...]
//   [float64 masterGainNorm]
//   If hasSession (kit-preset only):
//     [int32 uiMode]
//
// writeKitBlob: always succeeds for a valid stream.
// readKitBlob:  accepts kBlobVersion and the released versions 1, 2 and 5
//               (mapped as above). Returns kResultFalse on any other version
//               or on a short read, and then leaves `kit` as it was.
//               uiMode is OPTIONAL on read -- if the stream is exhausted
//               after the master-gain field, kit.hasSession=false and uiMode
//               stays at its default.
// ============================================================================

Steinberg::tresult writeKitBlob(Steinberg::IBStream* stream,
                                const KitSnapshot& kit);

Steinberg::tresult readKitBlob(Steinberg::IBStream* stream,
                               KitSnapshot& kit);

// ============================================================================
// Per-pad preset codec.
// Layout:
//   [int32 version == kPadBlobVersion; 1, 2 or 5 on read]
//   [int32 exciterType]
//   [int32 bodyModel]
//   [60 x float64 sound; 51 in version 1, 56 in 2, 59 in 5]
// Total: 492 bytes (12 + 8 x the slot count in older versions). A rejected
// or short blob leaves `pad` as it was.
// ============================================================================

Steinberg::tresult writePadPresetBlob(Steinberg::IBStream* stream,
                                      const PadPresetSnapshot& pad);

Steinberg::tresult readPadPresetBlob(Steinberg::IBStream* stream,
                                     PadPresetSnapshot& pad);

// ============================================================================
// PadConfig <-> PadSnapshot bridging.
// ============================================================================

[[nodiscard]] PadSnapshot toPadSnapshot(const PadConfig& cfg) noexcept;
void applyPadSnapshot(const PadSnapshot& snap, PadConfig& cfg) noexcept;

[[nodiscard]] PadPresetSnapshot toPadPresetSnapshot(const PadConfig& cfg) noexcept;
/// Applies sound-only fields; chokeGroup, outputBus, couplingAmount and
/// macros are left untouched per FR-061.
void applyPadPresetSnapshot(const PadPresetSnapshot& snap, PadConfig& cfg) noexcept;

} // namespace Membrum::State
