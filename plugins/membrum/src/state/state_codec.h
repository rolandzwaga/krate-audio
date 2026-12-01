#pragma once

// ==============================================================================
// Membrum state codec -- ONE on-wire format for kit/state save & load.
//
// This header is the single source of truth for the Membrum plugin's
// persisted state layout. Every writer and reader goes through the helpers
// below, and they differ only in where the snapshot comes from:
// Processor::getState fills it from the processor's published pad configs,
// and so do the processor's kit and pad preset writers (state-path-audit T3:
// no controller code encodes a state). The reads
// (Processor::setState, Controller::setComponentState and the preset load
// providers) use readComponentState / readPadPresetBlob.
//
// Current version: 7 (kBlobVersion). PadSnapshot::sound carries 63 slots.
// Released builds wrote 1 (v0.9.0, v0.9.1; 52 slots), 2 (v0.10.1, v0.10.2;
// 56 slots) and 5 (v0.12.0 - v0.12.5; 59 slots); development builds wrote 6
// (60 slots) before the strike ceiling. All four are read and mapped into the
// current meaning. 3 and 4 were never released and are rejected.
// ==============================================================================

#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "dsp/pad_config.h"
#include "dsp/sound_slots.h"

#include "pluginterfaces/base/ftypes.h"
#include "pluginterfaces/base/ibstream.h"

#include <array>
#include <cstdint>
#include <memory>
#include <tuple>
#include <vector>

namespace Membrum { class DrumVoice; }

namespace Membrum::State {

// ============================================================================
// Data-only snapshots. These POD types decouple the on-wire layout from the
// runtime Processor / Controller classes.
// ============================================================================

/// Per-pad snapshot matching the on-wire layout. The float64 sound params
/// (kSoundSlotCount slots, the index map below) are the PadConfig offsets
/// they name (chokeGroup and outputBus at indices 28-29 are redundantly
/// expressed as float64 -- the authoritative uint8 values below are the ones
/// applied on load).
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
    // index 60       -> offset 67     (bodyTrim)              [fix plan T4.36]
    // index 61       -> offset 68     (noiseCloud)            [fix plan T4.11]
    // index 62       -> offset 69     (headCoupling)          [fix plan T4.20]
    // Named by dsp/sound_slots.h; one row per slot in dsp/pad_field_table.h.
    std::array<double, kSoundSlotCount> sound{};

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
    // state). uiMode: 0=Simple, 1=Advanced (the kUiModeId labels). Kit
    // authors may design for a specific UI mode, so uiMode persists in the
    // kit preset.
    int                              uiMode{0};

    // When true on write: uiMode is emitted.
    // When true on read: uiMode was present in the blob.
    bool                             hasSession{false};

    // Read only (never written): the blob was saved before the strike ceiling
    // (any version before kBlobVersion), so every pad's Body Trim still has to
    // be migrated at the host's sample rate (fix plan T4.36; the processor
    // does it, BodyTrimMigration). Its trim slots then hold the neutral norm.
    bool                             savedBeforeCeiling{false};
};

/// Per-pad preset snapshot. Narrower slice than PadSnapshot -- excludes
/// chokeGroup, outputBus, couplingAmount, and macros (FR-061).
struct PadPresetSnapshot
{
    ExciterType   exciterType{};
    BodyModelType bodyModel{};
    std::array<double, kSoundSlotCount> sound{}; ///< Same layout as PadSnapshot::sound (M-9: index 56 = pan; index 57 = noiseLayerGain; index 58 = wireCoupling; index 59 = kettle; index 60 = bodyTrim; index 61 = noiseCloud; index 62 = headCoupling). Indices 28-29 (chokeGroup/outputBus float64) and index 51 (kit-level enabled flag) are written but ignored on load -- per-pad presets must not carry routing or per-pad-mute data.
    /// Read only (never written): saved before the strike ceiling, so the
    /// Body Trim still has to be migrated (KitSnapshot::savedBeforeCeiling).
    bool savedBeforeCeiling{false};
};

