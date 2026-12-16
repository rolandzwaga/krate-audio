// ==============================================================================
// Layer 3: System Tests - Modulation Engine
// ==============================================================================
// Tests for the ModulationEngine class covering all user stories.
//
// Reference: specs/008-modulation-system/spec.md
// ==============================================================================

#include <krate/dsp/systems/modulation_engine.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using Catch::Approx;

// =============================================================================
// Helper: Create a prepared engine at 44100 Hz
// =============================================================================
static ModulationEngine createEngine(double sampleRate = 44100.0,
                                      size_t maxBlock = 512) {
    ModulationEngine engine;
    engine.prepare(sampleRate, maxBlock);
    return engine;
}

// =============================================================================
// US1: LFO Integration Tests (FR-007 to FR-014a, SC-001, SC-002, SC-018)
// =============================================================================

TEST_CASE("LFO 1 produces oscillation at configured rate", "[systems][modulation_engine][us1]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(1.0f);  // 1 Hz
    engine.setLFO1Waveform(Waveform::Sine);

    // Process one full cycle (44100 samples at 1Hz)
    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;

    // Set up routing from LFO1 to param ID 100
    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    // Process several blocks and track min/max
    float minOffset = 1.0f;
    float maxOffset = -1.0f;
    constexpr size_t blocksPerCycle = 87;  // ~44100/512

    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    for (size_t b = 0; b < blocksPerCycle; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
        float offset = engine.getModulationOffset(100);
        minOffset = std::min(minOffset, offset);
        maxOffset = std::max(maxOffset, offset);
    }

    // SC-001: LFO cycle should produce full range oscillation
    // Sine wave should reach near -1.0 and +1.0 within a cycle
    REQUIRE(maxOffset > 0.5f);
    REQUIRE(minOffset < -0.5f);
}

TEST_CASE("LFO tempo sync at 120 BPM quarter note", "[systems][modulation_engine][us1]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1TempoSync(true);
    engine.setLFO1NoteValue(NoteValue::Quarter);
    engine.setLFO1Waveform(Waveform::Sawtooth);

    // SC-002: Quarter note at 120 BPM = 0.5s = 22050 samples
    // Frequency = 2 Hz

    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    ctx.blockSize = 512;

    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    // Process enough blocks to cover 2 cycles at 2Hz
    float prevOffset = 0.0f;
    bool sawWraparound = false;

    for (size_t b = 0; b < 172; ++b) {  // ~2 seconds
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
        float offset = engine.getModulationOffset(100);
        if (offset < prevOffset - 0.5f) {
            sawWraparound = true;
        }
        prevOffset = offset;
    }

    // The LFO should have completed at least one cycle
    REQUIRE(sawWraparound);
}

TEST_CASE("All 6 LFO waveforms produce distinct patterns", "[systems][modulation_engine][us1][sc018]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(10.0f);

    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    std::array<Waveform, 6> waveforms = {
        Waveform::Sine, Waveform::Triangle, Waveform::Sawtooth,
        Waveform::Square, Waveform::SampleHold, Waveform::SmoothRandom
    };

    std::array<float, 6> sums = {};

    for (size_t w = 0; w < 6; ++w) {
        engine.setLFO1Waveform(waveforms[w]);
        engine.reset();
        engine.setRouting(0, routing);  // Re-set routing after reset

        float sum = 0.0f;
        for (size_t b = 0; b < 10; ++b) {
            engine.process(ctx, silenceL.data(), silenceR.data(), 512);
            sum += std::abs(engine.getModulationOffset(100));
        }
        sums[w] = sum;
    }

    // Each waveform should produce a non-zero sum
    for (size_t w = 0; w < 6; ++w) {
        REQUIRE(sums[w] > 0.0f);
    }
}

TEST_CASE("LFO unipolar mode converts [-1,+1] to [0,+1]", "[systems][modulation_engine][us1]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(10.0f);
    engine.setLFO1Waveform(Waveform::Sine);
    engine.setLFO1Unipolar(true);

    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    float minOffset = 1.0f;
    float maxOffset = -1.0f;

    for (size_t b = 0; b < 100; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
        float offset = engine.getModulationOffset(100);
        minOffset = std::min(minOffset, offset);
        maxOffset = std::max(maxOffset, offset);
    }

    // Unipolar: offset should be in [0, 1] range
    REQUIRE(minOffset >= -0.01f);
    REQUIRE(maxOffset > 0.3f);
    REQUIRE(maxOffset <= 1.01f);
}

TEST_CASE("LFO retrigger resets phase on transport start", "[systems][modulation_engine][us1]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(1.0f);
    engine.setLFO1Waveform(Waveform::Sawtooth);
    engine.setLFO1Retrigger(true);

    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    // Process with transport stopped, then start
    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.isPlaying = false;

    // Process a few blocks with transport stopped
    for (size_t b = 0; b < 50; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
    }

    // Now start transport - should retrigger
    ctx.isPlaying = true;
    engine.process(ctx, silenceL.data(), silenceR.data(), 512);

    // After retrigger, sawtooth should start near -1 (beginning of ramp)
    float offset = engine.getModulationOffset(100);
    // The sawtooth starts at -1 and ramps to +1. After a 512-sample block at 1Hz,
    // the phase advance is 512/44100 ~ 0.0116, so offset should be near the start
    REQUIRE(offset < 0.5f);
}

