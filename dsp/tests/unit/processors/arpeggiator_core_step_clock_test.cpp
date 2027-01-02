// ==============================================================================
// ArpeggiatorCore step clock: partition-invariant step edges and bar lines in musical time
// ==============================================================================
// Block-rate audit T2.17 (BR-038, BR-075, BR-077, BR-138, BR-140, BR-172; design 2.11 / 2.15). The step clock is a
// MusicalStepClock: a step edge is llround of its exact position, the same absolute sample however the host cuts
// its calls; a host sync of a locked clock changes nothing, and a tempo change re-derives the next edge with the
// NEW tempo; Retrigger Beat finds the bar line in musical time, rounded as the step edges are.
//
// The driver behaves like a host: per call it takes the PPQ at the call start (from the tempo map, the same value
// in every plan), calls syncToMusicalPosition when it syncs (as Gradus does, every playing call), then
// processBlock with that call's tempo, time signature, PPQ and transportPositionSamples. Every plan is also cut at
// each scripted tempo change, so all plans see the same input. Plans compare EXACTLY (one build, one code path);
// comparisons with a computed grid allow +/- 1 sample (the test's own double arithmetic is a separately compiled
// computation, dsp/CLAUDE.md).
// ==============================================================================

#include <krate/dsp/processors/arpeggiator_core.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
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

enum class HostSync : std::uint8_t { EveryCall, FirstCall, Never };

struct TempoChange {
    std::int64_t sample = 0;
    double tempo = 120.0;
};

struct HostRun {
    double fs = 44100.0;
    std::vector<TempoChange> tempoMap{{0, 120.0}};  ///< sorted, the first at sample 0
    std::int64_t total = 0;
    bool ppqValid = true;  ///< false: no PPQ, transportPositionSamples counts samples from 0 (Ruinae's free-run)
    HostSync sync = HostSync::EveryCall;
    std::uint8_t numerator = 4;
    std::uint8_t denominator = 4;
};

struct Plan {
    std::string name;
    std::vector<std::size_t> sizes;
};

std::vector<Plan> plans() {
    std::vector<Plan> p;
    for (const std::size_t n : {std::size_t{1}, std::size_t{2}, std::size_t{7}, std::size_t{16}, std::size_t{64},
                                std::size_t{441}, std::size_t{512}, std::size_t{4096}, std::size_t{8192}}) {
        p.push_back({std::to_string(n), {n}});
    }
    p.push_back({"varying", {1, 3, 17, 64, 500, 2048, 7, 333, 8192, 129, 4095, 2}});
    p.push_back({"varying+zero", {0, 1, 3, 0, 17, 64, 500, 0, 2048, 7, 333, 8192, 129}});
    return p;
}

/// The tempo segment that holds `sample`.
std::size_t segmentAt(const HostRun& run, std::int64_t sample) {
    std::size_t s = 0;
    while (s + 1 < run.tempoMap.size() && run.tempoMap[s + 1].sample <= sample) ++s;
    return s;
}

/// The host PPQ at `sample`, from the tempo map: the same value whichever call starts there.
double ppqAt(const HostRun& run, std::int64_t sample) {
    double ppq = 0.0;
    for (std::size_t s = 0; s < run.tempoMap.size(); ++s) {
        const std::int64_t start = run.tempoMap[s].sample;
        if (start >= sample) break;
        const std::int64_t end = (s + 1 < run.tempoMap.size()) ? std::min(run.tempoMap[s + 1].sample, sample) : sample;
        ppq += static_cast<double>(end - start) * run.tempoMap[s].tempo / 60.0 / run.fs;
    }
    return ppq;
}

/// Drives a configured arp through `run` in calls of `sizes` (cycled), cut at every tempo change.
std::vector<AbsEvent> runHost(ArpeggiatorCore& arp, const HostRun& run, const std::vector<std::size_t>& sizes) {
    std::vector<AbsEvent> out;
    std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
    std::int64_t start = 0;
    std::size_t call = 0;
    bool first = true;
    while (start < run.total) {
        const std::size_t seg = segmentAt(run, start);
        std::int64_t limit = run.total;
        if (seg + 1 < run.tempoMap.size()) limit = std::min(limit, run.tempoMap[seg + 1].sample);
        const auto n = static_cast<std::size_t>(
            std::min<std::int64_t>(static_cast<std::int64_t>(sizes[call++ % sizes.size()]), limit - start));

        const double tempo = run.tempoMap[seg].tempo;
        const double ppq = ppqAt(run, start);
        BlockContext ctx;
        ctx.sampleRate = run.fs;
        ctx.blockSize = n;
        ctx.tempoBPM = tempo;
        ctx.timeSignatureNumerator = run.numerator;
        ctx.timeSignatureDenominator = run.denominator;
        ctx.isPlaying = true;
        if (run.ppqValid) {
            ctx.projectTimeMusic = ppq;
            ctx.projectTimeMusicValid = true;
            ctx.transportPositionSamples = std::llround(ppq * 60.0 / tempo * run.fs);
            if (run.sync == HostSync::EveryCall || (run.sync == HostSync::FirstCall && first)) {
                arp.syncToMusicalPosition(ppq);
            }
        } else {
            ctx.transportPositionSamples = start;
        }
        first = false;

        const std::size_t count = arp.processBlock(ctx, events);
        for (std::size_t i = 0; i < count; ++i) {
            out.push_back({events[i].type, events[i].note, events[i].velocity, start + events[i].sampleOffset});
        }
        start += static_cast<std::int64_t>(n);
    }
    return out;
}

