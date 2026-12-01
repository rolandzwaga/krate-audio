#pragma once

// ==============================================================================
// Vorago tests - one pack block of a component-state stream, as the controller sees it
// ==============================================================================
// State-path Phase 5 (T9.6) moved the controller onto the one reader
// (parameters/component_state.h): src no longer parses the stream per pack
// for the controller. The tests that pinned those per-pack parsers keep their
// contract through these test-side functions, built ONLY from src's own pieces:
// the pack's stream loader (load<Pack>Params, the reader's codec), its mapping
// to normalized values (<pack>PackToController) and the processor's forward map
// (handle<Pack>ParamChange). So they still test src, not a copy of it.
//
// The contract (unchanged): fields in stream order; a short read stops there
// (no later field is set); a non-finite float sets nothing for that field.
// "Was this field loaded?" is answered by loading the block twice, into packs
// seeded far apart (the defaults, and every parameter flipped to the other end
// of its range): a field the stream set agrees, a field it left alone does not.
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

#include "base/source/fstreamer.h"

#include <map>
#include <utility>
#include <vector>

namespace Vorago {
namespace stream_to_controller_detail {

template <typename Pack, typename Load, typename ToController, typename Handle, typename SetParamFunc>
void blockToController(Steinberg::IBStreamer& in, Load load, ToController toController, Handle handle,
                       SetParamFunc setParam) {
    std::vector<std::pair<Steinberg::Vst::ParamID, double>> defaults;
    Pack seedA;
    toController(seedA, [&defaults](Steinberg::Vst::ParamID id, double n) { defaults.emplace_back(id, n); });
    Pack seedB;
    for (const auto& [id, n] : defaults) {
        handle(seedB, id, n < 0.5 ? 1.0 : 0.0);
    }
    const Steinberg::int64 start = in.tell();
    (void)load(seedA, in);
    in.seek(start, Steinberg::kSeekSet);
    (void)load(seedB, in);
    std::map<Steinberg::Vst::ParamID, double> loadedB;
    toController(seedB, [&loadedB](Steinberg::Vst::ParamID id, double n) { loadedB[id] = n; });
    toController(seedA, [&loadedB, &setParam](Steinberg::Vst::ParamID id, double n) {
        if (loadedB[id] == n) {
            setParam(id, n);
        }
    });
}

}  // namespace stream_to_controller_detail

#define VORAGO_STREAM_TO_CONTROLLER(Name, Pack, Load, ToController, Handle)                              \
    template <typename SetParamFunc>                                                                     \
    void Name(Steinberg::IBStreamer& in, SetParamFunc setParam) {                                        \
        stream_to_controller_detail::blockToController<Pack>(                                            \
            in, [](Pack& p, Steinberg::IBStreamer& s) { return Load(p, s); },                            \
            [](const Pack& p, auto set) { ToController(p, set); },                                       \
            [](Pack& p, Steinberg::Vst::ParamID id, double v) { Handle(p, id, v); }, setParam);          \
    }

VORAGO_STREAM_TO_CONTROLLER(loadGlobalParamsToController, GlobalParams, loadGlobalParams, globalPackToController,
                            handleGlobalParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadGlobalParamsV2ExtToController, GlobalParams, loadGlobalParamsV2Ext,
                            globalV2ExtPackToController, handleGlobalParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadMacroParamsToController, MacroParams, loadMacroParams, macroPackToController,
                            handleMacroParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadCloudParamsToController, CloudParams, loadCloudParams, cloudPackToController,
                            handleCloudParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadNoiseParamsToController, NoiseParams, loadNoiseParams, noisePackToController,
                            handleNoiseParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadResonanceParamsToController, ResonanceParams, loadResonanceParams,
                            resonancePackToController, handleResonanceParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadEcologyParamsToController, EcologyParams, loadEcologyParams,
                            ecologyPackToController, handleEcologyParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadSubParamsToController, SubParams, loadSubParams, subPackToController,
                            handleSubParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadSmearParamsToController, SmearParams, loadSmearParams, smearPackToController,
                            handleSmearParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadEventsParamsToController, EventsParams, loadEventsParams, eventsPackToController,
                            handleEventsParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadEcosystemParamsToController, EcosystemParams, loadEcosystemParams,
                            ecosystemPackToController, handleEcosystemParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadEcosystemParamsV3ExtToController, EcosystemParams, loadEcosystemParamsV3Ext,
                            ecosystemV3ExtPackToController, handleEcosystemParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadBodyParamsToController, BodyParams, loadBodyParams, bodyPackToController,
                            handleBodyParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadSpaceParamsToController, SpaceParams, loadSpaceParams, spacePackToController,
                            handleSpaceParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadEnvelopeParamsToController, EnvelopeParams, loadEnvelopeParams,
                            envelopePackToController, handleEnvelopeParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadBloomParamsToController, BloomParams, loadBloomParams, bloomPackToController,
                            handleBloomParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadGhostParamsToController, GhostParams, loadGhostParams, ghostPackToController,
                            handleGhostParamChange)
VORAGO_STREAM_TO_CONTROLLER(loadLifeParamsToController, LifeParams, loadLifeParams, lifePackToController,
                            handleLifeParamChange)

#undef VORAGO_STREAM_TO_CONTROLLER

}  // namespace Vorago
