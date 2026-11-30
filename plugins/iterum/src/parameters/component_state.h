#pragma once

// ==============================================================================
// Iterum component state: one struct, one writer, one reader
// ==============================================================================
// Everything that touches the component-state format goes through these
// (state-path audit Phase 5, T9.4):
// - Processor::getState: the processor's values as a ComponentState, then
//   writeComponentState.
// - Processor::setState: readComponentState, then the ComponentState applied.
// - Controller::setComponentState (and so the preset browser's load mirror):
//   readComponentState, then componentStateToController.
// - The factory preset generator (tools/preset_generator.cpp): fills a
//   ComponentState, writeComponentState, Processor::setState, one block,
//   Processor::getState.
//
// Layout: global gain (float), mode (int32), the ten mode packs in spec order
// (034, 033, 031, 030, 029, 024, 025, 026, 027, 028), then the tails that came
// later: Tape sync, MultiTap pattern length, Freeze capture (the last fields).
// The state has no version field: an older state is a shorter one. A field the
// stream does not hold keeps the ComponentState's default, except where a tail
// reader gives an older state its legacy meaning (Tape sync: Free time; Pattern
// Length: Free; Freeze capture: Hold off, 1/1, Dry = Mix).
// ==============================================================================

#include "bbd_params.h"
#include "digital_params.h"
#include "freeze_params.h"
#include "granular_params.h"
#include "multitap_params.h"
#include "pingpong_params.h"
#include "plugin_ids.h"
#include "reverse_params.h"
#include "shimmer_params.h"
#include "spectral_params.h"
#include "tape_params.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"

namespace Iterum {

/// What one Iterum component state holds, in the processor's units.
struct ComponentState {
    float gain = 1.0f;          // linear, 0-2
    Steinberg::int32 mode = 0;  // delay mode index, 0-9
    GranularState granular;
    SpectralState spectral;
    FreezeState freeze;
    ReverseState reverse;
    ShimmerState shimmer;
    TapeState tape;
    BBDState bbd;
    DigitalState digital;
    PingPongState pingPong;
    MultiTapState multiTap;
};

/// Writes @p source as an Iterum component state into @p state.
inline Steinberg::tresult writeComponentState(const ComponentState& source, Steinberg::IBStream* state)
{
    if (state == nullptr) {
        return Steinberg::kResultFalse;
    }
    Steinberg::IBStreamer streamer(state, kLittleEndian);

    streamer.writeFloat(source.gain);
    // Note: bypass removed - DAWs provide their own bypass functionality
    streamer.writeInt32(source.mode);

    writeGranularState(source.granular, streamer);
    writeSpectralState(source.spectral, streamer);
    writeFreezeState(source.freeze, streamer);
    writeReverseState(source.reverse, streamer);
    writeShimmerState(source.shimmer, streamer);
    writeTapeState(source.tape, streamer);
    writeBBDState(source.bbd, streamer);
    writeDigitalState(source.digital, streamer);
    writePingPongState(source.pingPong, streamer);
    writeMultiTapState(source.multiTap, streamer);
    writeTapeSyncState(source.tape, streamer);  // after every mode: see tape_params.h
    writeMultiTapLengthState(source.multiTap, streamer);  // see multitap_params.h
    writeFreezeCaptureState(source.freeze, streamer);  // the last fields: see freeze_params.h

    return Steinberg::kResultTrue;
}

/// Reads an Iterum component state of any layout from @p state into @p out (which starts at its defaults).
inline Steinberg::tresult readComponentState(Steinberg::IBStream* state, ComponentState& out)
{
    if (state == nullptr) {
        return Steinberg::kResultFalse;
    }
    out = ComponentState{};
    Steinberg::IBStreamer streamer(state, kLittleEndian);

    float gain = 1.0f;
    if (streamer.readFloat(gain)) {
        out.gain = gain;
    }
    Steinberg::int32 mode = 0;
    if (streamer.readInt32(mode)) {
        out.mode = mode;
    }

    readGranularState(out.granular, streamer);
    readSpectralState(out.spectral, streamer);
    readFreezeState(out.freeze, streamer);
    readReverseState(out.reverse, streamer);
    readShimmerState(out.shimmer, streamer);
    readTapeState(out.tape, streamer);
    readBBDState(out.bbd, streamer);
    readDigitalState(out.digital, streamer);
    readPingPongState(out.pingPong, streamer);
    readMultiTapState(out.multiTap, streamer);
    readTapeSyncState(out.tape, streamer);  // absent in states from before Tape sync
    readMultiTapLengthState(out.multiTap, streamer);  // absent in states from before Pattern Length: Free
    readFreezeCaptureState(out.freeze, streamer);  // absent before the Freeze redesign: Hold off, 1/1, Mix

    return Steinberg::kResultTrue;
}

/// Every parameter @p state sets, as normalized values through @p setParam(ParamID, double).
template <typename SetParamFunc>
void componentStateToController(const ComponentState& state, SetParamFunc setParam)
{
    // gain range: 0.0 to 2.0, normalized = gain / 2.0
    setParam(kGainId, static_cast<double>(state.gain / 2.0f));
    // mode index (0-9) to normalized (0.0-1.0)
    setParam(kModeId, static_cast<double>(state.mode) / 9.0);

    granularStateToController(state.granular, setParam);  // Granular Delay (spec 034)
    spectralStateToController(state.spectral, setParam);  // Spectral Delay (spec 033)
    freezeStateToController(state.freeze, setParam);      // Freeze Mode (spec 031)
    reverseStateToController(state.reverse, setParam);    // Reverse Delay (spec 030)
    shimmerStateToController(state.shimmer, setParam);    // Shimmer Delay (spec 029)
    tapeStateToController(state.tape, setParam);          // Tape Delay (spec 024)
    bbdStateToController(state.bbd, setParam);            // BBD Delay (spec 025)
    digitalStateToController(state.digital, setParam);    // Digital Delay (spec 026)
    pingPongStateToController(state.pingPong, setParam);  // PingPong Delay (spec 027)
    multiTapStateToController(state.multiTap, setParam);  // MultiTap Delay (spec 028)
    tapeSyncStateToController(state.tape, setParam);      // Tape tempo sync
    multiTapLengthStateToController(state.multiTap, setParam);  // MultiTap Custom Length
    freezeCaptureStateToController(state.freeze, setParam);  // Freeze Hold / Capture / Dry Mode
}

}  // namespace Iterum
