// ==============================================================================
// Layer 0: Core Utility Tests - MusicalStepClock
// ==============================================================================
// Step edges from host musical time at llround of their exact position, the same
// absolute sample whatever the block partition (block-rate audit T2.9, design 2.11).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/musical_step_clock.h>
#include <krate/dsp/core/transport_sync.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::int64_t kSixRates[] = {44100, 48000, 88200, 96000, 176400, 192000};

/// llround(num / den) for num >= 0, den > 0, in integers: the exact boundary sample, half away from zero.
std::int64_t roundedRatio(std::int64_t num, std::int64_t den) {
    return (2 * num + den) / (2 * den);
}

/// The PPQ a host reports for a block that starts at `sample`.
double hostPpqAt(std::int64_t sample, double fs, double tempo) {
    return static_cast<double>(sample) / fs * tempo / 60.0;
}

/// The exact 1/16 step length the clock derives: quartersPerStep x 60 / tempo x fs.
double sixteenthSamples(double fs, double tempo) {
    return 0.25 * (60.0 / tempo) * fs;
}

struct StepEdge {
    std::int64_t sample = 0;
    std::uint64_t step = 0;
    bool operator==(const StepEdge&) const = default;
};

enum class Sync : std::uint8_t { FirstBlockOnly, EveryBlock };

/// Drives a clock over `total` samples of a host playing from ppq 0 at a constant tempo, cut into calls by
/// `sizes`. A consumer standing on an edge records it, optionally re-sets the step length there (swing), and
/// runs to the next edge or the end of the call.
template <typename OnEdge>
std::vector<StepEdge> runClock(double fs, double tempo, double quartersPerStep, std::int64_t total,
                               const std::vector<std::size_t>& sizes, Sync sync, OnEdge onEdge) {
    MusicalStepClock clock;
    clock.prepare(fs);
    std::vector<StepEdge> edges;
    std::int64_t start = 0;
    std::size_t call = 0;
    while (start < total) {
        const std::size_t n =
            std::min<std::size_t>(sizes[call++ % sizes.size()], static_cast<std::size_t>(total - start));
        if (sync == Sync::EveryBlock || start == 0) clock.syncToPpq(hostPpqAt(start, fs, tempo), quartersPerStep, tempo);
        std::size_t pos = 0;
        while (pos < n) {
            const std::size_t toEdge = clock.samplesToNextStep();
            if (toEdge == 0) {
                edges.push_back({start + static_cast<std::int64_t>(pos), clock.stepIndex()});
                onEdge(clock);
            }
            const std::size_t run = std::min(toEdge == 0 ? clock.currentStepSamples() : toEdge, n - pos);
            if (run == 0) FAIL("the clock reports a zero-length step");
            clock.advance(run);
            pos += run;
        }
        start += static_cast<std::int64_t>(n);
    }
    return edges;
}

std::vector<StepEdge> runClock(double fs, double tempo, std::int64_t total, const std::vector<std::size_t>& sizes,
                               Sync sync) {
    return runClock(fs, tempo, 0.25, total, sizes, sync, [](MusicalStepClock&) {});
}

std::vector<Krate::TestSupport::PartitionPlan> clockPlans() {
    auto plans = Krate::TestSupport::standardPartitions();  // 1, 7, 64, 513, 4097, 8192, varying
    plans.push_back({"512", {512}});
    plans.push_back({"2048", {2048}});
    return plans;
}

/// The next `count` edges of a clock advanced edge to edge from where it stands (on a copy).
std::vector<StepEdge> nextEdges(MusicalStepClock clock, std::int64_t elapsed, std::size_t count) {
    std::vector<StepEdge> edges;
    while (edges.size() < count) {
        std::size_t toEdge = clock.samplesToNextStep();
        if (toEdge == 0) {
            edges.push_back({elapsed, clock.stepIndex()});
            toEdge = clock.currentStepSamples();
        }
        clock.advance(toEdge);
        elapsed += static_cast<std::int64_t>(toEdge);
    }
    return edges;
}

} // namespace

static_assert(std::is_trivially_copyable_v<MusicalStepClock>, "no owned storage: nothing to allocate");
static_assert(std::is_nothrow_default_constructible_v<MusicalStepClock>);

