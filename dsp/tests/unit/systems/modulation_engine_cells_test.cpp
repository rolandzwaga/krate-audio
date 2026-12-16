// ==============================================================================
// Layer 3: System Tests - ModulationEngine cell driver
// ==============================================================================
// Block-rate audit T2.11 (design 2.14; findings BR-015, BR-016, BR-121, BR-143).
// process() advances every source through the whole call, never only its first
// 4096 samples; processCells() evaluates the routings on an absolute cell grid,
// so the held offsets at every absolute sample do not depend on how the owner
// cuts its samples into calls.
// ==============================================================================

#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/systems/modulation_engine.h>
#include "dsp_partition_check.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::uint32_t kDestLfo1 = 10;
constexpr std::uint32_t kDestEnv = 11;
constexpr std::uint32_t kDestRungler = 12;
constexpr std::uint32_t kDestRandom = 13;
constexpr std::uint32_t kDestSampleHold = 14;
constexpr std::uint32_t kDestChaos = 15;
constexpr std::uint32_t kDestPitch = 16;

constexpr std::array<std::uint32_t, 7> kAllDests{kDestLfo1,       kDestEnv,   kDestRungler, kDestRandom,
                                                 kDestSampleHold, kDestChaos, kDestPitch};

/// A 220 Hz sine at -12 dBFS with a 50 ms full-scale burst starting at
/// 6000 samples' worth of 44.1 kHz time.
std::vector<float> makeInput(double fs, std::size_t n) {
    std::vector<float> in(n);
    const double amp = std::pow(10.0, -12.0 / 20.0);
    const auto burstStart = static_cast<std::size_t>(std::llround(6000.0 * fs / 44100.0));
    const auto burstEnd = burstStart + static_cast<std::size_t>(std::llround(0.05 * fs));
    for (std::size_t i = 0; i < n; ++i) {
        const double a = (i >= burstStart && i < burstEnd) ? 1.0 : amp;
        in[i] = static_cast<float>(a * std::sin(2.0 * std::numbers::pi * 220.0 * static_cast<double>(i) / fs));
    }
    return in;
}

void route(ModulationEngine& e, std::size_t slot, ModSource src, std::uint32_t dest) {
    ModRouting r;
    r.source = src;
    r.destParamId = dest;
    r.amount = 1.0f;
    r.curve = ModCurve::Linear;
    r.active = true;
    e.setRouting(slot, r);
}

/// Heap-allocated: the S&H source holds pointers into the engine's LFOs, so the
/// engine must not move after prepare().
std::unique_ptr<ModulationEngine> makeBasicEngine(double fs) {
    auto e = std::make_unique<ModulationEngine>();
    e->setLFO1Rate(2.0f);
    e->setLFO1Waveform(Waveform::Sine);
    e->setRandomRate(3.0f);
    route(*e, 0, ModSource::LFO1, kDestLfo1);
    route(*e, 1, ModSource::EnvFollower, kDestEnv);
    route(*e, 2, ModSource::Rungler, kDestRungler);
    route(*e, 3, ModSource::Random, kDestRandom);
    e->prepare(fs, 8192);
    return e;
}

BlockContext makeCtx(double fs) {
    BlockContext ctx;
    ctx.sampleRate = fs;
    ctx.tempoBPM = 120.0;
    return ctx;
}

/// Every route of makeBasicEngine plus S&H, Chaos and Pitch
/// Follower. Configured before prepare(), so a re-prepared engine starts from
/// the same state as a fresh one.
std::unique_ptr<ModulationEngine> makeFullEngine(double fs) {
    auto e = std::make_unique<ModulationEngine>();
    e->setLFO1Rate(2.0f);
    e->setLFO1Waveform(Waveform::Sine);
    e->setLFO2Rate(0.7f);
    e->setLFO2Waveform(Waveform::Triangle);
    e->setRandomRate(3.0f);
    // Random input: the LFO1 / LFO2 inputs of SampleHoldSource::sampleCurrentInput
    // return 0 today, which would leave this destination flat.
    e->setSampleHoldSource(SampleHoldInputType::Random);
    e->setSampleHoldRate(5.0f);
    route(*e, 0, ModSource::LFO1, kDestLfo1);
    route(*e, 1, ModSource::EnvFollower, kDestEnv);
    route(*e, 2, ModSource::Rungler, kDestRungler);
    route(*e, 3, ModSource::Random, kDestRandom);
    route(*e, 4, ModSource::SampleHold, kDestSampleHold);
    route(*e, 5, ModSource::Chaos, kDestChaos);
    route(*e, 6, ModSource::PitchFollower, kDestPitch);
    e->prepare(fs, 8192);
    return e;
}

