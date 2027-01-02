// ==============================================================================
// Deactivation must not strand sounding notes (Gradus audit F4)
// ==============================================================================
// setActive() only did work for state == true (resetting arpCore_/midiDelay_);
// the state == false path fell straight through to AudioEffect::setActive with
// no note-off flush, and terminate()/the defaulted destructor do nothing either.
//
// The engine genuinely holds notes across blocks (pendingNoteOffs_ with per-note
// samplesRemaining), and Gradus emits its own arp and echo NoteOns to a MIDI
// *output* bus that the host cannot recall. Deactivating mid-note therefore
// stranded them downstream.
//
// VST3 does not call process() after setActive(false) returns, so the flush
// cannot emit MIDI from inside setActive(false) itself. Instead the obligation
// is registered on deactivate and discharged by the first process() after
// reactivation, which is the contract this test pins.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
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
using namespace Gradus;

namespace {

constexpr double kSampleRate = 44100.0;
constexpr int32  kBlockSize  = 512;

struct Harness {
    std::unique_ptr<Gradus::Processor> proc;

    std::vector<float> outL{static_cast<size_t>(kBlockSize), 0.0f};
    std::vector<float> outR{static_cast<size_t>(kBlockSize), 0.0f};
    float* channels[2]{};
    AudioBusBuffers outputBus{};

    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    Krate::Test::ParameterChanges noParams;

    ProcessContext ctx{};
    ProcessData data{};

    std::array<int, 128> onCount{};
    std::array<int, 128> offCount{};

    Harness()
    {
        proc = std::make_unique<Gradus::Processor>();
        proc->initialize(nullptr);

        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = kBlockSize;
        proc->setupProcessing(setup);

        outL.assign(static_cast<size_t>(kBlockSize), 0.0f);
        outR.assign(static_cast<size_t>(kBlockSize), 0.0f);
        channels[0] = outL.data();
        channels[1] = outR.data();
        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channels;

        ctx.state = ProcessContext::kPlaying | ProcessContext::kTempoValid
                  | ProcessContext::kTimeSigValid;
        ctx.tempo = 120.0;
        ctx.timeSigNumerator = 4;
        ctx.timeSigDenominator = 4;
        ctx.sampleRate = kSampleRate;
        ctx.projectTimeSamples = 0;

        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlockSize;
        data.numInputs = 0;
        data.inputs = nullptr;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.outputParameterChanges = nullptr;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;
    }

    void noteOn(int16 pitch)
    {
        Event e{};
        e.type = Event::kNoteOnEvent;
        e.noteOn.pitch = pitch;
        e.noteOn.velocity = 100.0f / 127.0f;
        e.noteOn.noteId = -1;
        inEvents.addEvent(e);
    }

    void runBlock(IParameterChanges* params = nullptr)
    {
        outEvents.clear();
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        data.inputParameterChanges = params ? params : &noParams;
        proc->process(data);
        inEvents.clear();

        const int32 count = outEvents.getEventCount();
        for (int32 i = 0; i < count; ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultTrue) continue;
            if (e.type == Event::kNoteOnEvent)       ++onCount[e.noteOn.pitch];
            else if (e.type == Event::kNoteOffEvent) ++offCount[e.noteOff.pitch];
        }
        ctx.projectTimeSamples += kBlockSize;
    }

    void runBlocks(int n) { for (int i = 0; i < n; ++i) runBlock(); }

    /// Re-run setupProcessing with a different sample rate / block size, the way
    /// a host does when the audio device changes. Only legal while inactive.
    void reconfigure(double sampleRate, int32 maxBlockSize)
    {
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = sampleRate;
        setup.maxSamplesPerBlock = maxBlockSize;
        proc->setupProcessing(setup);
        ctx.sampleRate = sampleRate;
    }

    [[nodiscard]] int outstanding() const
    {
        int total = 0;
        for (int p = 0; p < 128; ++p) total += onCount[p] - offCount[p];
        return total;
    }
};

}  // namespace