using Setup = std::function<void(ArpeggiatorCore&)>;

std::vector<AbsEvent> render(const Setup& setup, const HostRun& run, const std::vector<std::size_t>& sizes) {
    auto arp = std::make_unique<ArpeggiatorCore>();
    arp->prepare(run.fs, 8192);
    arp->setEnabled(true);
    arp->setMode(ArpMode::Up);
    setup(*arp);
    return runHost(*arp, run, sizes);
}

std::vector<AbsEvent> noteOns(const std::vector<AbsEvent>& events) {
    std::vector<AbsEvent> ons;
    for (const auto& e : events) {
        if (e.type == ArpEvent::Type::NoteOn) ons.push_back(e);
    }
    return ons;
}

std::string describeFirstMismatch(const std::vector<AbsEvent>& ref, const std::vector<AbsEvent>& got) {
    const std::size_t n = std::min(ref.size(), got.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (!(ref[i] == got[i])) {
            return "#" + std::to_string(i) + ": 512 has note " + std::to_string(ref[i].note) + " type " +
                   std::to_string(static_cast<int>(ref[i].type)) + " at " + std::to_string(ref[i].sample) +
                   ", plan has note " + std::to_string(got[i].note) + " type " +
                   std::to_string(static_cast<int>(got[i].type)) + " at " + std::to_string(got[i].sample);
        }
    }
    return "sizes " + std::to_string(ref.size()) + " vs " + std::to_string(got.size());
}

/// Every plan renders the 512 plan's event list exactly; returns that list.
std::vector<AbsEvent> requireAllPlansAgree(const Setup& setup, const HostRun& run) {
    const auto reference = render(setup, run, {512});
    for (const auto& plan : plans()) {
        const auto events = render(setup, run, plan.sizes);
        INFO("plan " << plan.name << ": " << events.size() << " events, 512 has " << reference.size() << "; first "
                     << "mismatch " << describeFirstMismatch(reference, events));
        CHECK(events == reference);
    }
    return reference;
}

std::int64_t roundedSample(double exact) {
    return static_cast<std::int64_t>(std::llround(exact));
}

void configureChord(ArpeggiatorCore& arp) {
    arp.noteOn(60, 100);
    arp.noteOn(64, 100);
    arp.noteOn(67, 100);
}

}  // namespace

TEST_CASE("ArpeggiatorCore_SyncedStepEdgesArePartitionInvariant", "[processors][arpeggiator][block-rate]") {
    struct Case {
        const char* name;
        double tempo;
        double fs;
        NoteValue value;
        double quarters;
    };
    for (const Case c : {Case{"120 BPM 1/16 44.1k", 120.0, 44100.0, NoteValue::Sixteenth, 0.25},
                         Case{"140 BPM 1/64 44.1k", 140.0, 44100.0, NoteValue::SixtyFourth, 0.0625},
                         Case{"140 BPM 1/64 48k", 140.0, 48000.0, NoteValue::SixtyFourth, 0.0625}}) {
        INFO(c.name);
        HostRun run;
        run.fs = c.fs;
        run.tempoMap = {{0, c.tempo}};
        run.total = static_cast<std::int64_t>(10.0 * c.fs);
        const Setup setup = [&](ArpeggiatorCore& arp) {
            arp.setTempoSync(true);
            arp.setNoteValue(c.value, NoteModifier::None);
            configureChord(arp);
        };
        const auto reference = requireAllPlansAgree(setup, run);

        const double step = c.quarters * 60.0 / c.tempo * c.fs;
        const auto ons = noteOns(reference);
        const auto expectedSteps = static_cast<std::size_t>(std::floor(static_cast<double>(run.total - 1) / step)) + 1;
        CHECK(ons.size() == expectedSteps);
        for (std::size_t k = 0; k < ons.size(); ++k) {
            const std::int64_t grid = roundedSample(static_cast<double>(k) * step);
            INFO("NoteOn " << k << " at " << ons[k].sample << ", grid " << grid);
            CHECK(std::abs(ons[k].sample - grid) <= 1);
        }
    }
}

