// ==============================================================================
// Sequencer Transport-Gating Tests (spec 142, FR-031 at the Processor boundary)
// ==============================================================================
// Bug repro: in Source = Sequencer mode the plugin ignores the host transport.
// Gradus::Processor::process() hard-codes BlockContext::isPlaying = true on every
// block, so when the user presses Stop in the DAW the sequencer keeps clocking and
// keeps emitting note-ons. Spec 142 requires Sequencer playback to follow the host
// transport (spec.md US1: "When the host transport starts ... Then the plugin emits
// the programmed notes ... at the configured tempo").
//
// The free-running behavior is CORRECT for Live (held-note) mode — a hardware-style
// arp clocks off held notes without a transport — so the fix must gate isPlaying on
// transport ONLY in Sequencer mode. A companion test below pins that Live mode keeps
// emitting while the transport is stopped (no regression).
//
// Reference: specs/142-gradus-piano-roll-sequencer/spec.md (US1, FR-031)
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <sstream>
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

using ParamChanges = Krate::Test::ParameterChanges;
using TestEventList = Krate::Test::EventList;

struct CapturedMidi {
    int64_t absoluteSample;
    bool    isNoteOn;
    int16_t pitch;
};

// Shared driver: owns the processor, the buffers, and the ProcessContext, and
// runs one block at a time, draining emitted MIDI events into `dest`.
struct ProcDriver {
    static constexpr double kSampleRate = 44100.0;
    static constexpr int32  kBlockSize  = 512;

    std::unique_ptr<Gradus::Processor> proc = std::make_unique<Gradus::Processor>();
    std::vector<float> outL = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    float* outChannels[2] = { outL.data(), outR.data() };
    AudioBusBuffers outputBus{};
    TestEventList inEvents;
    TestEventList outEvents;
    ProcessContext ctx{};
    ProcessData data{};
    int64_t blockStart = 0;

    ProcDriver() {
        proc->initialize(nullptr);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = kBlockSize;
        proc->setupProcessing(setup);
        proc->setActive(static_cast<TBool>(true));

        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = outChannels;

        ctx.tempo = 120.0;
        ctx.timeSigNumerator = 4;
        ctx.timeSigDenominator = 4;
        ctx.sampleRate = kSampleRate;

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

    ~ProcDriver() {
        proc->setActive(static_cast<TBool>(false));
        proc->terminate();
    }

    // transportPlaying drives ProcessContext::kPlaying for this block.
    void runBlock(IParameterChanges* params, bool transportPlaying,
                  std::vector<CapturedMidi>& dest) {
        inEvents.clear();
        outEvents.clear();
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);

        ctx.state = ProcessContext::kTempoValid
                  | (transportPlaying ? ProcessContext::kPlaying : 0);
        ctx.projectTimeSamples = blockStart;

        data.inputParameterChanges = params;
        proc->process(data);

        int32 n = outEvents.getEventCount();
        for (int32 i = 0; i < n; ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultTrue) continue;
            if (e.type == Event::kNoteOnEvent) {
                dest.push_back({blockStart + e.sampleOffset, true, e.noteOn.pitch});
            } else if (e.type == Event::kNoteOffEvent) {
                dest.push_back({blockStart + e.sampleOffset, false, e.noteOff.pitch});
            }
        }
        blockStart += kBlockSize;
    }
};

// Program a 4-step Sequencer pattern (60/62/64/65, all play) at a 1/16 rate so
// step boundaries fall every ~11 blocks @ 120 BPM — fast enough that the buggy
// always-playing path fires several note-ons across a multi-block stop window.
void buildSequencerSetup(ParamChanges& p) {
    using namespace Gradus;
    p.add(kArpSourceModeId, 1.0);                       // Sequencer
    p.add(kArpTempoSyncId, 1.0);                        // tempo-synced
    p.add(kArpNoteValueId, 7.0 / 29.0);                 // "1/16" (dropdown index 7)
    p.add(kArpSequencerNoteLaneLengthId, 3.0 / 31.0);   // length 4
    const int pitches[4] = {60, 62, 64, 65};
    for (int i = 0; i < 4; ++i) {
        p.add(static_cast<ParamID>(kArpSequencerNoteLaneStep0Id + i),
              pitches[i] / 127.0);
        p.add(static_cast<ParamID>(kArpSequencerNoteLaneRestStep0Id + i), 0.0); // play
    }
}

