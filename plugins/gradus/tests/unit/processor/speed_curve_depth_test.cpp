// ==============================================================================
// Automated Speed Curve Depth reaches the engine (Gradus audit T2.12, GRA-043)
// ==============================================================================
// The Speed Curve Depth of the lanes 0 to 7 (parameters 3500-3507) got to the arp only through a state load or the
// editor's SpeedCurveTable message. Host automation and a hardware knob changed the stored value and nothing else,
// until the project was loaded again. The reference here is that reload: a state saved with the same depth.
// ==============================================================================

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

#include <catch2/catch_test_macros.hpp>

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
constexpr size_t kLanes = 8;
// Parameter and engine order
constexpr std::array<const char*, kLanes> kLaneNames{"Velocity",  "Gate",      "Pitch", "Modifier",
                                                     "Ratchet", "Condition", "Chord", "Inversion"};

ParamID depthId(size_t lane)
{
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
    p.chordLaneLength.store(lane >= 6 ? kSteps : 1);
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
    const std::array<std::atomic<float>*, kLanes> depths{
        &p.velocityLaneSpeedCurveDepth, &p.gateLaneSpeedCurveDepth,    &p.pitchLaneSpeedCurveDepth,
        &p.modifierLaneSpeedCurveDepth, &p.ratchetLaneSpeedCurveDepth, &p.conditionLaneSpeedCurveDepth,
        &p.chordLaneSpeedCurveDepth,    &p.inversionLaneSpeedCurveDepth};
    depths[lane]->store(depth);
    if (curveOn) p.speedCurves[lane] = sineCurve();

    auto stream = owned(new MemoryStream());
    REQUIRE(Gradus::writeComponentState(p, stream) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    return stream;
}

/// Loads `state`, hands over `message` and `changes` if there are any, then holds C4 for 32 steps: every note event.
std::vector<std::string> playedNotes(const IPtr<MemoryStream>& state, IParameterChanges* changes = nullptr,
                                     IMessage* message = nullptr)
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
    REQUIRE(proc->setState(state) == kResultOk);

    std::vector<float> left(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> right(static_cast<size_t>(kBlock), 0.0f);
    std::array<float*, 2> channels{left.data(), right.data()};
    AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = channels.data();
    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    std::vector<std::string> notes;
    int64_t position = 0;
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
        proc->process(data);
        inEvents.clear();
        for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultOk) continue;
            const std::string at = " at " + std::to_string(position + e.sampleOffset);
            if (e.type == Event::kNoteOnEvent) {
                notes.push_back("on " + std::to_string(e.noteOn.pitch) + " velocity "
                                + std::to_string(std::lround(e.noteOn.velocity * 127.0f)) + at);
            } else if (e.type == Event::kNoteOffEvent) {
                notes.push_back("off " + std::to_string(e.noteOff.pitch) + at);
            }
        }
        position += kBlock;
    };

    // No key yet: the lanes stand at their first step while the values arrive.
    process(nullptr);
    if (message != nullptr) REQUIRE(proc->notify(message) == kResultOk);
    process(changes);
    for (int i = 0; i < 8; ++i) process(nullptr);

    inEvents.addNoteOn(60, 1.0f);
    for (int i = 0; i < 32 * 5513 / kBlock; ++i) process(nullptr);

    proc->setActive(static_cast<TBool>(false));
    proc->terminate();
    return notes;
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
    for (size_t lane = 0; lane < kLanes; ++lane) {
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

}} // namespace KRATE_UNITY_ID
