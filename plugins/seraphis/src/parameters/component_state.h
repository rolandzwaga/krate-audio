#pragma once

// ==============================================================================
// Seraphis component state: one struct, one writer, one reader
// ==============================================================================
// Everything that touches the component-state format goes through these
// (state-path audit Phase 5, T9.5):
// - Processor::getState: the processor's values as a ComponentState, then
//   writeComponentState.
// - Processor::setState: readComponentState, then the ComponentState applied
//   (the payloads through the staging ring, the partial overrides through the
//   pending handoff).
// - Controller::setComponentState (and so the preset browser's load mirror):
//   readComponentState, then componentStateToController, the payloads into the
//   display mirror and the partial overrides into the cached cloud frame.
//
// Layout (plan 5.1's write order, little-endian): the version int32, then
// [global] [macro] [seed] [cloud] [morph] (52 scalar bytes and four 541-byte
// SpectralState payloads) [life] [body] [atmos] [aether] [effects] [partials].
// The version is read only to refuse a future (or invalid) state: every older
// state is a strict byte prefix of the current one, so a short stream simply
// leaves every field it does not reach at the ComponentState's default (FR-093,
// Phase 10 C-8). A payload that is absent or rejected is not loaded (the
// processor takes the factory state its dropdown names), and a [partials] block
// that is not whole reads as no overrides: a state saved before Phase 11 clears
// the instance's partial edits (user ruling 2026-12-01).
// ==============================================================================