TEST_CASE("setActive(false) does not strand sounding arp notes",
          "[processor][gradus][lifecycle][F4]")
{
    Harness h;
    h.proc->setActive(static_cast<TBool>(true));

    // Long note value so a note is still sounding when we deactivate: 1/2 note
    // at 120 BPM is ~58k samples, far longer than the run below.
    Krate::Test::ParameterChanges setupParams;
    setupParams.add(kArpTempoSyncId, 1.0);
    setupParams.add(kArpNoteValueId, 16.0 / 20.0);  // 1/2 note

    h.noteOn(60);
    h.runBlock(&setupParams);
    h.runBlocks(4);

    // A note must actually be sounding, otherwise the test proves nothing.
    const int soundingBeforeDeactivate = h.outstanding();
    INFO("outstanding note-ons at deactivate: " << soundingBeforeDeactivate);
    REQUIRE(soundingBeforeDeactivate > 0);

    // Host deactivates, then reactivates and resumes processing.
    h.proc->setActive(static_cast<TBool>(false));
    h.proc->setActive(static_cast<TBool>(true));
    h.runBlock();

    INFO("outstanding after reactivation + one block: " << h.outstanding());
    REQUIRE(h.outstanding() == 0);

    h.proc->setActive(static_cast<TBool>(false));
    h.proc->terminate();
}

TEST_CASE("GMF-001: setupProcessing between deactivate and reactivate does not strand arp notes",
          "[processor][gradus][lifecycle][flush]")
{
    // deactivate -> setupProcessing -> activate is the standard VST3 sample-rate
    // / block-size change sequence (setupProcessing is only legal while
    // inactive). setupProcessing calls arpCore_.prepare() -> reset(), which used
    // to wipe the panic obligation recorded by setActive(false) *and* the note
    // list it would have released, while pendingDeactivateFlush_ stayed true so
    // setActive(true) still skipped its own reset. midiDelay_ is untouched by
    // setupProcessing, so echo NoteOffs still fired -- the two flush paths were
    // asymmetric and the arp NoteOns were stranded downstream.
    Harness h;
    h.proc->setActive(static_cast<TBool>(true));

    Krate::Test::ParameterChanges setupParams;
    setupParams.add(kArpTempoSyncId, 1.0);
    setupParams.add(kArpNoteValueId, 16.0 / 20.0);  // 1/2 note

    h.noteOn(60);
    h.noteOn(64);
    h.noteOn(67);
    h.runBlock(&setupParams);
    h.runBlocks(4);

    const int soundingBeforeDeactivate = h.outstanding();
    INFO("outstanding note-ons at deactivate: " << soundingBeforeDeactivate);
    REQUIRE(soundingBeforeDeactivate > 0);

    h.proc->setActive(static_cast<TBool>(false));
    h.reconfigure(48000.0, 1024);
    h.proc->setActive(static_cast<TBool>(true));
    h.runBlock();

    for (int p = 0; p < 128; ++p) {
        INFO("pitch " << p << ": on=" << h.onCount[p] << " off=" << h.offCount[p]);
        REQUIRE(h.offCount[p] >= h.onCount[p]);
    }

    h.proc->setActive(static_cast<TBool>(false));
    h.proc->terminate();
}

TEST_CASE("setActive(false) does not strand pending MIDI-delay echoes",
          "[processor][gradus][lifecycle][midi-delay][F4]")
{
    Harness h;
    h.proc->setActive(static_cast<TBool>(true));

    // Echoes whose NoteOn has been emitted but whose NoteOff is still pending
    // are the other half of the obligation: midiDelay_.reset() used to discard
    // them silently.
    Krate::Test::ParameterChanges setupParams;
    setupParams.add(kArpTempoSyncId, 1.0);
    setupParams.add(kArpNoteValueId, 16.0 / 20.0);       // 1/2 note
    setupParams.add(kArpMidiDelayLaneLengthId, 0.0);      // length 1 -> step 0
    setupParams.add(kArpMidiDelayActiveStep0Id, 1.0);
    setupParams.add(kArpMidiDelayFeedbackStep0Id, 0.25);  // 4 echoes
    setupParams.add(kArpMidiDelayTimeModeStep0Id, 0.0);   // Free
    setupParams.add(kArpMidiDelayTimeStep0Id, 0.0955);    // ~200 ms

    h.noteOn(72);
    h.runBlock(&setupParams);
    // ~200 ms is ~17 blocks; run past the first couple of echoes so at least
    // one echo NoteOn has been emitted with its NoteOff still outstanding.
    h.runBlocks(40);

    const int soundingBeforeDeactivate = h.outstanding();
    INFO("outstanding note-ons at deactivate: " << soundingBeforeDeactivate);
    REQUIRE(soundingBeforeDeactivate > 0);

    h.proc->setActive(static_cast<TBool>(false));
    h.proc->setActive(static_cast<TBool>(true));
    h.runBlock();

    INFO("outstanding after reactivation + one block: " << h.outstanding());
    REQUIRE(h.outstanding() == 0);

    h.proc->setActive(static_cast<TBool>(false));
    h.proc->terminate();
}

