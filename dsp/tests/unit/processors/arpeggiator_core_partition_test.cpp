// ==============================================================================
// ArpeggiatorCore under host partitions: time is kept at the event cap, late NoteOns are deferred
// ==============================================================================
// Block-rate audit T2.18 (BR-030, BR-072, BR-071, BR-078; design 2.15, ruling R11 (a)).
//
// The driver behaves like Gradus: per host call it builds the call's BlockContext (PPQ from the constant tempo when
// the run has one, syncToMusicalPosition once per call), then calls the THREE-argument processBlock with a fresh
// 128-entry span and, while the core returns consumedSamples < the piece length, calls again with a fresh span and
// the context advanced by consumedSamples. Every event is converted to its absolute sample (call start + piece start
// + sampleOffset). The reference is one call per 512 samples; every plan of standardPartitions() must give EXACTLY
// the same stream: count, order, type, note, velocity and absolute sample (B1 for event output, no tolerance: one
// build, one code path).
// ==============================================================================

#include <krate/dsp/processors/arpeggiator_core.h>

#include "dsp_partition_check.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

struct AbsEvent {
    ArpEvent::Type type = ArpEvent::Type::NoteOn;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    std::int64_t sample = 0;
    bool operator==(const AbsEvent&) const = default;
};

struct HostRun {
    double fs = 44100.0;
    double tempo = 120.0;
    bool ppq = false;  ///< true: the host reports a steady PPQ and the arp syncs to it every call
    std::int64_t total = 0;
};

struct DriveResult {
    std::vector<AbsEvent> events;
    std::size_t offsetsOutOfCall = 0;  ///< emitted sampleOffsets outside [0, consumed) (0 when consumed is 0)
    bool stalled = false;              ///< a call made no progress
};

double ppqAt(const HostRun& run, std::int64_t sample) {
    return static_cast<double>(sample) * run.tempo / 60.0 / run.fs;
}

BlockContext contextAt(const HostRun& run, std::int64_t sample, std::size_t blockSize) {
    BlockContext ctx;
    ctx.sampleRate = run.fs;
    ctx.blockSize = blockSize;
    ctx.tempoBPM = run.tempo;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = sample;
    if (run.ppq) {
        ctx.projectTimeMusic = ppqAt(run, sample);
        ctx.projectTimeMusicValid = true;
    }
    return ctx;
}

/// Gradus's loop over one host call, through the three-argument overload.
DriveResult driveThreeArg(ArpeggiatorCore& arp, const HostRun& run, const std::vector<std::size_t>& sizes) {
    DriveResult r;
    std::int64_t start = 0;
    std::size_t call = 0;
    while (start < run.total) {
        const auto n = static_cast<std::size_t>(
            std::min<std::int64_t>(static_cast<std::int64_t>(sizes[call++ % sizes.size()]), run.total - start));
        if (run.ppq) arp.syncToMusicalPosition(ppqAt(run, start));
        std::size_t done = 0;
        std::size_t zeroProgress = 0;
        do {
            const std::int64_t pieceStart = start + static_cast<std::int64_t>(done);
            const BlockContext piece = contextAt(run, pieceStart, n - done);
            std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
            std::size_t consumed = 0;
            const std::size_t count = arp.processBlock(piece, events, consumed);
            for (std::size_t i = 0; i < count; ++i) {
                const std::size_t walked = std::max<std::size_t>(consumed, 1);
                if (events[i].sampleOffset < 0 || std::cmp_greater_equal(events[i].sampleOffset, walked)) {
                    ++r.offsetsOutOfCall;
                }
                r.events.push_back({events[i].type, events[i].note, events[i].velocity,
                                    pieceStart + events[i].sampleOffset});
            }
            done += consumed;
            zeroProgress = (consumed == 0) ? zeroProgress + 1 : 0;
            if (zeroProgress > 4) {
                r.stalled = true;
                return r;
            }
        } while (done < n);
        start += static_cast<std::int64_t>(n);
    }
    return r;
}

