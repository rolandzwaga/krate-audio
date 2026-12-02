// ==============================================================================
// Processor MIDI Event Handling (processEvents, onNoteOn, onNoteOff)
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

namespace {

/// One event, presented as an event list of one. Lets Ruinae hand the shared
/// dispatcher one event at a time, so it knows each event's sampleOffset while
/// the dispatcher's callbacks run (they carry none). It holds a copy, so the
/// host list is read once per event.
class SingleEventView final : public Steinberg::Vst::IEventList {
public:
    explicit SingleEventView(const Steinberg::Vst::Event& event) noexcept : event_(event) {}
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        if (obj) *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::int32 PLUGIN_API getEventCount() override { return 1; }
    Steinberg::tresult PLUGIN_API getEvent(Steinberg::int32 index, Steinberg::Vst::Event& e) override {
        if (index != 0) return Steinberg::kResultFalse;
        e = event_;
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API addEvent(Steinberg::Vst::Event& /*e*/) override {
        return Steinberg::kResultFalse;
    }

private:
    Steinberg::Vst::Event event_;
};

} // namespace

void Processor::processEvents(Steinberg::Vst::IEventList* events, Steinberg::int32 numSamples) {
    // The shared dispatcher does not read Event.sampleOffset, so Ruinae hands it
    // one event at a time and records the offset first: the callbacks below
    // queue the engine's part of each event at that offset, and process()
    // renders the engine in segments split there (sample-accurate notes).
    if (!events) return;
    const Steinberg::int32 count = events->getEventCount();
    const auto lastSample = static_cast<uint32_t>(numSamples > 0 ? numSamples - 1 : 0);
    for (Steinberg::int32 i = 0; i < count; ++i) {
        Steinberg::Vst::Event e{};
        if (events->getEvent(i, e) != Steinberg::kResultTrue) continue;
        currentEventOffset_ = std::min(static_cast<uint32_t>(std::max<Steinberg::int32>(e.sampleOffset, 0)),
                                       lastSample);
        SingleEventView view(e);
        Krate::Plugins::dispatchMidiEvents(&view, *this);
    }
    currentEventOffset_ = 0;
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
    for (size_t i = 0; i < timedEventCount_; ++i) applyTimedEvent(timedEvents_[i]);
    timedEventCount_ = 0;
}

void Processor::renderEngineSegments(float* left, float* right, size_t numSamples,
                                     const Krate::DSP::BlockContext& blockCtx,
                                     const float* sidechainL, const float* sidechainR) noexcept {
    size_t next = 0;
    size_t pos = 0;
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
        // The engine renders at most the setupProcessing block size per call
        // (it truncates beyond that): split an oversized buffer into chunks.
        if (maxBlockSize_ > 0) {
            end = std::min(end, pos + static_cast<size_t>(maxBlockSize_));
        }
        // The engine reads the transport per call (trance gate sync), so each
        // segment gets the musical time of its first sample.
        Krate::DSP::BlockContext segment = blockCtx;
        segment.blockSize = end - pos;
        if (pos > 0) {
            segment.transportPositionSamples += static_cast<int64_t>(pos);
            if (segment.projectTimeMusicValid) {
                segment.projectTimeMusic += static_cast<double>(pos) / blockCtx.sampleRate
                                          * (blockCtx.tempoBPM / 60.0);
            }
        }
        engine_.setBlockContext(segment);
        engine_.setSidechainInput(sidechainL ? sidechainL + pos : nullptr,
                                  sidechainR ? sidechainR + pos : nullptr);
        engine_.processBlock(left + pos, right + pos, end - pos);
        ++engineRenderCalls_;
        pos = end;
    }
    // Events past the buffer (none after clamping) apply now.
    while (next < timedEventCount_) applyTimedEvent(timedEvents_[next++]);
    timedEventCount_ = 0;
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
    for (size_t i = 0; i < arpKeyEventCount_; ++i) applyArpKey(arpKeyEvents_[i]);
    arpKeyEventCount_ = 0;
}

void Processor::runArpSegments(const Krate::DSP::BlockContext& arpCtx, bool hostSync,
                               Steinberg::Vst::ProcessData& data, bool dispatchNotes, bool modSource,
                               bool& skipped) noexcept {
    const size_t numSamples = arpCtx.blockSize;
    size_t total = 0;
    size_t next = 0;
    size_t pos = 0;
    while (pos < numSamples) {
        while (next < arpKeyEventCount_ && arpKeyEvents_[next].offset <= pos) {
            applyArpKey(arpKeyEvents_[next++]);
        }
        const size_t end = (next < arpKeyEventCount_)
            ? std::min(static_cast<size_t>(arpKeyEvents_[next].offset), numSamples)
            : numSamples;
        if (hostSync) arpCore_.syncToMusicalPosition(arpCtx.projectTimeMusic + static_cast<double>(pos)
                                                     / arpCtx.sampleRate * (arpCtx.tempoBPM / 60.0));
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
            Krate::DSP::BlockContext segment = arpCtx;
            segment.blockSize = end - pos;
            if (pos > 0) {
                segment.transportPositionSamples += static_cast<int64_t>(pos);
                if (segment.projectTimeMusicValid) {
                    segment.projectTimeMusic += static_cast<double>(pos) / arpCtx.sampleRate
                                              * (arpCtx.tempoBPM / 60.0);
                }
            }
            size_t consumed = 0;
            const size_t count = arpCore_.processBlock(segment, std::span(arpEvents_).subspan(total), consumed);
            for (size_t i = total; i < total + count; ++i) {
                arpEvents_[i].sampleOffset += static_cast<int32_t>(pos);
            }
            total += count;
            pos += consumed;
            if (pos < end) {
                routeArpEvents(data, total, dispatchNotes, modSource, skipped);
                total = 0;
            }
        }
    }
    // Keys of an empty buffer (and any past its end, none after clamping).
    while (next < arpKeyEventCount_) applyArpKey(arpKeyEvents_[next++]);
    arpKeyEventCount_ = 0;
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