// ==============================================================================
// Block-rate audit T6.5: a re-activation resets the arp as a fresh instance is (BR-128), and a re-setup at another
// rate plays the fresh random pattern (BR-199).
// ==============================================================================

namespace {

int totalNoteOns(const Harness& h)
{
    int total = 0;
    for (const int n : h.onCount) total += n;
    return total;
}

struct TimedNoteOn {
    int64 position;
    int16 pitch;
    bool operator==(const TimedNoteOn&) const = default;
};

/// One block of `numSamples` (at most kBlockSize) through the Harness, collecting NoteOns at their position since
/// `clock` (advanced by the block).
void runShortBlock(Harness& h, int32 numSamples, int64& clock, std::vector<TimedNoteOn>& noteOns,
                   IParameterChanges* params = nullptr)
{
    h.outEvents.clear();
    h.data.numSamples = numSamples;
    h.data.inputParameterChanges = params ? params : &h.noParams;
    h.proc->process(h.data);
    h.inEvents.clear();
    const int32 count = h.outEvents.getEventCount();
    for (int32 i = 0; i < count; ++i) {
        Event e{};
        if (h.outEvents.getEvent(i, e) != kResultTrue) continue;
        if (e.type == Event::kNoteOnEvent) noteOns.push_back({clock + e.sampleOffset, e.noteOn.pitch});
    }
    h.ctx.projectTimeSamples += numSamples;
    clock += numSamples;
}

constexpr double kRandomModeNorm = 6.0 / 11.0;  // ArpMode::Random = index 6 of Gradus's 12 modes

std::vector<TimedNoteOn> playRandomTriadAt96k(Harness& h)
{
    Krate::Test::ParameterChanges params;
    params.add(kArpModeId, kRandomModeNorm);
    h.ctx.projectTimeSamples = 0;
    h.noteOn(60);
    h.noteOn(64);
    h.noteOn(67);
    int64 clock = 0;
    std::vector<TimedNoteOn> noteOns;
    runShortBlock(h, 64, clock, noteOns, &params);
    for (int b = 1; b < 4 * 96000 / 64; ++b) runShortBlock(h, 64, clock, noteOns);  // 4 s: 16 steps of the 1/8 default
    return noteOns;
}

}  // namespace

TEST_CASE("BR-128: a key held across deactivation does not keep the arp running",
          "[processor][gradus][lifecycle][BR-128]")
{
    Harness h;
    h.proc->setActive(static_cast<TBool>(true));
    h.noteOn(60);  // never released
    h.runBlocks(8);
    REQUIRE(totalNoteOns(h) > 0);

    h.proc->setActive(static_cast<TBool>(false));
    h.proc->setActive(static_cast<TBool>(true));  // no setupProcessing in between
    h.runBlock();
    INFO("outstanding after reactivation + one block: " << h.outstanding());
    REQUIRE(h.outstanding() == 0);

    const int noteOnsBefore = totalNoteOns(h);
    h.runBlocks(static_cast<int>(2.0 * kSampleRate) / kBlockSize);
    INFO("NoteOns emitted after the first block of the re-activation: " << totalNoteOns(h) - noteOnsBefore);
    CHECK(totalNoteOns(h) == noteOnsBefore);

    h.proc->setActive(static_cast<TBool>(false));
    h.proc->terminate();
}