/// One two-argument call per host call (the overload tools and older tests use).
std::vector<AbsEvent> driveTwoArg(ArpeggiatorCore& arp, const HostRun& run, std::size_t callSize) {
    std::vector<AbsEvent> out;
    std::int64_t start = 0;
    while (start < run.total) {
        const auto n = static_cast<std::size_t>(
            std::min<std::int64_t>(static_cast<std::int64_t>(callSize), run.total - start));
        if (run.ppq) arp.syncToMusicalPosition(ppqAt(run, start));
        std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
        const std::size_t count = arp.processBlock(contextAt(run, start, n), events);
        for (std::size_t i = 0; i < count; ++i) {
            out.push_back({events[i].type, events[i].note, events[i].velocity, start + events[i].sampleOffset});
        }
        start += static_cast<std::int64_t>(n);
    }
    return out;
}

using Setup = std::function<void(ArpeggiatorCore&, double fs)>;

/// Asserts the stream of every standard plan equals the 512-sample reference exactly.
void requireEqualUnderEveryPlan(const Setup& setup, const HostRun& run) {
    ArpeggiatorCore refArp;
    setup(refArp, run.fs);
    const DriveResult ref = driveThreeArg(refArp, run, {Krate::TestSupport::kPartitionReferenceBlock});
    REQUIRE_FALSE(ref.stalled);
    REQUIRE(ref.offsetsOutOfCall == 0);
    REQUIRE(ref.events.size() > 100);
    CHECK(refArp.deferredOverflowCount() == 0);

    for (const auto& plan : Krate::TestSupport::standardPartitions()) {
        ArpeggiatorCore arp;
        setup(arp, run.fs);
        const DriveResult got = driveThreeArg(arp, run, plan.sizes);
        INFO("plan " << plan.name << ": " << got.events.size() << " events, reference " << ref.events.size());
        REQUIRE_FALSE(got.stalled);
        CHECK(got.offsetsOutOfCall == 0);
        CHECK(arp.deferredOverflowCount() == 0);
        const std::size_t n = std::min(got.events.size(), ref.events.size());
        std::size_t firstMismatch = n;
        for (std::size_t i = 0; i < n; ++i) {
            if (!(got.events[i] == ref.events[i])) {
                firstMismatch = i;
                break;
            }
        }
        if (firstMismatch < n) {
            const auto& e = ref.events[firstMismatch];
            const auto& g = got.events[firstMismatch];
            INFO("first mismatch #" << firstMismatch << ": reference type " << static_cast<int>(e.type) << " note "
                                    << static_cast<int>(e.note) << " vel " << static_cast<int>(e.velocity) << " at "
                                    << e.sample << ", got type " << static_cast<int>(g.type) << " note "
                                    << static_cast<int>(g.note) << " vel " << static_cast<int>(g.velocity) << " at "
                                    << g.sample);
            CHECK(firstMismatch == n);
        }
        CHECK(got.events.size() == ref.events.size());
    }
}

void setupEventCap(ArpeggiatorCore& arp, double fs) {
    arp.prepare(fs, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Chord);
    arp.setTempoSync(false);
    arp.setFreeRate(50.0f);
    arp.setGateLength(80.0f);
    arp.ratchetLane().setStep(0, std::uint8_t{4});
    for (const int note : {60, 62, 64, 65, 67, 69, 71, 72}) arp.noteOn(static_cast<std::uint8_t>(note), 100);
}

