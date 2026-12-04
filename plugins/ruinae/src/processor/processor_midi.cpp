// ==============================================================================
// Processor MIDI Event Handling (onEvent, onNoteOn, onNoteOff)
// ==============================================================================

#include "processor.h"
#include "plugin_ids.h"

#include "midi/midi_event_dispatcher.h"

#include <krate/dsp/core/db_utils.h>

#include "pluginterfaces/vst/ivstnoteexpression.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>


namespace Ruinae {

// ==============================================================================
// MIDI Event Handling
// ==============================================================================

// Block-rate adoption step 1 (T3.15): the slicer hands every event of the call
// over before its first slice (SliceOptions::eventsAtCallStart). The shared
// dispatcher does not read Event.sampleOffset, so the offset is recorded first:
// the callbacks below queue the engine's part of each event at that offset, and
// render() renders the engine in segments split there (sample-accurate notes).
void Processor::onEvent(const Steinberg::Vst::Event& event) noexcept {
    const auto lastSample = static_cast<uint32_t>(callTotal_ > 0 ? callTotal_ - 1 : 0);
    currentEventOffset_ = std::min(static_cast<uint32_t>(std::max<Steinberg::int32>(event.sampleOffset, 0)),
                                   lastSample);
    Krate::Plugins::dispatchMidiEvent(event, *this);
}

void Processor::queueTimedEvent(const TimedEvent& event) noexcept {
    if (timedEventCount_ >= kMaxTimedEvents) {
        // Queue full: apply everything queued so far, then this event, now (at
        // the buffer start). That gives up their timing for this buffer but
        // keeps their order, so a note-off never runs before its note-on.
        flushTimedEvents();
        applyTimedEvent(event);
        return;
    }
    // Insertion keeps the queue sorted by offset and stable for equal offsets.
    size_t i = timedEventCount_;
    while (i > 0 && timedEvents_[i - 1].offset > event.offset) {
        timedEvents_[i] = timedEvents_[i - 1];
        --i;
    }
    timedEvents_[i] = event;
    ++timedEventCount_;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static) accesses engine_
void Processor::applyTimedEvent(const TimedEvent& event) noexcept {
    switch (event.kind) {
        case TimedEventKind::NoteOn:
            if (event.noteId >= 0) engine_.noteOn(event.pitch, event.velocity, event.noteId);
            else engine_.noteOn(event.pitch, event.velocity);
            break;
        case TimedEventKind::NoteOff:
            if (event.noteId >= 0) engine_.noteOff(event.pitch, event.noteId);
            else engine_.noteOff(event.pitch);
            break;
        case TimedEventKind::ArpNoteOn:
            engine_.noteOn(event.pitch, event.velocity, event.legato, event.legatoContinues);
            break;
        case TimedEventKind::ArpNoteOff:
            engine_.noteOff(event.pitch);
            break;
        case TimedEventKind::Expression:
            engine_.setNoteExpression(event.noteId, event.typeId, event.value);
            break;
        case TimedEventKind::PitchBend:
            engine_.setPitchBend(static_cast<float>(event.value));
            break;
        case TimedEventKind::Aftertouch:
            engine_.setAftertouch(static_cast<float>(event.value));
            break;
        case TimedEventKind::ModWheel:
            if (!Krate::DSP::detail::isFinite(static_cast<float>(event.value))) break;
            modWheelValue_ = std::clamp(static_cast<float>(event.value), 0.0f, 1.0f);
            modWheelOwnsMacro1_ = true;
            engine_.setModWheel(modWheelValue_);
            break;
    }
}

void Processor::flushTimedEvents() noexcept {
    for (size_t i = timedEventNext_; i < timedEventCount_; ++i) applyTimedEvent(timedEvents_[i]);
    timedEventCount_ = 0;
    timedEventNext_ = 0;
}

void Processor::renderEngineSegments(float* left, float* right, size_t start, size_t length, bool lastSlice,
                                     const float* sidechainL, const float* sidechainR) noexcept {
    // The slices of one call consume the queue in order: timedEventNext_ carries
    // the position from slice to slice. Offsets and pos are from the call start.
    size_t& next = timedEventNext_;
    const size_t numSamples = start + length;
    size_t pos = start;
    while (pos < numSamples) {
        while (next < timedEventCount_ && timedEvents_[next].offset <= pos) {
            applyTimedEvent(timedEvents_[next++]);
        }
        // Note events split the render at their own sample. Controller data
        // (bend, expression, aftertouch, mod wheel) does not (R-006): it waits
        // for the start of the engine's next modulation cell (64 samples,
        // counted across buffers, where the engine reads it) or the next note
        // event, whichever comes first. The engine call count then follows
        // the notes and the block length, not the density of the controller
        // data, and the result does not depend on the host buffer size.
        const size_t cell = Krate::DSP::RuinaeEngine::modCellSamples();
        const size_t toCell = engine_.samplesToNextModCell();  // from pos
        size_t end = numSamples;
        for (size_t k = next; k < timedEventCount_; ++k) {
            const TimedEvent& ev = timedEvents_[k];
            const auto at = static_cast<size_t>(ev.offset);
            if (at >= end) break;
            const bool isNote = ev.kind == TimedEventKind::NoteOn ||
                                ev.kind == TimedEventKind::NoteOff ||
                                ev.kind == TimedEventKind::ArpNoteOn ||
                                ev.kind == TimedEventKind::ArpNoteOff;
            if (isNote) {
                end = at;
                break;
            }
            // First cell start at or after `at` (at > pos here)
            const size_t firstCell = pos + toCell;
            const size_t cellStart = (at <= firstCell)
                ? firstCell
                : firstCell + (at - firstCell + cell - 1) / cell * cell;
            end = std::min(end, cellStart);
        }
        // No cap here: a slice is at most kMaxSliceSamples, the size the engine
        // was prepared to (the slicer cuts on its absolute multiples).
        // The engine reads the transport per call (trance gate sync), so each
        // segment gets the musical time of its first sample: the shared
        // transport's context at its offset in the call.
        engine_.setBlockContext(slicer_->transport().at(pos, end - pos));
        engine_.setSidechainInput(sidechainL ? sidechainL + pos : nullptr,
                                  sidechainR ? sidechainR + pos : nullptr);
        engine_.processBlock(left + pos, right + pos, end - pos);
        ++engineRenderCalls_;
        pos = end;
    }
    // At the call's last slice, events past the buffer (none after clamping) apply now.
    if (lastSlice) {
        while (next < timedEventCount_) applyTimedEvent(timedEvents_[next++]);
        timedEventCount_ = 0;
        next = 0;
    }
}

// ==============================================================================
// Arp key timing (R-072)
// ==============================================================================

void Processor::queueArpKey(const ArpKeyEvent& key) noexcept {
    if (arpKeyEventCount_ >= kMaxArpKeyEvents) {
        // Queue full: apply what is queued, then this key, at the buffer start
        // (the order holds, so a key-off never runs before its key-on).
        flushArpKeys();
        applyArpKey(key);
        return;
    }
    size_t i = arpKeyEventCount_;
    while (i > 0 && arpKeyEvents_[i - 1].offset > key.offset) {
        arpKeyEvents_[i] = arpKeyEvents_[i - 1];
        --i;
    }
    arpKeyEvents_[i] = key;
    ++arpKeyEventCount_;
}

void Processor::applyArpKey(const ArpKeyEvent& key) noexcept {
    if (key.on) arpCore_.noteOn(key.pitch, key.velocity);
    else arpCore_.noteOff(key.pitch);
}

void Processor::flushArpKeys() noexcept {
    // The keys an earlier slice of this call applied are not applied twice.
    for (size_t i = arpKeyNext_; i < arpKeyEventCount_; ++i) applyArpKey(arpKeyEvents_[i]);
    arpKeyEventCount_ = 0;
    arpKeyNext_ = 0;
}

void Processor::runArpSegments(size_t offset, const Krate::DSP::BlockContext& arpCtx, bool hostSync,
                               Steinberg::Vst::ProcessData& data, bool dispatchNotes, bool modSource,
                               bool& skipped) noexcept {
    // The slice's samples; pos counts from the slice start, the keys' offsets
    // and the routed events' offsets from the call start. The slices of one
    // call consume the key queue in order: arpKeyNext_ carries the position.
    const size_t numSamples = arpCtx.blockSize;
    const bool lastSlice = offset + numSamples >= callTotal_;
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
    size_t total = 0;
    size_t& next = arpKeyNext_;
    size_t pos = 0;
    while (pos < numSamples) {
        while (next < arpKeyEventCount_ && arpKeyEvents_[next].offset <= offset + pos) {
            applyArpKey(arpKeyEvents_[next++]);
        }
        const size_t end = (next < arpKeyEventCount_)
            ? std::min(static_cast<size_t>(arpKeyEvents_[next].offset) - offset, numSamples)
            : numSamples;
        if (hostSync) arpCore_.syncToMusicalPosition(segmentAt(pos, end - pos).projectTimeMusic);
        // The segment, in calls: when the core's span fills it stops at an event
        // position and reports the samples it walked (BR-030); the events so far
        // are routed and the call continues from there with a fresh span, without
        // a second sync (the clock is continuous inside a segment).
        while (pos < end) {
            if (arpEvents_.size() - total < Krate::DSP::ArpeggiatorCore::kEventHeadroom) {
                routeArpEvents(data, total, dispatchNotes, modSource, skipped);
                total = 0;
            }
            // Each call carries the position of its first sample, as the
            // engine's render segments do.
            const Krate::DSP::BlockContext segment = segmentAt(pos, end - pos);
            size_t consumed = 0;
            const size_t count = arpCore_.processBlock(segment, std::span(arpEvents_).subspan(total), consumed);
            for (size_t i = total; i < total + count; ++i) {
                arpEvents_[i].sampleOffset += static_cast<int32_t>(offset + pos);
            }
            total += count;
            pos += consumed;
            if (pos < end) {
                routeArpEvents(data, total, dispatchNotes, modSource, skipped);
                total = 0;
            }
        }
    }
    // At the call's last slice: keys of an empty buffer (and any past its end,
    // none after clamping); the queue empties.
    if (lastSlice) {
        while (next < arpKeyEventCount_) applyArpKey(arpKeyEvents_[next++]);
        arpKeyEventCount_ = 0;
        next = 0;
    }
    routeArpEvents(data, total, dispatchNotes, modSource, skipped);
}

// ==============================================================================
// MIDI Dispatcher Callbacks (FR-006)
// ==============================================================================
// The plain overloads are the noteId-aware ones with no id (-1), which the
// timed-event queue already treats as "route by pitch".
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

