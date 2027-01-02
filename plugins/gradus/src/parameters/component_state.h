#pragma once

// ==============================================================================
// Gradus component state: the one writer and the one reader
// ==============================================================================
// Processor::getState writes through writeComponentState and nothing else writes the
// Gradus component-state layout (state-path audit T4, route C). The factory
// preset generator (tools/gradus_preset_generator.cpp) calls it to encode a
// preset definition, loads the bytes into the real Processor and saves what
// Processor::getState returns.
//
// readComponentState is the only reader (state-path audit Phase 5): Processor::setState
// and Controller::setComponentState (host and preset-browser loads) both read into a
// fresh state (freshArpState: a load is decided by the stream alone, so a section an
// older stream lacks takes its default), then the processor copies it (assignArpState)
// and the controller maps it onto its parameters (applyArpStateToParams). Every version
// gate lives here. The arp block's reader stays Gradus-local (loadArpParams): its clamp
// ranges and version gates differ from Ruinae's, which shares only the save prefix.
//
// Layout: state version (int32, kCurrentStateVersion), the arp block
// (saveArpParams), the Sequencer Note lane appendix (saveSequencerNoteLaneParams), and, when one
// of them is not off and flat or the instance has a random seed, the speed curves of the MIDI Delay and
// Sequencer Note lanes (saveLateSpeedCurves), then the seed (uint32), if there is one.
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

    // 4. The speed curves of the two last lanes, if one is in use or the seed follows
    saveLateSpeedCurves(params, streamer);

    // 5. The seed of the instance's random choices, if it has one (GRA-066)
    if (const auto seed = params.randomSeed.load(std::memory_order_relaxed); seed != 0)
        streamer.writeInt32u(seed);

    return Steinberg::kResultOk;
}

/// A fresh processor's state: the parameters' defaults, the arp in MIDI mode (always on in Gradus). Every load reads
/// into one, and the controller's registered defaults are mapped from it.
inline void makeFreshArpState(ArpeggiatorParams& params)
{
    params.operatingMode.store(kArpMIDI, std::memory_order_relaxed);
}

/// Stream -> @p params: the one reader of the Gradus component state. @p params should be fresh (makeFreshArpState):
/// whatever the stream does not carry (v1 / v2: the Sequencer Note lane appendix; an older arp block: its later
/// sections; the two curves and the seed at the end) keeps that default (FR-039a). @return false when the stream is not a loadable Gradus state (no version,
/// a version isLoadableStateVersion refuses, or a section cut inside its data).
inline bool readComponentState(Steinberg::IBStreamer& streamer, ArpeggiatorParams& params)
{
    // v1: Gradus 1.0-1.5 and every factory preset; the same arp block as v2.
    // v2: no Sequencer Note lane appendix. v3: the appendix. Newer: refused.
    Steinberg::int32 version = 0;
    if (!streamer.readInt32(version) || !isLoadableStateVersion(version))
        return false;
    if (!loadArpParams(params, streamer))
        return false;
    if (!loadSequencerNoteLaneParams(params, streamer))
        return false;
    if (!loadLateSpeedCurves(params, streamer))
        return false;
    if (Steinberg::uint32 seed = 0; streamer.readInt32u(seed))
        params.randomSeed.store(seed, std::memory_order_relaxed);
    // The arp is always on in Gradus: MIDI mode whatever the stream says
    params.operatingMode.store(kArpMIDI, std::memory_order_relaxed);
    return true;
}

inline bool readComponentState(Steinberg::IBStream* state, ArpeggiatorParams& params)
{
    if (!state)
        return false;
    Steinberg::IBStreamer streamer(state, kLittleEndian);
    return readComponentState(streamer, params);
}

}  // namespace Gradus