#include "parameters/aether_params.h"
#include "parameters/atmosphere_params.h"
#include "parameters/body_params.h"
#include "parameters/cloud_params.h"
#include "parameters/effects_params.h"
#include "parameters/global_params.h"
#include "parameters/life_mod_params.h"
#include "parameters/macro_params.h"
#include "parameters/morph_params.h"
#include "plugin_ids.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/processors/spectral_state.h>

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace Seraphis {

/// Phase 11 FR-034a's [partials] block: 64 pans in index order, then the two
/// 64-bit masks (272 bytes, the last fields of the state).
struct PartialOverridesState {
    std::array<float, 64> pan{};
    std::uint64_t panOverrideBits = 0;
    std::uint64_t maskBits = 0;
};

/// What one Seraphis component state holds, in the processor's units.
struct ComponentState {
    GlobalState global;
    MacroState macro;
    CloudState cloud;
    MorphState morph;
    std::array<Krate::DSP::SpectralState, 4> payloads{};
    std::array<bool, 4> payloadLoaded{};  ///< read and accepted; else the slot's factory state
    LifeModState life;
    BodyState body;
    AtmosphereState atmosphere;
    AetherState aether;
    EffectsState effects;
    PartialOverridesState partials;  ///< all clear unless the whole block was present
};

/// Writes @p source as a Seraphis component state into @p state. Every payload
/// is written: an invalid one as 541 zero bytes (saveSpectralPayloads).
inline Steinberg::tresult writeComponentState(const ComponentState& source, Steinberg::IBStream* state) {
    if (state == nullptr) {
        return Steinberg::kResultFalse;
    }
    Steinberg::IBStreamer streamer(state, kLittleEndian);

    streamer.writeInt32(kCurrentStateVersion);      //             4 B
    writeGlobalState(source.global, streamer);      // [global]   12 B
    writeMacroState(source.macro, streamer);        // [macro]    20 B
    writeGlobalSeedState(source.global, streamer);  // [seed]      4 B (FR-091a)
    writeCloudState(source.cloud, streamer);        // [cloud]    44 B
    writeMorphState(source.morph, streamer);        // [morph]    52 B of scalars
    saveSpectralPayloads(source.payloads, streamer);// [morph]  2164 B of payload
    writeLifeModState(source.life, streamer);       // [life]     40 B
    writeBodyState(source.body, streamer);          // [body]     52 B
    writeAtmosphereState(source.atmosphere, streamer);  // [atmos] 68 B
    writeAetherState(source.aether, streamer);      // [aether]   72 B
    writeEffectsState(source.effects, streamer);    // [effects]  64 B

    for (const float value : source.partials.pan) {  // [partials] 272 B (LAST)
        streamer.writeFloat(value);
    }
    streamer.writeInt64u(static_cast<Steinberg::uint64>(source.partials.panOverrideBits));
    streamer.writeInt64u(static_cast<Steinberg::uint64>(source.partials.maskBits));

    return Steinberg::kResultTrue;
}

/// The [partials] block into @p out. @return true only when the WHOLE block was
/// present: a pre-Phase-11 stream runs out before it (absent, not garbage).
/// A stream is untrusted input: a NaN or infinite pan reads as 0 (BIT PATTERN,
/// never std::isnan: the macOS leg is -ffast-math), and every pan is clamped to
/// [-1, 1].
inline bool readPartialOverrides(PartialOverridesState& out, Steinberg::IBStreamer& streamer) {
    PartialOverridesState read;
    for (float& slot : read.pan) {
        float value = 0.0f;
        if (!streamer.readFloat(value)) {
            return false;
        }
        if (Krate::DSP::detail::isNaN(value) || Krate::DSP::detail::isInf(value)) {
            value = 0.0f;
        }
        slot = std::clamp(value, -1.0f, 1.0f);
    }
    Steinberg::uint64 panBits = 0;
    if (!streamer.readInt64u(panBits)) {
        return false;
    }
    Steinberg::uint64 maskBits = 0;
    if (!streamer.readInt64u(maskBits)) {
        return false;
    }
    read.panOverrideBits = static_cast<std::uint64_t>(panBits);
    read.maskBits = static_cast<std::uint64_t>(maskBits);
    out = read;
    return true;
}

/// Reads a Seraphis component state of any loadable version from @p state into
/// @p out (which starts at its defaults). kResultFalse, with @p out unchanged,
/// for a stream too short to carry the version or of a version this build cannot
/// load (FR-093): nothing may be applied from it.
inline Steinberg::tresult readComponentState(Steinberg::IBStream* state, ComponentState& out) {
    if (state == nullptr) {
        return Steinberg::kResultFalse;
    }
    Steinberg::IBStreamer streamer(state, kLittleEndian);

    Steinberg::int32 version = 0;
    if (!streamer.readInt32(version) || !isLoadableStateVersion(version)) {
        return Steinberg::kResultFalse;
    }

    ComponentState read;
    // Every reader is EOF-safe: a short stream stops it and leaves the rest at
    // its default; the chain goes on, and every later read fails the same way.
    (void) readGlobalState(read.global, streamer);      // [global]
    (void) readMacroState(read.macro, streamer);        // [macro]
    // ---- end of a version-1 stream: 36 B, a STRICT PREFIX of v2 ----
    (void) readGlobalSeedState(read.global, streamer);  // [seed]
    (void) readCloudState(read.cloud, streamer);        // [cloud]
    if (readMorphState(read.morph, streamer)) {         // [morph] scalars
        (void) readSpectralPayloads(read.payloads, read.payloadLoaded, streamer);
    }
    (void) readLifeModState(read.life, streamer);       // [life]
    (void) readBodyState(read.body, streamer);          // [body]
    (void) readAtmosphereState(read.atmosphere, streamer);  // [atmos]
    (void) readAetherState(read.aether, streamer);      // [aether]
    // ---- end of a version-2 stream: 2532 B, a STRICT PREFIX of v3 ----
    (void) readEffectsState(read.effects, streamer);    // [effects] (v3)
    // ---- end of a PHASE 10 stream: 2596 B ----
    (void) readPartialOverrides(read.partials, streamer);  // [partials] (LAST)

    out = read;
    return Steinberg::kResultTrue;
}

/// Every parameter @p state sets, as normalized values through @p setParam(ParamID, double).
/// The payloads and the partial overrides carry no parameter (session state).
template <typename SetParamFunc>
void componentStateToController(const ComponentState& state, const SetParamFunc& setParam) {
    globalStateToController(state.global, setParam);      // 0, 1, 2
    macroStateToController(state.macro, setParam);        // 100-104
    globalSeedStateToController(state.global, setParam);  // 3
    cloudStateToController(state.cloud, setParam);        // 200-210
    morphStateToController(state.morph, setParam);        // 400-412
    lifeModStateToController(state.life, setParam);       // 600-604, 700-704
    bodyStateToController(state.body, setParam);          // 800-812
    atmosphereStateToController(state.atmosphere, setParam);  // 1000-1016
    aetherStateToController(state.aether, setParam);      // 1200-1217
    effectsStateToController(state.effects, setParam);    // 1400-1443 (v3)
}

}  // namespace Seraphis
