// ==============================================================================
// MIDI Event Dispatcher - Unit Tests
// ==============================================================================
// Tests for: plugins/shared/src/midi/midi_event_dispatcher.h
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "midi/midi_event_dispatcher.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"

#include <cstdint>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;

// ==============================================================================
// Test Event List (minimal IEventList mock)
// ==============================================================================

class TestEventList : public Steinberg::Vst::IEventList {
public:
    virtual ~TestEventList() = default;

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void**) override {
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

    Steinberg::int32 PLUGIN_API getEventCount() override {
        return static_cast<Steinberg::int32>(events_.size());
    }

    Steinberg::tresult PLUGIN_API getEvent(Steinberg::int32 index,
                                            Steinberg::Vst::Event& e) override {
        if (index < 0 || std::cmp_greater_equal(index, events_.size()))
            return Steinberg::kResultFalse;
        e = events_[static_cast<size_t>(index)];
        return Steinberg::kResultTrue;
    }

    Steinberg::tresult PLUGIN_API addEvent(Steinberg::Vst::Event& e) override {
        events_.push_back(e);
        return Steinberg::kResultTrue;
    }

    void addNoteOn(int16_t pitch, float velocity) {
        Steinberg::Vst::Event e{};
        e.type = Steinberg::Vst::Event::kNoteOnEvent;
        e.noteOn.channel = 0;
        e.noteOn.pitch = pitch;
        e.noteOn.velocity = velocity;
        e.noteOn.noteId = -1;
        e.noteOn.length = 0;
        e.noteOn.tuning = 0.0f;
        events_.push_back(e);
    }

    void addNoteOff(int16_t pitch) {
        Steinberg::Vst::Event e{};
        e.type = Steinberg::Vst::Event::kNoteOffEvent;
        e.noteOff.channel = 0;
        e.noteOff.pitch = pitch;
        e.noteOff.velocity = 0.0f;
        e.noteOff.noteId = -1;
        e.noteOff.tuning = 0.0f;
        events_.push_back(e);
    }

    void addPitchBend(int msb, int lsb) {
        Steinberg::Vst::Event e{};
        e.type = Steinberg::Vst::Event::kLegacyMIDICCOutEvent;
        e.midiCCOut.controlNumber =
            static_cast<uint8_t>(Steinberg::Vst::ControllerNumbers::kPitchBend);
        e.midiCCOut.channel = 0;
        e.midiCCOut.value = static_cast<Steinberg::int8>(msb);
        e.midiCCOut.value2 = static_cast<Steinberg::int8>(lsb);
        events_.push_back(e);
    }

private:
    std::vector<Steinberg::Vst::Event> events_;
};

// ==============================================================================
// Test Handlers
// ==============================================================================

/// Handler with all three callbacks (including pitch bend)
struct FullHandler {
    int noteOnCount = 0;
    int noteOffCount = 0;
    int pitchBendCount = 0;

    int16_t lastNoteOnPitch = -1;
    float lastNoteOnVelocity = -1.0f;
    int16_t lastNoteOffPitch = -1;
    float lastPitchBend = -99.0f;

    void onNoteOn(int16_t pitch, float velocity) {
        noteOnCount++;
        lastNoteOnPitch = pitch;
        lastNoteOnVelocity = velocity;
    }

    void onNoteOff(int16_t pitch) {
        noteOffCount++;
        lastNoteOffPitch = pitch;
    }

    void onPitchBend(float bipolar) {
        pitchBendCount++;
        lastPitchBend = bipolar;
    }
};

/// Handler without pitch bend (onPitchBend should not be called)
struct NoPitchBendHandler {
    int noteOnCount = 0;
    int noteOffCount = 0;
    int16_t lastNoteOnPitch = -1;
    float lastNoteOnVelocity = -1.0f;
    int16_t lastNoteOffPitch = -1;

    void onNoteOn(int16_t pitch, float velocity) {
        noteOnCount++;
        lastNoteOnPitch = pitch;
        lastNoteOnVelocity = velocity;
    }

    void onNoteOff(int16_t pitch) {
        noteOffCount++;
        lastNoteOffPitch = pitch;
    }
};

// Compile-time concept check
static_assert(Krate::Plugins::HasPitchBend<FullHandler>);
static_assert(!Krate::Plugins::HasPitchBend<NoPitchBendHandler>);