// ============================================================================
// On-wire version constants. Writers write the current version; a version a
// released build wrote is read and mapped into the current meaning, any other
// version is rejected.
//   1: 52-slot sound array, pad presets 51 slots (released v0.9.0, v0.9.1).
//   2: 56-slot sound array (released v0.10.1, v0.10.2).
//      readComponentState and readPadPresetBlob map a version-1 or -2 pad onto the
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
//      its macros are offsets on them (dsp/macro_offsets.h). readComponentState maps
//      a version-5 kit's fields to bases with baseFromEffective, so it keeps
//      its macro positions and its sound. Pad presets carry no macros.
//      Body damping b1 / b3 (kSlotBodyDampingB1 / B3, fix plan T1.23) are
//      relative to the pad's derived law (0.5 = derived); version 5 stored
//      them absolute (b1 = 0.2 + n * 49.8 s^-1, b3 = n * 1e-3 s, -1 = derive),
//      so readComponentState and readPadPresetBlob re-encode a version-5 blob's two
//      slots against the fields the pad played.
//      Fix plan T4.7 appended slot 59 (Kettle, the Membrane's radiation
//      damping amount) to this unreleased layout: 60 slots. A version-1, -2
//      or -5 blob loads it as 0, the value that plays the old damping law.
//   7: fix plan T4.36 (MB-284) appended slot 60 (Body Trim, the dB gain on
//      the body path after the strike ceiling of T4.25): 61 slots. Every
//      older version was saved before the ceiling: readComponentState and
//      readPadPresetBlob load its trims as 0 dB and set savedBeforeCeiling.
//      The processor then gives each such pad the trim that keeps its old
//      body level, measured at the host's sample rate (BodyTrimMigration;
//      user ruling 2026-11-26), and sends it to the controller.
//      Fix plan T4.11 (MB-213) appended slot 61 (Noise Cloud, NoiseBody's
//      mode cloud: 0 Sparse, 1 Dense) to this unreleased layout: 62 slots.
//      No release wrote version 7 (git ls-remote: the newest tag,
//      membrum/v0.12.5, writes 5), so the version stays; every older blob
//      loads it as 0, Sparse, the 1500 Hz law it played.
//      Fix plan T4.20 (MB-231) appended slot 62 (Head Coupling, the
//      Membrane's two-mass head pairs) the same way: 63 slots. Version 7 is
//      still unreleased (newest tag membrum/v0.12.5, 2026-11-27); every older
//      blob loads it as 0, no head pair, the head it played.
// ============================================================================

constexpr Steinberg::int32 kBlobVersion    = 7;
constexpr Steinberg::int32 kPadBlobVersion = 7;

/// Sound-slot indices of the version-7 fields (PadSnapshot::sound). Body Trim
/// is no longer the last slot since T4.11 appended Noise Cloud (and T4.20
/// Head Coupling), so code that writes a migrated trim names its slot.
constexpr std::size_t kBodyTrimSoundSlot  = kSlotBodyTrim;
constexpr std::size_t kNoiseCloudSoundSlot = kSlotNoiseCloud;
constexpr std::size_t kHeadCouplingSoundSlot = kSlotHeadCoupling;

// ============================================================================
// Blob codec -- one format for full kit/state.
// Layout (little-endian as produced by IBStream::write):
//   [int32 version == kBlobVersion]
//   [int32 maxPolyphony]
//   [int32 voiceStealingPolicy]
//   Per pad (32 times):
//     [int32 exciterType]
//     [int32 bodyModel]
//     [63 x float64 sound (see PadSnapshot); 52 in version 1, 56 in 2, 59 in 5,
//      60 in 6]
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
// readComponentState: accepts kBlobVersion, the released versions 1, 2 and 5 and
//               the development version 6 (mapped as above). Returns kResultFalse on any other version
//               or on a short read, and then leaves `kit` as it was.
//               uiMode is OPTIONAL on read -- if the stream is exhausted
//               after the master-gain field, kit.hasSession=false and uiMode
//               stays at its default.
// ============================================================================

