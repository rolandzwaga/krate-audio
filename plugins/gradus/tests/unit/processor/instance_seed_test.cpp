// ==============================================================================
// Each instance makes its own random choices (Gradus audit GRA-066)
// ==============================================================================
// Every random generator of the arp started from the same constant in every instance, so two Gradus tracks with
// 50 % Probability played and rested on the same steps. Ruling (2027-01-01): a new instance gets its own seed, saved
// with the project; projects from before sound as they did. A preset does not carry the seed into the instance that
// loads it. The Spice pattern before the first Dice stays the same in every instance (ruling on GRA-073).
//
// The instances come from Processor::createInstance, as the host makes them.

#include "parameters/arpeggiator_params.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include "preset/preset_state_transport.h"

#include <krate/dsp/core/random.h>

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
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
using namespace Gradus;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int32 kBlockSize = 480;
constexpr int64_t kStepSamples = 960;  // the free rate at its maximum, 50 Hz
constexpr size_t kSteps = 256;

struct Note {
    int64_t sample;
    int pitch;
    int velocity;
    bool operator==(const Note&) const = default;
};

/// What an instance is asked to play: parameters on top of the free rate of 50 Hz, and the held keys.
struct Setting {
    std::vector<std::pair<ParamID, double>> params;
    std::vector<int16> keys{60};
    bool dice = false;  ///< Dice pressed at the start
};

const Setting kHalfProbability{
    .params = {{kArpConditionLaneLengthId, 0.0}, {kArpConditionLaneStep0Id, 3.0 / 17.0}}};

std::vector<char> bytesOf(MemoryStream& stream)
{
    return {stream.getData(), stream.getData() + stream.getSize()};
}

/// Where two saved states part, "same" when they are equal.
std::string difference(const std::vector<char>& a, const std::vector<char>& b)
{
    if (a == b) return "same";
    const size_t n = std::min(a.size(), b.size());
    size_t at = 0;
    while (at < n && a[at] == b[at]) ++at;
    return std::to_string(a.size()) + " and " + std::to_string(b.size()) + " bytes, different from byte " +
           std::to_string(at) + " on";
}

/// Where two performances part, "same" when they are equal.
std::string difference(const std::vector<Note>& a, const std::vector<Note>& b)
{
    if (a == b) return "same";
    size_t at = 0;
    while (at < a.size() && at < b.size() && a[at] == b[at]) ++at;
    const auto told = [at](const std::vector<Note>& events) {
        if (at >= events.size()) return std::string("nothing");
        const Note& n = events[at];
        return std::to_string(n.pitch) + " velocity " + std::to_string(n.velocity) + " at sample " +
               std::to_string(n.sample);
    };
    return std::to_string(a.size()) + " and " + std::to_string(b.size()) + " events, event " + std::to_string(at) +
           " is " + told(a) + " and " + told(b);
}

class Instance {
public:
    Instance()
        : unknown_(owned(Processor::createInstance(nullptr))), component_(unknown_), processor_(unknown_),
          connection_(unknown_)
    {
        REQUIRE(component_);
        REQUIRE(processor_);
        REQUIRE(connection_);
        REQUIRE(component_->initialize(nullptr) == kResultOk);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = kBlockSize;
        REQUIRE(processor_->setupProcessing(setup) == kResultOk);
    }
    Instance(const Instance&) = delete;
    Instance& operator=(const Instance&) = delete;
    Instance(Instance&&) = delete;
    Instance& operator=(Instance&&) = delete;
    ~Instance()
    {
        if (active_) component_->setActive(static_cast<TBool>(false));
        component_->terminate();
    }