// ==============================================================================
// Tests
// ==============================================================================

TEST_CASE("dispatchMidiEvents dispatches VST3 MIDI events to handler",
          "[shared][midi][dispatcher]") {

    SECTION("Null events pointer does not call any handler methods") {
        FullHandler handler;
        Krate::Plugins::dispatchMidiEvents(nullptr, handler);
        REQUIRE(handler.noteOnCount == 0);
        REQUIRE(handler.noteOffCount == 0);
        REQUIRE(handler.pitchBendCount == 0);
    }

    SECTION("NoteOn event dispatches onNoteOn with correct pitch and velocity") {
        TestEventList events;
        events.addNoteOn(60, 0.8f);

        FullHandler handler;
        Krate::Plugins::dispatchMidiEvents(&events, handler);

        REQUIRE(handler.noteOnCount == 1);
        REQUIRE(handler.lastNoteOnPitch == 60);
        REQUIRE(handler.lastNoteOnVelocity == Approx(0.8f));
        REQUIRE(handler.noteOffCount == 0);
    }

    SECTION("Velocity-0 noteOn dispatches onNoteOff instead") {
        TestEventList events;
        events.addNoteOn(64, 0.0f);

        FullHandler handler;
        Krate::Plugins::dispatchMidiEvents(&events, handler);

        REQUIRE(handler.noteOnCount == 0);
        REQUIRE(handler.noteOffCount == 1);
        REQUIRE(handler.lastNoteOffPitch == 64);
    }

    SECTION("NoteOff event dispatches onNoteOff with correct pitch") {
        TestEventList events;
        events.addNoteOff(72);

        FullHandler handler;
        Krate::Plugins::dispatchMidiEvents(&events, handler);

        REQUIRE(handler.noteOffCount == 1);
        REQUIRE(handler.lastNoteOffPitch == 72);
        REQUIRE(handler.noteOnCount == 0);
    }

    SECTION("Pitch bend event dispatches onPitchBend when handler supports it") {
        TestEventList events;
        events.addPitchBend(64, 0); // center

        FullHandler handler;
        Krate::Plugins::dispatchMidiEvents(&events, handler);

        REQUIRE(handler.pitchBendCount == 1);
        REQUIRE(handler.lastPitchBend == Approx(0.0f).margin(0.001f));
    }

    SECTION("Pitch bend max up") {
        TestEventList events;
        events.addPitchBend(127, 127);

        FullHandler handler;
        Krate::Plugins::dispatchMidiEvents(&events, handler);

        REQUIRE(handler.pitchBendCount == 1);
        REQUIRE(handler.lastPitchBend == Approx(1.0f).margin(0.001f));
    }

    SECTION("Pitch bend event NOT dispatched when handler lacks onPitchBend") {
        TestEventList events;
        events.addPitchBend(127, 127);

        NoPitchBendHandler handler;
        Krate::Plugins::dispatchMidiEvents(&events, handler);

        // No pitch bend count field -- just verify note counts are 0
        REQUIRE(handler.noteOnCount == 0);
        REQUIRE(handler.noteOffCount == 0);
    }

    SECTION("Multiple events dispatched in order") {
        TestEventList events;
        events.addNoteOn(60, 0.5f);
        events.addNoteOn(64, 0.7f);
        events.addNoteOff(60);

        FullHandler handler;
        Krate::Plugins::dispatchMidiEvents(&events, handler);

        REQUIRE(handler.noteOnCount == 2);
        REQUIRE(handler.noteOffCount == 1);
        REQUIRE(handler.lastNoteOnPitch == 64);
        REQUIRE(handler.lastNoteOffPitch == 60);
    }

    SECTION("Empty event list does not call any handler methods") {
        TestEventList events;

        FullHandler handler;
        Krate::Plugins::dispatchMidiEvents(&events, handler);

        REQUIRE(handler.noteOnCount == 0);
        REQUIRE(handler.noteOffCount == 0);
        REQUIRE(handler.pitchBendCount == 0);
    }
}

// ==============================================================================
// dispatchMidiEvent (single-event entry) - Helpers
// ==============================================================================

