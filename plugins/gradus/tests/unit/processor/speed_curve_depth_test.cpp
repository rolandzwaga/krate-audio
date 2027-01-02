// ==============================================================================
// Automated Speed Curve Depth reaches the engine (Gradus audit T2.12, GRA-043)
// ==============================================================================
// The Speed Curve Depth of the lanes 0 to 7 (parameters 3500-3507) got to the arp only through a state load or the
// editor's SpeedCurveTable message. Host automation and a hardware knob changed the stored value and nothing else,
// until the project was loaded again. The reference here is that reload: a state saved with the same depth.
//
// The MIDI Delay lane (3706) and the Sequencer Note lane (3810) had a depth but no curve for it to act on (T4.1, GRA-044).
// ==============================================================================

#include "controller/controller.h"
#include "parameters/arpeggiator_params.h"
#include "parameters/component_state.h"
#include "parameters/speed_curve_message.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "ui/speed_curve_presets.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "vst_event_list.h"
#include "vst_param_changes.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr int32 kBlock = 512;
constexpr size_t kLanes = 10;
constexpr size_t kDelayLane = 8;
constexpr size_t kSequencerLane = 9;
// Parameter and engine order
constexpr std::array<const char*, kLanes> kLaneNames{"Velocity",  "Gate",  "Pitch",     "Modifier",   "Ratchet",
                                                     "Condition", "Chord", "Inversion", "MIDI Delay", "Sequencer Note"};

ParamID depthId(size_t lane)
{
    if (lane == kDelayLane) return Gradus::kArpMidiDelayLaneSpeedCurveDepthId;
    if (lane == kSequencerLane) return Gradus::kArpSequencerNoteLaneSpeedCurveDepthId;
    return static_cast<ParamID>(Gradus::kArpVelocityLaneSpeedCurveDepthId + lane);
}

Gradus::SpeedCurveData sineCurve()
{
    Gradus::SpeedCurveData curve;
    curve.enabled = true;
    curve.presetIndex = static_cast<int>(Gradus::SpeedCurvePreset::Sine);
    curve.points = Gradus::generateSinePreset();
    return curve;
}

