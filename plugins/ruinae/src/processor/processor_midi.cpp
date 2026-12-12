// ==============================================================================
// Processor MIDI Event Handling (onEvent, onNoteOn, onNoteOff)
// ==============================================================================

#include "processor.h"
#include "plugin_ids.h"

#include "midi/midi_event_dispatcher.h"

#include "pluginterfaces/vst/ivstnoteexpression.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>


namespace Ruinae {

// ==============================================================================
// MIDI Event Handling
// ==============================================================================

// Block-rate adoption step 3 (T3.20): the slicer hands each event over at the
// slice start at or after its offset; a note cuts the render, so that is its own
// sample. The callbacks act now: a note on the engine or the arp core, controller
// data into the store (applied at the engine's next modulation cell tick,
// onControlTick). Today's rule "the next cell start or the next note event,
// whichever comes first" (R-006): the store applies before a host note event,
// and at once after a host note event at the same sample (an expression that
// follows its note-on in the list reaches the new voice). Nothing is applied at
// a block end, so where controller data lands does not depend on the host block
// (BR-034).
void Processor::onEvent(const Steinberg::Vst::Event& event) noexcept {
    const bool isNote = event.type == Steinberg::Vst::Event::kNoteOnEvent ||
                        event.type == Steinberg::Vst::Event::kNoteOffEvent;
    if (isNote) {
        applyStoredControllerData();
    }
    Krate::Plugins::dispatchMidiEvent(event, *this);
    if (isNote) {
        noteEventPos_ = slicePos_;
    } else if (noteEventPos_ == slicePos_ && !cutsRender(event)) {
        applyStoredControllerData();
    }
}

bool Processor::cutsRender(const Steinberg::Vst::Event& event) noexcept {
    using Steinberg::Vst::Event;
    return event.type != Event::kNoteExpressionValueEvent && event.type != Event::kPolyPressureEvent &&
           event.type != Event::kLegacyMIDICCOutEvent;
}

bool Processor::ignoresEvent(const Steinberg::Vst::Event& event) noexcept {
    using Steinberg::Vst::Event;
    using Steinberg::Vst::NoteExpressionTypeIDs;
    switch (event.type) {
        case Event::kNoteExpressionValueEvent: {
            // Only the types RuinaeEngine::setNoteExpression applies (R-036).
            const auto typeId = event.noteExpressionValue.typeId;
            return typeId != NoteExpressionTypeIDs::kVolumeTypeID && typeId != NoteExpressionTypeIDs::kTuningTypeID &&
                   typeId != NoteExpressionTypeIDs::kBrightnessTypeID;
        }
        case Event::kPolyPressureEvent:
            return true;
        case Event::kLegacyMIDICCOutEvent:
            return event.midiCCOut.controlNumber != Steinberg::Vst::ControllerNumbers::kPitchBend;
        default:
            return false;
    }
}

// At a tick the engine has finished the cell that ends here, so the global mod
// engine's offsets are that cell's: the arp's rate, gate, octave, swing and
// spice follow the modulation every 64 samples at every block size (BR-175).
void Processor::onControlTick(std::size_t /*offset*/) noexcept {
    applyStoredControllerData();
    if (callArpOpMode_ != kArpOff && arpModRouted_) {
        applyArpModOffsets();
    }
}

void Processor::storeExpression(int32_t noteId, uint32_t typeId, double value) noexcept {
    for (size_t i = 0; i < storedExpressionCount_; ++i) {
        StoredExpression& s = storedExpressions_[i];
        if (s.noteId == noteId && s.typeId == typeId) {
            s.value = value;  // the latest value per (noteId, type)
            return;
        }
    }
    if (storedExpressionCount_ >= kMaxStoredExpressions) {
        // Table full: what it holds applies now, then this value is stored.
        applyStoredControllerData();
    }
    storedExpressions_[storedExpressionCount_++] = {.noteId = noteId, .typeId = typeId, .value = value};
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static) accesses engine_
void Processor::applyStoredControllerData() noexcept {
    for (size_t i = 0; i < storedExpressionCount_; ++i) {
        const StoredExpression& s = storedExpressions_[i];
        engine_.setNoteExpression(s.noteId, s.typeId, s.value);
    }
    storedExpressionCount_ = 0;
    if (storedBendPending_) {
        engine_.setPitchBend(storedBend_);
        storedBendPending_ = false;
    }
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static) accesses engine_
void Processor::renderEngineRange(size_t start, size_t length) noexcept {
    if (!callRenders_ || length == 0) {
        return;
    }
    // No cap here: a slice is at most kMaxSliceSamples, the size the engine
    // was prepared to (the slicer cuts on its absolute multiples).
    // The engine reads the transport per call (trance gate sync), so each
    // range gets the musical time of its first sample: the shared transport's
    // context at its offset in the call.
    engine_.setBlockContext(slicer_->transport().at(start, length));
    engine_.setSidechainInput(sidechainL_ ? sidechainL_ + start : nullptr,
                              sidechainR_ ? sidechainR_ + start : nullptr);
    engine_.processBlock(out_.left + start, out_.right + start, length);
    ++engineRenderCalls_;
}

// ==============================================================================
// Arp timing (R-072): a host key cuts the slice at its sample (onEvent applies
// it to the core at the slice start), so the arp runs once over each slice; its
// events cut the engine render at their own sample (renderAtItems, design 2.4).
// ==============================================================================

void Processor::renderArpSlice(size_t offset, const Krate::DSP::BlockContext& arpCtx, bool hostSync,
                               bool dispatchNotes, bool modSource) noexcept {
    // The slice's samples; done counts from the slice start, the events'
    // positions from the call start.
    const size_t numSamples = arpCtx.blockSize;
    // The context of the samples [offset + at, offset + at + len): the shared
    // transport's, with the arp's own isPlaying and, without a host position,
    // its free-running position (arpCtx holds both at the slice start).
    const auto segmentAt = [this, offset, &arpCtx](size_t at, size_t len) noexcept {
        Krate::DSP::BlockContext s = slicer_->transport().at(offset + at, len);
        s.isPlaying = arpCtx.isPlaying;
        if (!s.projectTimeMusicValid) {
            s.transportPositionSamples = arpCtx.transportPositionSamples + static_cast<int64_t>(at);
        }
        return s;
    };
    const bool midiOut = arpParams_.midiOut.load(std::memory_order_relaxed);
    if (hostSync && numSamples > 0) arpCore_.syncToMusicalPosition(segmentAt(0, numSamples).projectTimeMusic);
    // The slice, in calls: when the core's span fills it stops at an event
    // position and reports the samples it walked (BR-030); the call continues
    // from there with a fresh span, without a second sync (the clock is
    // continuous inside a slice). Each call's events are applied at their own
    // sample while the engine renders the samples it walked.
    size_t done = 0;
    while (done < numSamples) {
        // Each call carries the position of its first sample, as the
        // engine's render ranges do.
        const Krate::DSP::BlockContext segment = segmentAt(done, numSamples - done);
        size_t consumed = 0;
        const size_t count = arpCore_.processBlock(segment, arpEvents_, consumed);
        const size_t base = offset + done;
        Krate::Plugins::renderAtItems(
            std::span<const Krate::DSP::ArpEvent>(arpEvents_.data(), count), consumed,
            [this, count, base, dispatchNotes, modSource, midiOut](const Krate::DSP::ArpEvent& evt) noexcept {
                const auto index = static_cast<size_t>(&evt - arpEvents_.data());
                applyArpEvent(index, count, static_cast<Steinberg::int32>(base) + evt.sampleOffset, dispatchNotes,
                              modSource, midiOut);
            },
            [this, base](size_t at, size_t len) noexcept { renderEngineRange(base + at, len); });
        done += consumed;
    }
}

// ==============================================================================
// MIDI Dispatcher Callbacks (FR-006)
// ==============================================================================
// The plain overloads are the noteId-aware ones with no id (-1), which the
// note callbacks treat as "route by pitch".
void Processor::onNoteOn(int16_t pitch, float velocity) {
    onNoteOn(pitch, velocity, -1);
}

void Processor::onNoteOff(int16_t pitch) {
    onNoteOff(pitch, -1);
}

// ==============================================================================
// MPE Callbacks (noteId-aware overloads)
// ==============================================================================

// NOLINTNEXTLINE(readability-convert-member-functions-to-static) accesses members arpParams_, arpCore_, engine_
void Processor::onNoteOn(int16_t pitch, float velocity, int32_t noteId) {
    if (pitch < 0 || pitch > 127) return;
    auto midiPitch = static_cast<uint8_t>(pitch);
    // A positive VST3 velocity is a note-on: it maps to MIDI 1-127, never 0 (R-167)
    const auto midiVelocity = static_cast<uint8_t>(
        velocity > 0.0f
            ? std::clamp(static_cast<int>(std::lround(std::min(velocity, 1.0f) * 127.0f)), 1, 127)
            : 0);

    const int opMode = arpParams_.operatingMode.load(std::memory_order_relaxed);

    // FR-006: route note-on based on arp operating mode
    const bool arpRunning = (opMode != kArpOff);
    const bool arpDispatchesNotes = (opMode == kArpMIDI || opMode == kArpMIDIMod);

    // At the event's own sample (the slice starts there; the arp renders the
    // slice after it, R-072).
    if (arpRunning) {
        // Feed note to arp core for pattern building
        arpCore_.noteOn(midiPitch, midiVelocity);
        if (arpCoreKeysOpen_[midiPitch] < UINT8_MAX) ++arpCoreKeysOpen_[midiPitch];
    }
    if (!arpDispatchesNotes) {
        // Direct to engine: Off mode or Mod-only mode (voices play held notes)
        if (noteId >= 0) engine_.noteOn(midiPitch, midiVelocity, noteId);
        else engine_.noteOn(midiPitch, midiVelocity);
        if (engineDirectOpen_[midiPitch] < UINT8_MAX) ++engineDirectOpen_[midiPitch];
    }
}

// The release goes to every sink its note-on reached, whatever the operating
// mode is now: a key pressed with the arp Off and released after switching it
// on still ends its engine voice, and a key released while the arp is Off
// still leaves the arp's held buffer (R-029, R-065).
// NOLINTNEXTLINE(readability-convert-member-functions-to-static) accesses members arpCore_, engine_
void Processor::onNoteOff(int16_t pitch, int32_t noteId) {
    if (pitch < 0 || pitch > 127) return;
    auto midiPitch = static_cast<uint8_t>(pitch);

    if (arpCoreKeysOpen_[midiPitch] > 0) {
        --arpCoreKeysOpen_[midiPitch];
        arpCore_.noteOff(midiPitch);
    }
    if (engineDirectOpen_[midiPitch] > 0) {
        --engineDirectOpen_[midiPitch];
        if (noteId >= 0) engine_.noteOff(midiPitch, noteId);
        else engine_.noteOff(midiPitch);
    }
}

void Processor::onNoteExpression(int32_t noteId, uint32_t typeId, double value) {
    // Only the types RuinaeEngine::setNoteExpression applies are stored: any
    // other type stores nothing and adds no cut (R-036; ignoresEvent keeps
    // them away from the slicer).
    using Steinberg::Vst::NoteExpressionTypeIDs;
    if (typeId != NoteExpressionTypeIDs::kVolumeTypeID &&
        typeId != NoteExpressionTypeIDs::kTuningTypeID &&
        typeId != NoteExpressionTypeIDs::kBrightnessTypeID) {
        return;
    }
    storeExpression(noteId, typeId, value);
}

void Processor::onPitchBend(float bipolar) {
    // The latest legacy bend, applied at the next controller tick.
    storedBend_ = bipolar;
    storedBendPending_ = true;
}

} // namespace Ruinae