namespace {

/// One handler callback as recorded, with every argument it carried.
struct DispatchCall {
    enum class Kind : uint8_t { NoteOn, NoteOff, PitchBend, NoteExpression };
    Kind kind = Kind::NoteOn;
    int16_t pitch = 0;
    float velocity = 0.0f;
    int32_t noteId = 0;
    uint32_t typeId = 0;
    double value = 0.0;
    float bend = 0.0f;
    bool operator==(const DispatchCall&) const = default;
};

using CallLog = std::vector<DispatchCall>;

/// Same callbacks as FullHandler, recording every call in order.
struct RecordingFullHandler {
    CallLog calls;
    void onNoteOn(int16_t pitch, float velocity) {
        calls.push_back({.kind = DispatchCall::Kind::NoteOn, .pitch = pitch, .velocity = velocity});
    }
    void onNoteOff(int16_t pitch) {
        calls.push_back({.kind = DispatchCall::Kind::NoteOff, .pitch = pitch});
    }
    void onPitchBend(float bipolar) {
        calls.push_back({.kind = DispatchCall::Kind::PitchBend, .bend = bipolar});
    }
};

/// Same callbacks as NoPitchBendHandler, recording every call in order.
struct RecordingNoPitchBendHandler {
    CallLog calls;
    void onNoteOn(int16_t pitch, float velocity) {
        calls.push_back({.kind = DispatchCall::Kind::NoteOn, .pitch = pitch, .velocity = velocity});
    }
    void onNoteOff(int16_t pitch) {
        calls.push_back({.kind = DispatchCall::Kind::NoteOff, .pitch = pitch});
    }
};

/// The note-id overloads, note expression and pitch bend (Innexus / Ruinae shape).
struct RecordingNoteIdHandler {
    CallLog calls;
    void onNoteOn(int16_t pitch, float velocity, int32_t noteId) {
        calls.push_back({.kind = DispatchCall::Kind::NoteOn, .pitch = pitch,
                         .velocity = velocity, .noteId = noteId});
    }
    void onNoteOff(int16_t pitch, int32_t noteId) {
        calls.push_back({.kind = DispatchCall::Kind::NoteOff, .pitch = pitch, .noteId = noteId});
    }
    void onNoteExpression(int32_t noteId, uint32_t typeId, double value) {
        calls.push_back({.kind = DispatchCall::Kind::NoteExpression, .noteId = noteId,
                         .typeId = typeId, .value = value});
    }
    void onPitchBend(float bipolar) {
        calls.push_back({.kind = DispatchCall::Kind::PitchBend, .bend = bipolar});
    }
};

static_assert(Krate::Plugins::HasNoteIdCallbacks<RecordingNoteIdHandler>);
static_assert(Krate::Plugins::HasNoteIdNoteOff<RecordingNoteIdHandler>);
static_assert(Krate::Plugins::HasNoteExpression<RecordingNoteIdHandler>);
static_assert(!Krate::Plugins::HasNoteIdCallbacks<RecordingFullHandler>);
static_assert(!Krate::Plugins::HasPitchBend<RecordingNoPitchBendHandler>);

Steinberg::Vst::Event makeNoteOn(int16_t pitch, float velocity, int32_t noteId) {
    Steinberg::Vst::Event e{};
    e.type = Steinberg::Vst::Event::kNoteOnEvent;
    e.noteOn.pitch = pitch;
    e.noteOn.velocity = velocity;
    e.noteOn.noteId = noteId;
    return e;
}

Steinberg::Vst::Event makeNoteOff(int16_t pitch, int32_t noteId) {
    Steinberg::Vst::Event e{};
    e.type = Steinberg::Vst::Event::kNoteOffEvent;
    e.noteOff.pitch = pitch;
    e.noteOff.noteId = noteId;
    return e;
}

Steinberg::Vst::Event makeNoteExpression(int32_t noteId, uint32_t typeId, double value) {
    Steinberg::Vst::Event e{};
    e.type = Steinberg::Vst::Event::kNoteExpressionValueEvent;
    e.noteExpressionValue.noteId = noteId;
    e.noteExpressionValue.typeId = typeId;
    e.noteExpressionValue.value = value;
    return e;
}

Steinberg::Vst::Event makeLegacyCC(uint8_t controlNumber, int value, int value2) {
    Steinberg::Vst::Event e{};
    e.type = Steinberg::Vst::Event::kLegacyMIDICCOutEvent;
    e.midiCCOut.controlNumber = controlNumber;
    e.midiCCOut.value = static_cast<Steinberg::int8>(value);
    e.midiCCOut.value2 = static_cast<Steinberg::int8>(value2);
    return e;
}

Steinberg::Vst::Event makePitchBend(int msb, int lsb) {
    return makeLegacyCC(static_cast<uint8_t>(Steinberg::Vst::ControllerNumbers::kPitchBend),
                        msb, lsb);
}

struct NamedEvent {
    const char* name;
    Steinberg::Vst::Event event;
    size_t fullCalls;   // calls RecordingFullHandler receives
    size_t noPbCalls;   // calls RecordingNoPitchBendHandler receives
    size_t noteIdCalls; // calls RecordingNoteIdHandler receives
};

std::vector<NamedEvent> everyEventType() {
    Steinberg::Vst::Event unknown{};
    unknown.type = 999;
    return {
        {.name = "note-on", .event = makeNoteOn(60, 0.8f, 7),
         .fullCalls = 1, .noPbCalls = 1, .noteIdCalls = 1},
        {.name = "velocity-0 note-on", .event = makeNoteOn(64, 0.0f, 8),
         .fullCalls = 1, .noPbCalls = 1, .noteIdCalls = 1},
        {.name = "note-off", .event = makeNoteOff(72, 9),
         .fullCalls = 1, .noPbCalls = 1, .noteIdCalls = 1},
        {.name = "note expression", .event = makeNoteExpression(7, 3, 0.25),
         .fullCalls = 0, .noPbCalls = 0, .noteIdCalls = 1},
        {.name = "pitch bend min", .event = makePitchBend(0, 0),
         .fullCalls = 1, .noPbCalls = 0, .noteIdCalls = 1},
        {.name = "pitch bend centre", .event = makePitchBend(64, 0),
         .fullCalls = 1, .noPbCalls = 0, .noteIdCalls = 1},
        {.name = "pitch bend max", .event = makePitchBend(127, 127),
         .fullCalls = 1, .noPbCalls = 0, .noteIdCalls = 1},
        {.name = "unrelated legacy CC (mod wheel)", .event = makeLegacyCC(1, 100, 0),
         .fullCalls = 0, .noPbCalls = 0, .noteIdCalls = 0},
        {.name = "unknown event type", .event = unknown,
         .fullCalls = 0, .noPbCalls = 0, .noteIdCalls = 0},
    };
}

template <class Handler>
Handler throughSingleEntry(const std::vector<Steinberg::Vst::Event>& events) {
    Handler h;
    for (const auto& e : events)
        Krate::Plugins::dispatchMidiEvent(e, h);
    return h;
}

template <class Handler>
Handler throughListEntry(std::vector<Steinberg::Vst::Event> events) {
    TestEventList list;
    for (auto& e : events)
        list.addEvent(e);
    Handler h;
    Krate::Plugins::dispatchMidiEvents(&list, h);
    return h;
}

bool sameState(const FullHandler& a, const FullHandler& b) {
    return a.noteOnCount == b.noteOnCount && a.noteOffCount == b.noteOffCount &&
           a.pitchBendCount == b.pitchBendCount && a.lastNoteOnPitch == b.lastNoteOnPitch &&
           a.lastNoteOnVelocity == b.lastNoteOnVelocity &&
           a.lastNoteOffPitch == b.lastNoteOffPitch && a.lastPitchBend == b.lastPitchBend;
}

bool sameState(const NoPitchBendHandler& a, const NoPitchBendHandler& b) {
    return a.noteOnCount == b.noteOnCount && a.noteOffCount == b.noteOffCount &&
           a.lastNoteOnPitch == b.lastNoteOnPitch &&
           a.lastNoteOnVelocity == b.lastNoteOnVelocity &&
           a.lastNoteOffPitch == b.lastNoteOffPitch;
}

} // namespace