void setupStrumChord(ArpeggiatorCore& arp, double fs, float humanize, NoteValue value) {
    arp.prepare(fs, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Chord);
    arp.setTempoSync(true);
    arp.setNoteValue(value, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setStrumTime(100.0f);
    arp.setStrumDirection(0);  // Up
    arp.setHumanize(humanize);
    for (const int note : {60, 64, 67, 72}) arp.noteOn(static_cast<std::uint8_t>(note), 100);
}

/// One stretch of the host transport: stopped, or playing from startPpq (the host looped back to it when loop is set).
struct TransportSegment {
    std::int64_t length = 0;
    bool playing = false;
    double startPpq = 0.0;
    bool loop = false;
};

/// Gradus's loop over host calls through a transport timeline: the calls are cut by `sizes` (cycled) inside each
/// segment, so every transport change falls on a call start; a loop is notified and the position synced before the
/// segment's first call, as Gradus acts on the host-call facts before its first slice.
std::vector<AbsEvent> driveTransport(ArpeggiatorCore& arp, double fs, double tempo,
                                     const std::vector<TransportSegment>& segments,
                                     const std::vector<std::size_t>& sizes) {
    std::vector<AbsEvent> out;
    std::int64_t segmentStart = 0;
    std::size_t call = 0;
    for (const auto& segment : segments) {
        if (segment.loop) arp.notifyTransportLoop();
        std::int64_t done = 0;
        while (done < segment.length) {
            const auto n = static_cast<std::size_t>(
                std::min<std::int64_t>(static_cast<std::int64_t>(sizes[call++ % sizes.size()]), segment.length - done));
            const std::int64_t start = segmentStart + done;
            const double ppq = segment.startPpq + static_cast<double>(done) * tempo / 60.0 / fs;
            if (segment.playing) arp.syncToMusicalPosition(ppq);
            std::size_t walked = 0;
            do {
                BlockContext piece;
                piece.sampleRate = fs;
                piece.blockSize = n - walked;
                piece.tempoBPM = tempo;
                piece.isPlaying = segment.playing;
                piece.transportPositionSamples = start + static_cast<std::int64_t>(walked);
                if (segment.playing) {
                    piece.projectTimeMusic = ppq + static_cast<double>(walked) * tempo / 60.0 / fs;
                    piece.projectTimeMusicValid = true;
                }
                std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
                std::size_t consumed = 0;
                const std::size_t count = arp.processBlock(piece, events, consumed);
                for (std::size_t i = 0; i < count; ++i) {
                    out.push_back({events[i].type, events[i].note, events[i].velocity,
                                   start + static_cast<std::int64_t>(walked) + events[i].sampleOffset});
                }
                walked += consumed;
            } while (walked < n);
            done += static_cast<std::int64_t>(n);
        }
        segmentStart += segment.length;
    }
    return out;
}

}  // namespace