int countNoteOns(const std::vector<CapturedMidi>& v) {
    return static_cast<int>(std::count_if(
        v.begin(), v.end(), [](const CapturedMidi& c) { return c.isNoteOn; }));
}

}  // namespace

TEST_CASE("Sequencer follows host transport: Stop halts note emission (FR-031)",
          "[gradus][processor][sequencer][transport][spec142]")
{
    ProcDriver d;
    ParamChanges setupParams;
    buildSequencerSetup(setupParams);
    ParamChanges none;

    // --- Phase A: transport PLAYING. Configure + clock a few blocks. ---
    std::vector<CapturedMidi> whilePlaying;
    d.runBlock(&setupParams, /*transportPlaying=*/true, whilePlaying);   // block 0
    for (int b = 0; b < 24; ++b)                                          // ~12 steps
        d.runBlock(&none, /*transportPlaying=*/true, whilePlaying);

    // Control: the sequencer must actually play while the transport rolls.
    INFO("note-ons while playing: " << countNoteOns(whilePlaying));
    REQUIRE(countNoteOns(whilePlaying) >= 2);

    // --- Phase B: transport STOPPED. No NEW note-ons may be emitted. ---
    std::vector<CapturedMidi> whileStopped;
    for (int b = 0; b < 40; ++b)                                          // ~3.6 steps
        d.runBlock(&none, /*transportPlaying=*/false, whileStopped);

    INFO("note-ons after stop: " << countNoteOns(whileStopped));
    CHECK(countNoteOns(whileStopped) == 0);

    // No stuck notes: every note-on across the whole run gets a note-off.
    std::vector<CapturedMidi> all = whilePlaying;
    all.insert(all.end(), whileStopped.begin(), whileStopped.end());
    int ons = 0;
    int offs = 0;
    for (const auto& c : all) (c.isNoteOn ? ons : offs)++;
    INFO("total ons=" << ons << " offs=" << offs);
    CHECK(offs >= ons);
}

TEST_CASE("GMF-002: Sequencer stop-then-play flushes in-flight echoes without stranding NoteOffs",
          "[gradus][processor][sequencer][transport][echo]")
{
    // The rising transport-play edge called midiDelay_.reset(), which zeroes
    // pendingCount_ with no NoteOff emission. midiDelay_.process() runs every
    // block regardless of transport (only arp step generation is gated), so
    // echo NoteOns keep reaching the host while stopped with their NoteOffs
    // still pending -- reset() then discarded those obligations. setActive(false)
    // deliberately uses flushWithNoteOffs() for exactly this reason; the
    // transport edge is the same situation (the host is still listening).
    ProcDriver d;
    using namespace Gradus;

    ParamChanges setupParams;
    buildSequencerSetup(setupParams);
    // MIDI-delay lane: length 1 (step 0 only), active, 8 echoes, ~200 ms Free.
    // Gate scaling stays at 100% (it compounds geometrically, and 200% would
    // give the 8th echo a ~40 s gate that no drain phase could outlast); the
    // default 80%-of-delay gate already leaves echoes sounding with their
    // NoteOff pending across the transport edge, which is what this pins.
    setupParams.add(kArpMidiDelayLaneLengthId, 0.0);
    setupParams.add(kArpMidiDelayActiveStep0Id, 1.0);
    setupParams.add(kArpMidiDelayFeedbackStep0Id, 0.5);       // 8 echoes
    setupParams.add(kArpMidiDelayTimeModeStep0Id, 0.0);       // Free
    setupParams.add(kArpMidiDelayTimeStep0Id, 0.0955);        // ~200 ms
    setupParams.add(kArpMidiDelayGateScaleStep0Id, 90.0 / 190.0);  // 100%
    setupParams.add(kArpMidiDelayVelDecayStep0Id, 0.0);       // no velocity decay
    ParamChanges none;

    std::vector<CapturedMidi> all;
    d.runBlock(&setupParams, /*transportPlaying=*/true, all);
    for (int b = 0; b < 60; ++b)
        d.runBlock(&none, /*transportPlaying=*/true, all);

    // Guard against a vacuous pass: echoes must actually be in flight. The
    // sequencer emits one NoteOn per step; with 8 echoes per step the capture
    // holds far more NoteOns than steps if echoes are really being produced.
    const int onsBeforeStop = countNoteOns(all);
    INFO("note-ons before stop: " << onsBeforeStop);
    REQUIRE(onsBeforeStop > 8);

    // Stop for one block, then resume: the rising edge hits the reset.
    d.runBlock(&none, /*transportPlaying=*/false, all);
    d.runBlock(&none, /*transportPlaying=*/true, all);
    for (int b = 0; b < 60; ++b)
        d.runBlock(&none, /*transportPlaying=*/true, all);

    // Drain: stop the transport (no new steps) and run long enough for the whole
    // echo tail to play out -- 8 echoes x ~200 ms is ~1.6 s ~= 140 blocks. At
    // quiescence every NoteOn ever emitted must have been closed, so a leftover
    // imbalance is a genuinely stranded note rather than one still sounding.
    for (int b = 0; b < 260; ++b)
        d.runBlock(&none, /*transportPlaying=*/false, all);

    std::array<int, 128> ons{};
    std::array<int, 128> offs{};
    for (const auto& c : all) {
        if (c.pitch < 0 || c.pitch > 127) continue;
        (c.isNoteOn ? ons : offs)[static_cast<size_t>(c.pitch)]++;
    }
    for (int p = 0; p < 128; ++p) {
        INFO("pitch " << p << ": on=" << ons[static_cast<size_t>(p)]
                      << " off=" << offs[static_cast<size_t>(p)]);
        REQUIRE(offs[static_cast<size_t>(p)] >= ons[static_cast<size_t>(p)]);
    }
}