TEST_CASE("MusicalStepClock_EdgesAreLlroundOfExactBoundaries", "[core][musical-time][musical_step_clock]") {
    for (const std::int64_t tempo : {std::int64_t{128}, std::int64_t{140}}) {
        for (const std::int64_t fs : kSixRates) {
            constexpr std::int64_t kSteps = 64;
            // A 1/16 step is 15 x fs / tempo samples; edge k sits at llround(k x 15 x fs / tempo).
            const std::int64_t total = roundedRatio(kSteps * 15 * fs, tempo) + 1;
            const auto edges = runClock(static_cast<double>(fs), static_cast<double>(tempo), total, {512},
                                        Sync::FirstBlockOnly);
            INFO(tempo << " BPM, " << fs << " Hz");
            REQUIRE(edges.size() == static_cast<std::size_t>(kSteps + 1));
            for (std::uint64_t k = 0; k <= static_cast<std::uint64_t>(kSteps); ++k) {
                const auto& e = edges[static_cast<std::size_t>(k)];
                INFO("edge " << k);
                CHECK(e.sample == roundedRatio(static_cast<std::int64_t>(k) * 15 * fs, tempo));
                CHECK(e.step == k);
            }
        }
    }
    // 128 BPM / 44.1 kHz: a 1/16 is 5167.96875 samples, step 16 a bar at 82687.5 -> 82688 (not the truncated 82684).
    const auto edges = runClock(44100.0, 128.0, 90000, {512}, Sync::FirstBlockOnly);
    REQUIRE(edges.size() > 16);
    CHECK(edges[16].sample == 82688);
}

TEST_CASE("MusicalStepClock_IsPartitionInvariant", "[core][musical-time][musical_step_clock]") {
    for (const auto [tempo, fs] : {std::pair{std::int64_t{128}, std::int64_t{44100}},
                                   std::pair{std::int64_t{140}, std::int64_t{48000}}}) {
        constexpr std::int64_t kSteps = 96;
        const std::int64_t total = roundedRatio(kSteps * 15 * fs, tempo) + 777;
        std::vector<StepEdge> expected;
        for (std::int64_t k = 0; k <= kSteps; ++k)
            expected.push_back({roundedRatio(k * 15 * fs, tempo), static_cast<std::uint64_t>(k)});

        for (const auto& plan : clockPlans()) {
            INFO(tempo << " BPM, " << fs << " Hz, plan " << plan.name);
            const auto edges = runClock(static_cast<double>(fs), static_cast<double>(tempo), total, plan.sizes,
                                        Sync::EveryBlock);
            CHECK(edges == expected);
        }
    }
}

TEST_CASE("MusicalStepClock_SyncOfLockedClockIsNoOp", "[core][musical-time][musical_step_clock]") {
    for (const auto [tempo, fs] : {std::pair{128.0, 44100.0}, std::pair{140.0, 48000.0}}) {
        MusicalStepClock locked;
        locked.prepare(fs);
        locked.syncToPpq(0.0, 0.25, tempo);

        // Stand at a sample mid-step and at a sample that is exactly a step edge (edge 16 = one bar).
        const auto barEdge = static_cast<std::int64_t>(std::llround(16.0 * sixteenthSamples(fs, tempo)));
        for (const std::int64_t at : {std::int64_t{100000}, barEdge}) {
            MusicalStepClock clock = locked;
            clock.advance(static_cast<std::size_t>(at));
            const auto reference = nextEdges(clock, at, 40);

            // The host's own PPQ, the PPQ an ulp either side, and a host off by up to 2 samples.
            const double exact = hostPpqAt(at, fs, tempo);
            std::vector<double> ppqs{exact, std::nextafter(exact, 0.0), std::nextafter(exact, 1e9)};
            for (const double off : {-2.0, -1.5, -1.0, -0.5, 0.5, 1.0, 1.5, 2.0})
                ppqs.push_back((static_cast<double>(at) + off) / fs * tempo / 60.0);

            for (const double ppq : ppqs) {
                MusicalStepClock synced = clock;
                synced.syncToPpq(ppq, 0.25, tempo);
                INFO(tempo << " BPM, " << fs << " Hz, at " << at << ", ppq " << ppq);
                CHECK(nextEdges(synced, at, 40) == reference);
            }
        }
    }
}

