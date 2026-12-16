// ==============================================================================
// GrainScheduler / GranularEngine / GranularDelay: reset equals fresh (BR-160)
// ==============================================================================
// Design 2.20 (construction-state reset rule): after reset(), prepare() or
// startIncrementalReset() every random stream is where a never-used object's is,
// with the seeds its owner configured. Before the fix the grain scheduler's jitter
// and the engine's spray draws continued the old sequence after a reset, so a
// re-activated Iterum / Ruinae granular delay rendered other grains than a fresh one.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/effects/granular_delay.h>
#include <krate/dsp/processors/grain_scheduler.h>
#include <krate/dsp/systems/granular_engine.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr double kGrfFs = 44100.0;

/// 3 s: 200 ms of silence (the parameter smoothers of a fresh object glide from
/// their construction values to the configured ones there and settle, so only the
/// random streams can differ afterwards), then 440 Hz bursts, 150 ms on / 100 ms off.
std::vector<float> grfToneBursts() {
    const auto total = static_cast<std::size_t>(3.0 * kGrfFs);
    const auto lead = static_cast<std::size_t>(0.2 * kGrfFs);
    const auto period = static_cast<std::size_t>(0.25 * kGrfFs);
    const auto on = static_cast<std::size_t>(0.15 * kGrfFs);
    std::vector<float> x(total, 0.0f);
    for (std::size_t i = lead; i < total; ++i) {
        if ((i - lead) % period < on) {
            x[i] = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * static_cast<double>(i) / kGrfFs));
        }
    }
    return x;
}

/// Trigger sample positions of a scheduler over `samples` samples.
std::vector<std::size_t> grfTriggers(GrainScheduler& s, std::size_t samples) {
    std::vector<std::size_t> at;
    for (std::size_t i = 0; i < samples; ++i) {
        if (s.process()) at.push_back(i);
    }
    return at;
}

void grfConfigureScheduler(GrainScheduler& s) {
    s.prepare(kGrfFs);
    s.setMode(SchedulingMode::Asynchronous);
    s.setJitter(0.5f);
    s.setDensity(20.0f);
}

std::unique_ptr<GranularEngine> grfMakeEngine() {
    auto e = std::make_unique<GranularEngine>();
    e->prepare(kGrfFs);
    e->setDensity(25.0f);
    e->setJitter(0.5f);
    e->setPitchSpray(0.3f);
    e->setPositionSpray(0.3f);
    e->setPanSpray(0.5f);
    e->setReverseProbability(0.2f);
    return e;
}

/// The mode-granular scenario of Iterum's block-rate probe in engine units (as in
/// iterum_engine_partition_test.cpp): 300 ms, grain 80 ms, 25 grains/s, +7 st,
/// sprays 0.1 / 0.3 / 0.5, reverse 0.2, feedback 0.3, mix 0.6, Trapezoid, Free,
/// jitter 0.3, texture 0.4, width 0.7.
std::unique_ptr<GranularDelay> grfMakeDelay() {
    auto d = std::make_unique<GranularDelay>();
    d->prepare(kGrfFs);
    d->setGrainSize(80.0f);
    d->setDensity(25.0f);
    d->setDelayTime(300.0f);
    d->setPitch(7.0f);
    d->setPitchSpray(0.1f);
    d->setPositionSpray(0.3f);
    d->setPanSpray(0.5f);
    d->setReverseProbability(0.2f);
    d->setFreeze(false);
    d->setFeedback(0.3f);
    d->setDryWet(0.6f);
    d->setEnvelopeType(GrainEnvelopeType::Trapezoid);
    d->setTimeMode(0);
    d->setNoteValue(kNoteValueDefaultIndex);
    d->setJitter(0.3f);
    d->setPitchQuantMode(PitchQuantMode::Off);
    d->setTexture(0.4f);
    d->setStereoWidth(0.7f);
    return d;
}