TEST_CASE("Live mode free-runs while transport is stopped (no regression)",
          "[gradus][processor][live][transport][spec142]")
{
    // Live (held-note) mode is a classic arp: it must keep clocking off held
    // notes even when the transport is stopped. The transport-gating fix must
    // NOT touch this path.
    ProcDriver d;
    using namespace Gradus;

    // Source = Live (default 0), tempo-synced, 1/16 rate.
    ParamChanges setupParams;
    setupParams.add(kArpSourceModeId, 0.0);
    setupParams.add(kArpTempoSyncId, 1.0);
    setupParams.add(kArpNoteValueId, 7.0 / 29.0);

    std::vector<CapturedMidi> captured;
    d.runBlock(&setupParams, /*transportPlaying=*/false, captured);

    // Hold a note so the Live arp has something to clock. runBlock() clears
    // inEvents at the top of the block, so stage the note-on first, then drive a
    // block with no param changes — the arp latches the held note internally and
    // keeps clocking it on subsequent (empty) blocks.
    d.inEvents.addNoteOn(60, 1.0f);
    d.proc->process(d.data);
    d.blockStart += ProcDriver::kBlockSize;

    ParamChanges none;
    for (int b = 0; b < 40; ++b)
        d.runBlock(&none, /*transportPlaying=*/false, captured);

    INFO("Live note-ons while stopped: " << countNoteOns(captured));
    CHECK(countNoteOns(captured) >= 2);
}

// =============================================================================
// The song position decides the step (Gradus audit T2.9, GRA-021; ruling (a): silent until the next grid line)
// =============================================================================

namespace {

constexpr double kBeatSamples = 22050.0;  // 120 BPM at 44.1 kHz
constexpr double kOnePosition = 2.5 / kBeatSamples;  // positions this close (in beats) are the same one

struct SongNote {
    double ppq;
    int pitch;
    int velocity;
};

std::string describeSongNotes(const std::vector<SongNote>& notes)
{
    std::ostringstream s;
    for (const auto& n : notes) s << n.pitch << "/" << n.velocity << "@" << n.ppq << " ";
    return s.str();
}

/// Plays the Sequencer through a list of stretches of the song; each one after the first is a jump of the playing host.
class SongPlayer {
public:
    explicit SongPlayer(ParamChanges& setup)
    {
        ParamChanges none;
        std::vector<CapturedMidi> ignored;
        d_.runBlock(&setup, /*transportPlaying=*/false, ignored);
        for (int i = 0; i < 8; ++i) d_.runBlock(&none, /*transportPlaying=*/false, ignored);
        REQUIRE(ignored.empty());
    }