TEST_CASE("BR-199: re-setup at another rate plays the fresh random pattern",
          "[processor][gradus][lifecycle][BR-199]")
{
    Harness live;
    live.proc->setActive(static_cast<TBool>(true));
    Krate::Test::ParameterChanges params;
    params.add(kArpModeId, kRandomModeNorm);
    live.noteOn(60);
    live.noteOn(64);
    live.noteOn(67);
    live.runBlock(&params);
    live.runBlocks(static_cast<int>(2.0 * kSampleRate) / kBlockSize);
    REQUIRE(totalNoteOns(live) > 8);

    live.proc->setActive(static_cast<TBool>(false));
    live.reconfigure(96000.0, 64);
    live.proc->setActive(static_cast<TBool>(true));
    const auto liveNoteOns = playRandomTriadAt96k(live);

    Harness fresh;
    fresh.reconfigure(96000.0, 64);
    fresh.proc->setActive(static_cast<TBool>(true));
    const auto freshNoteOns = playRandomTriadAt96k(fresh);

    REQUIRE(freshNoteOns.size() > 8);
    size_t firstDiff = 0;
    while (firstDiff < liveNoteOns.size() && firstDiff < freshNoteOns.size()
           && liveNoteOns[firstDiff] == freshNoteOns[firstDiff])
        ++firstDiff;
    INFO("live " << liveNoteOns.size() << " NoteOns, fresh " << freshNoteOns.size() << "; first difference at NoteOn "
                 << firstDiff
                 << (firstDiff < liveNoteOns.size() && firstDiff < freshNoteOns.size()
                         ? " (live pitch " + std::to_string(liveNoteOns[firstDiff].pitch) + " at "
                               + std::to_string(liveNoteOns[firstDiff].position) + ", fresh pitch "
                               + std::to_string(freshNoteOns[firstDiff].pitch) + " at "
                               + std::to_string(freshNoteOns[firstDiff].position) + ")"
                         : std::string()));
    CHECK(liveNoteOns == freshNoteOns);

    live.proc->setActive(static_cast<TBool>(false));
    live.proc->terminate();
    fresh.proc->setActive(static_cast<TBool>(false));
    fresh.proc->terminate();
}

// ==============================================================================
// Block-rate audit T9.46: the ev-groove reconfigure rows are the performed Dice overlay R17 (b) keeps, not a rate
// difference. An instance that rolled Dice twice before a move plays after it exactly what a fresh instance given the
// same two rolls plays; a fresh instance that never rolled plays another pattern.
// ==============================================================================

namespace {

struct TimedEvent {
    int64 position;
    int type;
    int16 pitch;
    float velocity;
    bool operator==(const TimedEvent&) const = default;
};

enum class MoveKind : std::uint8_t { Reconfigure, Reactivate, SetStateAfterSetup };

struct Move {
    const char* name;
    double fromRate;
    int32 fromBlock;
    double toRate;
    int32 toBlock;
    MoveKind kind;
};

void sizeBuffers(Harness& h, int32 n)
{
    h.outL.assign(static_cast<size_t>(n), 0.0f);
    h.outR.assign(static_cast<size_t>(n), 0.0f);
    h.channels[0] = h.outL.data();
    h.channels[1] = h.outR.data();
}

/// The ev-groove scenario's arp parameters that shape what a Dice overlay changes (Spice 0.6, ratchet, condition and
/// velocity lanes), the four held notes and, when `rolls`, its two Dice rolls (0.8007 s, released 0.9011 s, 2.0003 s).
/// Plays `seconds` at `rate` in blocks of `block`; returns every NoteOn at its position (the NoteOffs a live instance
/// flushes for notes it held across the move are not what the ev-groove rows compare).
std::vector<TimedEvent> playGroove(Harness& h, double rate, int32 block, double seconds, bool notes, bool rolls)
{
    sizeBuffers(h, block);
    h.data.numSamples = block;
    h.ctx.projectTimeSamples = 0;
    std::vector<TimedEvent> events;
    bool roll1 = false;
    bool release1 = false;
    bool roll2 = false;
    const auto total = static_cast<int64>(seconds * rate);
    for (int64 clock = 0; clock < total; clock += block) {
        Krate::Test::ParameterChanges params;
        if (clock == 0) {
            params.add(kArpSpiceId, 0.6);
            params.add(kArpHumanizeId, 0.4);
            params.add(kArpRatchetLaneLengthId, 3.0 / 31.0);
            params.add(kArpRatchetDecayId, 0.3);
            params.add(kArpConditionLaneLengthId, 2.0 / 31.0);
            params.add(kArpConditionLaneStep0Id + 1, 3.0 / 17.0);
            params.add(kArpConditionLaneStep0Id + 2, 6.0 / 17.0);
            params.add(kArpVelocityLaneLengthId, 2.0 / 31.0);
            params.add(kArpVelocityLaneStep0Id + 1, 0.5);
            params.add(kArpVelocityLaneStep0Id + 2, 0.75);
            if (notes) {
                h.noteOn(60);
                h.noteOn(64);
                h.noteOn(67);
                h.noteOn(71);
            }
        }
        const double t = static_cast<double>(clock) / rate;
        if (rolls && !roll1 && t >= 0.8007) { params.add(kArpDiceTriggerId, 1.0); roll1 = true; }
        if (rolls && roll1 && !release1 && t >= 0.9011) { params.add(kArpDiceTriggerId, 0.0); release1 = true; }
        if (rolls && !roll2 && t >= 2.0003) { params.add(kArpDiceTriggerId, 1.0); roll2 = true; }

        h.outEvents.clear();
        h.data.inputParameterChanges = &params;
        h.proc->process(h.data);
        h.inEvents.clear();
        const int32 count = h.outEvents.getEventCount();
        for (int32 i = 0; i < count; ++i) {
            Event e{};
            if (h.outEvents.getEvent(i, e) != kResultTrue) continue;
            if (e.type == Event::kNoteOnEvent)
                events.push_back({clock + e.sampleOffset, 0, e.noteOn.pitch, e.noteOn.velocity});
        }
        h.ctx.projectTimeSamples += block;
    }
    return events;
}

void performMove(Harness& h, const Move& m)
{
    h.proc->setActive(static_cast<TBool>(false));
    IPtr<MemoryStream> state;
    if (m.kind == MoveKind::SetStateAfterSetup) {
        state = owned(new MemoryStream());
        REQUIRE(h.proc->getState(state) == kResultOk);
        state->seek(0, IBStream::kIBSeekSet, nullptr);
    }
    if (m.kind != MoveKind::Reactivate) h.reconfigure(m.toRate, m.toBlock);
    if (state) REQUIRE(h.proc->setState(state) == kResultOk);
    h.proc->setActive(static_cast<TBool>(true));
}

constexpr double kGrooveFirstPlay = 2.2;
constexpr double kGrooveWindow = 0.75;

}  // namespace

