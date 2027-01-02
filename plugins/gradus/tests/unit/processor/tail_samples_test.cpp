// ==============================================================================
// Gradus - the tail the processor reports (block-rate audit BR-136, T6.12)
// ==============================================================================
// getTailSamples() reports, through the shared tailSamplesFromSeconds (shared-design 2.6):
// - kInfiniteTail while Latch is Hold or Add, or the sustain pedal holds a released key (the arp plays on after the keys
//   are released), or the Source is Sequencer (it plays from the transport with no key);
// - otherwise the audition voice's 30 ms release plus the longest MIDI-echo chain: over every active delay step with
//   repeats, d = the step's delay (Free: clamp(ms, 10, 2000); Synced: the note value at the last call's tempo),
//   n = clamp(repeats, 0, 16), g = clamp(gate scaling, 0.1, 2), at most 2 after n repeats: the last echo of a note of
//   length L ends n x d + L x g^n ms after its source step (MidiNoteDelay's own law, GRA-058). The tail has to hold the
//   longest note the settings allow: with every lane at its default that is one step times Gate Length. It may be up to
//   one step (times g^n) longer, not more: the host renders it all.
// Before T6.12 the SDK default (kNoTail, 0) was reported. Expectations are computed here from those definitions.
// ==============================================================================

#include "processor/processor.h"
#include "processor/process_bus.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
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
constexpr double kAuditionReleaseSeconds = 0.030;  // the audition voice's release, 30 ms

struct TailHarness {
    std::unique_ptr<Gradus::Processor> proc = std::make_unique<Gradus::Processor>();
    std::vector<float> outL = std::vector<float>(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outR = std::vector<float>(static_cast<size_t>(kBlock), 0.0f);
    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    ProcessContext ctx{};
    double rate;

    explicit TailHarness(double sampleRate) : rate(sampleRate)
    {
        REQUIRE(proc->initialize(nullptr) == kResultOk);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.maxSamplesPerBlock = kBlock;
        setup.sampleRate = sampleRate;
        REQUIRE(proc->setupProcessing(setup) == kResultOk);
        REQUIRE(proc->setActive(true) == kResultOk);
        ctx.state = ProcessContext::kTempoValid | ProcessContext::kTimeSigValid;
        ctx.tempo = 120.0;
        ctx.timeSigNumerator = 4;
        ctx.timeSigDenominator = 4;
        ctx.sampleRate = sampleRate;
    }
    ~TailHarness()
    {
        proc->setActive(static_cast<TBool>(false));
        proc->terminate();
    }
    TailHarness(const TailHarness&) = delete;
    TailHarness& operator=(const TailHarness&) = delete;
    TailHarness(TailHarness&&) = delete;
    TailHarness& operator=(TailHarness&&) = delete;

    void process(IParameterChanges* changes)
    {
        float* channels[2] = {outL.data(), outR.data()};
        AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = channels;
        outEvents.clear();
        ProcessData data{};
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlock;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputParameterChanges = changes;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;
        proc->process(data);
        ctx.projectTimeSamples += kBlock;
    }

    /// One call carrying the changes, then enough calls that every reference-cell tick has delivered them at any rate.
    void apply(Krate::Test::ParameterChanges& changes)
    {
        process(&changes);
        for (int i = 0; i < 8; ++i) {
            process(nullptr);
        }
    }

    [[nodiscard]] uint32 expected(double seconds) const
    {
        return Krate::Plugins::tailSamplesFromSeconds(seconds, rate, false);
    }
};

constexpr double kEighthMs = 250.0;     // the default step at 120 BPM
constexpr double kDefaultGate = 0.8;    // the default Gate Length

/// The tail holds the last echo of the longest note and is at most one step longer. `gn` is the gate scale of that echo.
void checkTailRange(const TailHarness& h, int repeats, double delayMs, double gn, double stepMs, double gate)
{
    const double tailMs = static_cast<double>(h.proc->getTailSamples()) / h.rate * 1000.0;
    const double lastEchoMs = static_cast<double>(repeats) * delayMs + stepMs * gate * gn;
    INFO("the tail is " << tailMs << " ms, the last echo of the longest note ends after " << lastEchoMs << " ms");
    CHECK(tailMs >= lastEchoMs + kAuditionReleaseSeconds * 1000.0 - 0.1);
    CHECK(tailMs <= lastEchoMs + stepMs * gn + kAuditionReleaseSeconds * 1000.0 + 0.1);
}

/// Step 0 active, 3 repeats, gate scaling 100 %.
void activateStep0(Krate::Test::ParameterChanges& changes)
{
    changes.add(Gradus::kArpMidiDelayActiveStep0Id, 1.0);
    changes.add(Gradus::kArpMidiDelayFeedbackStep0Id, 3.0 / 16.0);
    changes.add(Gradus::kArpMidiDelayGateScaleStep0Id, (1.0 - 0.1) / 1.9);
}

}  // namespace

