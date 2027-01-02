// ==============================================================================
// Processor State Management (getState, setState, applyPresetSnapshot)
// ==============================================================================

#include "processor.h"
#include "plugin_ids.h"

#include "base/source/fstreamer.h"

#include <krate/dsp/systems/voice_mod_types.h>

#include "parameters/component_state.h"
#include "parameters/dropdown_mappings.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace Ruinae {

// ==============================================================================
// IComponent - State Management
// ==============================================================================

Steinberg::tresult PLUGIN_API Processor::getState(Steinberg::IBStream* state) {
    Steinberg::IBStreamer streamer(state, kLittleEndian);
    // A host point still waiting for its delivery tick (block_slicer.h
    // readPending) is part of the state: the live state goes through the one
    // reader into scratch packs, the pending values are laid onto them by the
    // pure pack routing, and the scratch packs are written (T3.20). The three
    // MIDI-mapped controllers are not saved. Nothing pending: the live packs.
    const auto saved = [](Steinberg::Vst::ParamID id) {
        return id != kMidiPitchBendId && id != kMidiAftertouchId && id != kMidiModWheelId;
    };
    bool pending = false;
    slicer_->readPending([&pending, &saved](Steinberg::Vst::ParamID id, double /*value*/) {
        pending = pending || saved(id);
    });
    if (!pending) {
        writeStatePacks(*this, arpParams_, streamer);
        return Steinberg::kResultTrue;
    }
    Steinberg::MemoryStream live;
    {
        Steinberg::IBStreamer liveStreamer(&live, kLittleEndian);
        writeStatePacks(*this, arpParams_, liveStreamer);
    }
    const auto packs = std::make_unique<ScratchStatePacks>();
    const auto arp = std::make_unique<ArpeggiatorParams>();
    (void)readComponentState(live.getData(), static_cast<size_t>(live.getSize()), *packs, *arp);
    slicer_->readPending([&packs, &arp, &saved](Steinberg::Vst::ParamID id, double value) {
        if (saved(id)) {
            routeParamToPacks(*packs, *arp, id, value);
        }
    });
    writeStatePacks(*packs, *arp, streamer);
    return Steinberg::kResultTrue;
}

Steinberg::tresult PLUGIN_API Processor::setState(Steinberg::IBStream* state) {
    return loadStateStream(state, false);
}

Steinberg::tresult Processor::loadStateStream(Steinberg::IBStream* state, bool arpOnly) {
    if (!state) return Steinberg::kResultTrue;

    // Read all bytes from the IBStream into a contiguous buffer.
    std::vector<char> bytes;
    constexpr Steinberg::int32 kChunkSize = 4096;
    char chunk[kChunkSize];
    Steinberg::int32 bytesRead = 0;

    while (true) {
        auto result = state->read(chunk, kChunkSize, &bytesRead);
        if (result != Steinberg::kResultTrue || bytesRead <= 0) break;
        bytes.insert(bytes.end(), chunk, chunk + bytesRead);
    }

    return loadStateBytes(std::move(bytes), arpOnly);
}

Steinberg::tresult Processor::loadStateBytes(std::vector<char> bytes, bool arpOnly) {
    // =========================================================================
    // Hybrid crash-proof preset loading, one path for host and browser loads:
    //
    // 1. Parse into the ATOMIC parameters right here on the message thread, so
    //    that getState() returns the new values at once (host contract).
    //    Individual atomic writes are safe: worst case is one process() block
    //    with mixed old/new params (brief audio glitch, not a crash). Voice
    //    routes are published as one table (VoiceRouteTable), safe from here,
    //    and their controller notification (setBinary allocates) stays off the
    //    audio thread.
    //
    // 2. Hand the engine/arp reset to the audio thread via RTTransferT.
    // =========================================================================

    // The one reader (readComponentState). An arp-only preset reads the other
    // packs into scratch, so the synth, the voice routes and the voice LFO keep
    // the loaded synth preset's values.
    ComponentStateRead read = ComponentStateRead::Ignored;
    if (arpOnly) {
        const auto scratch = std::make_unique<ScratchStatePacks>();
        read = readComponentState(bytes.data(), bytes.size(), *scratch, arpParams_);
    } else {
        read = readComponentState(bytes.data(), bytes.size(), *this, arpParams_);
    }
    // A stream this version does not read applies nothing and keeps the current
    // state (an empty or unknown-version stream is not an error); one that ends
    // inside the required prefix is rejected with nothing stored (R-076).
    if (read == ComponentStateRead::Ignored) return Steinberg::kResultTrue;
    if (read == ComponentStateRead::Refused) return Steinberg::kResultFalse;
    if (!arpOnly) sendVoiceModRouteState();

    // A host point still waiting for its tick never overwrites the state just
    // loaded: the slicer drops the pending values (T3.20).
    slicer_->requestStateLoaded();

    auto snapshot = std::make_unique<PresetSnapshot>();
    snapshot->arpOnly = arpOnly;
    stateTransfer_.transferObject_ui(std::move(snapshot));

    return Steinberg::kResultTrue;
}

// ==============================================================================
// Preset Snapshot Application (audio thread)
// ==============================================================================

void Processor::applyPresetSnapshot(const PresetSnapshot& snapshot) {
    // =========================================================================
    // Audio-thread-only operations for preset loading. The parameters and the
    // voice routes were stored by loadStateBytes on the message thread; no
    // stream is read here (R-197).
    // =========================================================================

    // Drop the old preset's voices and arp state; an arp-only preset leaves
    // the synth (and the notes it holds outside the arp) alone.
    resetPlayingState(!snapshot.arpOnly);

    // The roll of a Dice is not in the state: the loaded one plays with the
    // starting Spice pattern, as in a fresh instance (ruling of 2027-01-02). A
    // Dice still waiting was meant for the pattern before the load.
    arpParams_.diceTrigger.store(false, std::memory_order_relaxed);
    arpCore_.restoreStartingOverlays();

    // Restore reverb and delay types from loaded state (125-dual-reverb)
    // Set directly to avoid a crossfade on state load: the engine reset above
    // emptied both slots, so there is nothing to fade from (T2.31).
    if (!snapshot.arpOnly) {
        engine_.setReverbTypeDirect(
            reverbParams_.reverbType.load(std::memory_order_relaxed));
        engine_.setDelayTypeDirect(static_cast<Krate::DSP::RuinaeDelayType>(
            delayParams_.type.load(std::memory_order_relaxed)));
    }

    // Force arp tracking variables to sentinel values so that
    // applyParamsToEngine() will unconditionally re-apply all arp setters.
    // Using -1/invalid values ensures the dirty check always triggers.
    prevArpMode_ = static_cast<Krate::DSP::ArpMode>(-1);
    prevArpOctaveRange_ = -1;
    prevArpOctaveMode_ = static_cast<Krate::DSP::OctaveMode>(-1);
    prevArpNoteValue_ = -1;
    prevArpLatchMode_ = static_cast<Krate::DSP::LatchMode>(-1);
    prevArpRetrigger_ = static_cast<Krate::DSP::ArpRetriggerMode>(-1);

    // No host point carries the loaded parameters: the slicer run of this same
    // call drops any pending value and pushes once (onParamsDelivered), which
    // re-applies every parameter and the arp setters reset above (T3.19).
    slicer_->requestStateLoaded();
}

} // namespace Ruinae