/// The object a partition check renders: an engine on its cell grid, the
/// destination read, and the held value carried across calls.
struct CellRender {
    std::unique_ptr<ModulationEngine> engine;
    BlockContext ctx;
    std::uint32_t dest = 0;
    float held = 0.0f;
};

CellRender makeCellRender(double fs, std::uint32_t dest) {
    CellRender r{makeFullEngine(fs), makeCtx(fs), dest, 0.0f};
    r.engine->prepareCells(ControlClock::referenceTime(512, fs));
    return r;
}

/// processCells over [offset, offset + n); out holds, per sample, the
/// destination's offset recorded at the last cell start at or before it.
void renderCells(CellRender& r, std::span<const float> in, std::span<float> out, std::size_t offset,
                 std::size_t n) {
    std::vector<std::pair<std::size_t, float>> marks;
    r.engine->processCells(r.ctx, in.data() + offset, in.data() + offset, n, [&](std::size_t o) {
        marks.emplace_back(o, r.engine->getModulationOffset(r.dest));
    });
    std::size_t m = 0;
    for (std::size_t i = 0; i < n; ++i) {
        while (m < marks.size() && marks[m].first <= i) {
            r.held = marks[m++].second;
        }
        out[offset + i] = r.held;
    }
}

/// The reference render must not be trivially flat, or the checks prove nothing.
void requireMoves(double fs, std::uint32_t dest, std::span<const float> in) {
    auto r = makeCellRender(fs, dest);
    std::vector<float> out(in.size(), 0.0f);
    for (std::size_t o = 0; o < in.size(); o += 512) {
        renderCells(r, in, out, o, std::min<std::size_t>(512, in.size() - o));
    }
    const auto [lo, hi] = std::minmax_element(out.begin(), out.end());
    INFO("destination " << dest << " at " << fs << " Hz: range [" << *lo << ", " << *hi << "]");
    REQUIRE(*hi - *lo > 1e-3f);
}

}  // namespace

// BR-015: process(8192) advanced every source by only 4096 samples.
TEST_CASE("ModulationEngine_Process8192EqualsTwoProcess4096", "[systems][modulation-engine][block-rate]") {
    constexpr double fs = 44100.0;
    constexpr std::size_t kCalls = 4;
    const auto in = makeInput(fs, 8192 * kCalls);

    auto whole = makeBasicEngine(fs);
    auto halves = makeBasicEngine(fs);
    BlockContext ctx = makeCtx(fs);

    for (std::size_t c = 0; c < kCalls; ++c) {
        const float* p = in.data() + c * 8192;
        ctx.blockSize = 8192;
        whole->process(ctx, p, p, 8192);
        ctx.blockSize = 4096;
        halves->process(ctx, p, p, 4096);
        halves->process(ctx, p + 4096, p + 4096, 4096);

        for (const std::uint32_t dest : {kDestLfo1, kDestEnv, kDestRungler, kDestRandom}) {
            INFO("after " << (c + 1) * 8192 << " samples, destination " << dest);
            const float a = whole->getModulationOffset(dest);
            const float b = halves->getModulationOffset(dest);
            INFO("process(8192): " << a << ", 2 x process(4096): " << b);
            CHECK(std::abs(a - b) <= 1e-6f);
        }
    }
}

// BR-016 / BR-121: the routings are evaluated once per absolute cell, and the
// block-path sources (Random, S&H, Pitch Follower) only ever see whole cells.
TEST_CASE("ModulationEngine_ProcessCellsIsPartitionInvariant", "[systems][modulation-engine][block-rate]") {
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        const auto in = makeInput(fs, static_cast<std::size_t>(fs));  // 1 s
        for (const std::uint32_t dest : kAllDests) {
            INFO("fs " << fs << ", destination " << dest);
            requireMoves(fs, dest, in);
            Krate::TestSupport::checkPartitionInvariant([fs, dest] { return makeCellRender(fs, dest); },
                                                        renderCells, in);
        }
    }
}