IPtr<MemoryStream> streamOf(std::vector<char> bytes)  // by value: write() takes no const
{
    auto stream = owned(new MemoryStream());
    REQUIRE(stream->write(bytes.data(), static_cast<int32>(bytes.size()), nullptr) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    return stream;
}

std::vector<char> bytesOf(MemoryStream& stream)
{
    return {stream.getData(), stream.getData() + stream.getSize()};
}

/// Step i of the MIDI Delay lane echoes its note once, i + 1 semitones up. The lane runs at `speed`.
void fillDelayLane(Gradus::ArpeggiatorParams& p, int steps, float speed)
{
    p.midiDelayLaneLength.store(steps);
    p.midiDelayLaneSpeed.store(speed);
    for (size_t i = 0; i < static_cast<size_t>(steps); ++i) {
        p.midiDelayActiveSteps[i].store(1);
        p.midiDelayTimeModeSteps[i].store(0);  // Free: about 110 ms
        p.midiDelayTimeSteps[i].store(0.05f);
        p.midiDelayFeedbackSteps[i].store(1);
        p.midiDelayVelDecaySteps[i].store(0.0f);
        p.midiDelayPitchShiftSteps[i].store(static_cast<int>(i) + 1);
    }
}

/// Source = Sequencer, step i of the Sequencer Note lane plays i + 1 semitones above C4. The lane runs at `speed`.
void fillSequencerLane(Gradus::ArpeggiatorParams& p, int steps, float speed)
{
    p.sourceMode.store(1);
    p.seqNoteLaneLength.store(steps);
    p.seqNoteLaneSpeed.store(speed);
    for (size_t i = 0; i < static_cast<size_t>(steps); ++i) {
        p.seqNoteLanePitches[i].store(61 + static_cast<int>(i));
        p.seqNoteLaneRestFlags[i].store(0);
    }
}

/// 1/16 notes, every step of `lane` audible in the notes, its speed curve (a sine) on or off at `depth`.
IPtr<MemoryStream> stateWith(size_t lane, bool curveOn, float depth)
{
    Gradus::ArpeggiatorParams p;
    Gradus::makeFreshArpState(p);
    p.noteValue.store(7);  // 1/16
    constexpr int kSteps = 8;
    p.velocityLaneLength.store(kSteps);
    p.gateLaneLength.store(kSteps);
    p.pitchLaneLength.store(kSteps);
    p.modifierLaneLength.store(kSteps);
    p.ratchetLaneLength.store(kSteps);
    p.conditionLaneLength.store(kSteps);
    p.chordLaneLength.store(lane == 6 || lane == 7 ? kSteps : 1);
    p.inversionLaneLength.store(kSteps);
    for (size_t i = 0; i < static_cast<size_t>(kSteps); ++i) {
        const int step = static_cast<int>(i);
        const bool every3rd = i % 3 == 1;
        if (lane == 0) p.velocityLaneSteps[i].store(0.2f + 0.1f * static_cast<float>(i));
        if (lane == 1) p.gateLaneSteps[i].store(0.2f + 0.1f * static_cast<float>(i));
        if (lane == 2) p.pitchLaneSteps[i].store(step);
        if (lane == 3) p.modifierLaneSteps[i].store(every3rd ? 0 : static_cast<int>(Krate::DSP::kStepActive));
        if (lane == 4) p.ratchetLaneSteps[i].store(1 + step % 4);
        if (lane == 5) {
            p.conditionLaneSteps[i].store(static_cast<int>(every3rd ? Krate::DSP::TrigCondition::Fill
                                                                    : Krate::DSP::TrigCondition::Always));
        }
        if (lane == 6) p.chordLaneSteps[i].store(step % 5);
        if (lane == 7) {
            p.chordLaneSteps[i].store(1);
            p.inversionLaneSteps[i].store(step % 3);
        }
    }
    if (lane == kDelayLane) fillDelayLane(p, kSteps, 1.0f);
    if (lane == kSequencerLane) fillSequencerLane(p, kSteps, 1.0f);
    const std::array<std::atomic<float>*, kLanes> depths{
        &p.velocityLaneSpeedCurveDepth,  &p.gateLaneSpeedCurveDepth,    &p.pitchLaneSpeedCurveDepth,
        &p.modifierLaneSpeedCurveDepth,  &p.ratchetLaneSpeedCurveDepth, &p.conditionLaneSpeedCurveDepth,
        &p.chordLaneSpeedCurveDepth,     &p.inversionLaneSpeedCurveDepth,
        &p.midiDelayLaneSpeedCurveDepth, &p.seqNoteLaneSpeedCurveDepth};
    depths[lane]->store(depth);
    if (curveOn) {
        REQUIRE(lane < p.speedCurves.size());
        p.speedCurves[lane] = sineCurve();
    }

    auto stream = owned(new MemoryStream());
    REQUIRE(Gradus::writeComponentState(p, stream) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    return stream;
}

struct NoteEvent {
    bool on = false;
    int pitch = 0;
    long velocity = 0;  ///< of a NoteOn, 0 to 127
    int64_t at = 0;
};

/// What a processor is given before the music starts, in this order.
struct Session {
    std::vector<IPtr<MemoryStream>> states;  ///< loaded one after the other
    IMessage* message = nullptr;
    IParameterChanges* changes = nullptr;
    int64_t samples = int64_t{32} * 5513;  ///< 32 steps of 1/16 at 120 BPM
    std::vector<char>* savedAs = nullptr;  ///< getState at the end
};

/// Sets a processor up as `session` says, then starts the transport and holds C4: every note event.
std::vector<NoteEvent> playedEvents(const Session& session)
{
    auto proc = std::make_unique<Gradus::Processor>();
    REQUIRE(proc->initialize(nullptr) == kResultOk);
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.sampleRate = 44100.0;
    setup.maxSamplesPerBlock = kBlock;
    REQUIRE(proc->setupProcessing(setup) == kResultOk);
    REQUIRE(proc->setActive(static_cast<TBool>(true)) == kResultOk);
    for (const auto& state : session.states) {
        state->seek(0, IBStream::kIBSeekSet, nullptr);
        REQUIRE(proc->setState(state) == kResultOk);
    }

    std::vector<float> left(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> right(static_cast<size_t>(kBlock), 0.0f);
    std::array<float*, 2> channels{left.data(), right.data()};
    AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = channels.data();
    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    std::vector<NoteEvent> notes;
    int64_t position = 0;
    ProcessContext transport{};
    transport.sampleRate = 44100.0;
    transport.tempo = 120.0;
    transport.state = ProcessContext::kTempoValid;
    const auto process = [&](IParameterChanges* blockChanges) {
        outEvents.clear();
        ProcessData data{};
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlock;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputParameterChanges = blockChanges;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &transport;
        transport.projectTimeSamples = position;
        proc->process(data);
        inEvents.clear();
        for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultOk) continue;
            const int64_t at = position + e.sampleOffset;
            if (e.type == Event::kNoteOnEvent) {
                notes.push_back({.on = true,
                                 .pitch = e.noteOn.pitch,
                                 .velocity = std::lround(e.noteOn.velocity * 127.0f),
                                 .at = at});
            } else if (e.type == Event::kNoteOffEvent) {
                notes.push_back({.on = false, .pitch = e.noteOff.pitch, .velocity = 0, .at = at});
            }
        }
        position += kBlock;
    };

    // No key yet and the transport stopped: the lanes stand at their first step while the values arrive.
    process(nullptr);
    if (session.message != nullptr) CHECK(proc->notify(session.message) == kResultOk);
    process(session.changes);
    for (int i = 0; i < 8; ++i) process(nullptr);

    transport.state |= ProcessContext::kPlaying;
    inEvents.addNoteOn(60, 1.0f);
    for (int64_t i = 0; i < session.samples / kBlock; ++i) process(nullptr);

    if (session.savedAs != nullptr) {
        MemoryStream saved;
        REQUIRE(proc->getState(&saved) == kResultOk);
        *session.savedAs = bytesOf(saved);
    }

    proc->setActive(static_cast<TBool>(false));
    proc->terminate();
    return notes;
}

/// The events of playedEvents as text.
std::vector<std::string> playedNotes(const Session& session)
{
    std::vector<std::string> notes;
    for (const NoteEvent& e : playedEvents(session)) {
        notes.push_back((e.on ? "on " : "off ") + std::to_string(e.pitch)
                        + (e.on ? " velocity " + std::to_string(e.velocity) : "") + " at " + std::to_string(e.at));
    }
    return notes;
}

std::vector<std::string> playedNotes(const IPtr<MemoryStream>& state, IParameterChanges* changes = nullptr,
                                     IMessage* message = nullptr)
{
    return playedNotes(Session{.states = {state}, .message = message, .changes = changes});
}

/// The first event in which the two lists differ, or "none".
std::string firstDifference(const std::vector<std::string>& got, const std::vector<std::string>& expected)
{
    for (size_t i = 0; i < got.size() || i < expected.size(); ++i) {
        const std::string a = i < got.size() ? got[i] : "<none>";
        const std::string b = i < expected.size() ? expected[i] : "<none>";
        if (a == b) continue;
        std::ostringstream s;
        s << "event " << i << ": played \"" << a << "\", expected \"" << b << "\"";
        return s.str();
    }
    return "none";
}

}  // namespace

