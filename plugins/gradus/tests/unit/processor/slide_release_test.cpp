// ==============================================================================
// A Slide step releases the note it slides from (Gradus audit GRA-001)
// ==============================================================================
// On a Slide step the arp engine cancels the scheduled NoteOffs of the sounding
// notes, strikes the new notes and forgets the old ones: Ruinae turns the legato
// NoteOn into a voice glide. Gradus writes plain MIDI, so there the old notes
// need their NoteOff: right after the new NoteOn at the same sample (a mono synth
// sees an overlapping legato change), or right before it when the same pitch is
// struck again. Without it every slide strands a note. With strum the new notes
// start one after the other and the old ones end with the last of them.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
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

constexpr double kSampleRate = 48000.0;
constexpr int32 kBlockSize = 64;
constexpr int kBlocks = 1500;            // 96000 samples: 16 steps
constexpr int64_t kStepSamples = 6000;   // 1/16 at 120 BPM
constexpr size_t kSteps = 16;
constexpr int64_t kOnsetWindow = 1000;   // holds the latest humanized onset (20 ms = 960 samples)

struct MidiEvent {
    int64_t sample;
    bool on;
    int pitch;
};

struct Driver {
    std::unique_ptr<Gradus::Processor> proc = std::make_unique<Gradus::Processor>();
    std::vector<float> outL = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    float* channels[2] = { outL.data(), outR.data() };
    AudioBusBuffers outputBus{};

    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    Krate::Test::ParameterChanges params;

    ProcessContext ctx{};
    ProcessData data{};
    int64_t position = 0;
    std::vector<MidiEvent> midi;   ///< every NoteOn / NoteOff, in output order, at absolute samples

    Driver()
    {
        proc->initialize(nullptr);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = kBlockSize;
        proc->setupProcessing(setup);
        proc->setActive(static_cast<Steinberg::TBool>(true));

        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channels;

        ctx.state = ProcessContext::kPlaying | ProcessContext::kTempoValid;
        ctx.tempo = 120.0;
        ctx.sampleRate = kSampleRate;

        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlockSize;
        data.numInputs = 0;
        data.inputs = nullptr;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.inputParameterChanges = &params;
        data.outputParameterChanges = nullptr;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;
    }

    ~Driver()
    {
        proc->setActive(static_cast<Steinberg::TBool>(false));
        proc->terminate();
    }

    Driver(const Driver&) = delete;
    Driver& operator=(const Driver&) = delete;

    void runBlocks(int n)
    {
        for (int b = 0; b < n; ++b) {
            outEvents.clear();
            ctx.projectTimeSamples = position;
            proc->process(data);
            inEvents.clear();
            params.clear();
            const int32 count = outEvents.getEventCount();
            for (int32 i = 0; i < count; ++i) {
                Event e{};
                if (outEvents.getEvent(i, e) != kResultTrue) continue;
                if (e.type == Event::kNoteOnEvent) {
                    midi.push_back({position + e.sampleOffset, true, e.noteOn.pitch});
                } else if (e.type == Event::kNoteOffEvent) {
                    midi.push_back({position + e.sampleOffset, false, e.noteOff.pitch});
                }
            }
            position += kBlockSize;
        }
    }
};

/// The events of step k's onset, in output order.
std::vector<MidiEvent> onsetOf(const std::vector<MidiEvent>& midi, size_t k)
{
    const int64_t from = static_cast<int64_t>(k) * kStepSamples - 1;
    std::vector<MidiEvent> onset;
    for (const auto& e : midi) {
        if (e.sample >= from && e.sample <= from + kOnsetWindow) onset.push_back(e);
    }
    return onset;
}

std::string describe(const std::vector<MidiEvent>& events)
{
    std::string s;
    for (const auto& e : events) {
        s += e.on ? "On " : "Off ";
        s += std::to_string(e.pitch);
        s += '@';
        s += std::to_string(e.sample);
        s += ' ';
    }
    return s;
}

}  // namespace

