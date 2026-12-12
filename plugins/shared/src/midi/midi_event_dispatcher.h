// ==============================================================================
// MIDI Event Dispatcher
// ==============================================================================
// Template-based VST3 MIDI event dispatcher that eliminates boilerplate
// processEvents() code across plugins.
//
// Constitution Principle II: Real-Time Audio Thread Safety
// - No allocation, no locks, no exceptions, no I/O
//
// Constitution Principle III: Modern C++ Standards
// - C++20 concepts for compile-time handler detection
//
// Usage:
//   void MyProcessor::processEvents(IEventList* events) {
//       Krate::Plugins::dispatchMidiEvents(events, *this);
//   }
//   // or one event at its sample offset, from the slice loop's onEvent:
//   Krate::Plugins::dispatchMidiEvent(event, *this);
//
// Handler must provide:
//   void onNoteOn(int16_t pitch, float velocity);
//   void onNoteOff(int16_t pitch);
//
// Handler may optionally provide:
//   void onPitchBend(float bipolar);  // detected at compile time
// ==============================================================================

#pragma once

#include <krate/dsp/core/midi_utils.h>

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"

#include <concepts>
#include <cstdint>

namespace Krate::Plugins {

// ==============================================================================
// Handler Concepts
// ==============================================================================

/// Concept: handler supports pitch bend callback
template<typename H>
concept HasPitchBend = requires(H& h, float f) {
    { h.onPitchBend(f) };
};

/// Concept: handler supports noteId-aware note-on callback (MPE/polyphonic)
template<typename H>
concept HasNoteIdCallbacks = requires(H& h, int16_t pitch, float vel, int32_t noteId) {
    { h.onNoteOn(pitch, vel, noteId) };
};

/// Concept: handler supports noteId-aware note-off callback (MPE/polyphonic)
template<typename H>
concept HasNoteIdNoteOff = requires(H& h, int16_t pitch, int32_t noteId) {
    { h.onNoteOff(pitch, noteId) };
};

/// Concept: handler supports NoteExpression events (MPE per-note expression)
template<typename H>
concept HasNoteExpression = requires(H& h, int32_t noteId, uint32_t typeId, double value) {
    { h.onNoteExpression(noteId, typeId, value) };
};

// ==============================================================================
// dispatchMidiEvent
// ==============================================================================

/// Dispatch ONE VST3 event to a handler.
///
/// - Velocity-0 noteOn → onNoteOff (MIDI convention)
/// - noteId-aware overloads and onNoteExpression when the handler has them
/// - kLegacyMIDICCOutEvent with kPitchBend → 14-bit decode → onPitchBend
///   (only if handler has onPitchBend, detected at compile time)
/// - every other event is ignored
///
/// @par Timing: the event fires when this is called; Event.sampleOffset is not
/// read and the callbacks carry no offset. A plugin that renders hands each
/// event to this function at its offset, from the onEvent callback of the
/// shared slice loop (plugins/shared/src/processor/block_slicer.h).
///
/// No state, no allocation.
///
/// @tparam Handler Must have onNoteOn(int16_t, float) and onNoteOff(int16_t).
///         May optionally have onPitchBend(float).
/// @param event The event to dispatch
/// @param handler The handler to dispatch it to
///
template<typename Handler>
void dispatchMidiEvent(const Steinberg::Vst::Event& event, Handler& handler)
{
    switch (event.type)
    {
    case Steinberg::Vst::Event::kNoteOnEvent:
    {
        // Velocity-0 noteOn is treated as noteOff per MIDI convention
        if (event.noteOn.velocity <= 0.0f)
        {
            if constexpr (HasNoteIdNoteOff<Handler>)
                handler.onNoteOff(event.noteOn.pitch, event.noteOn.noteId);
            else
                handler.onNoteOff(event.noteOn.pitch);
        }
        else
        {
            if constexpr (HasNoteIdCallbacks<Handler>)
                handler.onNoteOn(event.noteOn.pitch, event.noteOn.velocity,
                                 event.noteOn.noteId);
            else
                handler.onNoteOn(event.noteOn.pitch, event.noteOn.velocity);
        }
        break;
    }

    case Steinberg::Vst::Event::kNoteOffEvent:
    {
        if constexpr (HasNoteIdNoteOff<Handler>)
            handler.onNoteOff(event.noteOff.pitch, event.noteOff.noteId);
        else
            handler.onNoteOff(event.noteOff.pitch);
        break;
    }

    case Steinberg::Vst::Event::kNoteExpressionValueEvent:
    {
        if constexpr (HasNoteExpression<Handler>)
        {
            handler.onNoteExpression(
                event.noteExpressionValue.noteId,
                event.noteExpressionValue.typeId,
                event.noteExpressionValue.value);
        }
        break;
    }

    case Steinberg::Vst::Event::kLegacyMIDICCOutEvent:
    {
        if constexpr (HasPitchBend<Handler>)
        {
            if (event.midiCCOut.controlNumber ==
                Steinberg::Vst::ControllerNumbers::kPitchBend)
            {
                int msb = static_cast<int>(event.midiCCOut.value) & 0x7F;
                int lsb = static_cast<int>(event.midiCCOut.value2) & 0x7F;
                float bipolar = Krate::DSP::decodePitchBend(msb, lsb);
                handler.onPitchBend(bipolar);
            }
        }
        break;
    }

    default:
        break;
    }
}

// ==============================================================================
// dispatchMidiEvents
// ==============================================================================

/// Iterate a VST3 IEventList and dispatch each event through dispatchMidiEvent.
///
/// Handles the common boilerplate:
/// - Null-checks the event list
/// - Iterates with getEventCount()/getEvent()
///
/// @par Timing: for callers with no time axis. Every event fires when this is
/// called, whatever its Event.sampleOffset. A plugin that renders hands each
/// event to dispatchMidiEvent at its offset instead, from the onEvent callback
/// of the shared slice loop (plugins/shared/src/processor/block_slicer.h).
///
/// @tparam Handler Must have onNoteOn(int16_t, float) and onNoteOff(int16_t).
///         May optionally have onPitchBend(float).
/// @param events VST3 event list (may be null)
/// @param handler The handler to dispatch events to
///
template<typename Handler>
void dispatchMidiEvents(Steinberg::Vst::IEventList* events, Handler& handler)
{
    if (!events)
        return;

    const Steinberg::int32 numEvents = events->getEventCount();

    for (Steinberg::int32 i = 0; i < numEvents; ++i)
    {
        Steinberg::Vst::Event event{};
        if (events->getEvent(i, event) != Steinberg::kResultTrue)
            continue;

        dispatchMidiEvent(event, handler);
    }
}

} // namespace Krate::Plugins