TEST_CASE("Gradus: an automated Speed Curve Depth changes the pattern", "[gradus][processor][speedcurve]")
{
    for (size_t lane = 0; lane < kDelayLane; ++lane) {
        INFO("lane " << kLaneNames[lane]);
        const auto flat = playedNotes(stateWith(lane, true, 0.0f));
        const auto curved = playedNotes(stateWith(lane, true, 1.0f));
        REQUIRE(flat.size() > 20);
        REQUIRE(flat != curved);

        Krate::Test::ParameterChanges up;
        up.add(depthId(lane), 1.0);
        const auto automatedUp = playedNotes(stateWith(lane, true, 0.0f), &up);
        {
            INFO("depth 0 -> 100 % against the state saved with 100 %");
            CHECK(firstDifference(automatedUp, curved) == "none");
        }

        Krate::Test::ParameterChanges down;
        down.add(depthId(lane), 0.0);
        const auto automatedDown = playedNotes(stateWith(lane, true, 1.0f), &down);
        {
            INFO("depth 100 -> 0 % against the state saved with 0 %");
            CHECK(firstDifference(automatedDown, flat) == "none");
        }

        // The editor's message carries the depth too. It stays when other parameters are pushed after it.
        const auto message = owned(new HostMessage());
        REQUIRE(Gradus::fillSpeedCurveTableMessage(*message, lane, sineCurve(), 1.0f));
        Krate::Test::ParameterChanges other;
        other.add(Gradus::kArpTransposeId, 0.5);  // its default, no transposition
        const auto edited = playedNotes(stateWith(lane, false, 0.0f), &other, message);
        {
            INFO("curve and depth from the editor against the state saved with them");
            CHECK(firstDifference(edited, curved) == "none");
        }
    }
}