    if (arpRunning) {
        // Feed note to arp core for pattern building, at its offset (R-072)
        queueArpKey({.offset = currentEventOffset_, .pitch = midiPitch, .velocity = midiVelocity, .on = true});
        if (arpCoreKeysOpen_[midiPitch] < UINT8_MAX) ++arpCoreKeysOpen_[midiPitch];
    }
    if (!arpDispatchesNotes) {
        // Direct to engine: Off mode or Mod-only mode (voices play held notes)
        queueTimedEvent({.offset = currentEventOffset_, .kind = TimedEventKind::NoteOn,
                         .pitch = midiPitch, .velocity = midiVelocity, .noteId = noteId});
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
        queueArpKey({.offset = currentEventOffset_, .pitch = midiPitch, .on = false});
    }
    if (engineDirectOpen_[midiPitch] > 0) {
        --engineDirectOpen_[midiPitch];
        queueTimedEvent({.offset = currentEventOffset_, .kind = TimedEventKind::NoteOff,
                         .pitch = midiPitch, .noteId = noteId});
    }
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void Processor::onNoteExpression(int32_t noteId, uint32_t typeId, double value) {
    // Only the types RuinaeEngine::setNoteExpression applies are queued: any
    // other type would split the render for nothing (R-036).
    using Steinberg::Vst::NoteExpressionTypeIDs;
    if (typeId != NoteExpressionTypeIDs::kVolumeTypeID &&
        typeId != NoteExpressionTypeIDs::kTuningTypeID &&
        typeId != NoteExpressionTypeIDs::kBrightnessTypeID) {
        return;
    }
    // Queued like the notes, so an expression lands after a note-on it follows.
    queueTimedEvent({.offset = currentEventOffset_, .kind = TimedEventKind::Expression,
                     .noteId = noteId, .typeId = typeId, .value = value});
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void Processor::onPitchBend(float bipolar) {
    queueTimedEvent({.offset = currentEventOffset_, .kind = TimedEventKind::PitchBend,
                     .value = static_cast<double>(bipolar)});
}

} // namespace Ruinae