Steinberg::tresult writeKitBlob(Steinberg::IBStream* stream,
                                const KitSnapshot& kit);

/// The one reader of the Membrum component state (a kit blob): Processor::setState, the kit-preset load and
/// Controller::setComponentState all read through it (state-path Phase 5, T9.9).
Steinberg::tresult readComponentState(Steinberg::IBStream* stream,
                                      KitSnapshot& kit);

// ============================================================================
// Per-pad preset codec.
// Layout:
//   [int32 version == kPadBlobVersion; 1, 2, 5 or 6 on read]
//   [int32 exciterType]
//   [int32 bodyModel]
//   [63 x float64 sound; 51 in version 1, 56 in 2, 59 in 5, 60 in 6]
// Total: 516 bytes (12 + 8 x the slot count in older versions). A rejected
// or short blob leaves `pad` as it was.
// ============================================================================

static_assert(3 * sizeof(Steinberg::int32)
                      + std::tuple_size_v<decltype(PadPresetSnapshot::sound)> * sizeof(double)
                  == 516,
              "pad preset blob size stated above");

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

// ============================================================================
// Body Trim migration of a blob saved before the strike ceiling (fix plan
// T4.36, MB-284; user ruling 2026-11-26).
// ============================================================================

/// The configuration a loaded pad plays, which its migrated trim is measured
/// on: a kit pad with its macro offsets applied; a pad preset carries no
/// macros, so its fields are what it played.
[[nodiscard]] PadConfig bodyTrimMigrationConfig(const PadSnapshot& pad) noexcept;
[[nodiscard]] PadConfig bodyTrimMigrationConfig(const PadPresetSnapshot& pad) noexcept;

/// The identity of a loaded blob's sound, so the controller matches the
/// processor's migrated trims to the load it mirrored (FNV-1a over every
/// pad's exciter, body and sound slots as read).
[[nodiscard]] std::uint64_t bodyTrimMigrationKey(const KitSnapshot& kit) noexcept;
[[nodiscard]] std::uint64_t bodyTrimMigrationKey(const PadPresetSnapshot& pad) noexcept;

/// The Body Trim that gives a pad saved before the strike ceiling its old body
/// level at `sampleRate`. The ceiling multiplies a note's per-configuration
/// body gain by the configuration's level factor; the trim multiplies the
/// body's output gain after it, so -20 log10(factor) dB plays the old gain.
/// The factor is measured as VoicePool's StrikeNormTable measures a pad's
/// gains (the same probe voice id, a fresh probe strike at velocity 1 under
/// the same denormal mode). One probe voice serves every pad of a load.
/// Fix plan T4.39: StrikeNormTable plays every rate with the level factor
/// measured at DrumVoice::kLevelReferenceRate (48 kHz), so this probe runs
/// there too and the trim is the same at every `sampleRate`.
/// Message thread only: it allocates the probe and renders strikes.
class BodyTrimMigration
{
public:
    explicit BodyTrimMigration(double sampleRate);
    ~BodyTrimMigration();
    BodyTrimMigration(const BodyTrimMigration&) = delete;
    BodyTrimMigration& operator=(const BodyTrimMigration&) = delete;
    BodyTrimMigration(BodyTrimMigration&&) = delete;
    BodyTrimMigration& operator=(BodyTrimMigration&&) = delete;

    /// The trim norm for `played` (bodyTrimMigrationConfig). A factor of
    /// exactly 1 (the String body, or a configuration the ceiling did not
    /// move) is the neutral norm; the result is clamped to the trim range.
    [[nodiscard]] double trimNormFor(const PadConfig& played) noexcept;

private:
    std::unique_ptr<DrumVoice> probe_;
};

} // namespace Membrum::State
