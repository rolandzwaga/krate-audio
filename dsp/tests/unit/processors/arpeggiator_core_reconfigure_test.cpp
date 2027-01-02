// arpeggiator_core_reconfigure_test.cpp
// Block-rate audit T6.5 (BR-199, BR-128): a re-prepared or re-activated ArpeggiatorCore plays what a fresh one
// plays. prepare() and resetRetainingPanicNoteOff() start every PRNG from its construction seed; reset() alone keeps
// the continuous randomness of FR-035 (bar, loop and transport restarts call it mid-performance).
//
// This is the event-stream form of checkResetEqualsFresh (tests/test_helpers/dsp_partition_check.h), which compares
// float renders an event producer does not make: the same three steps (a fresh factory, use then re-prepare, the
// same render), compared as event vectors at absolute sample positions.
#include "arpeggiator_core_test_helpers.h"

#include <krate/dsp/core/chord_generator.h>

#include <algorithm>
#include <cstddef>
#include <map>
#include <sstream>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr std::array<uint8_t, 4> kChord{60, 64, 67, 71};

/// Settings that make every generator draw: the selector (Random / Walk / Markov), probability conditions
/// (conditionRng_), length jitter on the condition lane (lengthJitterRng_), a chord step strummed in Random
/// direction (strumRandomState_), humanize (humanizeRng_) and spice over the Dice overlays (spiceDiceRng_ draws in
/// triggerDice()).
void configure(ArpeggiatorCore& arp, ArpMode mode) {
    arp.setEnabled(true);
    arp.setMode(mode);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.conditionLane().setLength(4);
    for (size_t i = 0; i < 4; ++i) {
        arp.conditionLane().setStep(i, static_cast<uint8_t>(TrigCondition::Prob50));
    }
    arp.setLaneLengthJitter(5, 2);  // 5 = condition lane
    arp.chordLane().setLength(3);
    arp.chordLane().setStep(2, static_cast<uint8_t>(ChordType::Triad));
    arp.setStrumTime(20.0f);
    arp.setStrumDirection(2);  // Random
    arp.setHumanize(0.4f);
    arp.setSpice(0.6f);
}

void pressChord(ArpeggiatorCore& arp) {
    for (const uint8_t n : kChord) arp.noteOn(n, 100);
}

BlockContext makeContext(double sampleRate, size_t blockSize) {
    BlockContext ctx{};
    ctx.sampleRate = sampleRate;
    ctx.blockSize = blockSize;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;
    return ctx;
}

std::vector<ArpEvent> run(ArpeggiatorCore& arp, double sampleRate, size_t blockSize, double seconds) {
    BlockContext ctx = makeContext(sampleRate, blockSize);
    const auto blocks = static_cast<size_t>(seconds * sampleRate) / blockSize;
    return collectEvents(arp, ctx, blocks);
}

bool sameEvent(const ArpEvent& a, const ArpEvent& b) {
    return a.type == b.type && a.note == b.note && a.velocity == b.velocity && a.sampleOffset == b.sampleOffset;
}

std::string describe(const ArpEvent& e) {
    std::ostringstream s;
    const char* kind = "skip";
    if (e.type == ArpEvent::Type::NoteOn) {
        kind = "on";
    } else if (e.type == ArpEvent::Type::NoteOff) {
        kind = "off";
    }
    s << kind
      << " note " << static_cast<int>(e.note) << " vel " << static_cast<int>(e.velocity) << " at "
      << e.sampleOffset;
    return s.str();
}

/// Index of the first event where the two streams differ (a missing tail counts), or -1 when equal.
std::ptrdiff_t firstMismatch(const std::vector<ArpEvent>& a, const std::vector<ArpEvent>& b) {
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        if (!sameEvent(a[i], b[i])) return static_cast<std::ptrdiff_t>(i);
    }
    if (a.size() != b.size()) return static_cast<std::ptrdiff_t>(n);
    return -1;
}

