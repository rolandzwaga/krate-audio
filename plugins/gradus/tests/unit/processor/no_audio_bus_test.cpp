// ==============================================================================
// Gradus without a usable audio bus (block-rate T3.22, BR-134)
// ==============================================================================
// Gradus is a MIDI effect first: the arp, the echoes and the MIDI output must run
// whatever the host does with the audition bus. A host passes null channel
// pointers for an inactive bus (ivstaudioprocessor.h, AudioBusBuffers), or no
// output bus at all, and may send zero-length calls between blocks. In every
// case the MIDI-out stream must equal the one rendered with a normal stereo bus,
// and process() must return kResultOk. Before T3.22 the audition clear loop wrote
// through the null pointers of section 3 and crashed.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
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

namespace {

constexpr double kSampleRate = 44100.0;
constexpr int32 kBlockSize = 512;
constexpr int kBlocks = 40;

enum class BusShape { Stereo, NoOutputs, NullChannels, StereoWithZeroCalls };

struct OutEvent {
    bool isNoteOn = false;
    int16 pitch = 0;
    float velocity = 0.0f;
    int32 sampleOffset = 0;

    bool operator==(const OutEvent&) const = default;
};

/// The MIDI-out events of each rendered block; a zero-length call's events belong to the block after it.
using Stream = std::vector<std::vector<OutEvent>>;

struct Driver {
    std::unique_ptr<Gradus::Processor> proc = std::make_unique<Gradus::Processor>();
    std::vector<float> outL = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    float* channels[2] = {outL.data(), outR.data()};
    float* nullChannels[2] = {nullptr, nullptr};
    AudioBusBuffers outputBus{};

    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    Krate::Test::ParameterChanges noParams;

    ProcessContext ctx{};
    ProcessData data{};

    explicit Driver(BusShape shape)
    {
        proc->initialize(nullptr);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = kBlockSize;
        proc->setupProcessing(setup);
        proc->setActive(true);

        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = shape == BusShape::NullChannels ? nullChannels : channels;

        ctx.state = ProcessContext::kPlaying | ProcessContext::kTempoValid;
        ctx.tempo = 120.0;
        ctx.sampleRate = kSampleRate;

        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlockSize;
        data.numInputs = 0;
        data.inputs = nullptr;
        if (shape == BusShape::NoOutputs) {
            data.numOutputs = 0;
            data.outputs = nullptr;
        } else {
            data.numOutputs = 1;
            data.outputs = &outputBus;
        }
        data.outputParameterChanges = nullptr;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;
    }

    ~Driver()
    {
        proc->setActive(false);
        proc->terminate();
    }

    Driver(const Driver&) = delete;
    Driver& operator=(const Driver&) = delete;
    Driver(Driver&&) = delete;
    Driver& operator=(Driver&&) = delete;

    /// One call of numSamples; appends its MIDI-out events to `into`.
    void call(int32 numSamples, IParameterChanges* params, std::vector<OutEvent>& into)
    {
        outEvents.clear();
        data.numSamples = numSamples;
        data.inputParameterChanges = params != nullptr ? params : &noParams;
        const tresult r = proc->process(data);
        inEvents.clear();
        REQUIRE(r == kResultOk);

        const int32 count = outEvents.getEventCount();
        for (int32 i = 0; i < count; ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultTrue) continue;
            if (e.type == Event::kNoteOnEvent) {
                into.push_back({true, e.noteOn.pitch, e.noteOn.velocity, e.sampleOffset});
            } else if (e.type == Event::kNoteOffEvent) {
                into.push_back({false, e.noteOff.pitch, e.noteOff.velocity, e.sampleOffset});
            }
        }
        ctx.projectTimeSamples += numSamples;
    }
};

/// Holds C4 in Live mode at 1/16 and renders kBlocks blocks of 512 with the given bus.
Stream render(BusShape shape)
{
    Driver d(shape);
    Krate::Test::ParameterChanges setup;
    setup.add(Gradus::kArpSourceModeId, 0.0);        // Live
    setup.add(Gradus::kArpTempoSyncId, 1.0);
    setup.add(Gradus::kArpNoteValueId, 7.0 / 29.0);  // 1/16
    setup.add(Gradus::kAuditionEnabledId, 1.0);      // the audition render runs where a bus allows it

    Stream stream(static_cast<size_t>(kBlocks));
    std::vector<OutEvent> carried;  // a zero-length call's events, for the next block
    d.inEvents.addNoteOn(60, 0.8f);
    for (int b = 0; b < kBlocks; ++b) {
        auto& block = stream[static_cast<size_t>(b)];
        block = carried;
        carried.clear();
        d.call(kBlockSize, b == 0 ? &setup : nullptr, block);
        if (shape == BusShape::StereoWithZeroCalls) {
            d.call(0, nullptr, carried);
        }
    }
    return stream;
}

size_t noteOns(const Stream& s)
{
    size_t n = 0;
    for (const auto& block : s) {
        n += static_cast<size_t>(std::ranges::count_if(block, [](const OutEvent& e) { return e.isNoteOn; }));
    }
    return n;
}

void requireSameStream(const Stream& reference, const Stream& other)
{
    REQUIRE(other.size() == reference.size());
    for (size_t b = 0; b < reference.size(); ++b) {
        INFO("block " << b);
        const auto& want = reference[b];
        const auto& got = other[b];
        REQUIRE(got.size() == want.size());
        for (size_t i = 0; i < want.size(); ++i) {
            INFO("event " << i << ": want " << (want[i].isNoteOn ? "NoteOn" : "NoteOff") << " pitch "
                          << want[i].pitch << " velocity " << want[i].velocity << " offset "
                          << want[i].sampleOffset << ", got " << (got[i].isNoteOn ? "NoteOn" : "NoteOff")
                          << " pitch " << got[i].pitch << " velocity " << got[i].velocity << " offset "
                          << got[i].sampleOffset);
            CHECK(got[i] == want[i]);
        }
    }
}

}  // namespace

TEST_CASE("Gradus_NoUsableAudioBus_ArpAndMidiOutStillRun", "[gradus][processor][host-contract][block-rate]")
{
    const Stream reference = render(BusShape::Stereo);
    // 40 blocks of 512 at 44.1 kHz are 0.46 s, nearly one beat at 120 BPM: four 1/16 steps.
    REQUIRE(noteOns(reference) >= 3);

    SECTION("no output bus at all")
    {
        requireSameStream(reference, render(BusShape::NoOutputs));
    }
    SECTION("an inactive output bus: two null channel pointers")
    {
        requireSameStream(reference, render(BusShape::NullChannels));
    }
    SECTION("a zero-length call after every block")
    {
        requireSameStream(reference, render(BusShape::StereoWithZeroCalls));
    }
}

}} // namespace KRATE_UNITY_ID