TEST_CASE("ArpeggiatorCore_TempoChangeStepLandsOnNewGrid", "[processors][arpeggiator][block-rate]") {
    constexpr double kFs = 44100.0;

    SECTION("1/2-note steps, 120 -> 140 BPM on beat 3 (mid-step)") {
        HostRun run;
        run.fs = kFs;
        run.tempoMap = {{0, 120.0}, {66150, 140.0}};  // beat 3 at 120 BPM: ppq 3.0, inside the step ppq 2..4
        run.total = 300000;
        const Setup setup = [](ArpeggiatorCore& arp) {
            arp.setTempoSync(true);
            arp.setNoteValue(NoteValue::Half, NoteModifier::None);
            configureChord(arp);
        };
        const auto reference = requireAllPlansAgree(setup, run);
        // From ppq 3.0 at sample 66150 the steps at ppq 4, 6, 8 ... sit 1, 3, 5 ... quarters of 140 BPM later.
        std::vector<std::int64_t> grid;
        for (double q = 4.0; q < 20.0; q += 2.0) {
            const auto s = roundedSample(66150.0 + (q - 3.0) * 60.0 / 140.0 * kFs);
            if (s < run.total) grid.push_back(s);
        }
        std::vector<AbsEvent> after;
        for (const auto& e : noteOns(reference)) {
            if (e.sample >= 66150) after.push_back(e);
        }
        REQUIRE(after.size() == grid.size());
        for (std::size_t i = 0; i < grid.size(); ++i) {
            INFO("NoteOn " << i << " after the change at " << after[i].sample << ", grid " << grid[i]);
            CHECK(std::abs(after[i].sample - grid[i]) <= 1);
        }
    }

    SECTION("1/16, swing 50 %, 120 -> 140 BPM on a step boundary") {
        HostRun run;
        run.fs = kFs;
        run.tempoMap = {{0, 120.0}, {44100, 140.0}};  // ppq 2.0: a pair boundary of the 1/16 grid
        run.total = 140000;
        const Setup setup = [](ArpeggiatorCore& arp) {
            arp.setTempoSync(true);
            arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
            arp.setSwing(50.0f);
            configureChord(arp);
        };
        const auto reference = requireAllPlansAgree(setup, run);
        // Pairs start every 0.5 quarters from ppq 2.0; the long half lasts 0.25 x 1.5 = 0.375 quarters.
        std::vector<std::int64_t> grid;
        for (int j = 0; j < 200; ++j) {
            for (const double q : {0.5 * j, 0.5 * j + 0.375}) {
                const auto s = roundedSample(44100.0 + q * 60.0 / 140.0 * kFs);
                if (s < run.total) grid.push_back(s);
            }
        }
        std::vector<AbsEvent> after;
        for (const auto& e : noteOns(reference)) {
            if (e.sample >= 44100) after.push_back(e);
        }
        REQUIRE(after.size() == grid.size());
        for (std::size_t i = 0; i < grid.size(); ++i) {
            INFO("NoteOn " << i << " after the change at " << after[i].sample << ", grid " << grid[i]);
            CHECK(std::abs(after[i].sample - grid[i]) <= 1);
        }
    }
}

TEST_CASE("ArpeggiatorCore_RetriggerBeatBarLinesInMusicalTime", "[processors][arpeggiator][block-rate]") {
    constexpr int kBars = 64;
    struct Case {
        double tempo;
        double fs;
    };
    for (const Case c : {Case{128.0, 44100.0}, Case{128.0, 48000.0}, Case{140.0, 48000.0}, Case{174.0, 44100.0}}) {
        INFO(c.tempo << " BPM, " << c.fs << " Hz");
        HostRun run;
        run.fs = c.fs;
        run.tempoMap = {{0, c.tempo}};
        const double bar = 4.0 * 60.0 / c.tempo * c.fs;
        run.total = roundedSample(kBars * bar) + 100;
        const Setup setup = [](ArpeggiatorCore& arp) {
            arp.setTempoSync(true);
            arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
            arp.setSwing(50.0f);
            arp.setRetrigger(ArpRetriggerMode::Beat);
            configureChord(arp);  // 16 steps over 3 notes: only a pattern restart puts note 60 on every downbeat
        };
        const auto reference = requireAllPlansAgree(setup, run);
        const auto ons = noteOns(reference);
        for (int b = 0; b <= kBars; ++b) {
            const std::int64_t downbeat = roundedSample(b * bar);
            const auto it = std::find_if(ons.begin(), ons.end(),
                                         [&](const AbsEvent& e) { return std::abs(e.sample - downbeat) <= 1; });
            INFO("bar " << b << " downbeat at " << downbeat);
            REQUIRE(it != ons.end());
            CHECK(it->note == 60);
        }
    }
}

TEST_CASE("ArpeggiatorCore_FreeRunRetriggerBeatUsesExactBar", "[processors][arpeggiator][block-rate]") {
    constexpr int kBars = 64;
    constexpr double kFs = 44100.0;
    constexpr double kTempo = 128.0;
    for (const float swing : {0.0f, 50.0f}) {
        INFO("swing " << swing << " %");
        HostRun run;
        run.fs = kFs;
        run.tempoMap = {{0, kTempo}};
        run.ppqValid = false;
        run.sync = HostSync::Never;
        BlockContext barCtx;
        barCtx.sampleRate = kFs;
        barCtx.tempoBPM = kTempo;
        const double bar = barCtx.samplesPerBarExact();  // 82687.5
        run.total = roundedSample(kBars * bar) + 100;
        const Setup setup = [swing](ArpeggiatorCore& arp) {
            arp.setTempoSync(true);
            arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
            arp.setSwing(swing);
            arp.setRetrigger(ArpRetriggerMode::Beat);
            configureChord(arp);
        };
        const auto reference = requireAllPlansAgree(setup, run);
        const auto ons = noteOns(reference);
        for (int b = 0; b <= kBars; ++b) {
            const std::int64_t restart = roundedSample(b * bar);
            const auto it = std::find_if(ons.begin(), ons.end(),
                                         [&](const AbsEvent& e) { return std::abs(e.sample - restart) <= 1; });
            INFO("bar " << b << " restart at " << restart);
            REQUIRE(it != ons.end());
            CHECK(it->note == 60);
        }
    }
}