// Gradus audit GRA-044: a depth that the user sees and can automate acts on a curve, on all ten lanes.
TEST_CASE("Gradus: every visible Speed Curve Depth can change the notes", "[gradus][processor][speedcurve]")
{
    const auto controller = Steinberg::owned(static_cast<EditControllerEx1*>(new Gradus::Controller()));
    REQUIRE(controller->initialize(nullptr) == kResultOk);
    const auto visible = [&controller](ParamID id) {
        for (int32 i = 0; i < controller->getParameterCount(); ++i) {
            ParameterInfo info{};
            if (controller->getParameterInfo(i, info) == kResultOk && info.id == id) {
                return (info.flags & ParameterInfo::kIsHidden) == 0;
            }
        }
        return false;
    };

    for (size_t lane = 0; lane < kLanes; ++lane) {
        INFO("lane " << kLaneNames[lane]);
        CHECK(visible(depthId(lane)));  // ruling T4.1 (a): a curve on both lanes, neither depth goes

        const auto state = stateWith(lane, false, 0.0f);
        const auto straight = playedNotes(state);
        REQUIRE(straight.size() > 20);
        const auto noDepth = owned(new HostMessage());
        REQUIRE(Gradus::fillSpeedCurveTableMessage(*noDepth, lane, sineCurve(), 0.0f));
        const auto fullDepth = owned(new HostMessage());
        REQUIRE(Gradus::fillSpeedCurveTableMessage(*fullDepth, lane, sineCurve(), 1.0f));

        const auto flat = playedNotes(state, nullptr, noDepth);
        const auto curved = playedNotes(state, nullptr, fullDepth);
        {
            INFO("a curve at depth 0 against no curve");
            CHECK(firstDifference(flat, straight) == "none");
        }
        CHECK(curved != flat);

        Krate::Test::ParameterChanges up;
        up.add(depthId(lane), 1.0);
        const auto automated = playedNotes(state, &up, noDepth);
        CHECK(automated != flat);
        {
            INFO("the curve's depth automated to 100 % against the curve sent at 100 %");
            CHECK(firstDifference(automated, curved) == "none");
        }
    }
    controller->terminate();
}

