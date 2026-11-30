#pragma once

// ==============================================================================
// Gradus component state: the one writer
// ==============================================================================
// Processor::getState writes through this function and nothing else writes the
// Gradus component-state layout (state-path audit T4, route C). The factory
// preset generator (tools/gradus_preset_generator.cpp) calls it to encode a
// preset definition, loads the bytes into the real Processor and saves what
// Processor::getState returns.
//
// Layout: state version (int32, kCurrentStateVersion), the arp block
// (saveArpParams), the Sequencer Note lane appendix (saveSequencerNoteLaneParams).
// Audition params are session-only and never saved.
// ==============================================================================

#include "arpeggiator_params.h"
#include "../plugin_ids.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"

namespace Gradus {

/// Writes @p params as a Gradus component state into @p state.
inline Steinberg::tresult writeComponentState(const ArpeggiatorParams& params, Steinberg::IBStream* state)
{
    if (!state)
        return Steinberg::kResultFalse;

    Steinberg::IBStreamer streamer(state, kLittleEndian);

    // 1. State version (bumped to 3 in spec 142 for Sequencer Note lane)
    streamer.writeInt32(kCurrentStateVersion);

    // 2. Arp params (audition params are session-only, not saved in presets)
    saveArpParams(params, streamer);

    // 3. Sequencer Note lane appendix (spec 142, v3)
    saveSequencerNoteLaneParams(params, streamer);

    return Steinberg::kResultOk;
}

}  // namespace Gradus