TEST_CASE("ArpeggiatorCore_FreeRunStepsLandOnExactGrid", "[processors][arpeggiator][block-rate]") {
    constexpr double kFs = 44100.0;
    constexpr std::size_t kSteps = 1000;
    struct Case {
        const char* name;
        bool tempoSync;
        double step;
    };
    for (const Case c : {Case{"tempo sync 120 BPM 1/16, no host PPQ", true, 0.25 * 60.0 / 120.0 * kFs},
                         Case{"free rate 7 Hz", false, kFs / 7.0}}) {
        INFO(c.name);
        HostRun run;
        run.fs = kFs;
        run.tempoMap = {{0, 120.0}};
        run.ppqValid = false;
        run.sync = HostSync::Never;
        run.total = roundedSample(static_cast<double>(kSteps) * c.step) + 1;
        const Setup setup = [&](ArpeggiatorCore& arp) {
            arp.setTempoSync(c.tempoSync);
            arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
            arp.setFreeRate(7.0f);
            configureChord(arp);
        };
        const auto reference = requireAllPlansAgree(setup, run);
        const auto ons = noteOns(reference);
        REQUIRE(ons.size() == kSteps + 1);
        for (std::size_t k = 0; k <= kSteps; ++k) {
            const std::int64_t grid = roundedSample(static_cast<double>(k) * c.step);
            INFO("NoteOn " << k << " at " << ons[k].sample << ", grid " << grid);
            CHECK(std::abs(ons[k].sample - grid) <= 1);
        }
    }
}

TEST_CASE("ArpeggiatorCore_LockedSyncIsANoOp", "[processors][arpeggiator][block-rate]") {
    constexpr double kFs = 44100.0;
    for (const float swing : {0.0f, 50.0f}) {
        INFO("swing " << swing << " %");
        HostRun run;
        run.fs = kFs;
        run.tempoMap = {{0, 128.0}};  // 1/16 = 5167.96875 samples: fractional edges
        run.total = 600000;
        const Setup setup = [swing](ArpeggiatorCore& arp) {
            arp.setTempoSync(true);
            arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
            arp.setSwing(swing);
            configureChord(arp);
        };
        HostRun once = run;
        once.sync = HostSync::FirstCall;
        const auto reference = render(setup, once, {512});
        REQUIRE(noteOns(reference).size() > 100);
        for (const auto& plan : plans()) {
            for (const HostSync sync : {HostSync::FirstCall, HostSync::EveryCall}) {
                HostRun r = run;
                r.sync = sync;
                const auto events = render(setup, r, plan.sizes);
                INFO("plan " << plan.name << (sync == HostSync::EveryCall ? ", sync every call" : ", sync once")
                             << ": first mismatch " << describeFirstMismatch(reference, events));
                CHECK(events == reference);
            }
        }
    }
}

TEST_CASE("ArpeggiatorCore: a key pressed after an idle gap does not play the released key's ratchet sub-steps",
          "[processors][arpeggiator][ratchet]") {
    // Gradus audit GRA-022: 1/4 at 120 BPM and 48 kHz, ratchet 4, the host playing. Key 60 goes up inside the step
    // that began on beat 1; key 72 goes down at beat 4.3 and waits for beat 5.
    constexpr double kFs = 48000.0;
    constexpr std::int64_t kBeat = 24000;
    constexpr std::int64_t kBlock = 480;
    constexpr std::int64_t kRelease = 31200;  // beat 1.3
    constexpr std::int64_t kPress = 103200;   // beat 4.3

    auto arp = std::make_unique<ArpeggiatorCore>();
    arp->prepare(kFs, static_cast<std::size_t>(kBlock));
    arp->setEnabled(true);
    arp->setMode(ArpMode::Up);
    arp->setTempoSync(true);
    arp->setNoteValue(NoteValue::Quarter, NoteModifier::None);
    arp->ratchetLane().setLength(1);
    arp->ratchetLane().setStep(0, static_cast<std::uint8_t>(4));

    std::vector<AbsEvent> ons;
    std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
    for (std::int64_t start = 0; start < 6 * kBeat; start += kBlock) {
        if (start == 0) arp->noteOn(60, 100);
        if (start == kRelease) arp->noteOff(60);
        if (start == kPress) arp->noteOn(72, 100);
        const double ppq = static_cast<double>(start) / static_cast<double>(kBeat);
        BlockContext ctx;
        ctx.sampleRate = kFs;
        ctx.blockSize = static_cast<std::size_t>(kBlock);
        ctx.tempoBPM = 120.0;
        ctx.isPlaying = true;
        ctx.projectTimeMusic = ppq;
        ctx.projectTimeMusicValid = true;
        ctx.transportPositionSamples = start;
        arp->syncToMusicalPosition(ppq);
        const std::size_t count = arp->processBlock(ctx, events);
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                ons.push_back({events[i].type, events[i].note, events[i].velocity, start + events[i].sampleOffset});
            }
        }
    }

    std::string list;
    for (const auto& on : ons) {
        list += std::to_string(on.note);
        list += '@';
        list += std::to_string(on.sample);
        list += ' ';
    }
    INFO("NoteOns, note@sample (a beat is 24000 samples): " << list);

    const auto oldNotesAfterRelease = std::count_if(
        ons.begin(), ons.end(), [](const AbsEvent& e) { return e.note == 60 && e.sample > kRelease; });
    CHECK(oldNotesAfterRelease == 0);

    const auto next = std::find_if(ons.begin(), ons.end(), [](const AbsEvent& e) { return e.sample > kPress; });
    REQUIRE(next != ons.end());
    CHECK(next->note == 72);
    CHECK(std::abs(next->sample - 5 * kBeat) <= 1);
}