// BR-143: the cell walk inside the engine renders what Ruinae's private cell
// loop (ruinae_engine.h, modGridPhase_ / evaluateModulationCell) renders.
TEST_CASE("ModulationEngine_ProcessCellsMatchesRuinaeCellLoop", "[systems][modulation-engine][block-rate]") {
    constexpr double fs = 44100.0;
    constexpr std::size_t kCell = 64;
    constexpr std::size_t kCall = 512;
    const auto in = makeInput(fs, static_cast<std::size_t>(fs));
    const std::size_t total = in.size();
    const BlockContext ctx = makeCtx(fs);

    // Reference: Ruinae's loop, written out.
    auto ref = makeFullEngine(fs);
    std::array<float, kCell> ringL{};
    std::array<float, kCell> ringR{};
    std::size_t phase = 0;
    std::vector<std::array<float, kAllDests.size()>> expected(total);
    std::array<float, kAllDests.size()> held{};
    for (std::size_t base = 0; base < total; base += kCall) {
        const std::size_t numSamples = std::min(kCall, total - base);
        for (std::size_t start = 0; start < numSamples;) {
            const std::size_t len = std::min(kCell - phase, numSamples - start);
            if (phase == 0) {
                BlockContext cellCtx = ctx;
                cellCtx.blockSize = kCell;
                ref->process(cellCtx, ringL.data(), ringR.data(), kCell);
                for (std::size_t d = 0; d < kAllDests.size(); ++d) {
                    held[d] = ref->getModulationOffset(kAllDests[d]);
                }
            }
            for (std::size_t i = 0; i < len; ++i) {
                expected[base + start + i] = held;
            }
            const float* src = in.data() + base + start;
            std::copy(src, src + len, ringL.begin() + static_cast<std::ptrdiff_t>(phase));
            std::copy(src, src + len, ringR.begin() + static_cast<std::ptrdiff_t>(phase));
            phase = (phase + len) % kCell;
            start += len;
        }
    }

    // Candidate: processCells on a 64-sample cell.
    auto cand = makeFullEngine(fs);
    cand->prepareCells(kCell);
    std::vector<std::array<float, kAllDests.size()>> actual(total);
    held = {};
    for (std::size_t base = 0; base < total; base += kCall) {
        const std::size_t n = std::min(kCall, total - base);
        std::vector<std::pair<std::size_t, std::array<float, kAllDests.size()>>> marks;
        cand->processCells(ctx, in.data() + base, in.data() + base, n, [&](std::size_t o) {
            std::array<float, kAllDests.size()> v{};
            for (std::size_t d = 0; d < kAllDests.size(); ++d) {
                v[d] = cand->getModulationOffset(kAllDests[d]);
            }
            marks.emplace_back(o, v);
        });
        std::size_t m = 0;
        for (std::size_t i = 0; i < n; ++i) {
            while (m < marks.size() && marks[m].first <= i) {
                held = marks[m++].second;
            }
            actual[base + i] = held;
        }
    }

    std::size_t mismatches = 0;
    for (std::size_t i = 0; i < total; ++i) {
        for (std::size_t d = 0; d < kAllDests.size(); ++d) {
            if (!(std::abs(expected[i][d] - actual[i][d]) <= 1e-6f) && ++mismatches <= 5) {
                INFO("sample " << i << ", destination " << kAllDests[d] << ": Ruinae loop " << expected[i][d]
                               << ", processCells " << actual[i][d]);
                CHECK(false);
            }
        }
    }
    REQUIRE(mismatches == 0);
}

// prepare() + prepareCells() on a used engine renders what a fresh one renders.
TEST_CASE("ModulationEngine_ProcessCellsResetEqualsFresh", "[systems][modulation-engine][block-rate]") {
    constexpr double fs = 44100.0;
    const auto in = makeInput(fs, static_cast<std::size_t>(fs));
    const auto useInput = makeInput(fs, static_cast<std::size_t>(3.0 * fs));
    for (const std::uint32_t dest : kAllDests) {
        INFO("destination " << dest);
        Krate::TestSupport::checkResetEqualsFresh(
            [dest] { return makeCellRender(fs, dest); },
            [&useInput](CellRender& r) {
                std::vector<float> scratch(useInput.size(), 0.0f);
                for (std::size_t o = 0; o < useInput.size(); o += 512) {
                    renderCells(r, useInput, scratch, o, std::min<std::size_t>(512, useInput.size() - o));
                }
                r.engine->prepare(fs, 8192);
                r.engine->prepareCells(ControlClock::referenceTime(512, fs));
                r.held = 0.0f;
            },
            renderCells, in);
    }
}

}} // namespace KRATE_UNITY_ID