    /// Plays from beat to beat, the last block cut at the end. cycleLength > 0: the host loops the cycleLength beats
    /// before cycleEnd and wraps inside a block; `to` counts on over the wraps.
    std::vector<SongNote> play(double from, double to, double cycleEnd = 0.0, double cycleLength = 0.0)
    {
        std::vector<SongNote> notes;
        const auto fold = [&](double ppq) {
            while (cycleLength > 0.0 && ppq >= cycleEnd - kOnePosition) ppq -= cycleLength;
            return ppq;
        };
        const auto total = std::llround((to - from) * kBeatSamples);
        for (long long done = 0; done < total; done += d_.data.numSamples) {
            const double raw = from + static_cast<double>(done) / kBeatSamples;
            d_.data.numSamples = static_cast<int32>(std::min<long long>(ProcDriver::kBlockSize, total - done));
            d_.ctx.state = ProcessContext::kPlaying | ProcessContext::kTempoValid | ProcessContext::kTimeSigValid
                         | ProcessContext::kProjectTimeMusicValid;
            if (cycleLength > 0.0) {
                d_.ctx.state |= ProcessContext::kCycleValid | ProcessContext::kCycleActive;
                d_.ctx.cycleStartMusic = cycleEnd - cycleLength;
                d_.ctx.cycleEndMusic = cycleEnd;
            }
            d_.ctx.projectTimeMusic = raw;
            while (cycleLength > 0.0 && d_.ctx.projectTimeMusic >= cycleEnd) d_.ctx.projectTimeMusic -= cycleLength;
            d_.ctx.projectTimeSamples = std::llround(d_.ctx.projectTimeMusic * kBeatSamples);
            d_.inEvents.clear();
            d_.outEvents.clear();
            d_.data.inputParameterChanges = nullptr;
            d_.proc->process(d_.data);
            collect(raw, fold, notes);
        }
        d_.data.numSamples = ProcDriver::kBlockSize;
        return notes;
    }

    /// Stops the transport; returns the number of pitches that sound on.
    size_t stop()
    {
        ParamChanges none;
        std::vector<CapturedMidi> midi;
        for (int i = 0; i < 4; ++i) d_.runBlock(&none, /*transportPlaying=*/false, midi);
        for (const auto& m : midi) sounding_[static_cast<size_t>(m.pitch)] = m.isNoteOn;
        return static_cast<size_t>(std::count(sounding_.begin(), sounding_.end(), true));
    }

private:
    template <typename Fold>
    void collect(double raw, const Fold& fold, std::vector<SongNote>& notes)
    {
        for (int32 i = 0; i < d_.outEvents.getEventCount(); ++i) {
            Event e{};
            if (d_.outEvents.getEvent(i, e) != kResultTrue) continue;
            if (e.type == Event::kNoteOnEvent) {
                notes.push_back({fold(raw + e.sampleOffset / kBeatSamples), e.noteOn.pitch,
                                 static_cast<int>(std::lround(e.noteOn.velocity * 127.0f))});
                sounding_[static_cast<size_t>(e.noteOn.pitch)] = true;
            } else if (e.type == Event::kNoteOffEvent) {
                sounding_[static_cast<size_t>(e.noteOff.pitch)] = false;
            }
        }
    }