// Gradus audit GRA-056: the swung grid was rebuilt with the new Swing at once, in the middle of a pair. An onset of the
// pair that moved into the past was never played, one that moved into the future was played twice, and from there on the
// pattern was one step off the bar. A pair plays out with the swing it started with; the next one has the new swing.
TEST_CASE("ArpeggiatorCore: a swing change inside a pair neither drops nor repeats a step",
          "[processors][arpeggiator][swing]") {
    constexpr double kFs = 48000.0;
    constexpr std::int64_t kBeat = 24000;  // 120 BPM
    constexpr int kBeats = 12;
    constexpr std::array<std::uint8_t, 8> kHeld{60, 72, 62, 74, 64, 76, 65, 77};

    struct Change {
        const char* name;
        float from;
        float to;
        std::int64_t at;  ///< sample
    };
    for (const Change c : {Change{"75 to 0 % at ppq 4.7", 75.0f, 0.0f, 112800},
                           Change{"0 to 75 % at ppq 4.6", 0.0f, 75.0f, 110400},
                           Change{"75 to 30 % at ppq 4.7", 75.0f, 30.0f, 112800},
                           Change{"30 to 75 % at ppq 4.7", 30.0f, 75.0f, 112800}}) {
        for (const std::int64_t block : {std::int64_t{64}, std::int64_t{480}}) {
            DYNAMIC_SECTION(c.name << ", blocks of " << block) {
                ArpeggiatorCore arp;
                arp.prepare(kFs, 512);
                arp.setEnabled(true);
                arp.setMode(ArpMode::AsPlayed);
                arp.setTempoSync(true);
                arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
                for (const std::uint8_t n : kHeld) arp.noteOn(n, 100);

                std::vector<AbsEvent> ons;
                std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
                for (std::int64_t start = 0; start < kBeats * kBeat;) {
                    const std::int64_t end = start < c.at ? std::min(start + block, c.at) : start + block;
                    arp.setSwing(start < c.at ? c.from : c.to);  // on every call, as the processor sets it
                    BlockContext ctx;
                    ctx.sampleRate = kFs;
                    ctx.blockSize = static_cast<std::size_t>(end - start);
                    ctx.tempoBPM = 120.0;
                    ctx.isPlaying = true;
                    ctx.projectTimeMusic = static_cast<double>(start) / static_cast<double>(kBeat);
                    ctx.projectTimeMusicValid = true;
                    ctx.transportPositionSamples = start;
                    arp.syncToMusicalPosition(ctx.projectTimeMusic);
                    const std::size_t count = arp.processBlock(ctx, events);
                    for (std::size_t i = 0; i < count; ++i) {
                        if (events[i].type != ArpEvent::Type::NoteOn) continue;
                        ons.push_back({events[i].type, events[i].note, events[i].velocity,
                                       start + events[i].sampleOffset});
                    }
                    start = end;
                }

                constexpr std::int64_t kTol = 2;  // samples
                for (int b = 0; b < kBeats; ++b) {
                    std::vector<AbsEvent> inBeat;
                    for (const AbsEvent& e : ons) {
                        if (e.sample >= b * kBeat - kTol && e.sample < (b + 1) * kBeat - kTol) inBeat.push_back(e);
                    }
                    INFO("beat " << b << ": " << inBeat.size() << " NoteOns");
                    CHECK(inBeat.size() == 2);
                    if (inBeat.empty()) continue;
                    INFO("first at ppq " << static_cast<double>(inBeat.front().sample) / kBeat << ", pitch "
                                         << static_cast<int>(inBeat.front().note));
                    CHECK(std::abs(inBeat.front().sample - b * kBeat) <= kTol);
                    CHECK(inBeat.front().note == kHeld[static_cast<std::size_t>((2 * b) % 8)]);

                    // The short step lies where the swing of its own pair puts it: the old one up to the change, the
                    // new one from the next pair on.
                    const double swing = static_cast<double>(b <= 4 ? c.from : c.to) / 100.0;
                    const std::int64_t shortStep = b * kBeat + roundedSample(0.5 * (1.0 + swing) * kBeat);
                    INFO("last at ppq " << static_cast<double>(inBeat.back().sample) / kBeat << ", expected "
                                        << static_cast<double>(shortStep) / kBeat);
                    CHECK(std::abs(inBeat.back().sample - shortStep) <= kTol);
                }
            }
        }
    }
}