TEST_CASE("BR-199: a moved instance keeps the performed Dice overlay, a fresh one given the same rolls matches it",
          "[processor][gradus][lifecycle][BR-199]")
{
    const std::array<Move, 6> moves{{
        {"44.1k/512 -> 96k/64", 44100.0, 512, 96000.0, 64, MoveKind::Reconfigure},
        {"192k/64 -> 44.1k/512", 192000.0, 64, 44100.0, 512, MoveKind::Reconfigure},
        {"44.1k/64 -> 44.1k/8192", 44100.0, 64, 44100.0, 8192, MoveKind::Reconfigure},
        {"44.1k/8192 -> 44.1k/32", 44100.0, 8192, 44100.0, 32, MoveKind::Reconfigure},
        {"44.1k/512 reactivate", 44100.0, 512, 44100.0, 512, MoveKind::Reactivate},
        {"44.1k/512 setState after setup", 44100.0, 512, 44100.0, 512, MoveKind::SetStateAfterSetup},
    }};

    for (const Move& m : moves) {
        DYNAMIC_SECTION(m.name)
        {
            // live: played the scenario (two rolls) before the move, then plays it again with no roll.
            Harness live;
            live.reconfigure(m.fromRate, m.fromBlock);
            live.proc->setActive(static_cast<TBool>(true));
            playGroove(live, m.fromRate, m.fromBlock, kGrooveFirstPlay, true, true);
            performMove(live, m);
            const auto liveEvents = playGroove(live, m.toRate, m.toBlock, kGrooveWindow, true, false);

            // twin: the same two rolls (no notes held), the same move, the same second play.
            Harness twin;
            twin.reconfigure(m.fromRate, m.fromBlock);
            twin.proc->setActive(static_cast<TBool>(true));
            playGroove(twin, m.fromRate, m.fromBlock, kGrooveFirstPlay, false, true);
            performMove(twin, m);
            const auto twinEvents = playGroove(twin, m.toRate, m.toBlock, kGrooveWindow, true, false);

            // fresh: configured directly at the target, never rolled.
            Harness fresh;
            fresh.reconfigure(m.toRate, m.toBlock);
            fresh.proc->setActive(static_cast<TBool>(true));
            const auto freshEvents = playGroove(fresh, m.toRate, m.toBlock, kGrooveWindow, true, false);

            REQUIRE(liveEvents.size() > 4);
            CHECK(liveEvents == twinEvents);
            CHECK(liveEvents != freshEvents);

            for (Harness* h : {&live, &twin, &fresh}) {
                h->proc->setActive(static_cast<TBool>(false));
                h->proc->terminate();
            }
        }
    }
}