TEST_CASE("MusicalStepClock_JumpReanchors", "[core][musical-time][musical_step_clock]") {
    for (const auto [tempo, fs] : {std::pair{128.0, 44100.0}, std::pair{140.0, 48000.0}}) {
        MusicalStepClock clock;
        clock.prepare(fs);
        clock.syncToPpq(0.0, 0.25, tempo);
        constexpr std::int64_t kAt = 250000;  // past bar 3 at both tempi
        clock.advance(static_cast<std::size_t>(kAt));
        const std::uint64_t before = clock.stepIndex();
        const std::size_t unjumpedNext = clock.samplesToNextStep();
        const double hostPpq = hostPpqAt(kAt, fs, tempo);
        INFO(tempo << " BPM, " << fs << " Hz");

        // Loop back by a bar: 16 steps back, the next edge is the host's next 1/16 boundary.
        MusicalStepClock looped = clock;
        const double loopPpq = hostPpq - 4.0;
        looped.syncToPpq(loopPpq, 0.25, tempo);
        CHECK(looped.stepIndex() == before - 16);
        CHECK(static_cast<std::int64_t>(looped.samplesToNextStep()) == samplesToNextBoundary(loopPpq, 0.25, tempo, fs));

        // Forward by 3.25 steps: a quarter step off the old grid, so the next edge moves.
        MusicalStepClock skipped = clock;
        const double skipPpq = hostPpq + 3.25 * 0.25;
        skipped.syncToPpq(skipPpq, 0.25, tempo);
        CHECK(skipped.stepIndex() >= before + 3);
        CHECK(skipped.stepIndex() <= before + 4);
        CHECK(static_cast<std::int64_t>(skipped.samplesToNextStep()) == samplesToNextBoundary(skipPpq, 0.25, tempo, fs));
        CHECK(skipped.samplesToNextStep() != unjumpedNext);

        // Once re-anchored it is locked again: the host's continuing PPQ changes nothing.
        const auto reference = nextEdges(skipped, kAt, 12);
        MusicalStepClock resynced = skipped;
        resynced.advance(1000);
        resynced.syncToPpq(skipPpq + hostPpqAt(1000, fs, tempo), 0.25, tempo);
        const auto after = nextEdges(resynced, kAt + 1000, 12);
        auto stillAhead = reference;
        std::erase_if(stillAhead, [](const StepEdge& e) { return e.sample < kAt + 1000; });
        stillAhead.resize(std::min(stillAhead.size(), after.size()));
        CHECK(std::equal(stillAhead.begin(), stillAhead.end(), after.begin()));
    }
}

// Swing: the step lengths alternate 2L x 0.6, 2L x 0.4, set at each edge. Each pair still spans the exact 2L from
// its exact start, so pair starts sit at llround(j x 2L) and the long step's end at llround(j x 2L + 1.2 L).
TEST_CASE("MusicalStepClock_SwingPair", "[core][musical-time][musical_step_clock]") {
    for (const auto [tempo, fs] : {std::pair{std::int64_t{128}, std::int64_t{44100}},
                                   std::pair{std::int64_t{140}, std::int64_t{48000}}}) {
        const double pair = 2.0 * sixteenthSamples(static_cast<double>(fs), static_cast<double>(tempo));
        auto swing = [pair](MusicalStepClock& c) { c.setStepSamples(c.stepIndex() % 2 == 0 ? pair * 0.6 : pair * 0.4); };

        constexpr std::int64_t kPairs = 64;
        const std::int64_t total = roundedRatio(kPairs * 30 * fs, tempo) + 1;
        std::vector<StepEdge> expected;
        for (std::int64_t j = 0; j <= kPairs; ++j) {
            // 2L = 30 x fs / tempo; 1.2 L = 18 x fs / tempo.
            expected.push_back({roundedRatio(j * 30 * fs, tempo), static_cast<std::uint64_t>(2 * j)});
            if (j < kPairs) expected.push_back({roundedRatio((j * 30 + 18) * fs, tempo), static_cast<std::uint64_t>(2 * j + 1)});
        }

        for (const auto& plan : clockPlans()) {
            INFO(tempo << " BPM, " << fs << " Hz, plan " << plan.name);
            const auto edges = runClock(static_cast<double>(fs), static_cast<double>(tempo), 0.25, total, plan.sizes,
                                        Sync::FirstBlockOnly, swing);
            CHECK(edges == expected);
        }
    }
}

TEST_CASE("MusicalStepClock_AdvanceZeroAndReset", "[core][musical-time][musical_step_clock]") {
    MusicalStepClock clock;
    clock.prepare(44100.0);
    clock.syncToPpq(0.0, 0.25, 128.0);
    clock.advance(12345);
    const std::size_t toEdge = clock.samplesToNextStep();
    const std::uint64_t step = clock.stepIndex();
    const std::size_t length = clock.currentStepSamples();
    CHECK(step == 2);  // edges at 0, 5168, 10336, 15504
    CHECK(toEdge == 15504 - 12345);

    clock.advance(0);
    CHECK(clock.samplesToNextStep() == toEdge);
    CHECK(clock.stepIndex() == step);
    CHECK(clock.currentStepSamples() == length);

    clock.reset();
    CHECK(clock.stepIndex() == 0);
    CHECK(clock.samplesToNextStep() == 0);  // elapsed 0 is edge 0
    // Not synced: a host 1 sample in re-anchors (a locked clock would keep its edge at 0 within the 2-sample drift).
    clock.syncToPpq(hostPpqAt(1, 44100.0, 128.0), 0.25, 128.0);
    CHECK(clock.samplesToNextStep() == 5168 - 1);
    CHECK(clock.stepIndex() == 0);
}

}} // namespace KRATE_UNITY_ID
