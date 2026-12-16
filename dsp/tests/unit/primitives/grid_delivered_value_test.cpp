// ==============================================================================
// Layer 1: DSP Primitive - GridDeliveredValue Tests
// ==============================================================================
// A one-pole read on an absolute grid (block-rate audit T2.10, design 2.12): the
// value a consumer sees in grid cell k depends only on k and the targets set
// before it, never on how the host cut the samples into calls.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/primitives/grid_delivered_value.h>
#include <krate/dsp/primitives/smoother.h>
#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

// No member owns memory: the value cannot allocate, whatever it is asked to do.
static_assert(std::is_trivially_copyable_v<GridDeliveredValue>);
static_assert(std::is_trivially_destructible_v<GridDeliveredValue>);

constexpr std::size_t kCell = 64;

/// A consumer: an absolute sample counter, onTick() at each cell start, at(phase) per sample.
struct GridReader {
    GridDeliveredValue v;
    std::size_t absolute = 0;
};

// Input: 0 = nothing, otherwise setTarget(value) at that absolute sample (always a cell start).
std::vector<float> gridTargetInput() {
    std::vector<float> input(30000, 0.0f);
    input[0] = 1.0f;
    input[kCell * 40] = -0.5f;
    input[kCell * 130] = 0.75f;
    input[kCell * 260] = 0.25f;
    input[kCell * 400] = -1.0f;
    return input;
}

void renderGrid(GridReader& g, std::span<const float> in, std::span<float> out, std::size_t offset, std::size_t n) {
    for (std::size_t i = offset; i < offset + n; ++i) {
        const std::size_t phase = g.absolute % kCell;
        if (phase == 0) {
            if (in[i] != 0.0f) g.v.setTarget(in[i]);
            g.v.onTick();
        }
        out[i] = g.v.at(phase);
        ++g.absolute;
    }
}

GridReader makeGridReader() {
    GridReader g;
    g.v.configure(20.0f, 48000.0f, kCell);
    g.v.snapTo(0.0f);
    return g;
}

/// Milliseconds until the cell end first reaches 90 % of a 0 -> 1 step.
double msTo90Percent(GridDeliveredValue& v, double sampleRate) {
    v.snapTo(0.0f);
    v.setTarget(1.0f);
    std::size_t ticks = 0;
    while (v.cellEnd() < 0.9f && ticks < 1'000'000) {
        v.onTick();
        ++ticks;
    }
    return static_cast<double>(ticks * kCell) * 1000.0 / sampleRate;
}

}  // namespace

TEST_CASE("GridDeliveredValue_CellEndsAreTheSampledOnePole", "[primitives][grid-delivered]") {
    struct Config {
        float timeMs;
        float sampleRate;
    };
    // Times whose float OnePoleSmoother coefficient is resolved finely enough for a 1e-5 comparison
    // (a float coefficient within 3e-8 of 1 stops resolving the time constant at ms x fs above ~4e6).
    constexpr std::array<Config, 5> kConfigs{
        {{5.0f, 44100.0f}, {20.0f, 48000.0f}, {10.0f, 96000.0f}, {5.0f, 176400.0f}, {10.0f, 192000.0f}}};
    for (const auto& cfg : kConfigs) {
        for (const auto& [from, to] : std::array<std::pair<float, float>, 2>{{{0.0f, 1.0f}, {1.0f, -0.5f}}}) {
            OnePoleSmoother s;
            s.configure(cfg.timeMs, cfg.sampleRate);
            s.snapTo(from);
            s.setTarget(to);
            GridDeliveredValue g;
            g.configure(cfg.timeMs, cfg.sampleRate, kCell);
            g.snapTo(from);
            g.setTarget(to);

            const double step = std::abs(static_cast<double>(to) - static_cast<double>(from));
            double worst = 0.0;
            std::size_t cells = 0;
            bool settledWithin = true;
            for (; cells < 2000; ++cells) {
                g.onTick();
                for (std::size_t k = 0; k < kCell; ++k) (void)s.process();
                if (s.isComplete()) {
                    // The smoother snapped inside kCompletionThreshold; the grid is that close too.
                    settledWithin = std::abs(g.cellEnd() - to) < kCompletionThreshold;
                    break;
                }
                worst = std::max(worst, std::abs(static_cast<double>(g.cellEnd()) -
                                                 static_cast<double>(s.getCurrentValue())));
            }
            INFO(cfg.timeMs << " ms at " << cfg.sampleRate << " Hz, " << from << " -> " << to << ": worst "
                            << worst << " over " << cells << " cells");
            CHECK(cells > 1);
            CHECK(worst <= 1e-5 * step);
            CHECK(settledWithin);
        }
    }
}