// Gradus audit GRA-057: a new rate reaches the running step. While the rate rises, the end of that step comes closer and
// can pass the present sample between two calls: the next step is then due at once, not at the next multiple of the new
// length, which would be a lost step.
TEST_CASE("ArpeggiatorCore: a rate that rises all the time loses no step", "[processors][arpeggiator]") {
    constexpr double kFs = 48000.0;
    constexpr std::int64_t kTotal = 4 * 48000;
    const auto rateAt = [](std::int64_t sample) { return 2.0 + 18.0 * static_cast<double>(sample) / kTotal; };  // Hz

    for (const std::int64_t block : {std::int64_t{32}, std::int64_t{512}}) {
        DYNAMIC_SECTION("a new rate every " << block << " samples") {
            ArpeggiatorCore arp;
            arp.prepare(kFs, 512);
            arp.setEnabled(true);
            arp.setTempoSync(false);
            arp.noteOn(60, 100);

            std::vector<std::int64_t> ons;
            std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
            for (std::int64_t start = 0; start < kTotal; start += block) {
                arp.setFreeRate(static_cast<float>(rateAt(start)));
                BlockContext ctx;
                ctx.sampleRate = kFs;
                ctx.blockSize = static_cast<std::size_t>(block);
                ctx.isPlaying = true;
                const std::size_t count = arp.processBlock(ctx, events);
                for (std::size_t i = 0; i < count; ++i) {
                    if (events[i].type == ArpEvent::Type::NoteOn) ons.push_back(start + events[i].sampleOffset);
                }
            }

            REQUIRE(ons.size() >= 40);  // 44 periods of the ramp
            for (std::size_t i = 1; i < ons.size(); ++i) {
                const auto gap = static_cast<double>(ons[i] - ons[i - 1]);
                INFO("step " << i << " at sample " << ons[i] << ", " << gap << " after the one before");
                // No longer than the step was when it started, no shorter than a step is when it ends.
                CHECK(gap <= kFs / rateAt(ons[i - 1] - block) + 1.0);
                CHECK(gap >= kFs / rateAt(ons[i]) - 1.0);
            }
        }
    }
}

// =============================================================================
// Ruinae audit 2, RUI-004: Retrigger Beat with Swing plays step 0 on every bar line
// =============================================================================
// A start or a loop put the swung clock on a whole sample and kept it there, while the bar line is rounded from the
// host's ppq 0. Where the two rounded to neighbouring samples, the downbeat was swallowed or played the old lane step.
namespace {

struct BarLineResult {
    int bars = 0;
    int bad = 0;            ///< bar lines without exactly one NoteOn of step 0 within 1 sample
    std::string firstBad;
};

/// 1/16 with Retrigger Beat; step 0 of the velocity lane is the only loud one. Plays `bars` bars from ppq `startPpq`.
BarLineResult playBars(double bpm, float swing, double fs, double startPpq, int bars,
                       NoteModifier modifier = NoteModifier::None) {
    constexpr int kBlock = 256;
    constexpr std::uint8_t kLoud = 100;
    ArpeggiatorCore arp;
    arp.prepare(fs, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Sixteenth, modifier);
    arp.setRetrigger(ArpRetriggerMode::Beat);
    arp.setSwing(swing);
    arp.velocityLane().setLength(5);
    arp.velocityLane().setStep(0, 1.0f);
    for (std::size_t i = 1; i < 5; ++i) arp.velocityLane().setStep(i, 0.3f);
    arp.noteOn(60, kLoud);

    const double samplesPerQuarter = 60.0 / bpm * fs;
    const auto total = static_cast<std::int64_t>(std::llround(4.0 * bars * samplesPerQuarter));
    std::vector<AbsEvent> ons;
    std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
    for (std::int64_t start = 0; start < total; start += kBlock) {
        BlockContext ctx;
        ctx.sampleRate = fs;
        ctx.blockSize = kBlock;
        ctx.tempoBPM = bpm;
        ctx.isPlaying = true;
        ctx.projectTimeMusic = startPpq + static_cast<double>(start) / samplesPerQuarter;
        ctx.projectTimeMusicValid = true;
        ctx.transportPositionSamples = std::llround(ctx.projectTimeMusic * samplesPerQuarter);
        arp.syncToMusicalPosition(ctx.projectTimeMusic);
        const std::size_t count = arp.processBlock(ctx, events);
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].type != ArpEvent::Type::NoteOn) continue;
            ons.push_back({events[i].type, events[i].note, events[i].velocity, start + events[i].sampleOffset});
        }
    }

    BarLineResult r;
    const int firstBar = static_cast<int>(std::ceil((startPpq - 1e-3) / 4.0));
    for (int bar = firstBar; bar < firstBar + bars; ++bar) {
        const double line = (4.0 * bar - startPpq) * samplesPerQuarter;  // in samples from the start
        int loud = 0;
        int quiet = 0;
        for (const AbsEvent& e : ons) {
            if (std::abs(static_cast<double>(e.sample) - line) > 1.5) continue;  // 1 sample from the rounded line
            (e.velocity == kLoud ? loud : quiet) += 1;
        }
        ++r.bars;
        if (loud == 1 && quiet == 0) continue;
        ++r.bad;
        if (r.firstBad.empty()) {
            r.firstBad = "bar line at ppq " + std::to_string(4 * bar) + ": " + std::to_string(loud) +
                         " NoteOns of step 0, " + std::to_string(quiet) + " of another step";
        }
    }
    return r;
}

}  // namespace

TEST_CASE("ArpeggiatorCore: RetriggerBeat_WithSwing_PlaysStepZeroOnEveryBarLine",
          "[processors][arpeggiator_core][swing][retrigger]") {
    SECTION("playback starts on a bar line, rounded to the sample") {
        constexpr double kFs = 44100.0;
        for (const double bpm : {95.0, 110.0, 128.0, 130.0}) {
            for (const float swing : {20.0f, 50.0f}) {
                int bars = 0;
                int bad = 0;
                std::string first;
                for (int k = 1; k <= 8; ++k) {
                    const double samplesPerQuarter = 60.0 / bpm * kFs;
                    const double startPpq = static_cast<double>(roundedSample(4.0 * k * samplesPerQuarter)) /
                                            samplesPerQuarter;
                    const BarLineResult r = playBars(bpm, swing, kFs, startPpq, 32);
                    bars += r.bars;
                    bad += r.bad;
                    if (first.empty() && !r.firstBad.empty()) {
                        first = "start on bar " + std::to_string(k) + ", " + r.firstBad;
                    }
                }
                INFO(bpm << " BPM, swing " << swing << " %: " << bad << " of " << bars << " bar lines; " << first);
                CHECK(bad == 0);
            }
        }
    }

    SECTION("playback starts a fraction of a sample before the bar line") {
        // 128 BPM at 44.1 kHz: a bar is exactly 82687.5 samples, so every second bar line is a tie of the rounding.
        for (const float swing : {20.0f, 50.0f}) {
            const BarLineResult r = playBars(128.0, swing, 44100.0, 3.99999, 200);
            INFO("128 BPM from ppq 3.99999, swing " << swing << " %: " << r.bad << " of " << r.bars << " bar lines; "
                                                    << r.firstBad);
            CHECK(r.bad == 0);
        }
    }
}