    ProcDriver d_;
    std::array<bool, 128> sounding_{};
};

/// 1/8 notes, a pattern of the six pitches 60 to 65.
void buildSixStepPattern(ParamChanges& p)
{
    using namespace Gradus;
    p.add(kArpSourceModeId, 1.0);                      // Sequencer
    p.add(kArpTempoSyncId, 1.0);
    p.add(kArpNoteValueId, 10.0 / 29.0);               // 1/8
    p.add(kArpSequencerNoteLaneLengthId, 5.0 / 31.0);  // length 6
    for (int i = 0; i < 6; ++i) {
        p.add(static_cast<ParamID>(kArpSequencerNoteLaneStep0Id + i), (60 + i) / 127.0);
        p.add(static_cast<ParamID>(kArpSequencerNoteLaneRestStep0Id + i), 0.0);  // play
    }
}

/// What the six steps play on the 1/8 grid lines of [from, to): the pitch follows from the position alone. Before beat 0
/// the pattern runs on backwards, so the sixth step is the last one before it.
std::vector<SongNote> sixStepsBetween(double from, double to)
{
    std::vector<SongNote> notes;
    for (int step = static_cast<int>(std::floor(from * 2.0)); step * 0.5 < to - kOnePosition; ++step) {
        if (step * 0.5 >= from - kOnePosition) notes.push_back({step * 0.5, 60 + ((step % 6) + 6) % 6, 100});
    }
    return notes;
}

/// The notes of `song` in [from, to).
std::vector<SongNote> notesBetween(const std::vector<SongNote>& song, double from, double to)
{
    std::vector<SongNote> notes;
    std::copy_if(song.begin(), song.end(), std::back_inserter(notes),
                 [=](const SongNote& n) { return n.ppq >= from - kOnePosition && n.ppq < to - kOnePosition; });
    return notes;
}

void checkSongNotes(const std::vector<SongNote>& played, const std::vector<SongNote>& expected)
{
    INFO("played pitch/velocity@beat: " << describeSongNotes(played));
    INFO("expected:                   " << describeSongNotes(expected));
    CHECK(std::equal(played.begin(), played.end(), expected.begin(), expected.end(),
                     [](const SongNote& a, const SongNote& b) {
                         return std::abs(a.ppq - b.ppq) <= kOnePosition && a.pitch == b.pitch && a.velocity == b.velocity;
                     }));
    for (size_t i = 1; i < played.size(); ++i) {
        // A song that loops goes back; otherwise two notes are at least half a step apart (exactly that at Swing 50 %).
        if (played[i].ppq > played[i - 1].ppq) CHECK(played[i].ppq - played[i - 1].ppq >= 0.25 - kOnePosition);
    }
}

}  // namespace