    /// A new activation, then the NoteOns of kSteps steps.
    std::vector<Note> play(const Setting& setting)
    {
        if (active_) component_->setActive(static_cast<TBool>(false));
        REQUIRE(component_->setActive(static_cast<TBool>(true)) == kResultOk);
        active_ = true;

        std::vector<float> left(static_cast<size_t>(kBlockSize), 0.0f);
        std::vector<float> right(static_cast<size_t>(kBlockSize), 0.0f);
        std::array<float*, 2> channels{left.data(), right.data()};
        AudioBusBuffers bus{};
        bus.numChannels = 2;
        bus.channelBuffers32 = channels.data();
        ProcessContext ctx{};
        ctx.state = ProcessContext::kTempoValid;
        ctx.tempo = 120.0;
        ctx.sampleRate = kSampleRate;
        Krate::Test::EventList outEvents;
        ProcessData data{};
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlockSize;
        data.numOutputs = 1;
        data.outputs = &bus;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;

        std::vector<Note> notes;
        const auto blocks = static_cast<int64_t>(kSteps) * kStepSamples / kBlockSize;
        for (int64_t b = 0; b < blocks; ++b) {
            Krate::Test::ParameterChanges params;
            Krate::Test::EventList inEvents;
            if (b == 0) {
                params.add(kArpTempoSyncId, 0.0);
                params.add(kArpFreeRateId, 1.0);
                for (const auto& [id, value] : setting.params) params.add(id, value);
                for (const int16 key : setting.keys) inEvents.addNoteOn(key, 100.0f / 127.0f);
            }
            if (setting.dice && b < 2) params.add(kArpDiceTriggerId, b == 0 ? 1.0 : 0.0);
            data.inputParameterChanges = &params;
            data.inputEvents = &inEvents;
            outEvents.clear();
            REQUIRE(processor_->process(data) == kResultOk);
            for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
                Event e{};
                if (outEvents.getEvent(i, e) != kResultTrue || e.type != Event::kNoteOnEvent) continue;
                notes.push_back({b * kBlockSize + e.sampleOffset, e.noteOn.pitch,
                                 static_cast<int>(e.noteOn.velocity * 127.0f + 0.5f)});
            }
        }
        return notes;
    }

    /// The state that the host saves in the project.
    [[nodiscard]] std::vector<char> save() const
    {
        MemoryStream stream;
        REQUIRE(component_->getState(&stream) == kResultOk);
        return bytesOf(stream);
    }
    /// The host opens a project.
    void openProject(const std::vector<char>& state)
    {
        const IPtr<MemoryStream> stream = owned(new MemoryStream());
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): write() takes void* and only reads
        REQUIRE(stream->write(const_cast<char*>(state.data()), static_cast<int32>(state.size()), nullptr) == kResultOk);
        stream->seek(0, IBStream::kIBSeekSet, nullptr);
        REQUIRE(component_->setState(stream) == kResultOk);
    }
    /// The user loads a preset in the preset browser, whose file holds the state that another instance saved.
    void loadPreset(const std::vector<char>& state)
    {
        const IPtr<HostMessage> message = owned(new HostMessage());
        message->setMessageID(Krate::Plugins::kPresetLoadStateMsgId);
        message->getAttributes()->setBinary(Krate::Plugins::kPresetStateAttr, state.data(),
                                            static_cast<uint32>(state.size()));
        REQUIRE(connection_->notify(message) == kResultOk);
    }

private:
    IPtr<FUnknown> unknown_;
    FUnknownPtr<IComponent> component_;
    FUnknownPtr<IAudioProcessor> processor_;
    FUnknownPtr<IConnectionPoint> connection_;
    bool active_ = false;
};

/// 1 for a step with a note, 0 for a rest.
std::vector<int> firedSteps(const std::vector<Note>& notes)
{
    std::vector<int> fired(kSteps, 0);
    for (const Note& n : notes) fired.at(static_cast<size_t>(n.sample / kStepSamples)) = 1;
    return fired;
}

/// The pitch that each step starts with: where a strum begins.
std::vector<int> firstPitches(const std::vector<Note>& notes)
{
    std::vector<int> pitches(kSteps, 0);
    for (const Note& n : notes) {
        int& pitch = pitches.at(static_cast<size_t>(n.sample / kStepSamples));
        if (pitch == 0) pitch = n.pitch;
    }
    return pitches;
}

std::vector<int> pitchesOf(const std::vector<Note>& notes)
{
    std::vector<int> pitches;
    pitches.reserve(notes.size());
    for (const Note& n : notes) pitches.push_back(n.pitch);
    return pitches;
}

std::vector<int> velocitiesOf(const std::vector<Note>& notes)
{
    std::vector<int> velocities;
    velocities.reserve(notes.size());
    for (const Note& n : notes) velocities.push_back(n.velocity);
    return velocities;
}

/// How many of the choices are the same, 0 to 1.
double agreement(const std::vector<int>& a, const std::vector<int>& b)
{
    const size_t n = std::min(a.size(), b.size());
    REQUIRE(n > 100);
    size_t same = 0;
    for (size_t i = 0; i < n; ++i) same += a[i] == b[i] ? 1u : 0u;
    return static_cast<double>(same) / static_cast<double>(n);
}

}  // namespace