// RULE-1203-ARP-PLAY-EDGE (BR-172 follow-up, T3.38): on the play edge of a host-synced call the transport restart
// re-started the step clock after the host sync, so the clock ran unsynced until the next call's sync: 512 samples
// later at 512, too late at 4096 and 8192. The stream after a transport start (and a loop) from a PPQ that is not on a
// step boundary must be the same for every way of cutting the calls; the first step still fires at the play edge.
TEST_CASE("ArpeggiatorCore_PlayEdgeSyncsInTheSameCall", "[processors][arpeggiator][partition]") {
    constexpr double fs = 44100.0;
    constexpr double tempo = 120.0;
    constexpr double quarterPerSixteenth = 0.25;
    // Play edges 37 %, 62 % and 81 % into a sixteenth (5512.5 samples): each next grid step is more than 512 away.
    const std::vector<TransportSegment> timeline{
        {.length = 10000, .playing = false},
        {.length = 88200, .playing = true, .startPpq = 8.0 + 0.37 * quarterPerSixteenth},
        {.length = 66150, .playing = true, .startPpq = 4.0 + 0.62 * quarterPerSixteenth, .loop = true},
        {.length = 7000, .playing = false},
        {.length = 66150, .playing = true, .startPpq = 20.0 + 0.81 * quarterPerSixteenth},
    };
    const std::vector<std::int64_t> playEdges{10000, 98200, 171350};

    for (const float swing : {0.0f, 30.0f}) {
        INFO("swing " << swing << " %");
        const auto setup = [swing](ArpeggiatorCore& arp) {
            arp.prepare(fs, 512);
            arp.setEnabled(true);
            arp.setMode(ArpMode::Up);
            arp.setTempoSync(true);
            arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
            arp.setGateLength(50.0f);
            arp.setSwing(swing);
            for (const int note : {60, 64, 67}) arp.noteOn(static_cast<std::uint8_t>(note), 100);
        };

        ArpeggiatorCore refArp;
        setup(refArp);
        const auto ref = driveTransport(refArp, fs, tempo, timeline, {Krate::TestSupport::kPartitionReferenceBlock});
        REQUIRE(ref.size() > 40);
        // FR-023 / FR-025: the first step of every transport start (and the loop) fires at the play edge.
        for (const std::int64_t edge : playEdges) {
            INFO("play edge at " << edge);
            CHECK(std::any_of(ref.begin(), ref.end(), [edge](const AbsEvent& e) {
                return e.type == ArpEvent::Type::NoteOn && e.sample == edge;
            }));
        }

        std::vector<Krate::TestSupport::PartitionPlan> plans = Krate::TestSupport::standardPartitions();
        plans.push_back({.name = "4096", .sizes = {4096}});
        for (const auto& plan : plans) {
            ArpeggiatorCore arp;
            setup(arp);
            const auto got = driveTransport(arp, fs, tempo, timeline, plan.sizes);
            INFO("plan " << plan.name << ": " << got.size() << " events, reference " << ref.size());
            const std::size_t n = std::min(got.size(), ref.size());
            std::size_t firstMismatch = n;
            for (std::size_t i = 0; i < n; ++i) {
                if (!(got[i] == ref[i])) {
                    firstMismatch = i;
                    break;
                }
            }
            if (firstMismatch < n) {
                const auto& e = ref[firstMismatch];
                const auto& g = got[firstMismatch];
                INFO("first mismatch #" << firstMismatch << ": reference type " << static_cast<int>(e.type) << " note "
                                        << static_cast<int>(e.note) << " at " << e.sample << ", got type "
                                        << static_cast<int>(g.type) << " note " << static_cast<int>(g.note) << " at "
                                        << g.sample);
                CHECK(firstMismatch == n);
            }
            CHECK(got.size() == ref.size());
        }
    }
}

// BR-030 / BR-072: the walk stopped at the 128-event cap and discarded the rest of the call's time.
TEST_CASE("ArpCore_EventCapKeepsTime", "[processors][arpeggiator_core][block-rate]") {
    const HostRun run{.fs = 44100.0, .tempo = 120.0, .ppq = false, .total = 3 * 44100};

    SECTION("three-argument overload: every plan equals the 512 reference") {
        requireEqualUnderEveryPlan(setupEventCap, run);
    }

    SECTION("two-argument overload at 8192: events are dropped, time is not") {
        ArpeggiatorCore refArp;
        setupEventCap(refArp, run.fs);
        const DriveResult ref = driveThreeArg(refArp, run, {512});
        std::set<std::int64_t> refNoteOnSamples;
        for (const auto& e : ref.events) {
            if (e.type == ArpEvent::Type::NoteOn) refNoteOnSamples.insert(e.sample);
        }
        REQUIRE(refNoteOnSamples.size() > 100);

        ArpeggiatorCore arp;
        setupEventCap(arp, run.fs);
        const auto got = driveTwoArg(arp, run, 8192);
        std::size_t noteOns = 0;
        std::size_t displaced = 0;
        std::int64_t lastNoteOn = -1;
        for (const auto& e : got) {
            if (e.type != ArpEvent::Type::NoteOn) continue;
            ++noteOns;
            lastNoteOn = e.sample;
            if (!refNoteOnSamples.contains(e.sample)) ++displaced;
        }
        INFO(noteOns << " NoteOns at 8192, " << displaced << " not at a reference NoteOn sample, last at "
                     << lastNoteOn << ", reference last at " << *refNoteOnSamples.rbegin());
        REQUIRE(noteOns > 0);
        CHECK(displaced == 0);
        // Time was kept: the last step of the run still fires (one 882-sample step from the end at most).
        CHECK(lastNoteOn >= *refNoteOnSamples.rbegin() - 882);
    }
}

