#pragma once

// ==============================================================================
// Iterum component state: the one writer
// ==============================================================================
// Processor::getState writes through this function and nothing else writes the
// Iterum component-state layout (state-path audit T4, route C). The factory
// preset generator (tools/preset_generator.cpp) calls it to encode a preset
// definition, loads the bytes into the real Processor and saves what
// Processor::getState returns.
//
// Layout: global gain (float), mode (int32), the ten mode packs in spec order
// (034, 033, 031, 030, 029, 024, 025, 026, 027, 028), then the tails that came
// later: Tape sync, MultiTap pattern length, Freeze capture (the last fields).
// ==============================================================================

#include "bbd_params.h"
#include "digital_params.h"
#include "freeze_params.h"
#include "granular_params.h"
#include "multitap_params.h"
#include "pingpong_params.h"
#include "reverse_params.h"
#include "shimmer_params.h"
#include "spectral_params.h"
#include "tape_params.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"

namespace Iterum {

/// What one Iterum component state holds.
struct ComponentStateSource {
    float gain;
    Steinberg::int32 mode;
    const GranularParams& granular;
    const SpectralParams& spectral;
    const FreezeParams& freeze;
    const ReverseParams& reverse;
    const ShimmerParams& shimmer;
    const TapeParams& tape;
    const BBDParams& bbd;
    const DigitalParams& digital;
    const PingPongParams& pingPong;
    const MultiTapParams& multiTap;
};

/// Writes @p source as an Iterum component state into @p state.
inline Steinberg::tresult writeComponentState(const ComponentStateSource& source, Steinberg::IBStream* state)
{
    Steinberg::IBStreamer streamer(state, kLittleEndian);

    // Save global parameters
    streamer.writeFloat(source.gain);

    // Note: bypass removed - DAWs provide their own bypass functionality

    streamer.writeInt32(source.mode);

    // Save mode-specific parameter packs
    saveGranularParams(source.granular, streamer);
    saveSpectralParams(source.spectral, streamer);
    saveFreezeParams(source.freeze, streamer);
    saveReverseParams(source.reverse, streamer);
    saveShimmerParams(source.shimmer, streamer);
    saveTapeParams(source.tape, streamer);
    saveBBDParams(source.bbd, streamer);
    saveDigitalParams(source.digital, streamer);
    savePingPongParams(source.pingPong, streamer);
    saveMultiTapParams(source.multiTap, streamer);
    saveTapeSyncParams(source.tape, streamer);  // after every mode: see tape_params.h
    saveMultiTapLengthParams(source.multiTap, streamer);  // see multitap_params.h
    saveFreezeCaptureParams(source.freeze, streamer);  // the last fields: see freeze_params.h

    return Steinberg::kResultTrue;
}

}  // namespace Iterum