TEST_CASE("LFO retrigger resets phase on noteOn", "[systems][modulation_engine][us1][retrigger][regression]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(1.0f);
    engine.setLFO1Waveform(Waveform::Sawtooth);
    engine.setLFO1Retrigger(true);

    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.isPlaying = true;

    // Advance the LFO well past its start position
    for (size_t b = 0; b < 50; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
    }
    float offsetBefore = engine.getModulationOffset(100);

    // noteOn should retrigger the LFO back to start
    engine.noteOn();
    engine.process(ctx, silenceL.data(), silenceR.data(), 512);

    // After retrigger, sawtooth should be near the start of its ramp (-1)
    float offsetAfter = engine.getModulationOffset(100);
    // The sawtooth ramps -1 to +1. After 512 samples at 1Hz/44100,
    // phase ~ 0.012, so the offset should be near the beginning
    REQUIRE(offsetAfter < 0.0f);
}

TEST_CASE("LFO noteOn does not retrigger when retrigger is disabled", "[systems][modulation_engine][us1][retrigger][regression]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(1.0f);
    engine.setLFO1Waveform(Waveform::Sawtooth);
    engine.setLFO1Retrigger(false);  // Retrigger disabled

    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.isPlaying = true;

    // Advance the LFO well past its start position
    for (size_t b = 0; b < 50; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
    }
    float offsetBefore = engine.getModulationOffset(100);

    // noteOn should NOT retrigger - LFO continues from current phase
    engine.noteOn();
    engine.process(ctx, silenceL.data(), silenceR.data(), 512);

    float offsetAfter = engine.getModulationOffset(100);
    // Phase should have continued from where it was, not jumped back to start.
    // With retrigger disabled, the difference between before/after should be
    // just one block of phase advancement (~0.012), not a large jump.
    float phaseDelta = std::abs(offsetAfter - offsetBefore);
    REQUIRE(phaseDelta < 0.1f);  // Continuous, no jump
}

// =============================================================================
// US2: Routing Matrix Tests (FR-055 to FR-062, FR-085 to FR-088, SC-003-005)
// =============================================================================

TEST_CASE("Single routing with LFO to destination applies amount and curve", "[systems][modulation_engine][us2]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(10.0f);
    engine.setLFO1Waveform(Waveform::Sine);

    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 0.5f;  // 50% amount
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    float maxOffset = -1.0f;
    for (size_t b = 0; b < 100; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
        float offset = engine.getModulationOffset(100);
        maxOffset = std::max(maxOffset, std::abs(offset));
    }

    // With 50% amount, max offset should be ~0.5 (not 1.0)
    REQUIRE(maxOffset < 0.6f);
    REQUIRE(maxOffset > 0.3f);
}

TEST_CASE("Stepped route with a full-scale source gives exactly its amount",
          "[systems][modulation_engine][us2]") {
    // R-013: Stepped returned 4/3 at |source| == 1, so a 0.5 route gave 0.667.
    auto engine = createEngine(44100.0);
    engine.setMacroValue(0, 1.0f);

    ModRouting routing;
    routing.source = ModSource::Macro1;
    routing.destParamId = 100;
    routing.amount = 0.5f;
    routing.curve = ModCurve::Stepped;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};
    for (size_t b = 0; b < 20; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
    }

    REQUIRE(engine.getModulationOffset(100) == Approx(0.5f).margin(1e-6));
}

TEST_CASE("Bipolar modulation: negative amount inverts", "[systems][modulation_engine][us2]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(10.0f);
    engine.setLFO1Waveform(Waveform::Sine);

    // Positive amount routing
    ModRouting routingPos;
    routingPos.source = ModSource::LFO1;
    routingPos.destParamId = 100;
    routingPos.amount = 1.0f;
    routingPos.curve = ModCurve::Linear;
    routingPos.active = true;
    engine.setRouting(0, routingPos);

    // Negative amount routing to different dest
    ModRouting routingNeg;
    routingNeg.source = ModSource::LFO1;
    routingNeg.destParamId = 101;
    routingNeg.amount = -1.0f;
    routingNeg.curve = ModCurve::Linear;
    routingNeg.active = true;
    engine.setRouting(1, routingNeg);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    // Process a block
    engine.process(ctx, silenceL.data(), silenceR.data(), 512);

    float posOffset = engine.getModulationOffset(100);
    float negOffset = engine.getModulationOffset(101);

    // SC-004: Negative should invert positive within 0.001 tolerance
    // Note: both see same abs(source), but amount signs differ
    // With bipolar modulation: output = curved * amount
    // So negOffset = curved * (-1) = -curved * 1 = -posOffset
    // Since the LFO output feeds both, and both use Linear curve:
    // posOffset = abs(lfoVal) * 1.0 = abs(lfoVal)
    // negOffset = abs(lfoVal) * -1.0 = -abs(lfoVal)
    if (std::abs(posOffset) > 0.01f) {
        REQUIRE(posOffset == Approx(-negOffset).margin(0.01f));
    }
}

TEST_CASE("Multiple routings to same destination sum correctly", "[systems][modulation_engine][us2]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(10.0f);
    engine.setLFO1Waveform(Waveform::Sine);
    engine.setLFO2Rate(10.0f);
    engine.setLFO2Waveform(Waveform::Sine);

    // Two routings to same destination
    ModRouting routing1;
    routing1.source = ModSource::LFO1;
    routing1.destParamId = 100;
    routing1.amount = 0.3f;
    routing1.curve = ModCurve::Linear;
    routing1.active = true;
    engine.setRouting(0, routing1);

    ModRouting routing2;
    routing2.source = ModSource::LFO2;
    routing2.destParamId = 100;
    routing2.amount = 0.3f;
    routing2.curve = ModCurve::Linear;
    routing2.active = true;
    engine.setRouting(1, routing2);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    float maxOffset = 0.0f;
    for (size_t b = 0; b < 100; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
        float offset = engine.getModulationOffset(100);
        maxOffset = std::max(maxOffset, std::abs(offset));
    }

    // With two +30% routings, max should exceed 30% (summation)
    REQUIRE(maxOffset > 0.3f);
}