TEST_CASE("Gradus: a speed curve on the MIDI Delay or Sequencer Note lane keeps the lane's mean speed",
          "[gradus][processor][speedcurve]")
{
    constexpr int kSteps = 16;
    constexpr double kStepSamples = 44100.0 * 60.0 / 120.0 / 16.0;  // 1/64 at 120 BPM
    constexpr size_t kArpSteps = 1600;
    constexpr size_t kLast = 1536;  // a whole number of loops at every speed below

    for (const size_t lane : {kDelayLane, kSequencerLane}) {
        for (const float speed : {0.25f, 1.0f, 4.0f}) {
            INFO("lane " << kLaneNames[lane] << ", speed " << speed << "x");
            Gradus::ArpeggiatorParams p;
            Gradus::makeFreshArpState(p);
            p.noteValue.store(1);  // 1/64
            if (lane == kDelayLane) fillDelayLane(p, kSteps, speed);
            if (lane == kSequencerLane) fillSequencerLane(p, kSteps, speed);
            const auto state = owned(new MemoryStream());
            REQUIRE(Gradus::writeComponentState(p, state) == kResultOk);

            // The lane step behind each arp step: the echo or the note that it chose
            const auto laneSteps = [&](IMessage* message) {
                std::vector<int> steps;
                const auto samples = static_cast<int64_t>(static_cast<double>(kArpSteps + 8) * kStepSamples);
                for (const NoteEvent& e : playedEvents({.states = {state}, .message = message, .samples = samples})) {
                    if (e.on && e.pitch > 60) steps.push_back(e.pitch - 61);
                }
                return steps;
            };
            const auto message = owned(new HostMessage());
            REQUIRE(Gradus::fillSpeedCurveTableMessage(*message, lane, sineCurve(), 1.0f));
            const auto straight = laneSteps(nullptr);
            const auto curved = laneSteps(message);
            REQUIRE(straight.size() > kLast);
            REQUIRE(curved.size() > kLast);

            CHECK(!std::equal(curved.begin(), curved.begin() + kLast, straight.begin()));
            int moved = 0;
            for (size_t k = 1; k <= kLast; ++k) moved += (curved[k] + kSteps - curved[k - 1]) % kSteps;
            CHECK(static_cast<double>(moved) / static_cast<double>(kLast)
                  == Catch::Approx(static_cast<double>(speed)).margin(0.02 * static_cast<double>(speed)));
        }
    }
}

TEST_CASE("Gradus: the speed curves of the MIDI Delay and Sequencer Note lanes are saved with the project",
          "[gradus][processor][state][speedcurve]")
{
    // The released layout (state version 3) with eight curves of two points. What it holds keeps its place.
    constexpr size_t kReleasedSize = 3336;
    constexpr size_t kVersionSize = 4;

    for (const size_t lane : {kDelayLane, kSequencerLane}) {
        INFO("lane " << kLaneNames[lane]);
        const auto state = stateWith(lane, false, 1.0f);
        const auto straight = playedNotes(state);
        REQUIRE(straight.size() > 20);

        const auto message = owned(new HostMessage());
        REQUIRE(Gradus::fillSpeedCurveTableMessage(*message, lane, sineCurve(), 1.0f));
        std::vector<char> saved;
        const auto edited = playedNotes(Session{.states = {state}, .message = message, .savedAs = &saved});
        CHECK(edited != straight);

        const auto reloaded = playedNotes(streamOf(saved));
        CHECK(reloaded != straight);
        {
            INFO("the saved project against the session that saved it");
            CHECK(firstDifference(reloaded, edited) == "none");
        }

        // A project of an older version has no such curve: it plays straight, also when it is loaded over a curve.
        std::vector<char> older = bytesOf(*state);
        REQUIRE(older.size() >= kReleasedSize);
        REQUIRE(saved.size() >= kReleasedSize);
        CHECK(std::equal(saved.begin() + kVersionSize, saved.begin() + kReleasedSize, older.begin() + kVersionSize));
        older.resize(kReleasedSize);
        older[0] = 3;
        {
            INFO("an older project loaded over the curve");
            CHECK(firstDifference(playedNotes(Session{.states = {streamOf(saved), streamOf(older)}}), straight) == "none");
        }
    }
}

}} // namespace KRATE_UNITY_ID