TEST_CASE("Gradus slide step releases the previous note", "[gradus][processor][slide][stuck]")
{
    using namespace Gradus;
    Driver d;

    d.params.add(kArpSourceModeId, 0.0);                    // Live
    d.params.add(kArpModeId, 0.0);                          // Up
    d.params.add(kArpTempoSyncId, 1.0);
    d.params.add(kArpNoteValueId, 7.0 / 29.0);              // 1/16
    d.params.add(kArpModifierLaneLengthId, 1.0 / 31.0);     // 2 steps
    d.params.add(kArpModifierLaneStep0Id, 1.0 / 255.0);     // Active
    d.params.add(kArpModifierLaneStep1Id, 5.0 / 255.0);     // Active | Slide

    std::vector<int16> keys{60, 64};
    size_t notesPerStep = 1;

    SECTION("single note") {}
    SECTION("triad on the chord lane (the two chords share E4)") {
        d.params.add(kArpChordLaneStep0Id, 2.0 / 4.0);
        notesPerStep = 3;
    }
    SECTION("ratchet 3 on the slide step") {
        d.params.add(kArpRatchetLaneLengthId, 1.0 / 31.0);  // 2 steps: 1, 3
        d.params.add(kArpRatchetLaneStep0Id, 0.0);
        d.params.add(kArpRatchetLaneStep1Id, 2.0 / 3.0);
    }
    SECTION("triad with ratchet 3 on the slide step") {
        d.params.add(kArpChordLaneStep0Id, 2.0 / 4.0);
        d.params.add(kArpRatchetLaneLengthId, 1.0 / 31.0);
        d.params.add(kArpRatchetLaneStep0Id, 0.0);
        d.params.add(kArpRatchetLaneStep1Id, 2.0 / 3.0);
        notesPerStep = 3;
    }
    SECTION("the same pitch twice") { keys = {60}; }
    SECTION("humanize 100 %") { d.params.add(kArpHumanizeId, 1.0); }
    SECTION("strummed triad") {
        d.params.add(kArpChordLaneStep0Id, 2.0 / 4.0);
        d.params.add(kArpStrumTimeId, 0.1);                 // 10 ms = 480 samples
        notesPerStep = 3;
    }
    SECTION("strummed triad, highest note first") {
        d.params.add(kArpChordLaneStep0Id, 2.0 / 4.0);
        d.params.add(kArpStrumTimeId, 0.1);
        d.params.add(kArpStrumDirectionId, 1.0 / 3.0);      // Down
        notesPerStep = 3;
    }
    SECTION("strummed triad with ratchet 3 on the slide step") {
        d.params.add(kArpChordLaneStep0Id, 2.0 / 4.0);
        d.params.add(kArpStrumTimeId, 0.1);
        d.params.add(kArpRatchetLaneLengthId, 1.0 / 31.0);
        d.params.add(kArpRatchetLaneStep0Id, 0.0);
        d.params.add(kArpRatchetLaneStep1Id, 2.0 / 3.0);
        notesPerStep = 3;
    }

    for (const int16 key : keys) d.inEvents.addNoteOn(key, 0.8f);
    d.runBlocks(kBlocks);
    for (const int16 key : keys) d.inEvents.addNoteOff(key);
    d.runBlocks(kBlocks);
    d.ctx.state &= ~static_cast<uint32>(ProcessContext::kPlaying);
    d.runBlocks(10);

    // No note is left sounding, and no NoteOff is sent twice.
    std::array<int, 128> ons{};
    std::array<int, 128> offs{};
    for (const auto& e : d.midi) ++(e.on ? ons : offs)[static_cast<size_t>(e.pitch)];
    for (size_t pitch = 0; pitch < ons.size(); ++pitch) {
        INFO("pitch " << pitch << ": " << ons[pitch] << " NoteOns, " << offs[pitch] << " NoteOffs");
        CHECK(ons[pitch] - offs[pitch] == 0);
    }

    // Every odd step slides from the notes of the step before it.
    for (size_t k = 1; k < kSteps; k += 2) {
        std::vector<int> oldPitches;
        for (const auto& e : onsetOf(d.midi, k - 1)) {
            if (e.on) oldPitches.push_back(e.pitch);
        }
        const auto onset = onsetOf(d.midi, k);
        INFO("slide on step " << k << ": " << describe(onset));
        REQUIRE(oldPitches.size() == notesPerStep);

        const auto indexOf = [&onset](bool on, int pitch) {
            const auto it = std::find_if(onset.begin(), onset.end(),
                                         [=](const MidiEvent& e) { return e.on == on && e.pitch == pitch; });
            return static_cast<size_t>(it - onset.begin());
        };
        size_t lastOn = 0;
        size_t newNotes = 0;
        for (size_t i = 0; i < onset.size(); ++i) {
            if (!onset[i].on) continue;
            lastOn = i;
            ++newNotes;
        }
        REQUIRE(newNotes == notesPerStep);

        for (const int pitch : oldPitches) {
            INFO("the step slides from pitch " << pitch);
            const size_t off = indexOf(false, pitch);
            REQUIRE(off < onset.size());
            const size_t on = indexOf(true, pitch);
            if (on < onset.size()) {
                // Struck again: the NoteOff first, or it would end the new note.
                CHECK(off < on);
                CHECK(onset[off].sample <= onset[on].sample);
            } else {
                // With strum too: the old note lasts until the last new one has started.
                CHECK(off > lastOn);
                CHECK(onset[off].sample == onset[lastOn].sample);
            }
        }
    }
}

TEST_CASE("Gradus slide step with a strum longer than the step does not cut the next step's notes",
          "[gradus][processor][slide][strum]")
{
    using namespace Gradus;
    Driver d;
    d.params.add(kArpSourceModeId, 0.0);                    // Live
    d.params.add(kArpModeId, 0.0);                          // Up
    d.params.add(kArpTempoSyncId, 1.0);
    d.params.add(kArpNoteValueId, 4.0 / 29.0);              // 1/32: 3000 samples
    d.params.add(kArpModifierLaneLengthId, 1.0 / 31.0);     // 2 steps
    d.params.add(kArpModifierLaneStep0Id, 1.0 / 255.0);     // Active
    d.params.add(kArpModifierLaneStep1Id, 5.0 / 255.0);     // Active | Slide
    d.params.add(kArpChordLaneStep0Id, 2.0 / 4.0);          // triads
    d.params.add(kArpStrumTimeId, 1.0);                     // 100 ms = 4800 samples

    // C4 opens every even step and is in no odd one: it sounds until the slide step ends, when it is struck again. A
    // release held back for the whole strum would fall 1800 samples into the new C4.
    d.inEvents.addNoteOn(60, 0.8f);
    d.inEvents.addNoteOn(64, 0.8f);
    d.runBlocks(kBlocks);

    std::vector<int64_t> strikes;
    int64_t shortest = d.position;
    for (const auto& e : d.midi) {
        if (e.pitch != 60) continue;
        if (e.on) {
            strikes.push_back(e.sample);
        } else if (!strikes.empty()) {
            shortest = std::min(shortest, e.sample - strikes.back());
        }
    }
    REQUIRE(strikes.size() == 16);
    for (size_t i = 0; i < strikes.size(); ++i) CHECK(strikes[i] == static_cast<int64_t>(i) * 6000);
    CHECK(shortest >= 3000);
}

}} // namespace KRATE_UNITY_ID
