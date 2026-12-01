#pragma once

// ==============================================================================
// Vorago component state: one pack set, one writer, one reader (state-path Phase 5)
// ==============================================================================
// The state is the set of parameter packs (StatePacks: pointers to one set,
// the processor's own or a controller's scratch copy, as Ruinae's pack set).
// Everything that touches the component-state format goes through here:
// - Processor::getState: writeComponentState over its packs.
// - Processor::setState: readComponentState into a fresh pack set, then
//   copyComponentState into its packs.
// - Controller::setComponentState (and so the preset browser's load mirror):
//   readComponentState into a fresh pack set, then componentStateToController for
//   every parameter.
// Neither a processor nor a controller header: both include it.
//
// Layout (plugin_ids.h, CLAUDE.md "State"): int32 version, the 60-byte v1 block
// (global + macros), the v2 tail (global extension + 14 packs, to byte 428),
// the v3 extension (ecosystem rule knobs, to byte 436).
//   - version > kCurrentStateVersion: rejected, nothing loaded (FR-046).
//   - version < 2: the v1 block only (a version < 1 is read as v1: there has
//     never been another layout); every v2 field takes its REGISTERED DEFAULT,
//     whatever was held before (C-7 / FR-040).
//   - version < 3: both v3 fields take their registered default (FR-072).
//   - A short read stops the chain, and a non-finite float is not stored: those
//     fields keep the value the packs held. Both loads read into a fresh pack set,
//     so that value is the registered default whatever the instance held before
//     (FR-040 / FR-045, SC-010.4; user ruling 2026-12-01).
// A missing block is fed from default-constructed packs, serialized into stack
// memory and read back through the same pack loaders, so the defaults pass the
// same clamps as a stored value. No allocation.
// ==============================================================================

#include "parameters/bloom_params.h"
#include "parameters/body_params.h"
#include "parameters/cloud_params.h"
#include "parameters/ecology_params.h"
#include "parameters/ecosystem_params.h"
#include "parameters/envelope_params.h"
#include "parameters/events_params.h"
#include "parameters/ghost_params.h"
#include "parameters/global_params.h"
#include "parameters/life_params.h"
#include "parameters/macro_params.h"
#include "parameters/noise_params.h"
#include "parameters/resonance_params.h"
#include "parameters/smear_params.h"
#include "parameters/space_params.h"
#include "parameters/sub_params.h"
#include "plugin_ids.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "public.sdk/source/common/memorystream.h"

#include <array>
#include <cassert>
#include <cstddef>

namespace Vorago {

/// One set of Vorago's parameter packs: the state.
struct StatePacks {
    GlobalParams* global = nullptr;
    MacroParams* macro = nullptr;
    CloudParams* cloud = nullptr;
    NoiseParams* noise = nullptr;
    ResonanceParams* resonance = nullptr;
    EcologyParams* ecology = nullptr;
    SubParams* sub = nullptr;
    SmearParams* smear = nullptr;
    EventsParams* events = nullptr;
    EcosystemParams* ecosystem = nullptr;
    BodyParams* body = nullptr;
    SpaceParams* space = nullptr;
    EnvelopeParams* envelope = nullptr;
    BloomParams* bloom = nullptr;
    GhostParams* ghost = nullptr;
    LifeParams* life = nullptr;
};

/// A pack set of its own (the controller's scratch set), at the registered defaults.
struct OwnedStatePacks {
    GlobalParams global;
    MacroParams macro;
    CloudParams cloud;
    NoiseParams noise;
    ResonanceParams resonance;
    EcologyParams ecology;
    SubParams sub;
    SmearParams smear;
    EventsParams events;
    EcosystemParams ecosystem;
    BodyParams body;
    SpaceParams space;
    EnvelopeParams envelope;
    BloomParams bloom;
    GhostParams ghost;
    LifeParams life;