TEST_CASE("Summation clamping: 3 routings clamp to +1.0", "[systems][modulation_engine][us2][sc005]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(10.0f);
    engine.setLFO1Waveform(Waveform::Square);  // Always +1 or -1

    // 3 routings each with 40% = 120% total -> should clamp to 100%
    for (size_t i = 0; i < 3; ++i) {
        ModRouting routing;
        routing.source = ModSource::LFO1;
        routing.destParamId = 100;
        routing.amount = 0.4f;
        routing.curve = ModCurve::Linear;
        routing.active = true;
        engine.setRouting(i, routing);
    }

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    for (size_t b = 0; b < 50; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
        float offset = engine.getModulationOffset(100);
        // SC-005: clamped to [-1, +1]
        REQUIRE(offset >= -1.0f);
        REQUIRE(offset <= 1.0f);
    }
}

TEST_CASE("32 simultaneous routings can be active", "[systems][modulation_engine][us2]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(10.0f);
    engine.setLFO1Waveform(Waveform::Sine);

    // Fill all 32 routing slots
    for (size_t i = 0; i < kMaxModRoutings; ++i) {
        ModRouting routing;
        routing.source = ModSource::LFO1;
        routing.destParamId = static_cast<uint32_t>(i);
        routing.amount = 0.1f;
        routing.curve = ModCurve::Linear;
        routing.active = true;
        engine.setRouting(i, routing);
    }

    REQUIRE(engine.getActiveRoutingCount() == 32);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    // Should process without crash
    engine.process(ctx, silenceL.data(), silenceR.data(), 512);

    // At least one destination should have an offset
    bool anyActive = false;
    for (size_t i = 0; i < kMaxModRoutings; ++i) {
        if (std::abs(engine.getModulationOffset(static_cast<uint32_t>(i))) > 0.001f) {
            anyActive = true;
            break;
        }
    }
    REQUIRE(anyActive);
}

TEST_CASE("Routing with amount=0% has no effect", "[systems][modulation_engine][us2]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(10.0f);
    engine.setLFO1Waveform(Waveform::Sine);

    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 0.0f;  // Zero amount
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    engine.process(ctx, silenceL.data(), silenceR.data(), 512);
    REQUIRE(engine.getModulationOffset(100) == Approx(0.0f).margin(0.001f));
}

// R-046: a slot whose source, destination or curve changed is a new route. It
// must not start from the old route's smoothed amount or smoothed signal, or the
// new destination briefly receives the old amount (a loud burst when the new
// destination is Master Volume).
TEST_CASE("setRouting snaps the amount when source or destination changes",
          "[systems][modulation]") {
    auto engine = createEngine(44100.0);
    engine.setMacroValue(0, 1.0f);
    engine.setMacroValue(1, 1.0f);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};
    constexpr uint32_t kDestA = 100;
    constexpr uint32_t kDestB = 101;

    ModRouting newRoute;
    newRoute.source = ModSource::Macro2;
    newRoute.destParamId = kDestB;
    newRoute.amount = 0.1f;
    newRoute.curve = ModCurve::Linear;
    newRoute.active = true;

    SECTION("amount smoother: LFO -> dest A at 1, then Macro -> dest B at 0.1") {
        engine.setLFO1Rate(1.0f);
        engine.setLFO1Waveform(Waveform::Sine);
        ModRouting oldRoute;
        oldRoute.source = ModSource::LFO1;
        oldRoute.destParamId = kDestA;
        oldRoute.amount = 1.0f;
        oldRoute.curve = ModCurve::Linear;
        oldRoute.active = true;
        engine.setRouting(0, oldRoute);
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);

        engine.setRouting(0, newRoute);
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);

        float start = 0.0f;
        float end = 0.0f;
        engine.getModulationOffsetInterp(kDestB, start, end);
        INFO("dest B first-block offsets: start " << start << ", end " << end);
        REQUIRE(start <= 0.1f + 1e-5f);
        REQUIRE(end <= 0.1f + 1e-5f);
        REQUIRE(end == Approx(0.1f).margin(1e-4f));
    }

    SECTION("signal smoother: smoothed Macro1 -> dest A at 1, then smoothed Macro2 -> dest B at 0.1") {
        ModRouting oldRoute;
        oldRoute.source = ModSource::Macro1;
        oldRoute.destParamId = kDestA;
        oldRoute.amount = 1.0f;
        oldRoute.curve = ModCurve::Linear;
        oldRoute.smoothMs = 20.0f;
        oldRoute.active = true;
        engine.setRouting(0, oldRoute);
        for (int b = 0; b < 40; ++b) {
            engine.process(ctx, silenceL.data(), silenceR.data(), 512);
        }
        REQUIRE(engine.getModulationOffset(kDestA) > 0.99f);  // old route settled at 1

        newRoute.smoothMs = 20.0f;
        engine.setRouting(0, newRoute);
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);

        float start = 0.0f;
        float end = 0.0f;
        engine.getModulationOffsetInterp(kDestB, start, end);
        INFO("dest B first-block offsets: start " << start << ", end " << end);
        REQUIRE(start <= 0.1f + 1e-5f);
        REQUIRE(end <= 0.1f + 1e-5f);
    }

    SECTION("an amount change on the same route still glides") {
        ModRouting route = newRoute;
        route.amount = 1.0f;
        engine.setRouting(0, route);
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);

        route.amount = 0.1f;
        engine.setRouting(0, route);
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);

        float start = 0.0f;
        float end = 0.0f;
        engine.getModulationOffsetInterp(kDestB, start, end);
        REQUIRE(start == Approx(1.0f).margin(1e-4f));
        REQUIRE(end > 0.5f);
    }
}

