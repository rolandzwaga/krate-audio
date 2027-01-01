#pragma once

// ==============================================================================
// The one component-state reader (state-path audit Phase 5, T9.3)
// ==============================================================================
// readComponentState is the only reader of a Ruinae component state, the bytes
// Processor::getState writes (writeStatePacks). Processor::setState reads into
// its live packs (an arp-only preset: into ScratchStatePacks, keeping only the
// arp pack), and the controller (setComponentState and the preset browser's
// mirror) reads into ScratchStatePacks, then maps them to parameters. Every
// version gate and migration lives here, so both components see one state.
//
// A load is decided by the stream alone (R-212): every pack first takes its
// default (defaultStateBytes), so a stream that ends at a pack boundary (older
// versions legitimately do) leaves the packs it lacks at their defaults, never
// at the previous preset's values.

#include "parameters/state_packs.h"
#include "parameters/state_prefix_validator.h"
#include "parameters/modulation_effect_params.h"

#include "ui/mod_matrix_types.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Ruinae {

/// The voice routes of scratch packs: a plain table with the Processor's
/// VoiceRouteTable interface (loadAll / storeAll).
struct ScratchVoiceRoutes {
    using Routes = std::array<Krate::Plugins::VoiceModRoute, Krate::Plugins::kMaxVoiceRoutes>;
    Routes routes{};
    [[nodiscard]] Routes loadAll() const noexcept { return routes; }
    void storeAll(const Routes& r) noexcept { routes = r; }
};

/// Every pack of a component state except the arp, outside the Processor: the
/// controller's read, and the packs an arp-only preset load drops.
using ScratchStatePacks = StatePackSet<ScratchVoiceRoutes>;

/// What readComponentState did.
enum class ComponentStateRead : std::uint8_t {
    Ignored,  ///< empty, or a version this build does not read: nothing stored
    Refused,  ///< ends inside the required prefix (R-076): nothing stored
    Loaded,   ///< every pack stored (the ones the stream lacks at their defaults)
};