void grfProcessDelay(GranularDelay& d, const float* in, float* outL, float* outR, std::size_t n) {
    const BlockContext ctx{.sampleRate = kGrfFs, .tempoBPM = 120.0};
    d.process(in, in, outL, outR, n, ctx);
}

}  // namespace

TEST_CASE("GrainScheduler_ResetRestoresTheSeededStream", "[grain_scheduler][reset][block-rate]") {
    const auto twoSeconds = static_cast<std::size_t>(2.0 * kGrfFs);

    SECTION("construction seed") {
        GrainScheduler s;
        grfConfigureScheduler(s);
        const auto first = grfTriggers(s, twoSeconds);
        s.reset();
        const auto again = grfTriggers(s, twoSeconds);
        REQUIRE(first.size() > 20);
        REQUIRE(again == first);
    }

    SECTION("configured seed") {
        GrainScheduler fresh;
        grfConfigureScheduler(fresh);
        fresh.seed(777u);
        const auto expected = grfTriggers(fresh, twoSeconds);

        GrainScheduler used;
        grfConfigureScheduler(used);
        used.seed(777u);
        (void)grfTriggers(used, twoSeconds);
        used.reset();
        REQUIRE(grfTriggers(used, twoSeconds) == expected);
    }
}

TEST_CASE("GranularEngine_ResetEqualsFresh", "[granular_engine][reset][block-rate]") {
    const auto input = grfToneBursts();
    for (int channel = 0; channel < 2; ++channel) {
        INFO("channel " << (channel == 0 ? "L" : "R"));
        auto render = [channel](std::unique_ptr<GranularEngine>& e, std::span<const float> in, std::span<float> out,
                                std::size_t offset, std::size_t n) {
            for (std::size_t i = offset; i < offset + n; ++i) {
                float l = 0.0f;
                float r = 0.0f;
                e->process(in[i], in[i], l, r);
                out[i] = channel == 0 ? l : r;
            }
        };
        auto useThenReset = [&input](std::unique_ptr<GranularEngine>& e) {
            const auto twoSeconds = static_cast<std::size_t>(2.0 * kGrfFs);
            for (std::size_t i = 0; i < twoSeconds; ++i) {
                float l = 0.0f;
                float r = 0.0f;
                e->process(input[i], input[i], l, r);
            }
            (*e).reset();
        };
        Krate::TestSupport::checkResetEqualsFresh(grfMakeEngine, useThenReset, render, std::span<const float>(input));
    }
}

TEST_CASE("GranularDelay_StartIncrementalResetEqualsFresh", "[granular_delay][reset][block-rate]") {
    const auto input = grfToneBursts();
    for (int channel = 0; channel < 2; ++channel) {
        INFO("channel " << (channel == 0 ? "L" : "R"));
        auto render = [channel](std::unique_ptr<GranularDelay>& d, std::span<const float> in, std::span<float> out,
                                std::size_t offset, std::size_t n) {
            std::vector<float> l(n);
            std::vector<float> r(n);
            grfProcessDelay(*d, in.data() + offset, l.data(), r.data(), n);
            const auto& chosen = channel == 0 ? l : r;
            for (std::size_t i = 0; i < n; ++i) out[offset + i] = chosen[i];
        };
        auto useThenReset = [&input](std::unique_ptr<GranularDelay>& d) {
            const auto twoSeconds = static_cast<std::size_t>(2.0 * kGrfFs);
            std::vector<float> l(512);
            std::vector<float> r(512);
            for (std::size_t at = 0; at < twoSeconds; at += 512) {
                grfProcessDelay(*d, input.data() + at, l.data(), r.data(), std::min<std::size_t>(512, twoSeconds - at));
            }
            // The path Iterum and Ruinae take: a real-time reset in budgeted steps.
            d->startIncrementalReset();
            for (;;) {
                std::size_t budget = 4096;
                if (d->continueIncrementalReset(budget)) break;
            }
        };
        Krate::TestSupport::checkResetEqualsFresh(grfMakeDelay, useThenReset, render, std::span<const float>(input));
    }
}

}} // namespace KRATE_UNITY_ID