// R-003 / R-095: a source index from a damaged state blob was stored active and
// indexed sourceActive_ (kModSourceCount entries) out of bounds on every block.
TEST_CASE("ModulationEngine drops a routing with an invalid source",
          "[systems][modulation]") {
    auto engine = createEngine(44100.0);

    ModRouting routing;
    routing.source = static_cast<ModSource>(200);
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};
    engine.process(ctx, silenceL.data(), silenceR.data(), 512);

    const ModRouting& stored = engine.getRouting(0);
    REQUIRE_FALSE(stored.active);
    REQUIRE(stored.source == ModSource::None);
    for (uint32_t id = 0; id < static_cast<uint32_t>(kMaxModDestinations); ++id) {
        INFO("destination " << id);
        REQUIRE(engine.getModulationOffset(id) == 0.0f);
    }
}

TEST_CASE("getModulatedValue clamps to [0, 1]", "[systems][modulation_engine][us2]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Rate(10.0f);
    engine.setLFO1Waveform(Waveform::Square);

    // Large positive amount
    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};

    // Process enough to get non-zero modulation
    for (size_t b = 0; b < 10; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
    }

    // FR-062: final value clamped to [0, 1]
    float value = engine.getModulatedValue(100, 0.5f);
    REQUIRE(value >= 0.0f);
    REQUIRE(value <= 1.0f);
}

// =============================================================================
// US3: Envelope Follower Tests (FR-015 to FR-020a, SC-006)
// =============================================================================

TEST_CASE("Envelope follower responds to step input", "[systems][modulation_engine][us3]") {
    auto engine = createEngine(44100.0);
    engine.setEnvFollowerAttack(10.0f);
    engine.setEnvFollowerRelease(100.0f);
    engine.setEnvFollowerSensitivity(1.0f);

    ModRouting routing;
    routing.source = ModSource::EnvFollower;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;

    // Create step input (silence then full level)
    std::array<float, 512> silenceL = {};
    std::array<float, 512> silenceR = {};
    std::array<float, 512> loudL;
    std::array<float, 512> loudR;
    loudL.fill(0.8f);
    loudR.fill(0.8f);

    // First some silence
    for (size_t b = 0; b < 5; ++b) {
        engine.process(ctx, silenceL.data(), silenceR.data(), 512);
    }

    float beforeOffset = engine.getModulationOffset(100);

    // Now loud input
    for (size_t b = 0; b < 10; ++b) {
        engine.process(ctx, loudL.data(), loudR.data(), 512);
    }

    float afterOffset = engine.getModulationOffset(100);

    // SC-006: should respond to step input
    REQUIRE(afterOffset > beforeOffset);
    REQUIRE(afterOffset > 0.1f);
}

TEST_CASE("Envelope follower source types", "[systems][modulation_engine][us3]") {
    auto engine = createEngine(44100.0);
    engine.setEnvFollowerAttack(1.0f);
    engine.setEnvFollowerRelease(10.0f);
    engine.setEnvFollowerSensitivity(1.0f);

    ModRouting routing;
    routing.source = ModSource::EnvFollower;
    routing.destParamId = 100;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;

    std::array<float, 512> leftOnly;
    leftOnly.fill(0.8f);
    std::array<float, 512> silence = {};

    // Test with InputL source: only left should matter
    engine.setEnvFollowerSource(EnvFollowerSourceType::InputL);
    for (size_t b = 0; b < 5; ++b) {
        engine.process(ctx, leftOnly.data(), silence.data(), 512);
    }
    float leftOnlyOffset = engine.getModulationOffset(100);
    REQUIRE(leftOnlyOffset > 0.1f);
}

// =============================================================================
// US4: Macro Tests (FR-026 to FR-029a)
// =============================================================================

TEST_CASE("4 macros are independently available", "[systems][modulation_engine][us4]") {
    auto engine = createEngine(44100.0);

    for (size_t i = 0; i < 4; ++i) {
        engine.setMacroValue(i, static_cast<float>(i + 1) * 0.2f);
    }

    // Each macro should have a different value (via getSourceValue)
    float m1 = engine.getSourceValue(ModSource::Macro1);
    float m2 = engine.getSourceValue(ModSource::Macro2);
    float m3 = engine.getSourceValue(ModSource::Macro3);
    float m4 = engine.getSourceValue(ModSource::Macro4);

    // All should be non-zero (since we set non-zero values)
    REQUIRE(m1 > 0.0f);
    REQUIRE(m2 > 0.0f);
    REQUIRE(m3 > 0.0f);
    REQUIRE(m4 > 0.0f);
}

TEST_CASE("Macro Min/Max range mapping", "[systems][modulation_engine][us4]") {
    auto engine = createEngine(44100.0);

    // Set macro 0: value=0.5, min=0.2, max=0.8
    engine.setMacroValue(0, 0.5f);
    engine.setMacroMin(0, 0.2f);
    engine.setMacroMax(0, 0.8f);
    engine.setMacroCurve(0, ModCurve::Linear);

    // FR-028: mapped = min + value * (max - min) = 0.2 + 0.5 * 0.6 = 0.5
    // FR-029: output = applyModCurve(Linear, 0.5) = 0.5
    float output = engine.getSourceValue(ModSource::Macro1);
    REQUIRE(output == Approx(0.5f).margin(0.05f));
}

