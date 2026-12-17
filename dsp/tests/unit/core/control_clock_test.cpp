// ==============================================================================
// Layer 0: Core Utility Tests - Control Clock
// ==============================================================================
// Block-rate audit T2.1 (specs/block-rate-audit/shared-design.md section 2.8):
// an absolute control grid whose ticks do not depend on how the samples are
// cut into calls.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/control_clock.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::array<double, 6> kRates = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

/// Runs `total` samples through a clock of `interval`, cut into calls whose
/// lengths cycle through `partition`, and returns the absolute positions of
/// the pieces that start on a tick. Also checks that the pieces of each call
/// tile it exactly and never cross a tick.
std::vector<std::int64_t> tickPositions(std::size_t interval, const std::vector<std::size_t>& partition,
                                        std::size_t total, bool& tiled) {
    ControlClock clock;
    clock.prepare(interval);
    std::vector<std::int64_t> ticks;
    ticks.reserve(total / interval + 2);
    tiled = true;
    std::size_t done = 0;
    std::size_t k = 0;
    while (done < total) {
        const std::size_t n = std::min(partition[k % partition.size()], total - done);
        ++k;
        const std::int64_t base = clock.position();
        std::size_t expectedOffset = 0;
        clock.forEachPiece(n, [&](std::size_t offset, std::size_t length, bool startsOnTick) {
            if (offset != expectedOffset || length == 0)
                tiled = false;
            const std::int64_t at = base + static_cast<std::int64_t>(offset);
            if ((at % static_cast<std::int64_t>(interval) == 0) != startsOnTick)
                tiled = false;
            // A piece never runs past the next tick.
            const std::size_t phaseAtStart = static_cast<std::size_t>(at % static_cast<std::int64_t>(interval));
            if (phaseAtStart + length > interval)
                tiled = false;
            if (startsOnTick)
                ticks.push_back(at);
            expectedOffset = offset + length;
        });
        if (expectedOffset != n || clock.position() != base + static_cast<std::int64_t>(n))
            tiled = false;
        done += n;
    }
    return ticks;
}

/// Membrum's control grid, as plugins/membrum/src/dsp/drum_voice.h computes it.
int membrumGrid(double sampleRate) {
    constexpr int kControlGridSamples = 32;
    constexpr double kControlGridReferenceRate = 48000.0;
    return (sampleRate == kControlGridReferenceRate)
               ? kControlGridSamples
               : std::max(1, static_cast<int>(std::lround(static_cast<double>(kControlGridSamples) * sampleRate /
                                                          kControlGridReferenceRate)));
}

} // namespace

TEST_CASE("ControlClock_TicksAreAbsolute", "[core][control_clock]") {
    constexpr std::size_t kTotal = 50000;
    const std::vector<std::vector<std::size_t>> partitions = {
        {1}, {7}, {64}, {100}, {441}, {512}, {513}, {4097}, {8192},
        {1, 7, 513, 64, 2048, 3, 8192, 100},
    };
    for (const std::size_t interval : {std::size_t{1}, std::size_t{32}, std::size_t{64}, std::size_t{512},
                                       std::size_t{557}, std::size_t{2229}}) {
        std::vector<std::int64_t> expected;
        for (std::size_t p = 0; p < kTotal; p += interval)
            expected.push_back(static_cast<std::int64_t>(p));
        for (const auto& partition : partitions) {
            INFO("interval = " << interval << ", partition[0] = " << partition[0]
                               << ", partition size = " << partition.size());
            bool tiled = false;
            const auto ticks = tickPositions(interval, partition, kTotal, tiled);
            CHECK(tiled);
            CHECK(ticks == expected);
        }
    }
}

TEST_CASE("ControlClock_ReferenceTimeTable", "[core][control_clock]") {
    constexpr std::array<std::size_t, 6> expected64 = {64, 70, 128, 139, 256, 279};
    constexpr std::array<std::size_t, 6> expected512 = {512, 557, 1024, 1115, 2048, 2229};
    for (std::size_t i = 0; i < kRates.size(); ++i) {
        INFO("fs = " << kRates[i]);
        CHECK(ControlClock::referenceTime(64, kRates[i]) == expected64[i]);
        CHECK(ControlClock::referenceTime(512, kRates[i]) == expected512[i]);
        CHECK(ControlClock::referenceTime(32, kRates[i], 48000.0) ==
              static_cast<std::size_t>(membrumGrid(kRates[i])));
    }
    // Exact at the reference by a branch.
    for (const std::size_t n : {std::size_t{1}, std::size_t{29}, std::size_t{64}, std::size_t{557}}) {
        CHECK(ControlClock::referenceTime(n, 44100.0) == n);
        CHECK(ControlClock::referenceTime(n, 48000.0, 48000.0) == n);
    }
    // Never 0 for n >= 1 and fs >= 1.
    for (const double fs : {1.0, 2.0, 100.0, 8000.0, 44100.0, 192000.0}) {
        for (const std::size_t n : {std::size_t{1}, std::size_t{2}, std::size_t{32}}) {
            INFO("n = " << n << ", fs = " << fs);
            CHECK(ControlClock::referenceTime(n, fs) >= 1u);
            CHECK(ControlClock::referenceTime(n, fs, 48000.0) >= 1u);
        }
    }
    CHECK(ControlClock::fixedSamples(0) == 1u);
    CHECK(ControlClock::fixedSamples(64) == 64u);
}

TEST_CASE("ControlClock_AdvanceZeroAndReset", "[core][control_clock]") {
    ControlClock clock;
    clock.prepare(64);
    CHECK(clock.interval() == 64u);
    CHECK(clock.atTick());
    CHECK(clock.samplesToNextTick() == 0u);

    clock.advance(10);
    CHECK(clock.phase() == 10u);
    CHECK(clock.position() == 10);
    CHECK_FALSE(clock.atTick());
    CHECK(clock.samplesToNextTick() == 54u);

    clock.advance(0);
    CHECK(clock.phase() == 10u);
    CHECK(clock.position() == 10);

    clock.advance(130);  // 140 = 2 x 64 + 12
    CHECK(clock.phase() == 12u);
    CHECK(clock.position() == 140);

    bool called = false;
    clock.forEachPiece(0, [&](std::size_t, std::size_t, bool) { called = true; });
    CHECK_FALSE(called);
    CHECK(clock.phase() == 12u);
    CHECK(clock.position() == 140);

    CHECK(std::fabs(clock.secondsPerTick(32000.0) - 0.002) <= 1e-15);
    CHECK(std::fabs(clock.secondsPerTick(0.0) - 64.0) <= 1e-12);  // fs floored at 1 Hz

    clock.reset();
    CHECK(clock.phase() == 0u);
    CHECK(clock.position() == 0);
    CHECK(clock.interval() == 64u);

    clock.advance(5);
    clock.prepare(0);
    CHECK(clock.interval() == 1u);
    CHECK(clock.phase() == 0u);
    CHECK(clock.position() == 0);
    clock.advance(3);
    CHECK(clock.atTick());
    CHECK(clock.position() == 3);
}

}} // namespace KRATE_UNITY_ID
