// ==============================================================================
// The playhead parameters name the step that sounds (Gradus audit GRA-053)
// ==============================================================================
// process() publishes one playhead per lane as step / 32, and the editor lights
// that cell in the lanes and in the ring. The engine reads a lane's step and then
// moves the lane on in the same sample, so a lane's own position names the next
// step for as long as a step sounds.
//
// Each step plays a pitch of its own, so the note that sounds tells the step.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "vst_param_changes.h"
#include "vst_event_list.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Gradus;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int32 kBlockSize = 250;
constexpr int kBlocks = 10 * 24;  // ten 1/16 steps of 6000 samples
constexpr int kLaneLength = 4;

/// The host's side of outputParameterChanges: the last value of each parameter.
class PlayheadQueue final : public IParamValueQueue {
public:
    explicit PlayheadQueue(ParamID id) : id_(id) {}
    [[nodiscard]] ParamValue value() const { return value_; }

    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    ParamID PLUGIN_API getParameterId() override { return id_; }
    int32 PLUGIN_API getPointCount() override { return 1; }
    tresult PLUGIN_API getPoint(int32, int32& sampleOffset, ParamValue& value) override
    {
        sampleOffset = 0;
        value = value_;
        return kResultTrue;
    }
    tresult PLUGIN_API addPoint(int32, ParamValue value, int32& index) override
    {
        value_ = value;
        index = 0;
        return kResultTrue;
    }

private:
    ParamID id_;
    ParamValue value_ = -1.0;
};

class PlayheadSink final : public IParameterChanges {
public:
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    int32 PLUGIN_API getParameterCount() override { return static_cast<int32>(queues_.size()); }
    IParamValueQueue* PLUGIN_API getParameterData(int32) override { return nullptr; }
    IParamValueQueue* PLUGIN_API addParameterData(const ParamID& id, int32& index) override
    {
        index = 0;
        return &queues_.try_emplace(id, id).first->second;
    }

    /// The step a playhead names, or -1 when the processor did not publish it.
    [[nodiscard]] int stepOf(ParamID id) const
    {
        const auto it = queues_.find(id);
        return it == queues_.end() ? -1 : static_cast<int>(std::lround(it->second.value() * 32.0));
    }

private:
    std::map<ParamID, PlayheadQueue> queues_;
};

using Playhead = std::pair<ParamID, std::string>;

/// Plays key 60 for ten steps whose pitches are 60, 61, 62, 63, 60, ... and compares every playhead with the step
/// of the last note, in the block of its NoteOn and in every block until the next one.
void checkPlayheads(Krate::Test::ParameterChanges& params, const std::vector<Playhead>& playheads)
{
    auto proc = std::make_unique<Gradus::Processor>();
    proc->initialize(nullptr);
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.sampleRate = kSampleRate;
    setup.maxSamplesPerBlock = kBlockSize;
    proc->setupProcessing(setup);
    proc->setActive(static_cast<TBool>(true));

    std::vector<float> outL(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlockSize), 0.0f);
    float* channels[2] = {outL.data(), outR.data()};
    AudioBusBuffers outputBus{};
    outputBus.numChannels = 2;
    outputBus.channelBuffers32 = channels;

    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    PlayheadSink sink;

    ProcessContext ctx{};
    ctx.state = ProcessContext::kPlaying | ProcessContext::kTempoValid;
    ctx.tempo = 120.0;
    ctx.sampleRate = kSampleRate;

    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kBlockSize;
    data.numOutputs = 1;
    data.outputs = &outputBus;
    data.inputParameterChanges = &params;
    data.outputParameterChanges = &sink;
    data.inputEvents = &inEvents;
    data.outputEvents = &outEvents;
    data.processContext = &ctx;

    inEvents.addNoteOn(60, 0.8f);

    int soundingStep = -1;
    int notes = 0;
    std::map<std::string, std::string> shown;  // per lane: "sounding > shown" of every NoteOn block
    std::map<std::string, int> wrongBlocks;
    for (int b = 0; b < kBlocks; ++b) {
        outEvents.clear();
        proc->process(data);
        inEvents.clear();
        params.clear();
        ctx.projectTimeSamples += kBlockSize;

        bool struck = false;
        for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultTrue || e.type != Event::kNoteOnEvent) continue;
            soundingStep = e.noteOn.pitch - 60;
            struck = true;
            ++notes;
        }
        if (soundingStep < 0) continue;
        for (const auto& [id, name] : playheads) {
            const int step = sink.stepOf(id);
            if (step != soundingStep) ++wrongBlocks[name];
            if (struck) shown[name] += std::to_string(soundingStep) + " > " + std::to_string(step) + "  ";
        }
    }
    proc->setActive(static_cast<TBool>(false));
    proc->terminate();

    REQUIRE(notes == 10);
    for (const auto& [id, name] : playheads) {
        INFO(name << " lane, step that sounds > step the playhead shows: " << shown[name]);
        CHECK(wrongBlocks[name] == 0);
    }
}

double lengthNorm(int length)
{
    return static_cast<double>(length - 1) / 31.0;
}

}  // namespace

TEST_CASE("The playhead parameter names the step that sounds", "[processor][gradus][playhead]")
{
    Krate::Test::ParameterChanges params;
    params.add(kArpTempoSyncId, 1.0);
    params.add(kArpNoteValueId, 7.0 / 29.0);  // 1/16

    SECTION("Live: a pitch lane 0, 1, 2, 3, every other lane four steps long too") {
        params.add(kArpSourceModeId, 0.0);
        for (int i = 0; i < kLaneLength; ++i) {
            params.add(static_cast<ParamID>(kArpPitchLaneStep0Id + i), (24.0 + i) / 48.0);
        }
        for (const ParamID id : {kArpVelocityLaneLengthId, kArpGateLaneLengthId, kArpPitchLaneLengthId,
                                 kArpModifierLaneLengthId, kArpRatchetLaneLengthId, kArpConditionLaneLengthId,
                                 kArpChordLaneLengthId, kArpInversionLaneLengthId, kArpMidiDelayLaneLengthId}) {
            params.add(id, lengthNorm(kLaneLength));
        }
        checkPlayheads(params, {{kArpPitchPlayheadId, "pitch"},
                                {kArpVelocityPlayheadId, "velocity"},
                                {kArpGatePlayheadId, "gate"},
                                {kArpModifierPlayheadId, "modifier"},
                                {kArpRatchetPlayheadId, "ratchet"},
                                {kArpConditionPlayheadId, "condition"},
                                {kArpChordPlayheadId, "chord"},
                                {kArpInversionPlayheadId, "inversion"},
                                {kArpMidiDelayPlayheadId, "MIDI delay"}});
    }

    SECTION("Sequencer: a pattern 60, 61, 62, 63") {
        params.add(kArpSourceModeId, 1.0);
        params.add(kArpSequencerNoteLaneLengthId, lengthNorm(kLaneLength));
        for (int i = 0; i < kLaneLength; ++i) {
            params.add(static_cast<ParamID>(kArpSequencerNoteLaneStep0Id + i), (60.0 + i) / 127.0);
            params.add(static_cast<ParamID>(kArpSequencerNoteLaneRestStep0Id + i), 0.0);
        }
        checkPlayheads(params, {{kArpSequencerNoteLanePlayheadId, "sequencer note"}});
    }
}

}} // namespace KRATE_UNITY_ID