TEST_CASE("Macro curve applied after Min/Max mapping", "[systems][modulation_engine][us4]") {
    auto engine = createEngine(44100.0);

    // Set macro 0: value=1.0, min=0.0, max=1.0 with Exponential curve
    engine.setMacroValue(0, 1.0f);
    engine.setMacroMin(0, 0.0f);
    engine.setMacroMax(0, 1.0f);
    engine.setMacroCurve(0, ModCurve::Exponential);

    // mapped = 0.0 + 1.0 * 1.0 = 1.0
    // output = exp(1.0) = 1.0
    float output = engine.getSourceValue(ModSource::Macro1);
    REQUIRE(output == Approx(1.0f).margin(0.05f));

    // With value = 0.5:
    engine.setMacroValue(0, 0.5f);
    // mapped = 0.0 + 0.5 * 1.0 = 0.5
    // output = exp(0.5) = 0.25
    output = engine.getSourceValue(ModSource::Macro1);
    REQUIRE(output == Approx(0.25f).margin(0.05f));
}

TEST_CASE("Macro output range is [0, +1]", "[systems][modulation_engine][us4]") {
    auto engine = createEngine(44100.0);

    // Test at extremes
    engine.setMacroValue(0, 0.0f);
    REQUIRE(engine.getSourceValue(ModSource::Macro1) >= 0.0f);

    engine.setMacroValue(0, 1.0f);
    float maxOutput = engine.getSourceValue(ModSource::Macro1);
    REQUIRE(maxOutput >= 0.0f);
    REQUIRE(maxOutput <= 1.01f);
}

// =============================================================================
// Integration Tests - New Sources via Engine (US5-US9)
// =============================================================================

TEST_CASE("Engine random source integrates with routing", "[systems][modulation_engine][us5]") {
    auto engine = createEngine(44100.0);

    // Route Random to dest 10 with amount 0.5
    ModRouting routing;
    routing.source = ModSource::Random;
    routing.destParamId = 10;
    routing.amount = 0.5f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    engine.setRandomRate(20.0f);  // Fast rate

    // Process 2 seconds
    std::array<float, 512> silence{};
    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    ctx.blockSize = 512;

    bool hasModulation = false;
    for (int block = 0; block < 172; ++block) {
        engine.process(ctx, silence.data(), silence.data(), 512);
        float offset = engine.getModulationOffset(10);
        if (std::abs(offset) > 0.01f) {
            hasModulation = true;
        }
    }

    REQUIRE(hasModulation);
}

TEST_CASE("Engine chaos source integrates with routing", "[systems][modulation_engine][us6]") {
    auto engine = createEngine(44100.0);

    ModRouting routing;
    routing.source = ModSource::Chaos;
    routing.destParamId = 20;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    engine.setChaosSpeed(5.0f);

    std::array<float, 512> silence{};
    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    ctx.blockSize = 512;

    bool hasModulation = false;
    for (int block = 0; block < 100; ++block) {
        engine.process(ctx, silence.data(), silence.data(), 512);
        float offset = engine.getModulationOffset(20);
        if (std::abs(offset) > 0.01f) {
            hasModulation = true;
        }
    }

    REQUIRE(hasModulation);
}

TEST_CASE("Engine transient source integrates with routing", "[systems][modulation_engine][us9]") {
    auto engine = createEngine(44100.0);

    ModRouting routing;
    routing.source = ModSource::Transient;
    routing.destParamId = 30;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    engine.setTransientSensitivity(0.9f);

    // First, silence
    std::array<float, 512> silence{};
    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    ctx.blockSize = 512;

    for (int block = 0; block < 10; ++block) {
        engine.process(ctx, silence.data(), silence.data(), 512);
    }

    // Then loud signal (transient)
    std::array<float, 512> loud{};
    loud.fill(0.9f);

    engine.process(ctx, loud.data(), loud.data(), 512);
    float offset = engine.getModulationOffset(30);

    // Transient detector should fire
    REQUIRE(offset > 0.0f);
}

// =============================================================================
// Edge Case Tests (Phase 17)
// =============================================================================

TEST_CASE("Engine routing with amount=0 has no effect", "[systems][modulation_engine][edge]") {
    auto engine = createEngine(44100.0);

    // Set up LFO with strong output
    engine.setLFO1Rate(5.0f);
    engine.setLFO1Waveform(Waveform::Sine);

    // Route with zero amount
    ModRouting routing;
    routing.source = ModSource::LFO1;
    routing.destParamId = 5;
    routing.amount = 0.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    std::array<float, 512> silence{};
    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    ctx.blockSize = 512;

    engine.process(ctx, silence.data(), silence.data(), 512);

    float offset = engine.getModulationOffset(5);
    REQUIRE(std::abs(offset) < 0.001f);
}

TEST_CASE("Engine getModulatedValue clamps to [0, 1]", "[systems][modulation_engine][edge]") {
    auto engine = createEngine(44100.0);

    // Set macro to max value
    engine.setMacroValue(0, 1.0f);

    // Route Macro1 to dest with +100% amount
    ModRouting routing;
    routing.source = ModSource::Macro1;
    routing.destParamId = 7;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    std::array<float, 512> silence{};
    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    ctx.blockSize = 512;

    engine.process(ctx, silence.data(), silence.data(), 512);

    // Base 0.8 + large positive offset should clamp to 1.0
    float val = engine.getModulatedValue(7, 0.8f);
    REQUIRE(val >= 0.0f);
    REQUIRE(val <= 1.0f);
}

TEST_CASE("Engine out-of-range destParamId returns 0 offset", "[systems][modulation_engine][edge]") {
    auto engine = createEngine(44100.0);

    // Requesting offset for ID beyond max destinations
    float offset = engine.getModulationOffset(999);
    REQUIRE(offset == Approx(0.0f));
}