std::string mismatchReport(const std::vector<ArpEvent>& live, const std::vector<ArpEvent>& fresh) {
    const std::ptrdiff_t i = firstMismatch(live, fresh);
    std::ostringstream s;
    s << "live " << live.size() << " events, fresh " << fresh.size() << " events";
    if (i >= 0) {
        const auto k = static_cast<size_t>(i);
        s << "; first difference at event " << i << ": live "
          << (k < live.size() ? describe(live[k]) : std::string("<none>")) << ", fresh "
          << (k < fresh.size() ? describe(fresh[k]) : std::string("<none>"));
    }
    return s.str();
}

/// A core configured for `mode`, prepared at 44.1 kHz / 512, Dice rolled, chord held, played for 3 s.
void useAt44k(ArpeggiatorCore& arp, ArpMode mode, bool rollDice) {
    arp.prepare(44100.0, 512);
    configure(arp, mode);
    if (rollDice) arp.triggerDice();
    pressChord(arp);
    const auto firstLife = run(arp, 44100.0, 512, 3.0);
    REQUIRE(filterNoteOns(firstLife).size() > 8);
}

void checkPrepareEqualsFresh(ArpMode mode) {
    ArpeggiatorCore live;
    useAt44k(live, mode, true);
    live.prepare(96000.0, 64);

    ArpeggiatorCore fresh;
    configure(fresh, mode);
    fresh.prepare(96000.0, 64);

    // The Dice overlays survive prepare() (ruling R17 (b)); a roll on both puts them on the same draws.
    live.triggerDice();
    fresh.triggerDice();
    pressChord(live);
    pressChord(fresh);
    const auto liveEvents = run(live, 96000.0, 64, 3.0);
    const auto freshEvents = run(fresh, 96000.0, 64, 3.0);

    REQUIRE(filterNoteOns(freshEvents).size() > 8);
    INFO(mismatchReport(liveEvents, freshEvents));
    CHECK(firstMismatch(liveEvents, freshEvents) == -1);
}

}  // namespace

TEST_CASE("ArpeggiatorCore: prepare after use plays what a fresh core plays",
          "[processors][arpeggiator][reconfigure][BR-199]") {
    SECTION("Random") { checkPrepareEqualsFresh(ArpMode::Random); }
    SECTION("Walk") { checkPrepareEqualsFresh(ArpMode::Walk); }
    SECTION("Markov") { checkPrepareEqualsFresh(ArpMode::Markov); }
}