// The triplet note values are floats a little above 1/3, so after some bars the step on the bar line rounds to the sample
// after it. The running short step was then stretched over the downbeat.
TEST_CASE("ArpeggiatorCore: Retrigger Beat with swung triplets plays step 0 on every bar line",
          "[processors][arpeggiator_core][swing][retrigger]") {
    for (const double bpm : {95.0, 110.0, 128.0, 130.0}) {
        for (const float swing : {20.0f, 50.0f}) {
            const BarLineResult r = playBars(bpm, swing, 44100.0, 0.0, 200, NoteModifier::Triplet);
            INFO(bpm << " BPM, swing " << swing << " %: " << r.bad << " of " << r.bars << " bar lines; " << r.firstBad);
            CHECK(r.bad == 0);
        }
    }
}

// A host sync that finds a step on the grid where one has just sounded does not play it again (RUI-027). Time that
// passes while the arp is off or has no key counts, so the next step after such a gap is not taken for that one.
TEST_CASE("ArpeggiatorCore: a gap that began right after a step loses no step on the host's grid",
          "[processors][arpeggiator_core][tempo-sync][swing]") {
    constexpr double kFs = 44100.0;
    for (const float swing : {0.0f, 50.0f}) {
        for (const bool switchOff : {true, false}) {
            ArpeggiatorCore arp;
            arp.prepare(kFs, 512);
            arp.setEnabled(true);
            arp.setMode(ArpMode::Up);
            arp.setTempoSync(true);
            arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
            arp.setSwing(swing);
            std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
            // 120 BPM; the host cuts its calls at every change. Returns the offsets of the NoteOns.
            const auto play = [&](std::int64_t from, std::int64_t to) {
                std::vector<std::int64_t> ons;
                for (std::int64_t at = from; at < to;) {
                    BlockContext ctx;
                    ctx.sampleRate = kFs;
                    ctx.blockSize = static_cast<std::size_t>(std::min<std::int64_t>(512, to - at));
                    ctx.tempoBPM = 120.0;
                    ctx.isPlaying = true;
                    ctx.projectTimeMusic = static_cast<double>(at) / 22050.0;
                    ctx.projectTimeMusicValid = true;
                    ctx.transportPositionSamples = at;
                    arp.syncToMusicalPosition(ctx.projectTimeMusic);
                    const std::size_t count = arp.processBlock(ctx, events);
                    for (std::size_t i = 0; i < count; ++i) {
                        if (events[i].type == ArpEvent::Type::NoteOn) ons.push_back(at + events[i].sampleOffset);
                    }
                    at += static_cast<std::int64_t>(ctx.blockSize);
                }
                return ons;
            };
            INFO("swing " << swing << ", " << (switchOff ? "arp off" : "no key"));
            arp.noteOn(60, 100);
            REQUIRE(play(0, 11026).back() == 11025);  // step 2 starts a swing pair
            if (switchOff) {
                arp.setEnabled(false);
            } else {
                arp.noteOff(60);
            }
            CHECK(play(11026, 33075).empty());
            if (switchOff) {
                arp.setEnabled(true);
            } else {
                arp.noteOn(60, 100);
            }
            CHECK(play(33075, 33075 + 1000) == std::vector<std::int64_t>{33075});
        }
    }
}