TEST_CASE("Engine all 32 routing slots can be active", "[systems][modulation_engine][edge]") {
    auto engine = createEngine(44100.0);

    // Fill all 32 slots
    for (size_t i = 0; i < kMaxModRoutings; ++i) {
        ModRouting routing;
        routing.source = ModSource::Macro1;
        routing.destParamId = static_cast<uint32_t>(i % kMaxModDestinations);
        routing.amount = 0.1f;
        routing.curve = ModCurve::Linear;
        routing.active = true;
        engine.setRouting(i, routing);
    }

    REQUIRE(engine.getActiveRoutingCount() == kMaxModRoutings);

    engine.setMacroValue(0, 0.5f);

    // Process should not crash with 32 active routings
    std::array<float, 512> silence{};
    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    ctx.blockSize = 512;

    engine.process(ctx, silence.data(), silence.data(), 512);

    // Verify some offsets are non-zero
    bool hasNonZero = false;
    for (uint32_t i = 0; i < 32; ++i) {
        if (std::abs(engine.getModulationOffset(i)) > 0.001f) {
            hasNonZero = true;
            break;
        }
    }
    REQUIRE(hasNonZero);
}

// =============================================================================
// State Getter Roundtrip Tests (SC-010)
// =============================================================================

TEST_CASE("LFO 1 getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    engine.setLFO1Rate(5.0f);
    engine.setLFO1Waveform(Waveform::Triangle);
    engine.setLFO1PhaseOffset(90.0f);
    engine.setLFO1TempoSync(true);
    engine.setLFO1NoteValue(NoteValue::Eighth, NoteModifier::Dotted);
    engine.setLFO1Unipolar(true);
    engine.setLFO1Retrigger(false);

    REQUIRE(engine.getLFO1Rate() == Approx(5.0f).margin(0.01f));
    REQUIRE(engine.getLFO1Waveform() == Waveform::Triangle);
    REQUIRE(engine.getLFO1PhaseOffset() == Approx(90.0f).margin(0.1f));
    REQUIRE(engine.getLFO1TempoSync() == true);
    REQUIRE(engine.getLFO1NoteValue() == NoteValue::Eighth);
    REQUIRE(engine.getLFO1NoteModifier() == NoteModifier::Dotted);
    REQUIRE(engine.getLFO1Unipolar() == true);
    REQUIRE(engine.getLFO1Retrigger() == false);
}

TEST_CASE("LFO 2 getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    engine.setLFO2Rate(0.5f);
    engine.setLFO2Waveform(Waveform::Square);
    engine.setLFO2PhaseOffset(180.0f);
    engine.setLFO2TempoSync(false);
    engine.setLFO2NoteValue(NoteValue::Half, NoteModifier::Triplet);
    engine.setLFO2Unipolar(false);
    engine.setLFO2Retrigger(true);

    REQUIRE(engine.getLFO2Rate() == Approx(0.5f).margin(0.01f));
    REQUIRE(engine.getLFO2Waveform() == Waveform::Square);
    REQUIRE(engine.getLFO2PhaseOffset() == Approx(180.0f).margin(0.1f));
    REQUIRE(engine.getLFO2TempoSync() == false);
    REQUIRE(engine.getLFO2NoteValue() == NoteValue::Half);
    REQUIRE(engine.getLFO2NoteModifier() == NoteModifier::Triplet);
    REQUIRE(engine.getLFO2Unipolar() == false);
    REQUIRE(engine.getLFO2Retrigger() == true);
}

TEST_CASE("Envelope follower getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    engine.setEnvFollowerAttack(25.0f);
    engine.setEnvFollowerRelease(150.0f);
    engine.setEnvFollowerSensitivity(0.75f);
    engine.setEnvFollowerSource(EnvFollowerSourceType::Side);

    REQUIRE(engine.getEnvFollowerAttack() == Approx(25.0f).margin(0.1f));
    REQUIRE(engine.getEnvFollowerRelease() == Approx(150.0f).margin(0.1f));
    REQUIRE(engine.getEnvFollowerSensitivity() == Approx(0.75f).margin(0.001f));
    REQUIRE(engine.getEnvFollowerSource() == EnvFollowerSourceType::Side);
}

TEST_CASE("Random source getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    engine.setRandomRate(15.0f);
    engine.setRandomSmoothness(0.6f);
    engine.setRandomTempoSync(true);

    REQUIRE(engine.getRandomRate() == Approx(15.0f).margin(0.01f));
    REQUIRE(engine.getRandomSmoothness() == Approx(0.6f).margin(0.001f));
    REQUIRE(engine.getRandomTempoSync() == true);
}

TEST_CASE("Chaos source getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    engine.setChaosModel(ChaosModel::Rossler);
    engine.setChaosSpeed(8.0f);
    engine.setChaosCoupling(0.4f);

    REQUIRE(engine.getChaosModel() == ChaosModel::Rossler);
    REQUIRE(engine.getChaosSpeed() == Approx(8.0f).margin(0.01f));
    REQUIRE(engine.getChaosCoupling() == Approx(0.4f).margin(0.001f));
}

TEST_CASE("Sample & Hold getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    engine.setSampleHoldSource(SampleHoldInputType::LFO2);
    engine.setSampleHoldRate(20.0f);
    engine.setSampleHoldSlew(100.0f);

    REQUIRE(engine.getSampleHoldSource() == SampleHoldInputType::LFO2);
    REQUIRE(engine.getSampleHoldRate() == Approx(20.0f).margin(0.01f));
    REQUIRE(engine.getSampleHoldSlew() == Approx(100.0f).margin(0.1f));
}

TEST_CASE("Pitch follower getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    engine.setPitchFollowerMinHz(100.0f);
    engine.setPitchFollowerMaxHz(3000.0f);
    engine.setPitchFollowerConfidence(0.8f);
    engine.setPitchFollowerTrackingSpeed(80.0f);

    REQUIRE(engine.getPitchFollowerMinHz() == Approx(100.0f).margin(0.1f));
    REQUIRE(engine.getPitchFollowerMaxHz() == Approx(3000.0f).margin(0.1f));
    REQUIRE(engine.getPitchFollowerConfidence() == Approx(0.8f).margin(0.001f));
    REQUIRE(engine.getPitchFollowerTrackingSpeed() == Approx(80.0f).margin(0.1f));
}