TEST_CASE("Sequencer: the note at a song position does not depend on where playback started",
          "[gradus][processor][sequencer][transport]")
{
    ParamChanges setup;
    buildSixStepPattern(setup);

    SECTION("playback starts at beat 0, 1, 1.49 and 2") {
        for (const double start : {0.0, 1.0, 1.49, 2.0}) {
            INFO("start at beat " << start);
            SongPlayer song(setup);
            checkSongNotes(song.play(start, 7.9), sixStepsBetween(start, 7.9));
            CHECK(song.stop() == 0);
        }
    }

    SECTION("a locate from 3.7 to 9, to 9.2 and to 8.7 while playing") {
        // 3.7 is inside a sounding note; 8.7 stands at the same place within its step as 3.7.
        for (const double target : {9.0, 9.2, 8.7}) {
            INFO("locate to beat " << target);
            SongPlayer song(setup);
            checkSongNotes(song.play(2.0, 3.7), sixStepsBetween(2.0, 3.7));
            checkSongNotes(song.play(target, 11.9), sixStepsBetween(target, 11.9));
            CHECK(song.stop() == 0);
        }
    }

    SECTION("a loop from 4 to 1, the host cuts its block there") {
        SongPlayer song(setup);
        checkSongNotes(song.play(2.0, 4.0), sixStepsBetween(2.0, 4.0));
        for (int pass = 0; pass < 2; ++pass) {
            INFO("pass " << pass + 2);
            checkSongNotes(song.play(1.0, 4.0), sixStepsBetween(1.0, 4.0));
        }
        CHECK(song.stop() == 0);
    }

    SECTION("a loop from 4 to 1, the host wraps inside a block") {
        SongPlayer song(setup);
        const auto played = song.play(2.0, 9.9, 4.0, 3.0);
        std::vector<SongNote> expected = sixStepsBetween(2.0, 4.0);
        for (const double end : {4.0, 3.9}) {
            const auto pass = sixStepsBetween(1.0, end);
            expected.insert(expected.end(), pass.begin(), pass.end());
        }
        checkSongNotes(played, expected);
        CHECK(song.stop() == 0);
    }

    // Everything that counts steps comes from the position: what the song plays from beat 0 is the reference.
    const auto checkAgainstSongStart = [&setup] {
        SongPlayer fromStart(setup);
        const auto reference = fromStart.play(0.0, 11.9);
        REQUIRE(reference.size() > 8);
        for (const double start : {1.0, 1.49, 2.0, 3.5}) {
            INFO("start at beat " << start);
            SongPlayer song(setup);
            checkSongNotes(song.play(start, 11.9), notesBetween(reference, start, 11.9));
            CHECK(song.stop() == 0);
        }
        INFO("locate from beat 2.2 to 7.5");
        SongPlayer song(setup);
        checkSongNotes(song.play(1.0, 2.2), notesBetween(reference, 1.0, 2.2));
        checkSongNotes(song.play(7.5, 11.9), notesBetween(reference, 7.5, 11.9));
        CHECK(song.stop() == 0);
    };

    SECTION("with Swing 50 %") {
        setup.add(Gradus::kArpSwingId, 50.0 / 75.0);
        checkAgainstSongStart();
    }

    SECTION("with lanes of other lengths, speeds and swing") {
        using namespace Gradus;
        setup.add(kArpVelocityLaneLengthId, 4.0 / 31.0);  // length 5
        for (int i = 0; i < 5; ++i) setup.add(static_cast<ParamID>(kArpVelocityLaneStep0Id + i), 0.2 * (i + 1));
        setup.add(kArpVelocityLaneSpeedId, 1.0 / 9.0);    // 0.5x
        setup.add(kArpVelocityLaneSwingId, 50.0 / 75.0);
        setup.add(kArpSequencerNoteLaneSpeedId, 2.0 / 9.0);  // 0.75x
        checkAgainstSongStart();
    }

    SECTION("with conditions that count the lane's cycles") {
        using namespace Gradus;
        setup.add(kArpConditionLaneLengthId, 2.0 / 31.0);  // length 3: Always, 1:2, 2:3
        setup.add(static_cast<ParamID>(kArpConditionLaneStep0Id + 1),
                  static_cast<int>(Krate::DSP::TrigCondition::Ratio_1_2) / 17.0);
        setup.add(static_cast<ParamID>(kArpConditionLaneStep0Id + 2),
                  static_cast<int>(Krate::DSP::TrigCondition::Ratio_2_3) / 17.0);
        checkAgainstSongStart();
    }
}

// =============================================================================
// A count-in: the host starts before beat 0 (Gradus audit T2.24, GRA-U06)
// =============================================================================