TEST_CASE("GridDeliveredValue_IsPartitionInvariant", "[primitives][grid-delivered][partition]") {
    const auto input = gridTargetInput();
    // Bar 0: the value depends only on the absolute cell, so every cut is bit-identical.
    Krate::TestSupport::checkPartitionInvariant(makeGridReader, renderGrid, input, 0.0);
}

TEST_CASE("GridDeliveredValue_RateRederivesTheConstant", "[primitives][grid-delivered]") {
    constexpr float kTimeMs = 100.0f;
    GridDeliveredValue v;
    std::array<double, 3> ms{};
    constexpr std::array<double, 3> kRates{44100.0, 96000.0, 192000.0};
    for (std::size_t i = 0; i < kRates.size(); ++i) {
        v.configure(kTimeMs, static_cast<float>(kRates[i]), kCell);  // one object, re-configured per rate
        ms[i] = msTo90Percent(v, kRates[i]);
    }
    // One cell is longest at 44.1 kHz. A one-pole step whose 99 % time is T (tau = T / 5) reaches
    // 90 % at tau x ln 10; the first cell end at or past it is up to one cell later.
    const double cellMs = static_cast<double>(kCell) * 1000.0 / 44100.0;
    const double analyticMs = static_cast<double>(kTimeMs) / 5.0 * std::log(10.0);
    INFO("time to 90 %: " << ms[0] << " / " << ms[1] << " / " << ms[2] << " ms, analytic " << analyticMs
                          << " ms, one cell " << cellMs << " ms");
    CHECK(std::abs(ms[0] - ms[1]) <= cellMs);
    CHECK(std::abs(ms[0] - ms[2]) <= cellMs);
    CHECK(std::abs(ms[1] - ms[2]) <= cellMs);
    for (const double m : ms) {
        CHECK(m >= analyticMs);
        CHECK(m - analyticMs <= cellMs);
    }
}

TEST_CASE("GridDeliveredValue_SnapAndNonFinite", "[primitives][grid-delivered]") {
    GridDeliveredValue v;
    v.configure(50.0f, 44100.0f, kCell);
    v.snapTo(0.5f);
    CHECK(v.cellStart() == 0.5f);
    CHECK(v.cellEnd() == 0.5f);
    CHECK(v.at(0) == 0.5f);
    CHECK(v.at(37) == 0.5f);
    v.onTick();
    CHECK(v.cellEnd() == 0.5f);  // a held target stays exactly where it is

    v.setTarget(1.0f);
    v.onTick();
    const float start = v.cellStart();
    const float end = v.cellEnd();
    CHECK(start == 0.5f);
    CHECK(end > 0.5f);
    CHECK(end < 1.0f);
    CHECK(v.at(0) == start);  // exactly the cell start at phase 0
    CHECK(v.at(kCell / 2) > start);
    CHECK(v.at(kCell / 2) < end);

    // A NaN target (built from its bit pattern: no NaN constant under fast-math) is ignored.
    volatile std::uint32_t nanBits = 0x7FC00000u;
    const std::uint32_t bitsCopy = nanBits;
    float nanValue = 0.0f;
    std::memcpy(&nanValue, &bitsCopy, sizeof(nanValue));
    volatile std::uint32_t infBits = 0x7F800000u;
    const std::uint32_t infCopy = infBits;
    float infValue = 0.0f;
    std::memcpy(&infValue, &infCopy, sizeof(infValue));

    v.setTarget(nanValue);
    v.setTarget(infValue);
    v.onTick();
    CHECK(v.cellStart() == end);
    CHECK(v.cellEnd() > end);  // still heading for 1.0
    CHECK(v.cellEnd() < 1.0f);
    const float before = v.cellEnd();
    v.snapTo(nanValue);  // ignored too
    CHECK(v.cellEnd() == before);

    v.snapTo(-0.25f);
    CHECK(v.cellStart() == -0.25f);
    CHECK(v.cellEnd() == -0.25f);
    v.onTick();
    CHECK(v.cellEnd() == -0.25f);  // snapTo sets the target too
}

