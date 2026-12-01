#pragma once

// ==============================================================================
// Profundum component state: one struct, one writer, one reader
// ==============================================================================
// Everything that touches the component-state format goes through these
// (state-path audit Phase 5, T9.7):
// - Processor::getState: the processor's values as a ComponentState, then
//   writeComponentState.
// - Processor::setState: readComponentState, then the ComponentState applied
//   (the runtime blob through the restore hand-off).
// - Controller::setComponentState (and so the preset browser's load mirror):
//   readComponentState, then componentStateToController, the endpoints into
//   the display mirror and the names into the controller's copy.
//
// Layout (FR-040 / FR-041, plan 4.5, little-endian): the version int32,
// [global] [macro]; from version 2 [note] [morph control], the seed (uint32),
// the two 209-byte endpoint blobs and the 20-byte runtime blob; from version 3
// the two 32-byte name blocks and (Phase 14) the 36-byte Morph Modulation block.
//
// Every migration lives here. A future version is refused. Version 1 (or older)
// carries the globals and macros only. From version 2 the chain reads each step
// only if every earlier one read completely; a short read stops it. A field the
// stream does not reach, or that it carries invalid, takes the ComponentState's
// default: a load is decided by the stream alone (state-path Phase 5). The
// runtime blob is "loaded" only when the chain reached and completely read it
// (FR-042: otherwise the processor cancels a pending restore).
// ==============================================================================

#include "parameters/endpoint_names.h"
#include "parameters/global_params.h"
#include "parameters/macro_params.h"
#include "parameters/morph_mod_params.h"
#include "parameters/morph_params.h"
#include "parameters/note_params.h"
#include "parameters/sound_param_row.h"
#include "plugin_ids.h"