TEST_CASE("ArpeggiatorCore: reset keeps the continuous randomness, resetRetainingPanicNoteOff starts from the seeds",
          "[processors][arpeggiator][reconfigure][BR-128]") {
    ArpeggiatorCore fresh;
    configure(fresh, ArpMode::Random);
    fresh.prepare(44100.0, 512);
    pressChord(fresh);
    const auto freshEvents = run(fresh, 44100.0, 512, 3.0);
    REQUIRE(filterNoteOns(freshEvents).size() > 8);

    SECTION("reset() does not repeat the fresh sequence (FR-035)") {
        ArpeggiatorCore live;
        useAt44k(live, ArpMode::Random, false);
        live.reset();
        pressChord(live);
        const auto liveEvents = run(live, 44100.0, 512, 3.0);
        INFO(mismatchReport(liveEvents, freshEvents));
        CHECK(firstMismatch(liveEvents, freshEvents) != -1);
    }

    SECTION("resetRetainingPanicNoteOff() repeats the fresh sequence") {
        ArpeggiatorCore live;
        useAt44k(live, ArpMode::Random, false);
        live.resetRetainingPanicNoteOff();
        pressChord(live);
        const auto liveEvents = run(live, 44100.0, 512, 3.0);
        INFO(mismatchReport(liveEvents, freshEvents));
        CHECK(firstMismatch(liveEvents, freshEvents) == -1);
    }

    SECTION("a panic requested before it still releases the sounding notes") {
        ArpeggiatorCore live;
        live.prepare(44100.0, 512);
        configure(live, ArpMode::Random);
        pressChord(live);

        // Play block by block until a note is sounding at a block end.
        BlockContext ctx = makeContext(44100.0, 512);
        std::array<ArpEvent, 128> buf{};
        std::map<int, int> sounding;
        auto anySounding = [&sounding] {
            for (const auto& [note, count] : sounding) {
                if (count > 0) return true;
            }
            return false;
        };
        for (int b = 0; b < 1000 && (b < 40 || !anySounding()); ++b) {
            const size_t n = live.processBlock(ctx, buf);
            for (size_t i = 0; i < n; ++i) {
                if (buf[i].type == ArpEvent::Type::NoteOn) ++sounding[buf[i].note];
                else if (buf[i].type == ArpEvent::Type::NoteOff) --sounding[buf[i].note];
            }
            ctx.transportPositionSamples += 512;
        }
        REQUIRE(anySounding());

        live.requestPanicNoteOff();
        live.resetRetainingPanicNoteOff();
        const size_t n = live.processBlock(ctx, buf);
        std::map<int, int> released;
        for (size_t i = 0; i < n; ++i) {
            CHECK(buf[i].type != ArpEvent::Type::NoteOn);
            if (buf[i].type == ArpEvent::Type::NoteOff) ++released[buf[i].note];
        }
        for (const auto& [note, count] : sounding) {
            INFO("note " << note << " sounding " << count << " released " << released[note]);
            CHECK(released[note] >= count);
        }
    }
}

// Gradus audit T2.6 (GRA-028): a humanized step releases the notes before it up to 20 ms late, and until then the
// release waits in the deferred queue only. Deactivating there must not lose it.
TEST_CASE("Deferred releases survive resetRetainingPanicNoteOff", "[processors][arpeggiator][reconfigure][stuck]") {
    const auto base = [](ArpeggiatorCore& arp) {
        arp.prepare(48000.0, 50);
        arp.setEnabled(true);
        arp.setMode(ArpMode::Up);
        arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
        arp.setGateLength(150.0f);
        arp.setHumanize(1.0f);
        for (const uint8_t key : {48, 61, 74}) arp.noteOn(key, 100);
    };
    const auto triads = [](ArpeggiatorCore& arp) {
        arp.chordLane().setLength(1);
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
    };

    // Deactivate and activate at every block end of the first eight steps: every NoteOn ever sent gets a NoteOff.
    const auto checkEveryStop = [](const auto& configure) {
        const StopSweepResult r = sweepStops(configure,
                                             [](ArpeggiatorCore& arp, BlockContext&) {
                                                 arp.requestPanicNoteOff();
                                                 arp.resetRetainingPanicNoteOff();
                                             },
                                             size_t{8} * 6000);
        INFO(r.stops << " stops, the first that leaves a note hanging at sample " << r.firstHang);
        CHECK(r.soundingAtStop > r.stops / 2);
        CHECK(r.hangs == 0);
    };

    SECTION("chord lane steps of different roots") {
        checkEveryStop([&](ArpeggiatorCore& arp) {
            base(arp);
            triads(arp);
        });
    }
    SECTION("chords that slide into each other") {
        checkEveryStop([&](ArpeggiatorCore& arp) {
            base(arp);
            triads(arp);
            arp.setSlideReleasesPrevious(true);  // as Gradus does
            arp.modifierLane().setLength(1);
            arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepSlide));
        });
    }
    SECTION("ratcheted single notes") {
        checkEveryStop([&](ArpeggiatorCore& arp) {
            base(arp);
            arp.ratchetLane().setLength(1);
            arp.ratchetLane().setStep(0, static_cast<uint8_t>(2));
        });
    }
}

}} // namespace KRATE_UNITY_ID