    [[nodiscard]] StatePacks refs() noexcept {
        return {.global = &global, .macro = &macro, .cloud = &cloud, .noise = &noise,
                .resonance = &resonance, .ecology = &ecology, .sub = &sub, .smear = &smear,
                .events = &events, .ecosystem = &ecosystem, .body = &body, .space = &space,
                .envelope = &envelope, .bloom = &bloom, .ghost = &ghost, .life = &life};
    }
};

/// The processor's normalized -> plain maps: @p value of parameter @p id into the pack that owns it. An id no
/// pack owns is ignored. Processor::processParameterChanges and the controller's seed both map through here.
inline void handleParamChange(const StatePacks& p, Steinberg::Vst::ParamID id, double value) {
    if (id < kGlobalParamRangeEnd) {
        handleGlobalParamChange(*p.global, id, value);
    } else if (id < kMacroParamRangeEnd) {
        handleMacroParamChange(*p.macro, id, value);
    } else if (id < kCloudParamRangeEnd) {
        handleCloudParamChange(*p.cloud, id, value);
    } else if (id < kNoiseParamRangeEnd) {
        handleNoiseParamChange(*p.noise, id, value);
    } else if (id < kResonanceParamRangeEnd) {
        handleResonanceParamChange(*p.resonance, id, value);
    } else if (id < kEcologyParamRangeEnd) {
        handleEcologyParamChange(*p.ecology, id, value);
    } else if (id < kSubParamRangeEnd) {
        handleSubParamChange(*p.sub, id, value);
    } else if (id < kSmearParamRangeEnd) {
        handleSmearParamChange(*p.smear, id, value);
    } else if (id < kEventsParamRangeEnd) {
        handleEventsParamChange(*p.events, id, value);
    } else if (id < kEcosystemParamRangeEnd) {
        handleEcosystemParamChange(*p.ecosystem, id, value);
    } else if (id < kBodyParamRangeEnd) {
        handleBodyParamChange(*p.body, id, value);
    } else if (id < kSpaceParamRangeEnd) {
        handleSpaceParamChange(*p.space, id, value);
    } else if (id < kEnvelopeParamRangeEnd) {
        handleEnvelopeParamChange(*p.envelope, id, value);
    } else if (id < kBloomParamRangeEnd) {
        handleBloomParamChange(*p.bloom, id, value);
    } else if (id < kGhostParamRangeEnd) {
        handleGhostParamChange(*p.ghost, id, value);
    } else if (id < kLifeParamRangeEnd) {
        handleLifeParamChange(*p.life, id, value);
    }
    // id >= kLifeParamRangeEnd: no pack owns it, ignored.
}

/// Writes @p p as a Vorago component state (plan 4.9 write order: version, v1 block, v2 global extension, 14 packs
/// in band order, then the Phase 14 FR-072 v3 ecosystem extension).
inline Steinberg::tresult writeComponentState(const StatePacks& p, Steinberg::IBStream* state) {
    if (state == nullptr) {
        return Steinberg::kResultFalse;
    }
    Steinberg::IBStreamer s(state, kLittleEndian);
    s.writeInt32(kCurrentStateVersion);
    saveGlobalParams(*p.global, s);
    saveMacroParams(*p.macro, s);
    saveGlobalParamsV2Ext(*p.global, s);
    saveCloudParams(*p.cloud, s);
    saveNoiseParams(*p.noise, s);
    saveResonanceParams(*p.resonance, s);
    saveEcologyParams(*p.ecology, s);
    saveSubParams(*p.sub, s);
    saveSmearParams(*p.smear, s);
    saveEventsParams(*p.events, s);
    saveEcosystemParams(*p.ecosystem, s);
    saveBodyParams(*p.body, s);
    saveSpaceParams(*p.space, s);
    saveEnvelopeParams(*p.envelope, s);
    saveBloomParams(*p.bloom, s);
    saveGhostParams(*p.ghost, s);
    saveLifeParams(*p.life, s);
    saveEcosystemParamsV3Ext(*p.ecosystem, s);
    return Steinberg::kResultOk;
}

namespace component_state_detail {

/// The v2 tail (the global extension and the 14 packs, in getState's order); false at the first short read.
inline bool readV2Tail(const StatePacks& p, Steinberg::IBStreamer& in) {
    return loadGlobalParamsV2Ext(*p.global, in) && loadCloudParams(*p.cloud, in) && loadNoiseParams(*p.noise, in) &&
           loadResonanceParams(*p.resonance, in) && loadEcologyParams(*p.ecology, in) && loadSubParams(*p.sub, in) &&
           loadSmearParams(*p.smear, in) && loadEventsParams(*p.events, in) &&
           loadEcosystemParams(*p.ecosystem, in) && loadBodyParams(*p.body, in) && loadSpaceParams(*p.space, in) &&
           loadEnvelopeParams(*p.envelope, in) && loadBloomParams(*p.bloom, in) && loadGhostParams(*p.ghost, in) &&
           loadLifeParams(*p.life, in);
}

}  // namespace component_state_detail

/// Reads a Vorago component state of any loadable version into @p p (see the banner for what a field the stream
/// does not carry becomes). kResultFalse, with nothing loaded, for a null stream, a missing version word or a future
/// version; kResultOk otherwise.
inline Steinberg::tresult readComponentState(Steinberg::IBStream* state, const StatePacks& p) {
    using component_state_detail::readV2Tail;
    if (state == nullptr) {
        return Steinberg::kResultFalse;
    }
    Steinberg::IBStreamer in(state, kLittleEndian);
    Steinberg::int32 version = 0;
    if (!in.readInt32(version)) {
        return Steinberg::kResultFalse;
    }
    if (version > kCurrentStateVersion) {
        return Steinberg::kResultFalse;
    }
    const bool v1Complete = loadGlobalParams(*p.global, in) && loadMacroParams(*p.macro, in);
    bool v2Complete = false;
    if (version >= 2) {
        v2Complete = v1Complete && readV2Tail(p, in);
    } else {
        constexpr std::size_t kV2TailBytes = kStateV2Bytes - 60u;  // minus version + v1 block
        std::array<char, kV2TailBytes> tail{};
        Steinberg::MemoryStream tailStream(tail.data(), static_cast<Steinberg::TSize>(tail.size()));
        Steinberg::IBStreamer defaults(&tailStream, kLittleEndian);
        saveGlobalParamsV2Ext(GlobalParams{}, defaults);
        saveCloudParams(CloudParams{}, defaults);
        saveNoiseParams(NoiseParams{}, defaults);
        saveResonanceParams(ResonanceParams{}, defaults);
        saveEcologyParams(EcologyParams{}, defaults);
        saveSubParams(SubParams{}, defaults);
        saveSmearParams(SmearParams{}, defaults);
        saveEventsParams(EventsParams{}, defaults);
        saveEcosystemParams(EcosystemParams{}, defaults);
        saveBodyParams(BodyParams{}, defaults);
        saveSpaceParams(SpaceParams{}, defaults);
        saveEnvelopeParams(EnvelopeParams{}, defaults);
        saveBloomParams(BloomParams{}, defaults);
        saveGhostParams(GhostParams{}, defaults);
        saveLifeParams(LifeParams{}, defaults);
        tailStream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        [[maybe_unused]] const bool defaultsLoaded = readV2Tail(p, defaults);
        assert(defaultsLoaded);
        v2Complete = true;
    }

    if (version >= 3) {
        if (v2Complete) {
            [[maybe_unused]] const bool v3Complete = loadEcosystemParamsV3Ext(*p.ecosystem, in);
        }
    } else {
        std::array<char, kStateV3Bytes - kStateV2Bytes> ext{};
        Steinberg::MemoryStream extStream(ext.data(), static_cast<Steinberg::TSize>(ext.size()));
        Steinberg::IBStreamer defaults(&extStream, kLittleEndian);
        saveEcosystemParamsV3Ext(EcosystemParams{}, defaults);
        extStream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        [[maybe_unused]] const bool defaultsLoaded = loadEcosystemParamsV3Ext(*p.ecosystem, defaults);
        assert(defaultsLoaded);
    }
    return Steinberg::kResultOk;
}

/// Every field of @p from stored into @p to once, through a current-version copy on the stack: the processor's
/// setState reads into a fresh pack set at the registered defaults and copies it into its own packs with this, so
/// a field the stream lacks or rejects loads its default whatever the processor held (FR-040 / FR-045, user ruling
/// 2026-12-01) and no field passes through a default on its way while process() runs. No allocation.
inline void copyComponentState(const StatePacks& from, const StatePacks& to) {
    std::array<char, kStateV3Bytes> bytes{};
    Steinberg::MemoryStream copy(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    static_cast<void>(writeComponentState(from, &copy));
    copy.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    [[maybe_unused]] const Steinberg::tresult copied = readComponentState(&copy, to);
    assert(copied == Steinberg::kResultOk);
}

/// Every persisted parameter @p p holds, as normalized values through @p setParam(ParamID, double).
template <typename SetParamFunc>
void componentStateToController(const StatePacks& p, SetParamFunc setParam) {
    globalPackToController(*p.global, setParam);
    macroPackToController(*p.macro, setParam);
    globalV2ExtPackToController(*p.global, setParam);
    cloudPackToController(*p.cloud, setParam);
    noisePackToController(*p.noise, setParam);
    resonancePackToController(*p.resonance, setParam);
    ecologyPackToController(*p.ecology, setParam);
    subPackToController(*p.sub, setParam);
    smearPackToController(*p.smear, setParam);
    eventsPackToController(*p.events, setParam);
    ecosystemPackToController(*p.ecosystem, setParam);
    bodyPackToController(*p.body, setParam);
    spacePackToController(*p.space, setParam);
    envelopePackToController(*p.envelope, setParam);
    bloomPackToController(*p.bloom, setParam);
    ghostPackToController(*p.ghost, setParam);
    lifePackToController(*p.life, setParam);
    ecosystemV3ExtPackToController(*p.ecosystem, setParam);
}

}  // namespace Vorago