#include <krate/dsp/systems/morph_state.h>
#include <krate/dsp/systems/profundum_engine.h>

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Profundum {

/// The runtime blob (FR-041): the morph runtime the audio thread last published.
using RuntimeBytes = std::array<std::byte, Krate::DSP::BassMorphEngine::kMorphRuntimeBytes>;

/// What one Profundum component state holds, in the processor's units.
struct ComponentState {
    GlobalState global;
    MacroState macro;
    NoteState note;
    MorphControlState morph;
    std::uint32_t seed = Krate::DSP::ProfundumEngine::kDefaultSeed;  // FR-043
    std::array<MorphState, 2> endpoints{};                            // FR-040: A, B
    RuntimeBytes runtime{};
    bool runtimeLoaded = false;  ///< the chain reached and completely read the runtime blob
    std::array<EndpointName, 2> names{defaultEndpointName(Krate::DSP::BassMorphEngine::Endpoint::A),
                                      defaultEndpointName(Krate::DSP::BassMorphEngine::Endpoint::B)};
    MorphModState morphMod;
};

/// One endpoint as its 209-byte serializeMorphState blob. Should serialisation ever fail, the MorphState{} blob is
/// written instead so the layout stays fixed.
inline void writeEndpoint(const MorphState& endpoint, Steinberg::IBStreamer& s) {
    std::array<std::byte, Krate::DSP::kMorphStateBytes> buf{};
    if (Krate::DSP::serializeMorphState(endpoint, buf.data(), buf.size()) != buf.size()) {
        static_cast<void>(Krate::DSP::serializeMorphState(MorphState{}, buf.data(), buf.size()));
    }
    s.writeRaw(buf.data(), static_cast<Steinberg::TSize>(buf.size()));
}

/// Writes @p source as a Profundum component state (the current version) into @p state.
inline Steinberg::tresult writeComponentState(const ComponentState& source, Steinberg::IBStream* state) {
    if (state == nullptr) {
        return Steinberg::kResultFalse;
    }
    Steinberg::IBStreamer s(state, kLittleEndian);
    s.writeInt32(kCurrentStateVersion);
    writeGlobalState(source.global, s);
    writeMacroState(source.macro, s);
    writeNoteState(source.note, s);
    writeMorphControlState(source.morph, s);
    s.writeInt32u(source.seed);
    for (const MorphState& endpoint : source.endpoints) {
        writeEndpoint(endpoint, s);
    }
    s.writeRaw(source.runtime.data(), static_cast<Steinberg::TSize>(source.runtime.size()));
    for (const EndpointName& name : source.names) {  // Phase 12 FR-047 (plan 4.5): v3
        static_cast<void>(writeEndpointName(s, name));
    }
    writeMorphModState(source.morphMod, s);  // Phase 14 C-10: the 36-byte block after the names
    return Steinberg::kResultTrue;
}

/// The version-2 chain after [global] and [macro] (FR-044, plan 4.5.3), and from version 3 the names and the Morph
/// Modulation block. Each step runs only if every earlier one read completely.
inline void readStateTail(Steinberg::IBStreamer& s, Steinberg::int32 version, ComponentState& out) {
    if (!readNoteState(out.note, s) || !readMorphControlState(out.morph, s)) {
        return;
    }
    Steinberg::uint32 seed = 0;
    if (!s.readInt32u(seed)) {
        return;
    }
    out.seed = seed;
    for (MorphState& endpoint : out.endpoints) {
        std::array<std::byte, Krate::DSP::kMorphStateBytes> buf{};
        if (s.readRaw(buf.data(), static_cast<Steinberg::TSize>(buf.size())) !=
            static_cast<Steinberg::TSize>(buf.size())) {
            return;
        }
        MorphState decoded{};
        if (Krate::DSP::deserializeMorphState(buf.data(), buf.size(), decoded)) {
            endpoint = decoded;  // a rejected endpoint keeps its default; the chain continues
        }
    }
    out.runtimeLoaded = s.readRaw(out.runtime.data(), static_cast<Steinberg::TSize>(out.runtime.size())) ==
                        static_cast<Steinberg::TSize>(out.runtime.size());
    if (!out.runtimeLoaded) {
        out.runtime = RuntimeBytes{};
        return;
    }
    if (version < kCurrentStateVersion) {
        return;  // a version-2 stream has no names and no Morph Modulation block
    }
    // Plan 4.5: a short or invalid name block stops the chain; an empty name is the default.
    for (std::size_t e = 0; e < out.names.size(); ++e) {
        EndpointName name{};
        if (!readEndpointName(s, name)) {
            return;
        }
        if (name.length != 0u) {
            out.names[e] = name;
        }
    }
    static_cast<void>(readMorphModState(out.morphMod, s));  // Phase 14 C-10: after the names
}

/// Reads a Profundum component state of any loadable version from @p state into @p out (which starts at its
/// defaults). kResultFalse, with @p out unchanged, for a stream too short to carry the version or of a future
/// version (FR-044): nothing may be applied from it.
inline Steinberg::tresult readComponentState(Steinberg::IBStream* state, ComponentState& out) {
    if (state == nullptr) {
        return Steinberg::kResultFalse;
    }
    Steinberg::IBStreamer s(state, kLittleEndian);
    Steinberg::int32 version = 0;
    if (!s.readInt32(version) || version > kCurrentStateVersion) {
        return Steinberg::kResultFalse;
    }
    ComponentState read;
    const bool v1BodyComplete = readGlobalState(read.global, s) && readMacroState(read.macro, s);
    // Phase 12 T019 (R-11): only a v1 (or older) stream stops here; v2 and v3 both run the v2 chain.
    if (version > kStateV1Version && v1BodyComplete) {
        readStateTail(s, version, read);
    }
    out = read;
    return Steinberg::kResultTrue;
}

/// Every parameter @p state sets, as normalized values through @p setParam(ParamID, double). The seed, the
/// endpoints, the runtime blob and the names carry no parameter.
template <typename SetParamFunc>
void componentStateToController(const ComponentState& state, SetParamFunc setParam) {
    globalStateToController(state.global, setParam);
    macroStateToController(state.macro, setParam);
    noteStateToController(state.note, setParam);
    morphControlStateToController(state.morph, setParam);
    morphModStateToController(state.morphMod, setParam);
}

}  // namespace Profundum