TEST_CASE("GridDeliveredValue_ResetEqualsFresh", "[primitives][grid-delivered]") {
    const auto input = gridTargetInput();
    const auto useThenReset = [](GridReader& g) {
        std::vector<float> scratch(5000, 0.0f);
        std::vector<float> busy(5000, 0.0f);
        busy[0] = 0.9f;
        busy[kCell * 20] = -0.3f;
        renderGrid(g, busy, scratch, 0, busy.size());
        g.v.snapTo(0.0f);  // the owner's reset: snap, and its clock restarts
        g.absolute = 0;
    };
    Krate::TestSupport::checkResetEqualsFresh(makeGridReader, useThenReset, renderGrid, input, 0.0);
}

TEST_CASE("GridDeliveredValue_LandsOnItsTarget", "[primitives][grid-delivered]") {
    // T3.8's measurement (Seraphis's smoothing times, a 64-sample cell, 30 s of ticks) stalled a few ulps
    // short of every non-zero target. The value must land exactly, and only the last ulps may be cut: until
    // it lands, every cell end is the plain one-pole value target + retention^k x (start - target).
    constexpr std::array<double, 6> kRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
    constexpr std::array<float, 2> kTimesMs{20.0f, 300.0f};
    constexpr std::array<std::pair<float, float>, 5> kPairs{
        {{0.0f, 0.8f}, {0.7f, 0.2f}, {0.25f, 0.7f}, {0.0f, 1.0f}, {1.0f, 0.0f}}};
    for (const double rate : kRates) {
        for (const float timeMs : kTimesMs) {
            for (const auto& [from, to] : kPairs) {
                GridDeliveredValue v;
                v.configure(timeMs, static_cast<float>(rate), kCell);
                v.snapTo(from);
                v.setTarget(to);
                const double retention =
                    std::exp(-5000.0 * static_cast<double>(kCell) / (static_cast<double>(timeMs) * rate));
                const double step = static_cast<double>(from) - static_cast<double>(to);
                const auto ticks = static_cast<std::size_t>(30.0 * rate) / kCell;

                double worstRel = 0.0;           // before landing: |cellEnd - one-pole| / |one-pole|
                std::size_t landedAt = 0;        // first tick whose cell end is the target (0 = never)
                double onePoleAtLanding = 0.0;   // the plain one-pole distance to the target there
                bool targetHeld = true;          // target() reads the target at every tick
                bool settledEarly = false;       // isSettled() before the cell end landed
                for (std::size_t k = 1; k <= ticks; ++k) {
                    v.onTick();
                    const double onePole = static_cast<double>(to) + std::pow(retention, static_cast<double>(k)) * step;
                    targetHeld = targetHeld && v.target() == to;
                    if (landedAt == 0 && v.isSettled()) {
                        settledEarly = true;  // its cell start is still short of the target
                    }
                    if (landedAt == 0 && v.cellEnd() == to) {
                        landedAt = k;
                        onePoleAtLanding = std::abs(onePole - static_cast<double>(to));
                    }
                    if (landedAt == 0) {
                        worstRel = std::max(worstRel,
                                            std::abs(static_cast<double>(v.cellEnd()) - onePole) / std::abs(onePole));
                    }
                }
                INFO(timeMs << " ms at " << rate << " Hz, " << from << " -> " << to << ": cell end "
                            << v.cellEnd() << " (diff " << (static_cast<double>(v.cellEnd()) - static_cast<double>(to))
                            << "), landed at tick " << landedAt << " of " << ticks << ", one-pole distance there "
                            << onePoleAtLanding << ", worst relative deviation before landing " << worstRel);
                REQUIRE(v.cellEnd() == to);
                REQUIRE(v.isSettled());
                REQUIRE(v.target() == to);
                REQUIRE(targetHeld);
                REQUIRE_FALSE(settledEarly);
                REQUIRE(landedAt > 1);
                // The snap cuts only the tail: the one-pole value was already inside the completion threshold.
                REQUIRE(onePoleAtLanding <= static_cast<double>(kCompletionThreshold) + 1e-6 * std::abs(step));
                REQUIRE(worstRel <= 1e-6);
            }
        }
    }
}

}} // namespace KRATE_UNITY_ID