// BR-071: humanize and strum offsets were clamped into the call, so a late NoteOn landed on the call's last sample.
TEST_CASE("ArpCore_StrumHumanizeAtTrueOffsets", "[processors][arpeggiator_core][block-rate]") {
    const HostRun run{.fs = 44100.0, .tempo = 120.0, .ppq = true, .total = 4 * 44100};
    requireEqualUnderEveryPlan(
        [](ArpeggiatorCore& arp, double fs) { setupStrumChord(arp, fs, 1.0f, NoteValue::Eighth); }, run);
}

// BR-078: strum time is in ms; the call's length must not limit it at any rate.
TEST_CASE("ArpCore_StrumTimeInMsAtEveryRate", "[processors][arpeggiator_core][block-rate]") {
    for (const double fs : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        INFO("fs " << fs);
        ArpeggiatorCore arp;
        setupStrumChord(arp, fs, 0.0f, NoteValue::Quarter);
        const HostRun run{.fs = fs, .tempo = 120.0, .ppq = false, .total = static_cast<std::int64_t>(fs * 0.4)};
        const DriveResult r = driveThreeArg(arp, run, {512});
        REQUIRE_FALSE(r.stalled);
        CHECK(r.offsetsOutOfCall == 0);
        std::vector<std::int64_t> onsets;
        for (const auto& e : r.events) {
            if (e.type == ArpEvent::Type::NoteOn && onsets.size() < 4) onsets.push_back(e.sample);
        }
        REQUIRE(onsets.size() == 4);
        for (std::size_t i = 0; i < 4; ++i) {
            const double ms = static_cast<double>(onsets[i] - onsets[0]) * 1000.0 / fs;
            const double expected = 100.0 * static_cast<double>(i) / 3.0;
            INFO("note " << i << " at " << ms << " ms, expected " << expected << " ms");
            CHECK(std::abs(ms - expected) <= 1.0);
        }
    }
}

// R11 (a): a negative humanize offset is clamped at the step; late offsets are exact.
TEST_CASE("ArpCore_NegativeHumanizeClampsAtStep", "[processors][arpeggiator_core][block-rate]") {
    const HostRun run{.fs = 44100.0, .tempo = 120.0, .ppq = false, .total = 10 * 44100};
    const auto setup = [](ArpeggiatorCore& arp, float humanize) {
        arp.prepare(44100.0, 512);
        arp.setEnabled(true);
        arp.setMode(ArpMode::Up);
        arp.setTempoSync(true);
        arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
        arp.setGateLength(50.0f);
        arp.setHumanize(humanize);
        arp.noteOn(60, 100);
    };
    ArpeggiatorCore refArp;
    setup(refArp, 0.0f);
    ArpeggiatorCore arp;
    setup(arp, 1.0f);
    const DriveResult ref = driveThreeArg(refArp, run, {512});
    const DriveResult got = driveThreeArg(arp, run, {512});
    std::vector<std::int64_t> refOns;
    std::vector<std::int64_t> gotOns;
    for (const auto& e : ref.events) if (e.type == ArpEvent::Type::NoteOn) refOns.push_back(e.sample);
    for (const auto& e : got.events) if (e.type == ArpEvent::Type::NoteOn) gotOns.push_back(e.sample);
    REQUIRE(refOns.size() >= 70);
    REQUIRE(gotOns.size() >= refOns.size() - 1);
    std::int64_t earliest = 0;
    std::int64_t latest = 0;
    std::size_t late = 0;
    for (std::size_t i = 0; i < std::min(refOns.size(), gotOns.size()); ++i) {
        const std::int64_t d = gotOns[i] - refOns[i];
        earliest = std::min(earliest, d);
        latest = std::max(latest, d);
        if (d > 0) ++late;
    }
    INFO("earliest " << earliest << ", latest " << latest << ", late NoteOns " << late);
    CHECK(earliest >= 0);
    CHECK(latest <= 882);
    CHECK(late > 0);
}

}} // namespace KRATE_UNITY_ID