TEST_CASE("Sequencer: the pattern counts backwards before beat 0", "[gradus][processor][sequencer][transport]")
{
    constexpr double kEnd = 6.9;
    constexpr std::array<double, 5> kStarts = {-0.5, -1.49, -2.0, -4.0, -8.0};
    ParamChanges setup;
    buildSixStepPattern(setup);

    /// The count-in and the song on their own: each has its defect.
    const auto checkCountIn = [](const std::vector<SongNote>& played, const std::vector<SongNote>& expected, double from,
                                 double to) {
        {
            INFO("before beat 0");
            checkSongNotes(notesBetween(played, from, 0.0), notesBetween(expected, from, 0.0));
        }
        INFO("from beat 0 on");
        checkSongNotes(notesBetween(played, 0.0, to), notesBetween(expected, 0.0, to));
    };

    SECTION("six steps, starts from half a beat to two bars before beat 0") {
        for (const double start : kStarts) {
            INFO("start at beat " << start);
            SongPlayer song(setup);
            checkCountIn(song.play(start, kEnd), sixStepsBetween(start, kEnd), start, kEnd);
            CHECK(song.stop() == 0);
        }
    }

    SECTION("a locate from before beat 0 into the song and back") {
        SongPlayer song(setup);
        checkSongNotes(song.play(-2.0, 1.2), sixStepsBetween(-2.0, 1.2));
        checkSongNotes(song.play(5.5, 7.2), sixStepsBetween(5.5, 7.2));
        checkSongNotes(song.play(-1.0, 3.4), sixStepsBetween(-1.0, 3.4));
        CHECK(song.stop() == 0);
    }

    // What plays from beat 0 in a song that starts there is the reference. The pattern repeats after `period` beats, so
    // the count-in plays what the song plays as long before a later multiple of it, `repeat`.
    const auto songAround = [](const std::vector<SongNote>& song, double repeat, double from, double to) {
        std::vector<SongNote> notes = notesBetween(song, repeat + from, repeat);
        for (auto& note : notes) note.ppq -= repeat;
        const auto after = notesBetween(song, 0.0, to);
        notes.insert(notes.end(), after.begin(), after.end());
        return notes;
    };
    const auto checkAgainstSongStart = [&](double period, double repeat) {
        SongPlayer fromStart(setup);
        const auto reference = fromStart.play(0.0, repeat + period);
        REQUIRE(reference.size() > 8);
        {
            INFO("the song repeats after " << period << " beats");
            auto again = notesBetween(reference, repeat, repeat + period - 0.1);
            for (auto& note : again) note.ppq -= period;
            checkSongNotes(again, notesBetween(reference, repeat - period, repeat - 0.1));
        }
        for (const double start : kStarts) {
            INFO("start at beat " << start);
            SongPlayer song(setup);
            checkCountIn(song.play(start, kEnd), songAround(reference, repeat, start, kEnd), start, kEnd);
            CHECK(song.stop() == 0);
        }
        INFO("a locate from before beat 0 into the song and back");
        SongPlayer song(setup);
        checkSongNotes(song.play(-2.0, 1.2), songAround(reference, repeat, -2.0, 1.2));
        checkSongNotes(song.play(5.5, 7.2), notesBetween(reference, 5.5, 7.2));
        checkSongNotes(song.play(-4.0, 3.4), songAround(reference, repeat, -4.0, 3.4));
        CHECK(song.stop() == 0);
    };

    SECTION("with Swing 50 %") {
        setup.add(Gradus::kArpSwingId, 50.0 / 75.0);
        checkAgainstSongStart(3.0, 12.0);
    }

    SECTION("with a lane at another speed and with lane swing") {
        using namespace Gradus;
        setup.add(kArpVelocityLaneLengthId, 4.0 / 31.0);  // length 5
        for (int i = 0; i < 5; ++i) setup.add(static_cast<ParamID>(kArpVelocityLaneStep0Id + i), 0.2 * (i + 1));
        setup.add(kArpVelocityLaneSpeedId, 1.0 / 9.0);  // 0.5x
        setup.add(kArpVelocityLaneSwingId, 50.0 / 75.0);
        setup.add(kArpSequencerNoteLaneSpeedId, 2.0 / 9.0);  // 0.75x
        // Two cycles of the velocity lane (its swing goes long, short over five steps) and five of the notes: 40 steps
        checkAgainstSongStart(20.0, 20.0);
    }

    SECTION("with conditions: 1:2 and 1:3 count backwards too, First plays at beat 0 and not before") {
        using namespace Gradus;
        setup.add(kArpConditionLaneLengthId, 2.0 / 31.0);  // length 3: First, 1:2, 1:3
        constexpr std::array<Krate::DSP::TrigCondition, 3> kConditions = {
            Krate::DSP::TrigCondition::First, Krate::DSP::TrigCondition::Ratio_1_2, Krate::DSP::TrigCondition::Ratio_1_3};
        for (size_t i = 0; i < kConditions.size(); ++i) {
            setup.add(static_cast<ParamID>(kArpConditionLaneStep0Id + i), static_cast<int>(kConditions.at(i)) / 17.0);
        }
        {
            SongPlayer song(setup);
            const auto atStart = song.play(-3.0, 1.4);
            CHECK(notesBetween(atStart, 0.0, 0.4).size() == 1);  // First
            CHECK(notesBetween(atStart, -1.5, -1.4).empty());    // the cycle before it
            CHECK(song.stop() == 0);
        }
        // Six cycles of the lane are 18 steps. First belongs to the first of them alone, so the count-in is read before
        // beat 18, where no cycle is the first.
        checkAgainstSongStart(9.0, 18.0);
    }
}

}} // namespace KRATE_UNITY_ID