TEST_CASE("Gradus_TailSamples", "[gradus][processor][tail][BR-136]")
{
    const double rate = GENERATE(44100.0, 192000.0);
    INFO("sample rate " << rate);

    SECTION("(a) defaults: Latch Off, Source Live, no delay step active: the audition release")
    {
        TailHarness h(rate);
        h.process(nullptr);
        CHECK(h.proc->getTailSamples() == h.expected(kAuditionReleaseSeconds));
    }

    SECTION("(b) delay step 0, Free 500 ms, 3 repeats, gate 1.0: 1.73 s")
    {
        TailHarness h(rate);
        Krate::Test::ParameterChanges changes;
        activateStep0(changes);
        changes.add(Gradus::kArpMidiDelayTimeModeStep0Id, 0.0);                  // Free
        changes.add(Gradus::kArpMidiDelayTimeStep0Id, (500.0 - 10.0) / 1990.0);  // 10 + norm x 1990 ms
        h.apply(changes);
        checkTailRange(h, 3, 500.0, 1.0, kEighthMs, kDefaultGate);
    }

    SECTION("(c) the same step Synced to 1/8 at 100 BPM: d = 300 ms")
    {
        TailHarness h(rate);
        h.ctx.tempo = 100.0;
        Krate::Test::ParameterChanges changes;
        activateStep0(changes);
        changes.add(Gradus::kArpMidiDelayTimeModeStep0Id, 1.0);         // Synced
        changes.add(Gradus::kArpMidiDelayTimeStep0Id, 10.0 / 29.0);     // note value index 10: 1/8
        h.apply(changes);
        const double d = 0.5 * 60000.0 / 100.0;  // half a beat at 100 BPM
        REQUIRE(d == 300.0);
        checkTailRange(h, 3, d, 1.0, d, kDefaultGate);  // the arp step is a 1/8 too
    }

    SECTION("(d) Latch Hold: infinite")
    {
        TailHarness h(rate);
        Krate::Test::ParameterChanges changes;
        changes.add(Gradus::kArpLatchModeId, 0.5);  // Off / Hold / Add over 0..1
        h.apply(changes);
        CHECK(h.proc->getTailSamples() == kInfiniteTail);
    }

    SECTION("(e) Source Sequencer: infinite")
    {
        TailHarness h(rate);
        Krate::Test::ParameterChanges changes;
        changes.add(Gradus::kArpSourceModeId, 1.0);
        h.apply(changes);
        CHECK(h.proc->getTailSamples() == kInfiniteTail);
    }

    SECTION("(f) the sustain pedal holds a released key: infinite until it goes up")
    {
        TailHarness h(rate);
        Krate::Test::ParameterChanges down;
        down.add(Gradus::kMidiSustainId, 1.0);
        h.inEvents.addNoteOn(60, 1.0f);
        h.process(&down);
        h.inEvents.clear();
        CHECK(h.proc->getTailSamples() == h.expected(kAuditionReleaseSeconds));  // the key itself is down
        h.inEvents.addNoteOff(60);
        h.process(nullptr);
        h.inEvents.clear();
        CHECK(h.proc->getTailSamples() == kInfiniteTail);
        Krate::Test::ParameterChanges up;
        up.add(Gradus::kMidiSustainId, 0.0);
        h.process(&up);
        CHECK(h.proc->getTailSamples() == h.expected(kAuditionReleaseSeconds));
    }
}

// =============================================================================
// The reported tail and the echoes that sound (Gradus audit T2.10, T2.11: GRA-078, GRA-059, GRA-004)
// =============================================================================