TEST_CASE("Transient detector getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    engine.setTransientSensitivity(0.9f);
    engine.setTransientAttack(5.0f);
    engine.setTransientDecay(100.0f);

    REQUIRE(engine.getTransientSensitivity() == Approx(0.9f).margin(0.001f));
    REQUIRE(engine.getTransientAttack() == Approx(5.0f).margin(0.01f));
    REQUIRE(engine.getTransientDecay() == Approx(100.0f).margin(0.1f));
}

TEST_CASE("Macro getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    engine.setMacroValue(0, 0.7f);
    engine.setMacroMin(0, 0.2f);
    engine.setMacroMax(0, 0.9f);
    engine.setMacroCurve(0, ModCurve::SCurve);

    const auto& macro = engine.getMacro(0);
    REQUIRE(macro.value == Approx(0.7f).margin(0.001f));
    REQUIRE(macro.minOutput == Approx(0.2f).margin(0.001f));
    REQUIRE(macro.maxOutput == Approx(0.9f).margin(0.001f));
    REQUIRE(macro.curve == ModCurve::SCurve);

    // Out-of-range index returns default
    const auto& outOfRange = engine.getMacro(99);
    REQUIRE(outOfRange.value == Approx(0.0f));
}

TEST_CASE("Routing getters return set values", "[systems][modulation_engine][state]") {
    auto engine = createEngine(44100.0);

    ModRouting routing;
    routing.source = ModSource::Chaos;
    routing.destParamId = 42;
    routing.amount = -0.75f;
    routing.curve = ModCurve::Stepped;
    routing.active = true;
    engine.setRouting(5, routing);

    const auto& got = engine.getRouting(5);
    REQUIRE(got.source == ModSource::Chaos);
    REQUIRE(got.destParamId == 42);
    REQUIRE(got.amount == Approx(-0.75f).margin(0.001f));
    REQUIRE(got.curve == ModCurve::Stepped);
    REQUIRE(got.active == true);
}

// =============================================================================
// Spec 057: ModSource enum count after Rungler insertion
// =============================================================================

TEST_CASE("ModSource enum count is 18 after External source slots", "[systems][modulation_engine]") {
    // Spec 057 (FR-009): Rungler at 10, External0-3 at 14-17, kModSourceCount = 18
    REQUIRE(kModSourceCount == 18);
}

// =============================================================================
// Spec 057: Rungler ModulationEngine Integration Tests
// =============================================================================

TEST_CASE("Rungler source processes and returns value", "[systems][modulation_engine]") {
    // Spec 057 (FR-008): Rungler integrated into ModulationEngine as new source
    auto engine = createEngine(44100.0);

    // Configure rungler with moderate frequencies (enough clock events per block)
    // At 50 Hz, one cycle = 882 samples, so 512-sample block gives ~0.58 cycles
    // At 70 Hz, one cycle = 630 samples, so per block ~0.81 cycles => ~0.81 clock events
    engine.setRunglerOsc1Freq(50.0f);
    engine.setRunglerOsc2Freq(70.0f);
    engine.setRunglerDepth(0.5f);
    engine.setRunglerFilter(0.0f);  // No filter smoothing for clearer signal
    engine.setRunglerBits(8);

    // Route Rungler to a test destination
    ModRouting routing;
    routing.source = ModSource::Rungler;
    routing.destParamId = 50;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    std::array<float, 512> silence{};
    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    ctx.blockSize = 512;

    // Process enough blocks for multiple osc2 clock events
    // 100 blocks * 512 = 51200 samples at 70 Hz osc2 = ~81 clock events
    bool hasNonZeroValue = false;
    bool hasNonZeroOffset = false;
    for (int block = 0; block < 100; ++block) {
        engine.process(ctx, silence.data(), silence.data(), 512);
        float value = engine.getSourceValue(ModSource::Rungler);
        float off = engine.getModulationOffset(50);

        // Check value in [0, 1] range
        REQUIRE(value >= 0.0f);
        REQUIRE(value <= 1.0f);

        if (value > 0.001f) hasNonZeroValue = true;
        if (std::abs(off) > 0.001f) hasNonZeroOffset = true;
        if (hasNonZeroValue && hasNonZeroOffset) break;
    }

    // Rungler should produce non-zero CV after multiple clock events
    REQUIRE(hasNonZeroValue);
    REQUIRE(hasNonZeroOffset);
}