// ==============================================================================
// dispatchMidiEvent (single-event entry) - Tests
// ==============================================================================

TEST_CASE("dispatchMidiEvent single-event entry equals the list form",
          "[shared][midi][dispatcher]") {

    SECTION("Each event type: one event through dispatchMidiEvent equals a one-event list") {
        for (const auto& ne : everyEventType()) {
            INFO(ne.name);
            const std::vector<Steinberg::Vst::Event> one{ne.event};

            const auto fullSingle = throughSingleEntry<RecordingFullHandler>(one);
            const auto fullList = throughListEntry<RecordingFullHandler>(one);
            REQUIRE(fullSingle.calls.size() == ne.fullCalls);
            REQUIRE(fullSingle.calls == fullList.calls);

            const auto noPbSingle = throughSingleEntry<RecordingNoPitchBendHandler>(one);
            const auto noPbList = throughListEntry<RecordingNoPitchBendHandler>(one);
            REQUIRE(noPbSingle.calls.size() == ne.noPbCalls);
            REQUIRE(noPbSingle.calls == noPbList.calls);

            const auto idSingle = throughSingleEntry<RecordingNoteIdHandler>(one);
            const auto idList = throughListEntry<RecordingNoteIdHandler>(one);
            REQUIRE(idSingle.calls.size() == ne.noteIdCalls);
            REQUIRE(idSingle.calls == idList.calls);

            REQUIRE(sameState(throughSingleEntry<FullHandler>(one),
                              throughListEntry<FullHandler>(one)));
            REQUIRE(sameState(throughSingleEntry<NoPitchBendHandler>(one),
                              throughListEntry<NoPitchBendHandler>(one)));
        }
    }

    SECTION("Single-event entry keeps today's conventions") {
        const std::vector<Steinberg::Vst::Event> vel0{makeNoteOn(64, 0.0f, 8)};
        const auto id = throughSingleEntry<RecordingNoteIdHandler>(vel0);
        REQUIRE(id.calls.size() == 1);
        REQUIRE(id.calls[0].kind == DispatchCall::Kind::NoteOff);
        REQUIRE(id.calls[0].pitch == 64);
        REQUIRE(id.calls[0].noteId == 8);

        const std::vector<Steinberg::Vst::Event> bendMax{makePitchBend(127, 127)};
        const auto full = throughSingleEntry<RecordingFullHandler>(bendMax);
        REQUIRE(full.calls.size() == 1);
        REQUIRE(full.calls[0].bend == Approx(1.0f).margin(0.001f));

        const std::vector<Steinberg::Vst::Event> expr{makeNoteExpression(7, 3, 0.25)};
        const auto ex = throughSingleEntry<RecordingNoteIdHandler>(expr);
        REQUIRE(ex.calls.size() == 1);
        REQUIRE(ex.calls[0].noteId == 7);
        REQUIRE(ex.calls[0].typeId == 3u);
        REQUIRE(ex.calls[0].value == Approx(0.25));
    }

    SECTION("A mixed list through dispatchMidiEvents equals its events one by one, in order") {
        std::vector<Steinberg::Vst::Event> mixed;
        size_t fullTotal = 0;
        size_t noPbTotal = 0;
        size_t noteIdTotal = 0;
        for (int round = 0; round < 2; ++round) {
            for (const auto& ne : everyEventType()) {
                mixed.push_back(ne.event);
                fullTotal += ne.fullCalls;
                noPbTotal += ne.noPbCalls;
                noteIdTotal += ne.noteIdCalls;
            }
        }
        mixed.push_back(makeNoteOn(48, 0.3f, 11));
        mixed.push_back(makeNoteOff(48, 11));
        fullTotal += 2;
        noPbTotal += 2;
        noteIdTotal += 2;

        const auto fullList = throughListEntry<RecordingFullHandler>(mixed);
        REQUIRE(fullList.calls.size() == fullTotal);
        REQUIRE(throughSingleEntry<RecordingFullHandler>(mixed).calls == fullList.calls);

        const auto noPbList = throughListEntry<RecordingNoPitchBendHandler>(mixed);
        REQUIRE(noPbList.calls.size() == noPbTotal);
        REQUIRE(throughSingleEntry<RecordingNoPitchBendHandler>(mixed).calls == noPbList.calls);

        const auto idList = throughListEntry<RecordingNoteIdHandler>(mixed);
        REQUIRE(idList.calls.size() == noteIdTotal);
        REQUIRE(throughSingleEntry<RecordingNoteIdHandler>(mixed).calls == idList.calls);

        REQUIRE(sameState(throughSingleEntry<FullHandler>(mixed),
                          throughListEntry<FullHandler>(mixed)));
        REQUIRE(sameState(throughSingleEntry<NoPitchBendHandler>(mixed),
                          throughListEntry<NoPitchBendHandler>(mixed)));
    }
}

}} // namespace KRATE_UNITY_ID