// Gradus audit GRA-019: in Sequencer mode a transport that plays on through a re-activation is a play edge, and the
// play edge reset the arp before it could send the NoteOffs setActive(false) had recorded. Live has no play edge, so
// the F4 / GMF-001 cases above never saw it.
TEST_CASE("Sequencer: re-activation while the transport plays does not strand the sounding note",
          "[processor][gradus][lifecycle][sequencer]")
{
    Harness h;
    double ppq = 0.0;
    std::vector<int> started;  // pitches of the NoteOns since the last clear
    // One call at the musical position, which runs on while the transport plays.
    const auto call = [&](bool playing, IParameterChanges* params = nullptr) {
        h.ctx.state = ProcessContext::kTempoValid | ProcessContext::kTimeSigValid |
                      ProcessContext::kProjectTimeMusicValid |
                      (playing ? static_cast<Steinberg::uint32>(ProcessContext::kPlaying) : 0u);
        h.ctx.projectTimeMusic = ppq;
        h.runBlock(params);
        for (int32 i = 0; i < h.outEvents.getEventCount(); ++i) {
            Event e{};
            if (h.outEvents.getEvent(i, e) == kResultTrue && e.type == Event::kNoteOnEvent) {
                started.push_back(e.noteOn.pitch);
            }
        }
        if (playing) ppq += kBlockSize / h.ctx.sampleRate * 2.0;  // 120 BPM
    };
    const auto checkNothingHangs = [&h] {
        for (size_t p = 0; p < 128; ++p) {
            INFO("pitch " << p << ": on=" << h.onCount[p] << " off=" << h.offCount[p]);
            CHECK(h.onCount[p] == h.offCount[p]);
        }
    };

    Krate::Test::ParameterChanges pattern;  // 1/8, 8 steps with the pitches 60..67
    pattern.add(kArpSequencerNoteLaneLengthId, 7.0 / 31.0);
    for (int i = 0; i < 8; ++i) {
        pattern.add(static_cast<ParamID>(kArpSequencerNoteLaneStep0Id + i), (60 + i) / 127.0);
        pattern.add(static_cast<ParamID>(kArpSequencerNoteLaneRestStep0Id + i), 0.0);
    }

    h.proc->setActive(static_cast<TBool>(true));

    SECTION("re-activated while a note sounds") {
        const bool newRate = GENERATE(false, true);
        CAPTURE(newRate);
        pattern.add(kArpSourceModeId, 1.0);
        call(true, &pattern);
        for (int b = 0; b < 200 && (h.outstanding() != 1 || started.size() < 3); ++b) call(true);
        REQUIRE(h.outstanding() == 1);
        REQUIRE(started == std::vector<int>{60, 61, 62});

        h.proc->setActive(static_cast<TBool>(false));
        if (newRate) h.reconfigure(48000.0, kBlockSize);
        h.proc->setActive(static_cast<TBool>(true));
        started.clear();
        call(true);
        CHECK(started.empty());  // the play edge waits for the next grid line (ruling on GRA-021)
        for (int b = 0; b < 50 && started.empty(); ++b) call(true);
        CHECK(started == std::vector<int>{63});  // and goes on with the step of the song position
        CHECK(ppq > 1.5);  // that call held the grid line of step 3
        CHECK(ppq - kBlockSize / h.ctx.sampleRate * 2.0 <= 1.5);
        for (int b = 0; b < 190; ++b) call(false);  // stopped, 2 s
        checkNothingHangs();
        CHECK(h.outstanding() == 0);
    }

    SECTION("Source goes from Live to Sequencer in the call in which the transport starts") {
        h.noteOn(72);
        call(false, &pattern);
        for (int b = 0; b < 50 && h.outstanding() != 1; ++b) call(false);
        REQUIRE(h.outstanding() == 1);  // Live plays 72 with the transport stopped

        Krate::Test::ParameterChanges toSequencer;
        toSequencer.add(kArpSourceModeId, 1.0);
        call(true, &toSequencer);
        Event up{};
        up.type = Event::kNoteOffEvent;
        up.noteOff.pitch = 72;
        up.noteOff.noteId = -1;
        h.inEvents.addEvent(up);
        for (int b = 0; b < 190; ++b) call(false);
        checkNothingHangs();
    }

    h.proc->setActive(static_cast<TBool>(false));
    h.proc->terminate();
}

}} // namespace KRATE_UNITY_ID