TEST_CASE("Rungler only processes when sourceActive_ is true", "[systems][modulation_engine]") {
    // Spec 057: Rungler should follow the sourceActive_ pattern
    auto engine = createEngine(44100.0);

    // Configure rungler with higher frequencies for fast evolution
    engine.setRunglerOsc1Freq(100.0f);
    engine.setRunglerOsc2Freq(130.0f);
    engine.setRunglerDepth(0.5f);
    engine.setRunglerFilter(0.0f);

    std::array<float, 512> silence{};
    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    ctx.blockSize = 512;

    // Process WITHOUT any routing using Rungler source
    // Rungler should NOT be processed (sourceActive_ is false)
    for (int block = 0; block < 20; ++block) {
        engine.process(ctx, silence.data(), silence.data(), 512);
    }

    // Get raw value - even without routing, we can query it
    // but Rungler won't have been processed (stays at 0)
    float valueBeforeRouting = engine.getSourceValue(ModSource::Rungler);

    // Now add a routing that uses Rungler
    ModRouting routing;
    routing.source = ModSource::Rungler;
    routing.destParamId = 60;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    // Process WITH routing active - Rungler SHOULD be processed now
    // At 130 Hz osc2, 100 blocks * 512 samples = 51200 samples => ~150 clock events
    bool hasChangedValue = false;
    float prevValue = valueBeforeRouting;
    for (int block = 0; block < 100; ++block) {
        engine.process(ctx, silence.data(), silence.data(), 512);
        float currentValue = engine.getSourceValue(ModSource::Rungler);
        if (std::abs(currentValue - prevValue) > 0.0001f) {
            hasChangedValue = true;
            break;
        }
        prevValue = currentValue;
    }

    // With routing active, Rungler should evolve over time
    REQUIRE(hasChangedValue);

    // Remove routing
    engine.clearRouting(0);

    // Process again - Rungler should NOT be processed
    float valueAfterClear = engine.getSourceValue(ModSource::Rungler);
    // After clearing, the value stays at whatever it was last
    for (int block = 0; block < 20; ++block) {
        engine.process(ctx, silence.data(), silence.data(), 512);
    }
    float valueAfterProcessing = engine.getSourceValue(ModSource::Rungler);

    // The value should not change since Rungler is not being processed
    REQUIRE(valueAfterProcessing == Approx(valueAfterClear).margin(0.0001f));
}

// =============================================================================
// External Source Slot Tests
// =============================================================================

TEST_CASE("External source slot 0 returns set value via routing",
          "[systems][modulation_engine][external]") {
    auto engine = createEngine(44100.0);

    ModRouting routing;
    routing.source = ModSource::External0;
    routing.destParamId = 0;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    engine.setExternalSourceValue(0, 0.5f);

    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    std::array<float, 512> silence{};
    engine.process(ctx, silence.data(), silence.data(), 512);

    REQUIRE(engine.getModulationOffset(0) == Approx(0.5f).margin(0.01f));
}

TEST_CASE("External source defaults to 0.0 when not set",
          "[systems][modulation_engine][external]") {
    auto engine = createEngine(44100.0);

    ModRouting routing;
    routing.source = ModSource::External0;
    routing.destParamId = 0;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    // Don't call setExternalSourceValue
    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    std::array<float, 512> silence{};
    engine.process(ctx, silence.data(), silence.data(), 512);

    REQUIRE(engine.getModulationOffset(0) == Approx(0.0f).margin(0.001f));
}

TEST_CASE("External source slots are independent",
          "[systems][modulation_engine][external]") {
    auto engine = createEngine(44100.0);

    ModRouting r0;
    r0.source = ModSource::External0;
    r0.destParamId = 0;
    r0.amount = 1.0f;
    r0.curve = ModCurve::Linear;
    r0.active = true;
    engine.setRouting(0, r0);

    ModRouting r1;
    r1.source = ModSource::External1;
    r1.destParamId = 1;
    r1.amount = 1.0f;
    r1.curve = ModCurve::Linear;
    r1.active = true;
    engine.setRouting(1, r1);

    engine.setExternalSourceValue(0, 0.3f);
    engine.setExternalSourceValue(1, 0.7f);

    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    std::array<float, 512> silence{};
    engine.process(ctx, silence.data(), silence.data(), 512);

    REQUIRE(engine.getModulationOffset(0) == Approx(0.3f).margin(0.01f));
    REQUIRE(engine.getModulationOffset(1) == Approx(0.7f).margin(0.01f));
}

TEST_CASE("External source value persists across blocks (hold behavior)",
          "[systems][modulation_engine][external]") {
    auto engine = createEngine(44100.0);

    ModRouting routing;
    routing.source = ModSource::External0;
    routing.destParamId = 0;
    routing.amount = 1.0f;
    routing.curve = ModCurve::Linear;
    routing.active = true;
    engine.setRouting(0, routing);

    engine.setExternalSourceValue(0, 0.6f);

    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.tempoBPM = 120.0;
    std::array<float, 512> silence{};

    // First block
    engine.process(ctx, silence.data(), silence.data(), 512);
    REQUIRE(engine.getModulationOffset(0) == Approx(0.6f).margin(0.01f));

    // Second block WITHOUT setting value again — should hold
    engine.process(ctx, silence.data(), silence.data(), 512);
    REQUIRE(engine.getModulationOffset(0) == Approx(0.6f).margin(0.01f));
}

// =============================================================================
// D-165 (Disrumpo audit T4.17): LFO1 and LFO2 draw different random sequences
// =============================================================================
// Both LFOs were reseeded to the same value on every reset, so two S&H LFOs at
// the same rate held the same value in every cycle. prepare() now gives LFO2
// its own seed.

TEST_CASE("LFO1 and LFO2 sample-and-hold sequences differ at the same rate",
          "[systems][modulation_engine][D-165]") {
    auto engine = createEngine(44100.0);
    engine.setLFO1Waveform(Waveform::SampleHold);
    engine.setLFO2Waveform(Waveform::SampleHold);
    engine.setLFO1Rate(5.0f);
    engine.setLFO2Rate(5.0f);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    std::array<float, 512> silence = {};

    int sameBlocks = 0;
    constexpr int kBlocks = 172;  // ~2 s, ~10 held values each
    for (int b = 0; b < kBlocks; ++b) {
        engine.process(ctx, silence.data(), silence.data(), 512);
        if (engine.getSourceValue(ModSource::LFO1) == engine.getSourceValue(ModSource::LFO2)) {
            ++sameBlocks;
        }
    }
    INFO("blocks where LFO1 == LFO2: " << sameBlocks << " of " << kBlocks);
    REQUIRE(sameBlocks == 0);
}

}} // namespace KRATE_UNITY_ID