// =============================================================================
// Ruinae audit 2, RUI-027: a step length that changes all the time neither doubles nor drops a step
// =============================================================================
// Every new step length (a route to Arp Rate, tempo automation) re-rounds the grid. A step that had just played could
// land on the next slice's first sample and play again, and one that was due could land a sample in the past.
namespace {

struct ClockMotion {
    const char* name;
    double depth;     ///< of the sine on the rate scale
    double hertz;     ///< of that sine
    double bpmFrom;
    double bpmTo;     ///< reached at the end of the run
    float swing;
    double seconds;
};

struct StepTally {
    std::size_t ons = 0;
    double steps = 0.0;    ///< the 1/16 steps the scaled song position walked
    int close = 0;         ///< NoteOns less than 100 samples after the one before
    int repeated = 0;      ///< a grid step that played twice
    int skipped = 0;       ///< grid steps that never played
    std::string first;     ///< the first fault
};

/// Plays 1/16 in calls of 64 samples, as the plugin does between two controller ticks, and names the grid step each
/// NoteOn belongs to from the scaled song position.
StepTally playMotion(const ClockMotion& m) {
    constexpr double kFs = 44100.0;
    constexpr std::int64_t kBlock = 64;
    constexpr double kTwoPi = 6.283185307179586;
    ArpeggiatorCore arp;
    arp.prepare(kFs, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setSwing(m.swing);
    arp.noteOn(60, 100);

    const double shortOnset = 1.0 + static_cast<double>(m.swing) / 100.0;  // in steps from the start of its pair
    const auto total = static_cast<std::int64_t>(m.seconds * kFs);
    StepTally t;
    std::int64_t lastSample = -1;
    std::int64_t lastStep = -1;
    double ppq = 0.0;
    std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> events{};
    for (std::int64_t start = 0; start < total; start += kBlock) {
        const double seconds = static_cast<double>(start) / kFs;
        const auto scale = static_cast<float>(1.0 + m.depth * std::sin(kTwoPi * m.hertz * seconds));
        const double bpm = m.bpmFrom + (m.bpmTo - m.bpmFrom) * seconds / m.seconds;
        arp.setRateScale(scale);
        BlockContext ctx;
        ctx.sampleRate = kFs;
        ctx.blockSize = kBlock;
        ctx.tempoBPM = bpm;
        ctx.isPlaying = true;
        ctx.projectTimeMusic = ppq;
        ctx.projectTimeMusicValid = true;
        ctx.transportPositionSamples = start;
        arp.syncToMusicalPosition(ppq);
        const double stepsPerSample = 4.0 * static_cast<double>(scale) * bpm / (60.0 * kFs);
        const std::size_t count = arp.processBlock(ctx, events);
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].type != ArpEvent::Type::NoteOn) continue;
            ++t.ons;
            const std::int64_t sample = start + events[i].sampleOffset;
            const double at = t.steps + static_cast<double>(events[i].sampleOffset) * stepsPerSample;
            const std::int64_t longStep = 2 * std::llround(at / 2.0);
            const std::int64_t shortStep = 2 * std::llround((at - shortOnset) / 2.0) + 1;
            const double toLong = std::abs(at - static_cast<double>(longStep));
            const double toShort = std::abs(at - (static_cast<double>(shortStep - 1) + shortOnset));
            const std::int64_t step = toLong <= toShort ? longStep : shortStep;
            const bool isClose = lastSample >= 0 && sample - lastSample < 100;
            if (isClose) ++t.close;
            if (step <= lastStep) ++t.repeated;
            if (step > lastStep + 1) t.skipped += static_cast<int>(step - lastStep - 1);
            if (t.first.empty() && (isClose || step != lastStep + 1)) {
                t.first = "at " + std::to_string(static_cast<double>(sample) / kFs) + " s step " +
                          std::to_string(step) + " follows step " + std::to_string(lastStep) + " after " +
                          std::to_string(sample - lastSample) + " samples";
            }
            lastSample = sample;
            lastStep = step;
        }
        t.steps += static_cast<double>(kBlock) * stepsPerSample;
        ppq += static_cast<double>(kBlock) * bpm / (60.0 * kFs);
    }
    return t;
}

}  // namespace

TEST_CASE("ArpeggiatorCore: SyncedRateModulation_NeverDoublesOrDropsAStep",
          "[processors][arpeggiator_core][tempo-sync]") {
    const auto motion = GENERATE(values<ClockMotion>({
        {.name = "rate 1 +/- 0.5 at 2 Hz", .depth = 0.5, .hertz = 2.0, .bpmFrom = 120.0, .bpmTo = 120.0, .swing = 0.0f,
         .seconds = 600.0},
        {.name = "rate 1 +/- 0.5 at 0.5 Hz", .depth = 0.5, .hertz = 0.5, .bpmFrom = 120.0, .bpmTo = 120.0,
         .swing = 0.0f, .seconds = 600.0},
        {.name = "rate 1 +/- 0.125 at 2 Hz", .depth = 0.125, .hertz = 2.0, .bpmFrom = 120.0, .bpmTo = 120.0,
         .swing = 0.0f, .seconds = 600.0},
        {.name = "tempo from 100 to 160 BPM", .depth = 0.0, .hertz = 0.0, .bpmFrom = 100.0, .bpmTo = 160.0,
         .swing = 0.0f, .seconds = 300.0},
        {.name = "swing 50 %, rate 1 +/- 0.5 at 0.5 Hz", .depth = 0.5, .hertz = 0.5, .bpmFrom = 120.0,
         .bpmTo = 120.0, .swing = 50.0f, .seconds = 600.0},
        {.name = "swing 50 %, rate 1 +/- 0.5 at 2 Hz", .depth = 0.5, .hertz = 2.0, .bpmFrom = 120.0, .bpmTo = 120.0,
         .swing = 50.0f, .seconds = 600.0},
        {.name = "swing 20 %, tempo from 100 to 160 BPM", .depth = 0.0, .hertz = 0.0, .bpmFrom = 100.0,
         .bpmTo = 160.0, .swing = 20.0f, .seconds = 300.0},
    }));
    DYNAMIC_SECTION(motion.name) {
        const StepTally t = playMotion(motion);
        INFO(t.ons << " NoteOns for " << t.steps << " steps; " << t.close << " within 100 samples of the one before, "
                   << t.repeated << " steps played twice, " << t.skipped << " never; first fault " << t.first);
        CHECK(t.close == 0);
        CHECK(std::abs(static_cast<double>(t.ons) - t.steps) <= 1.0);
        CHECK(t.repeated == 0);
        CHECK(t.skipped == 0);
    }
}

}} // namespace KRATE_UNITY_ID