// The bars are more than six standard deviations away from what independent choices give over 256 steps.
TEST_CASE("Gradus: two new instances make their own random choices", "[gradus][processor][random]")
{
    Instance a;
    Instance b;

    SECTION("Probability 50 %")
    {
        const auto notesOfA = a.play(kHalfProbability);
        const double same = agreement(firedSteps(notesOfA), firedSteps(b.play(kHalfProbability)));
        INFO("the instances play and rest alike on " << same * 100.0 << " % of the steps");
        CHECK(same > 0.3);
        CHECK(same < 0.7);
        CHECK(a.play(kHalfProbability) == notesOfA);  // but each start of one instance sounds the same
    }
    SECTION("Random note order")
    {
        const Setting setting{.params = {{kArpModeId, 6.0 / 11.0}}, .keys = {60, 64, 67, 71}};
        const auto notesOfA = a.play(setting);
        const double same = agreement(pitchesOf(notesOfA), pitchesOf(b.play(setting)));
        INFO("the same note on " << same * 100.0 << " % of the steps");
        CHECK(same < 0.6);
        CHECK(a.play(setting) == notesOfA);
    }
    SECTION("Humanize")
    {
        const Setting setting{.params = {{kArpHumanizeId, 1.0}}};
        const auto notesOfA = a.play(setting);
        const double same = agreement(velocitiesOf(notesOfA), velocitiesOf(b.play(setting)));
        INFO("the same velocity on " << same * 100.0 << " % of the notes");
        CHECK(same < 0.5);
        CHECK(a.play(setting) == notesOfA);
    }
    SECTION("Strum direction Random")
    {
        const Setting setting{
            .params = {{kArpModeId, 9.0 / 11.0}, {kArpStrumTimeId, 0.05}, {kArpStrumDirectionId, 2.0 / 3.0}},
            .keys = {60, 64, 67}};
        const auto notesOfA = a.play(setting);
        const double same = agreement(firstPitches(notesOfA), firstPitches(b.play(setting)));
        INFO("the same direction on " << same * 100.0 << " % of the steps");
        CHECK(same > 0.3);
        CHECK(same < 0.7);
        CHECK(a.play(setting) == notesOfA);
    }
    SECTION("Length Jitter")
    {
        Setting setting{.params = {{kArpVelocityLaneLengthId, 7.0 / 31.0}, {kArpVelocityLaneJitterId, 1.0}}};
        for (int i = 0; i < 8; ++i) {
            setting.params.emplace_back(static_cast<ParamID>(kArpVelocityLaneStep0Id + i), 0.2 + 0.1 * i);
        }
        const auto notesOfA = a.play(setting);
        const double same = agreement(velocitiesOf(notesOfA), velocitiesOf(b.play(setting)));
        INFO("the same velocity on " << same * 100.0 << " % of the steps");
        CHECK(same < 0.7);
        CHECK(a.play(setting) == notesOfA);
    }
    SECTION("the first Dice")
    {
        Setting setting{.params = {{kArpSpiceId, 0.45}, {kArpVelocityLaneLengthId, 1.0}}};
        for (int i = 0; i < 32; ++i) {
            setting.params.emplace_back(static_cast<ParamID>(kArpVelocityLaneStep0Id + i), 0.4);
        }
        const auto starting = velocitiesOf(a.play(setting));
        CHECK(velocitiesOf(b.play(setting)) == starting);  // before it a preset sounds the same everywhere

        setting.dice = true;
        const auto rolledByA = velocitiesOf(a.play(setting));
        CHECK(rolledByA != starting);
        const double same = agreement(rolledByA, velocitiesOf(b.play(setting)));
        INFO("the same velocity on " << same * 100.0 << " % of the steps");
        CHECK(same < 0.5);
    }
}

TEST_CASE("Gradus: the random choices of an instance are saved with the project", "[gradus][state][random]")
{
    Setting setting = kHalfProbability;
    setting.params.emplace_back(kArpModeId, 6.0 / 11.0);
    setting.keys = {60, 64, 67, 71};

    Instance a;
    const auto notesOfA = a.play(setting);
    const auto project = a.save();

    SECTION("the project opened again sounds the same")
    {
        Instance reopened;
        reopened.openProject(project);
        CHECK(difference(reopened.play(setting), notesOfA) == "same");

        Instance again;  // saved and opened once more
        const auto projectAgain = reopened.save();
        again.openProject(projectAgain);
        CHECK(difference(again.save(), projectAgain) == "same");
        CHECK(difference(again.play(setting), notesOfA) == "same");

        Instance used;  // one that has already played its own choices
        CHECK(difference(used.play(setting), notesOfA) != "same");
        used.openProject(project);
        CHECK(difference(used.play(setting), notesOfA) == "same");
    }
    SECTION("a preset leaves the instance its own choices")
    {
        Instance other;
        const auto own = other.play(setting);
        other.loadPreset(project);
        const auto afterPreset = other.play(setting);
        CHECK(difference(afterPreset, own) == "same");
        CHECK(difference(afterPreset, notesOfA) != "same");
    }
    SECTION("a project from before sounds as it did")
    {
        // The layout of the releases up to now: version 3, the arp block and the Sequencer Note lane, no seed.
        const ArpeggiatorParams defaults;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        writer.writeInt32(3);
        saveArpParams(defaults, writer);
        saveSequencerNoteLaneParams(defaults, writer);

        // One draw per step, from the seed every instance had.
        Krate::DSP::Xorshift32 rng(7919);
        std::vector<int> expected;
        expected.reserve(kSteps);
        for (size_t i = 0; i < kSteps; ++i) expected.push_back(rng.nextUnipolar() < 0.5f ? 1 : 0);

        Instance opened;
        opened.openProject(bytesOf(stream));
        CHECK(firedSteps(opened.play(kHalfProbability)) == expected);

        Instance savedAgain;
        savedAgain.openProject(opened.save());
        CHECK(firedSteps(savedAgain.play(kHalfProbability)) == expected);
    }
}

}} // namespace KRATE_UNITY_ID