/// readComponentState after the version field: the packs a `version` stream
/// holds, with every migration of older versions. `packs` is the Processor or
/// a StatePackSet. False when the stream ends inside the required prefix.
template <typename Packs>
bool readComponentStateFields(Packs& packs, ArpeggiatorParams& arp,
                              Steinberg::IBStreamer& streamer, Steinberg::int32 version) {
    // The required prefix (Global ... Mono Mode); the same reader the
    // truncation check runs (R-076)
    if (!readRequiredStatePrefix(packs, streamer, version)) return false;
    // Before v9 the LFO and Chaos depths never reached the audio (R-041, R-183):
    // every source modulated at full depth, which these states keep.
    if (version < 9) {
        packs.lfo1Params_.depth.store(1.0f, std::memory_order_relaxed);
        packs.lfo2Params_.depth.store(1.0f, std::memory_order_relaxed);
        packs.chaosModParams_.depth.store(1.0f, std::memory_order_relaxed);
    }
    // Before v9 the Scale saturated the amount (R-053): keep the saved depth
    if (version < 9) migratePreV9ModMatrixAmounts(packs.modMatrixParams_);
    // Before v9 the Hall ignored its T60 map (R-220): keep the decay it had
    if (version < 9 && packs.reverbParams_.reverbType.load(std::memory_order_relaxed) == 1) {
        float size = packs.reverbParams_.size.load(std::memory_order_relaxed);
        float damping = packs.reverbParams_.damping.load(std::memory_order_relaxed);
        migratePreV9HallDecay(size, damping);
        packs.reverbParams_.size.store(size, std::memory_order_relaxed);
        packs.reverbParams_.damping.store(damping, std::memory_order_relaxed);
    }
    // Before v10 every tape head fed the whole Feedback back (RUI-006): keep the tail of those Tape states
    if (version < 10) migratePreV10TapeFeedback(packs.delayParams_);

    // Voice routes, sanitised (R-003, R-211): a damaged state must not hand the
    // voice router an index past its tables. All 16 are published in one write
    // (R-007); slots the stream does not reach keep their defaults.
    auto routes = packs.voiceRoutes_.loadAll();
    for (auto& route : routes) {
        LoadedVoiceRoute loaded;
        if (!readVoiceRoute(streamer, version, loaded)) break;
        Krate::Plugins::VoiceModRoute r{};
        r.source = static_cast<uint8_t>(loaded.source);
        r.destination = static_cast<uint8_t>(loaded.destination);
        r.amount = loaded.amount;
        r.curve = static_cast<uint8_t>(loaded.curve);
        r.smoothMs = loaded.smoothMs;
        r.scale = static_cast<uint8_t>(loaded.scale);
        r.bypass = static_cast<uint8_t>(loaded.bypass ? 1 : 0);
        r.active = static_cast<uint8_t>(loaded.active ? 1 : 0);
        route = r;
    }
    packs.voiceRoutes_.storeAll(routes);

    // FX enable flags
    Steinberg::int8 i8 = 0;
    if (streamer.readInt8(i8))
        packs.delayEnabled_.store(i8 != 0, std::memory_order_relaxed);
    if (streamer.readInt8(i8))
        packs.reverbEnabled_.store(i8 != 0, std::memory_order_relaxed);

    // Phaser params + enable flag
    loadPhaserParams(packs.phaserParams_, streamer);
    // Legacy format: 0 = disabled (None), 1 = enabled (Phaser)
    // New format: 0 = None, 1 = Phaser, 2 = Flanger
    // Default to Phaser (1) for very old presets with no byte (FR-011)
    const int modType = streamer.readInt8(i8) ? kModulationTypeLoad(i8) : 1;
    packs.modulationType_.store(modType, std::memory_order_relaxed);

    // Flanger params (version 6+); an older state loads the defaults
    if (version >= 6) {
        loadFlangerParams(packs.flangerParams_, streamer);
    } else {
        resetModEffectParams(kFlangerConfig, packs.flangerParams_);
    }

    // Chorus params (version 7+); an older state loads the defaults
    if (version >= 7) {
        loadChorusParams(packs.chorusParams_, streamer);
    } else {
        resetModEffectParams(kChorusConfig, packs.chorusParams_);
    }

    // Extended LFO params
    loadLFO1ExtendedParams(packs.lfo1Params_, streamer);
    loadLFO2ExtendedParams(packs.lfo2Params_, streamer);

    // Macro and Rungler params
    loadMacroParams(packs.macroParams_, streamer);
    loadRunglerParams(packs.runglerParams_, streamer);

    // Settings params
    loadSettingsParams(packs.settingsParams_, streamer);

    // Mod source params
    loadEnvFollowerParams(packs.envFollowerParams_, streamer);
    loadSampleHoldParams(packs.sampleHoldParams_, streamer);
    loadRandomParams(packs.randomParams_, streamer);
    loadPitchFollowerParams(packs.pitchFollowerParams_, streamer);
    loadTransientParams(packs.transientParams_, streamer);

    // Harmonizer params + enable flag
    loadHarmonizerParams(packs.harmonizerParams_, streamer);
    if (streamer.readInt8(i8))
        packs.harmonizerEnabled_.store(i8 != 0, std::memory_order_relaxed);

    // Arpeggiator params
    loadArpParams(arp, streamer, version);

    // Voice LFO (version 9+); older states load 1 Hz Sine, their sound
    loadVoiceLfoParams(packs.voiceLfoParams_, streamer, version);

    // Velocity > Amp (version 9+); older states load 0, the level they were saved with
    loadAmpVelocityAmount(packs.ampEnvParams_, streamer, version);

    return true;
}

/// The one reader of a whole component state (`bytes`, version int32 first)
/// into `packs` (the Processor, or ScratchStatePacks) and `arp`. A stream that
/// is ignored or refused stores nothing. Allocates: message thread only.
template <typename Packs>
ComponentStateRead readComponentState(const char* bytes, size_t size, Packs& packs,
                                      ArpeggiatorParams& arp) {
    if (bytes == nullptr || size == 0) return ComponentStateRead::Ignored;
    // MemoryStream only reads here; its constructor takes a non-const pointer.
    Steinberg::MemoryStream memStream(
        const_cast<char*>(bytes), // NOLINT(cppcoreguidelines-pro-type-const-cast): read-only use
        static_cast<Steinberg::TSize>(size));
    Steinberg::IBStreamer streamer(&memStream, kLittleEndian);
    Steinberg::int32 version = 0;
    if (!streamer.readInt32(version) || version < 1 || version > kCurrentStateVersion)
        return ComponentStateRead::Ignored;
    // A stream that ends inside the required prefix is refused before anything
    // is stored (R-076): no half-old, half-new patch.
    if (!isRequiredStatePrefixComplete(bytes, size, version)) return ComponentStateRead::Refused;

    // Every pack starts at its default (R-212)
    std::vector<char> defaults = defaultStateBytes();
    Steinberg::MemoryStream defaultStream(defaults.data(),
                                          static_cast<Steinberg::TSize>(defaults.size()));
    Steinberg::IBStreamer defaultStreamer(&defaultStream, kLittleEndian);
    Steinberg::int32 defaultVersion = 0;
    defaultStreamer.readInt32(defaultVersion);
    readComponentStateFields(packs, arp, defaultStreamer, defaultVersion);

    return readComponentStateFields(packs, arp, streamer, version) ? ComponentStateRead::Loaded
                                                                   : ComponentStateRead::Refused;
}

} // namespace Ruinae