namespace {

struct TailNotes {
    int64_t firstNoteOn = -1;  ///< absolute samples, as the other one
    int64_t lastEvent = -1;
    size_t noteOns = 0;
    size_t noteOffs = 0;
};

/// Processes `blocks` calls and adds their note events to `notes`.
void renderNotes(TailHarness& h, int blocks, TailNotes& notes)
{
    for (int b = 0; b < blocks; ++b) {
        const int64_t start = h.ctx.projectTimeSamples;
        h.process(nullptr);
        h.inEvents.clear();
        for (int32 i = 0; i < h.outEvents.getEventCount(); ++i) {
            Event e{};
            if (h.outEvents.getEvent(i, e) != kResultOk) continue;
            notes.lastEvent = start + e.sampleOffset;
            if (e.type == Event::kNoteOnEvent) {
                ++notes.noteOns;
                if (notes.firstNoteOn < 0) notes.firstNoteOn = notes.lastEvent;
            } else if (e.type == Event::kNoteOffEvent) {
                ++notes.noteOffs;
            }
        }
    }
}

/// One step of the arp at velocity 127: the key is down for one call.
void strikeOneStep(TailHarness& h, TailNotes& notes)
{
    h.inEvents.addNoteOn(60, 1.0f);
    renderNotes(h, 1, notes);
    h.inEvents.addNoteOff(60);
    renderNotes(h, 1, notes);
}

/// The tail counts the `repeats` echoes that sound, and holds them: the last NoteOff comes before it ends. `gn` is the
/// gate scale of the last echo.
void checkTailHoldsTheLastEcho(TailHarness& h, int repeats, double delayMs, double gn)
{
    if (repeats > 0) {
        checkTailRange(h, repeats, delayMs, gn, kEighthMs, kDefaultGate);
    } else {
        CHECK(h.proc->getTailSamples() == h.expected(kAuditionReleaseSeconds));
    }

    const auto tail = static_cast<int64_t>(h.proc->getTailSamples());
    TailNotes notes;
    strikeOneStep(h, notes);
    renderNotes(h, static_cast<int>((repeats * delayMs / 1000.0 + 2.0) * h.rate / kBlock), notes);
    CHECK(notes.noteOns == 1 + static_cast<size_t>(repeats));
    CHECK(notes.noteOffs == notes.noteOns);
    if (repeats > 0) {
        const auto release = static_cast<int64_t>(h.expected(kAuditionReleaseSeconds));
        INFO("the last echo ends " << notes.lastEvent - notes.firstNoteOn << " samples after the step, the tail is "
                                   << tail << " samples with the release of " << release);
        CHECK(notes.lastEvent - notes.firstNoteOn <= tail - release + 2);
    }
}

}  // namespace

TEST_CASE("Gradus: the reported tail holds every echo after the tempo goes up", "[gradus][processor][tail][tempo]")
{
    // The tail follows the present tempo, so the waiting echoes have to do so too.
    TailHarness h(44100.0);
    h.ctx.tempo = 60.0;
    Krate::Test::ParameterChanges changes;
    activateStep0(changes);
    changes.add(Gradus::kArpMidiDelayFeedbackStep0Id, 4.0 / 16.0);
    changes.add(Gradus::kArpMidiDelayVelDecayStep0Id, 0.0);
    changes.add(Gradus::kArpMidiDelayTimeModeStep0Id, 1.0);      // Synced
    changes.add(Gradus::kArpMidiDelayTimeStep0Id, 13.0 / 29.0);  // 1/4
    h.apply(changes);

    TailNotes before;
    strikeOneStep(h, before);
    renderNotes(h, 20, before);  // a quarter of a second: the first echo waits
    REQUIRE(before.noteOns == 1);

    h.ctx.tempo = 240.0;
    TailNotes after;
    renderNotes(h, 1, after);
    const int64_t now = h.ctx.projectTimeSamples;
    const auto tail = static_cast<int64_t>(h.proc->getTailSamples());
    renderNotes(h, static_cast<int>(6.0 * h.rate / kBlock), after);
    CHECK(after.noteOns == 4);
    INFO("the last note event comes " << after.lastEvent - now << " samples from now, the reported tail is " << tail);
    CHECK(after.lastEvent - now <= tail);
}

TEST_CASE("Gradus: the reported tail counts only the echoes that are loud enough to sound", "[gradus][processor][tail]")
{
    const double rate = GENERATE(44100.0, 192000.0);
    INFO("sample rate " << rate);
    TailHarness h(rate);
    Krate::Test::ParameterChanges changes;
    activateStep0(changes);
    changes.add(Gradus::kArpMidiDelayFeedbackStep0Id, 1.0);                  // 16 repeats
    changes.add(Gradus::kArpMidiDelayTimeModeStep0Id, 0.0);                  // Free
    changes.add(Gradus::kArpMidiDelayTimeStep0Id, (500.0 - 10.0) / 1990.0);  // 500 ms

    SECTION("decay 50 %: 64 32 16 8 4 2 1, then silence") {
        changes.add(Gradus::kArpMidiDelayVelDecayStep0Id, 0.5);
        h.apply(changes);
        checkTailHoldsTheLastEcho(h, 7, 500.0, 1.0);
    }
    SECTION("decay 100 %: no echo, only the audition release") {
        changes.add(Gradus::kArpMidiDelayVelDecayStep0Id, 1.0);
        h.apply(changes);
        checkTailHoldsTheLastEcho(h, 0, 0.0, 1.0);
    }
    SECTION("no decay: all 16") {
        changes.add(Gradus::kArpMidiDelayVelDecayStep0Id, 0.0);
        h.apply(changes);
        checkTailHoldsTheLastEcho(h, 16, 500.0, 1.0);
    }
}

TEST_CASE("Gradus: the reported tail stops growing at the gate scale limit", "[gradus][processor][tail]")
{
    // 200 % with 16 repeats of 1/8 reported 13111 s and held the last echoes as long. No echo is longer than
    // twice its note.
    TailHarness h(44100.0);
    Krate::Test::ParameterChanges changes;
    activateStep0(changes);
    changes.add(Gradus::kArpMidiDelayFeedbackStep0Id, 1.0);      // 16 repeats
    changes.add(Gradus::kArpMidiDelayVelDecayStep0Id, 0.0);
    changes.add(Gradus::kArpMidiDelayGateScaleStep0Id, 1.0);     // 200 %
    changes.add(Gradus::kArpMidiDelayTimeModeStep0Id, 1.0);      // Synced
    changes.add(Gradus::kArpMidiDelayTimeStep0Id, 10.0 / 29.0);  // 1/8 at 120 BPM: 250 ms
    h.apply(changes);
    checkTailHoldsTheLastEcho(h, 16, 250.0, 2.0);
}

// Gradus audit GRA-058: an echo is as long as its note times the gate scale, so a long note has echoes that go on far
// behind its key. The tail knew the delay time only.
TEST_CASE("Gradus: the reported tail holds the echoes of a long note", "[gradus][processor][tail]")
{
    TailHarness h(44100.0);
    Krate::Test::ParameterChanges changes;
    activateStep0(changes);
    changes.add(Gradus::kArpMidiDelayFeedbackStep0Id, 2.0 / 16.0);
    changes.add(Gradus::kArpMidiDelayVelDecayStep0Id, 0.0);
    changes.add(Gradus::kArpMidiDelayGateScaleStep0Id, 1.0);                  // 200 %
    changes.add(Gradus::kArpMidiDelayPitchShiftStep0Id, 36.0 / 48.0);        // an octave up each time
    changes.add(Gradus::kArpMidiDelayTimeModeStep0Id, 0.0);                  // Free
    changes.add(Gradus::kArpMidiDelayTimeStep0Id, (100.0 - 10.0) / 1990.0);  // 100 ms

    // Holds the key for keyMs and compares the tail reported at its release with the last note event.
    const auto checkTailAtRelease = [&h](double keyMs, double lastEchoAfterReleaseMs) {
        TailNotes notes;
        h.inEvents.addNoteOn(60, 1.0f);
        renderNotes(h, static_cast<int>(keyMs / 1000.0 * h.rate / kBlock), notes);
        h.inEvents.addNoteOff(60);
        renderNotes(h, 1, notes);
        const int64_t release = h.ctx.projectTimeSamples - kBlock;
        const uint32 tail = h.proc->getTailSamples();
        renderNotes(h, static_cast<int>(6.0 * h.rate / kBlock), notes);
        CHECK(notes.noteOffs == notes.noteOns);
        INFO("the last echo ends " << notes.lastEvent - release << " samples after the key, the reported tail is " << tail);
        CHECK(static_cast<double>(notes.lastEvent - release) >= lastEchoAfterReleaseMs / 1000.0 * h.rate);
        CHECK(notes.lastEvent - release <= static_cast<int64_t>(tail));
        CHECK(tail != kInfiniteTail);
    };

    SECTION("a whole note, held for 1.9 s: the second echo goes on for 2.1 s after it")
    {
        changes.add(Gradus::kArpNoteValueId, 19.0 / 29.0);      // 1/1 at 120 BPM: 2 s
        changes.add(Gradus::kArpGateLengthId, 99.0 / 199.0);    // 100 %
        h.apply(changes);
        checkTailRange(h, 2, 100.0, 2.0, 2000.0, 1.0);
        checkTailAtRelease(1900.0, 2050.0);
    }

    SECTION("four tied 1/8 steps, held for 0.9 s: the second echo goes on for 1.1 s after them")
    {
        changes.add(Gradus::kArpModifierLaneLengthId, 3.0 / 31.0);  // 4 steps, the first is a plain note
        for (int step = 1; step < 4; ++step) {
            changes.add(static_cast<ParamID>(Gradus::kArpModifierLaneStep0Id + step), 3.0 / 255.0);  // active, tie
        }
        h.apply(changes);
        checkTailAtRelease(900.0, 1050.0);
    }
}

}} // namespace KRATE_UNITY_ID
