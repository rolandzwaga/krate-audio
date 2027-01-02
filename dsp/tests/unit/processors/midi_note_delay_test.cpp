// ==============================================================================
// Unit Tests: MidiNoteDelay (Layer 2 Processor)
// ==============================================================================
// Tests for the MIDI echo post-processor for arpeggiator output.
// Reference: Gradus MIDI Delay Lane plan
// ==============================================================================

#include <krate/dsp/processors/midi_note_delay.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <span>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

// =============================================================================
// Test Helpers
// =============================================================================

BlockContext makeCtx(double sampleRate = 44100.0, size_t blockSize = 512,
                     double tempo = 120.0)
{
    BlockContext ctx{};
    ctx.sampleRate = sampleRate;
    ctx.blockSize = blockSize;
    ctx.tempoBPM = tempo;
    ctx.isPlaying = true;
    return ctx;
}

/// Create a single NoteOn ArpEvent at given sample offset.
ArpEvent makeNoteOn(uint8_t note, uint8_t velocity, int32_t sampleOffset = 0)
{
    return ArpEvent{ArpEvent::Type::NoteOn, note, velocity, sampleOffset, false};
}

/// Collect all events across multiple blocks, adjusting offsets to absolute positions.
/// The source note ends `sourceLength` samples after its strike (in the first block), as the arp ends every note; that
/// NoteOff is not in the result. Its echoes are as long as it is (GRA-058).
std::vector<ArpEvent> collectEchoes(MidiNoteDelay& delay, BlockContext& ctx,
                                    size_t numBlocks,
                                    const ArpEvent* initialEvent = nullptr,
                                    size_t currentStep = 0,
                                    int32_t sourceLength = 1)
{
    std::vector<ArpEvent> allEvents;
    std::array<ArpEvent, 512> output;

    for (size_t b = 0; b < numBlocks; ++b) {
        std::array<ArpEvent, 2> input;
        size_t inputCount = 0;

        // Only provide the initial event in block 0
        if (b == 0 && initialEvent != nullptr) {
            input[0] = *initialEvent;
            input[0].delayStep = static_cast<uint8_t>(currentStep);
            input[1] = ArpEvent{ArpEvent::Type::NoteOff, initialEvent->note, 0,
                                initialEvent->sampleOffset + sourceLength, false};
            inputCount = 2;
        }

        size_t count = delay.process(ctx,
            std::span<const ArpEvent>(input.data(), inputCount),
            inputCount,
            std::span<ArpEvent>(output.data(), output.size()));

        for (size_t i = 0; i < count; ++i) {
            ArpEvent evt = output[i];
            if (inputCount == 2 && evt.type == ArpEvent::Type::NoteOff && evt.note == input[1].note
                && evt.sampleOffset == input[1].sampleOffset) {
                continue;
            }
            evt.sampleOffset += static_cast<int32_t>(b * ctx.blockSize);
            allEvents.push_back(evt);
        }
    }
    return allEvents;
}

/// Filter events by type.
std::vector<ArpEvent> filterByType(const std::vector<ArpEvent>& events,
                                   ArpEvent::Type type)
{
    std::vector<ArpEvent> filtered;
    for (const auto& e : events) {
        if (e.type == type) filtered.push_back(e);
    }
    return filtered;
}

// =============================================================================
// Basic Functionality
// =============================================================================

TEST_CASE("MidiNoteDelay: no echoes when feedback is 0", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx();

    // Default config has feedbackCount = 0
    auto noteOn = makeNoteOn(60, 100, 0);
    std::array<ArpEvent, 64> output;

    size_t count = delay.process(ctx,
        std::span<const ArpEvent>(&noteOn, 1), 1,
        std::span<ArpEvent>(output.data(), output.size()));

    // Only the pass-through event
    REQUIRE(count == 1);
    CHECK(output[0].type == ArpEvent::Type::NoteOn);
    CHECK(output[0].note == 60);
    CHECK(output[0].velocity == 100);
    CHECK(delay.pendingCount() == 0);
}

TEST_CASE("MidiNoteDelay: pass-through preserves all input events", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx();

    std::array<ArpEvent, 3> input = {{
        {ArpEvent::Type::NoteOn, 60, 100, 0, false},
        {ArpEvent::Type::NoteOff, 60, 0, 100, false},
        {ArpEvent::Type::NoteOn, 64, 80, 200, false},
    }};
    std::array<ArpEvent, 64> output;

    size_t count = delay.process(ctx,
        std::span<const ArpEvent>(input.data(), input.size()), input.size(),
        std::span<ArpEvent>(output.data(), output.size()));

    REQUIRE(count >= 3);
    CHECK(output[0].type == ArpEvent::Type::NoteOn);
    CHECK(output[0].note == 60);
    CHECK(output[1].type == ArpEvent::Type::NoteOff);
    CHECK(output[1].note == 60);
    CHECK(output[2].type == ArpEvent::Type::NoteOn);
    CHECK(output[2].note == 64);
}

TEST_CASE("MidiNoteDelay: NoteOff events do not generate echoes", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx();

    MidiDelayStepConfig config;
    config.active = true;
    config.feedbackCount = 3;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 100.0f;
    delay.setStepConfig(0, config);

    ArpEvent noteOff{ArpEvent::Type::NoteOff, 60, 0, 0, false};
    std::array<ArpEvent, 64> output;

    size_t count = delay.process(ctx,
        std::span<const ArpEvent>(&noteOff, 1), 1,
        std::span<ArpEvent>(output.data(), output.size()));

    CHECK(count == 1); // Only pass-through
    CHECK(delay.pendingCount() == 0);
}

// =============================================================================
// Echo Timing (Free Mode)
// =============================================================================

TEST_CASE("MidiNoteDelay: single echo at correct time (free mode)", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 100.0f;  // 100ms = 4410 samples at 44100Hz
    config.feedbackCount = 1;
    config.velocityDecay = 0.0f;  // No decay — echo same velocity
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);

    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    // Should have 2 NoteOns: original + 1 echo
    REQUIRE(noteOns.size() == 2);
    CHECK(noteOns[0].sampleOffset == 0);        // Original
    CHECK(noteOns[1].sampleOffset == 4410);      // Echo at 100ms
    CHECK(noteOns[1].note == 60);
    CHECK(noteOns[1].velocity == 100);           // No decay
}

TEST_CASE("MidiNoteDelay: multiple echoes with correct spacing", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;   // 50ms = 2205 samples
    config.feedbackCount = 3;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 4); // Original + 3 echoes
    CHECK(noteOns[0].sampleOffset == 0);
    CHECK(noteOns[1].sampleOffset == 2205);  // 50ms
    CHECK(noteOns[2].sampleOffset == 4410);  // 100ms
    CHECK(noteOns[3].sampleOffset == 6615);  // 150ms
}

TEST_CASE("MidiNoteDelay: echo from non-zero source offset", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;  // 2205 samples
    config.feedbackCount = 1;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 256); // Source at sample 256
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 2);
    CHECK(noteOns[0].sampleOffset == 256);
    CHECK(noteOns[1].sampleOffset == 256 + 2205); // 256 + 50ms
}

// =============================================================================
// Echo Timing (Synced Mode)
// =============================================================================

TEST_CASE("MidiNoteDelay: tempo-synced echo timing", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512, 120.0); // 120 BPM

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Synced;
    config.noteValueIndex = 10;  // 1/8 note = 250ms at 120 BPM = 11025 samples
    config.feedbackCount = 1;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 40, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 2);
    CHECK(noteOns[0].sampleOffset == 0);
    CHECK(noteOns[1].sampleOffset == 11025); // 1/8 at 120 BPM
}

TEST_CASE("MidiNoteDelay: dotted note value timing", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512, 120.0);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Synced;
    config.noteValueIndex = 11;  // 1/8D = 375ms at 120 BPM = 16537 samples
    config.feedbackCount = 1;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 60, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 2);
    CHECK(noteOns[0].sampleOffset == 0);
    // 1/8 dotted = 0.75 beats = 375ms = 16537.5 → 16537 samples
    CHECK(noteOns[1].sampleOffset == Catch::Approx(16537).margin(1));
}

// =============================================================================
// Velocity Decay
// =============================================================================

TEST_CASE("MidiNoteDelay: velocity decay per echo", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    config.feedbackCount = 4;
    config.velocityDecay = 0.5f;  // Each echo = prev * 0.5
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 5); // Original + 4 echoes
    CHECK(noteOns[0].velocity == 100);  // Original
    CHECK(noteOns[1].velocity == 50);   // 100 * 0.5^1
    CHECK(noteOns[2].velocity == 25);   // 100 * 0.5^2
    CHECK(noteOns[3].velocity == 13);   // 100 * 0.5^3 ≈ 12.5 → 13
    CHECK(noteOns[4].velocity == 6);    // 100 * 0.5^4 = 6.25 → 6
}

TEST_CASE("MidiNoteDelay: zero decay means no velocity change", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    config.feedbackCount = 3;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 80, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 4);
    for (const auto& e : noteOns) {
        CHECK(e.velocity == 80);
    }
}

TEST_CASE("MidiNoteDelay: full decay stops echoes early", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    config.feedbackCount = 16;
    config.velocityDecay = 1.0f;  // (1 - 1.0)^N = 0 for N >= 1
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    // Only the original — all echoes would have velocity 0
    REQUIRE(noteOns.size() == 1);
}

// =============================================================================
// Pitch Shift
// =============================================================================

TEST_CASE("MidiNoteDelay: pitch shift per echo", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    config.feedbackCount = 3;
    config.velocityDecay = 0.0f;
    config.pitchShiftPerRepeat = 7;  // Perfect fifth per echo
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 4);
    CHECK(noteOns[0].note == 60);
    CHECK(noteOns[1].note == 67);  // +7
    CHECK(noteOns[2].note == 74);  // +14
    CHECK(noteOns[3].note == 81);  // +21
}

TEST_CASE("MidiNoteDelay: negative pitch shift", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    config.feedbackCount = 3;
    config.velocityDecay = 0.0f;
    config.pitchShiftPerRepeat = -12;  // Octave down per echo
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 4);
    CHECK(noteOns[0].note == 60);
    CHECK(noteOns[1].note == 48);  // -12
    CHECK(noteOns[2].note == 36);  // -24
    CHECK(noteOns[3].note == 24);  // -36
}

TEST_CASE("MidiNoteDelay: pitch clamped to MIDI range", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    config.feedbackCount = 3;
    config.velocityDecay = 0.0f;
    config.pitchShiftPerRepeat = 24;  // +24 per echo
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(100, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 4);
    CHECK(noteOns[0].note == 100);
    CHECK(noteOns[1].note == 124); // 100 + 24
    CHECK(noteOns[2].note == 127); // Clamped (100 + 48 = 148 → 127)
    CHECK(noteOns[3].note == 127); // Clamped
}

TEST_CASE("MidiNoteDelay: pitch clamped at bottom", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    config.feedbackCount = 3;
    config.velocityDecay = 0.0f;
    config.pitchShiftPerRepeat = -24;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(20, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 4);
    CHECK(noteOns[0].note == 20);
    CHECK(noteOns[1].note == 0);   // 20 - 24 → clamped to 0
    CHECK(noteOns[2].note == 0);
    CHECK(noteOns[3].note == 0);
}

// =============================================================================
// Gate Scaling
// =============================================================================

TEST_CASE("MidiNoteDelay: NoteOff emitted after gate duration", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;  // 2205 samples
    config.feedbackCount = 1;
    config.velocityDecay = 0.0f;
    config.gateScaling = 1.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0, 400);
    auto noteOffs = filterByType(events, ArpEvent::Type::NoteOff);

    // Should have at least 1 NoteOff for the echo
    REQUIRE(noteOffs.size() >= 1);

    // Find the echo's NoteOff (not the original's)
    // Echo NoteOn at sample 2205, as long as the source note: 400
    // Echo NoteOff at 2205 + 400 = 2605
    bool foundEchoNoteOff = false;
    for (const auto& e : noteOffs) {
        if (e.sampleOffset > 2000) {
            foundEchoNoteOff = true;
            CHECK(e.note == 60);
            CHECK(e.sampleOffset == Catch::Approx(2205 + 400).margin(2));
        }
    }
    CHECK(foundEchoNoteOff);
}

TEST_CASE("MidiNoteDelay: gate scaling shrinks echo gates", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 100.0f;  // 4410 samples
    config.feedbackCount = 2;
    config.velocityDecay = 0.0f;
    config.gateScaling = 0.5f;  // Each echo's gate halves
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 40, &noteOn, 0, 400);
    auto noteOffs = filterByType(events, ArpEvent::Type::NoteOff);

    // The source note lasts 400 samples
    // Echo 1 gate = 400 * 0.5 = 200 → NoteOff at 4410 + 200 = 4610
    // Echo 2 gate = 400 * 0.25 = 100 → NoteOff at 8820 + 100 = 8920
    int echoNoteOffCount = 0;
    for (const auto& e : noteOffs) {
        if (e.sampleOffset > 4000 && e.sampleOffset < 7000) {
            CHECK(e.sampleOffset == Catch::Approx(4610).margin(2));
            ++echoNoteOffCount;
        }
        if (e.sampleOffset > 8800 && e.sampleOffset < 10500) {
            CHECK(e.sampleOffset == Catch::Approx(8920).margin(2));
            ++echoNoteOffCount;
        }
    }
    CHECK(echoNoteOffCount == 2);
}

// =============================================================================
// Per-Step Configuration
// =============================================================================

TEST_CASE("MidiNoteDelay: different steps use different configs", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    // Step 0: 2 echoes
    MidiDelayStepConfig config0;
    config0.active = true;
    config0.timeMode = TimeMode::Free;
    config0.delayTimeMs = 50.0f;
    config0.feedbackCount = 2;
    config0.velocityDecay = 0.0f;
    delay.setStepConfig(0, config0);

    // Step 1: no echoes (bypass)
    MidiDelayStepConfig config1;
    config1.feedbackCount = 0;
    delay.setStepConfig(1, config1);

    // Process with step 0
    auto noteOn0 = makeNoteOn(60, 100, 0);
    auto events0 = collectEchoes(delay, ctx, 20, &noteOn0, 0);
    auto noteOns0 = filterByType(events0, ArpEvent::Type::NoteOn);
    CHECK(noteOns0.size() == 3); // Original + 2 echoes

    // Reset and process with step 1
    delay.reset();
    auto noteOn1 = makeNoteOn(64, 100, 0);
    auto events1 = collectEchoes(delay, ctx, 20, &noteOn1, 1);
    auto noteOns1 = filterByType(events1, ArpEvent::Type::NoteOn);
    CHECK(noteOns1.size() == 1); // Only original (no echoes)
}

// =============================================================================
// Reset
// =============================================================================

TEST_CASE("MidiNoteDelay: reset clears pending echoes", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 500.0f;  // Long delay
    config.feedbackCount = 8;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    // Schedule echoes
    auto noteOn = makeNoteOn(60, 100, 0);
    std::array<ArpEvent, 64> output;
    delay.process(ctx, std::span<const ArpEvent>(&noteOn, 1), 1,
        std::span<ArpEvent>(output.data(), output.size()));

    CHECK(delay.pendingCount() > 0);

    delay.reset();
    CHECK(delay.pendingCount() == 0);
}

// =============================================================================
// Overflow / Capacity
// =============================================================================

TEST_CASE("MidiNoteDelay: overflow steals oldest echoes", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 1000.0f;  // Long delay to keep echoes pending
    config.feedbackCount = 16;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    // Send more notes than the buffer holds: each is one waiting entry for the 16 s its echoes take
    std::array<ArpEvent, 64> output;
    for (int i = 0; i < 1100; ++i) {
        auto noteOn = makeNoteOn(60 + static_cast<uint8_t>(i % 12), 100, 0);
        delay.process(ctx, std::span<const ArpEvent>(&noteOn, 1), 1,
            std::span<ArpEvent>(output.data(), output.size()));
        // Should not exceed max capacity
        REQUIRE(delay.pendingCount() <= MidiNoteDelay::kMaxPendingEchoes);
    }
    CHECK(delay.pendingCount() == MidiNoteDelay::kMaxPendingEchoes);
}

// =============================================================================
// Edge Cases
// =============================================================================

TEST_CASE("MidiNoteDelay: minimum delay time clamped", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 1.0f;  // Below minimum (10ms)
    config.feedbackCount = 1;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 10, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 2);
    // 10ms minimum = 441 samples at 44100
    CHECK(noteOns[1].sampleOffset == 441);
}

TEST_CASE("MidiNoteDelay: empty input produces no output initially", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx();
    std::array<ArpEvent, 64> output;

    size_t count = delay.process(ctx,
        std::span<const ArpEvent>{}, 0,
        std::span<ArpEvent>(output.data(), output.size()));

    CHECK(count == 0);
}

TEST_CASE("MidiNoteDelay: max feedback count is 16", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 10.0f;  // 441 samples — short enough to fit in ~20 blocks
    config.feedbackCount = 100;  // Way above max — should clamp to 16
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 40, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    // Original + 16 echoes = 17
    CHECK(noteOns.size() == 17);
}

TEST_CASE("MidiNoteDelay: step config out of range uses clamped step", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.feedbackCount = 1;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(31, config);  // Last valid step

    // Access step 100 (out of range) — should clamp to step 31
    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 100);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    CHECK(noteOns.size() == 2); // Original + 1 echo (from step 31's config)
}

TEST_CASE("MidiNoteDelay: kSkip events pass through without echoes", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx();

    MidiDelayStepConfig config;
    config.active = true;
    config.feedbackCount = 3;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    delay.setStepConfig(0, config);

    ArpEvent skipEvent{ArpEvent::Type::kSkip, 5, 0, 0, false};
    std::array<ArpEvent, 64> output;

    size_t count = delay.process(ctx,
        std::span<const ArpEvent>(&skipEvent, 1), 1,
        std::span<ArpEvent>(output.data(), output.size()));

    CHECK(count == 1);
    CHECK(output[0].type == ArpEvent::Type::kSkip);
    CHECK(delay.pendingCount() == 0);
}

// =============================================================================
// Combined Parameters
// =============================================================================

TEST_CASE("MidiNoteDelay: combined pitch shift + velocity decay", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 50.0f;
    config.feedbackCount = 3;
    config.velocityDecay = 0.3f;
    config.pitchShiftPerRepeat = 12;  // Octave up per echo
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(48, 100, 0);
    auto events = collectEchoes(delay, ctx, 20, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 4);

    // Check pitch progression
    CHECK(noteOns[0].note == 48);
    CHECK(noteOns[1].note == 60);  // +12
    CHECK(noteOns[2].note == 72);  // +24
    CHECK(noteOns[3].note == 84);  // +36

    // Check velocity decay: 100 * 0.7^N
    CHECK(noteOns[0].velocity == 100);
    CHECK(noteOns[1].velocity == 70);   // 100 * 0.7
    CHECK(noteOns[2].velocity == 49);   // 100 * 0.49
    CHECK(noteOns[3].velocity == 34);   // 100 * 0.343 ≈ 34
}

// =============================================================================
// Multi-Block Spanning
// =============================================================================

TEST_CASE("MidiNoteDelay: echoes span multiple process blocks", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 256); // Small blocks

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 100.0f;  // 4410 samples = ~17 blocks of 256
    config.feedbackCount = 2;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 50, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 3);
    CHECK(noteOns[0].sampleOffset == 0);
    CHECK(noteOns[1].sampleOffset == Catch::Approx(4410).margin(1));
    CHECK(noteOns[2].sampleOffset == Catch::Approx(8820).margin(1));
}

// =============================================================================
// Tempo Changes (Synced Mode)
// =============================================================================

TEST_CASE("MidiNoteDelay: different tempo changes synced delay time", "[MidiNoteDelay]")
{
    MidiNoteDelay delay;

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Synced;
    config.noteValueIndex = 13;  // 1/4 note
    config.feedbackCount = 1;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    // At 120 BPM: 1/4 = 500ms = 22050 samples
    {
        auto ctx = makeCtx(44100.0, 512, 120.0);
        auto noteOn = makeNoteOn(60, 100, 0);
        auto events = collectEchoes(delay, ctx, 80, &noteOn, 0);
        auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);
        REQUIRE(noteOns.size() == 2);
        CHECK(noteOns[1].sampleOffset == 22050);
    }

    delay.reset();

    // At 60 BPM: 1/4 = 1000ms = 44100 samples
    {
        auto ctx = makeCtx(44100.0, 512, 60.0);
        auto noteOn = makeNoteOn(60, 100, 0);
        auto events = collectEchoes(delay, ctx, 120, &noteOn, 0);
        auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);
        REQUIRE(noteOns.size() == 2);
        CHECK(noteOns[1].sampleOffset == 44100);
    }
}

// =============================================================================
// Output-span saturation (Gradus audit F6)
// =============================================================================
// The Gradus processor hands MidiNoteDelay a fixed 512-slot output span shared
// with the arp's own events. When that span fills, `emitDueEchoes` stops
// emitting -- including NoteOffs for echoes whose NoteOn already reached the
// host. `advanceAndCompact`'s safety rule then discards those echoes outright
// once their NoteOff is more than one block overdue, so the NoteOn is never
// balanced and the note hangs downstream forever.
//
// This drives that path directly by shrinking the output span for a stretch of
// blocks (no input events in those blocks, so only echo emission is starved),
// then draining with a generous span. Every echo NoteOn that reached the output
// must eventually be matched by a NoteOff.

TEST_CASE("MidiNoteDelay: output-span saturation never strands an echo NoteOff",
          "[MidiNoteDelay][saturation][F6]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 10.0f;   // 441 samples; the notes and so their echoes last 352
    config.feedbackCount = 8;
    config.velocityDecay = 0.0f;  // keep every echo at full velocity
    delay.setStepConfig(0, config);

    // Tally per-pitch NoteOn/NoteOff counts over the whole run.
    std::array<int, 128> onCount{};
    std::array<int, 128> offCount{};

    std::array<ArpEvent, 512> output{};

    auto runBlock = [&](std::span<const ArpEvent> input, size_t spanSize) {
        size_t count = delay.process(ctx, input, input.size(),
                                     std::span<ArpEvent>(output.data(), spanSize));
        for (size_t i = 0; i < count; ++i) {
            if (output[i].type == ArpEvent::Type::NoteOn)  ++onCount[output[i].note];
            else if (output[i].type == ArpEvent::Type::NoteOff) ++offCount[output[i].note];
        }
    };

    // Block 0: 16 source notes at offset 0, each as a NoteOn/NoteOff pair so the
    // pass-through stream is self-balancing (MidiNoteDelay only owes NoteOffs for
    // the echoes it generates; balancing the source note is the arp core's job).
    // Generous span so every source is passed through and starts its chain of 8
    // echoes (far below kMaxPendingEchoes, so the stealing overflow path is NOT
    // what we are testing here).
    std::array<ArpEvent, 32> sources{};
    for (size_t i = 0; i < 16; ++i) {
        const auto pitch = static_cast<uint8_t>(60 + i);
        sources[i]      = makeNoteOn(pitch, 100, 0);
        sources[i + 16] = ArpEvent{ArpEvent::Type::NoteOff, pitch, 0, 352, false};
    }
    runBlock(std::span<const ArpEvent>(sources.data(), sources.size()), 512);

    // Blocks 1-6: output span throttled to 4 events and no new input. Many
    // echo NoteOffs are due each block but only a handful fit, so the rest are
    // starved for more than one block -- exactly the condition the safety rule
    // in advanceAndCompact discards.
    for (int b = 0; b < 6; ++b) {
        runBlock(std::span<const ArpEvent>(), 4);
    }

    // Drain: generous span, plenty of blocks for every outstanding NoteOff.
    for (int b = 0; b < 200; ++b) {
        runBlock(std::span<const ArpEvent>(), 512);
    }

    for (int pitch = 0; pitch < 128; ++pitch) {
        INFO("pitch=" << pitch << " on=" << onCount[pitch] << " off=" << offCount[pitch]);
        REQUIRE(offCount[pitch] >= onCount[pitch]);
    }
}

// =============================================================================
// Output event ordering (Gradus audit F5)
// =============================================================================
// process() appends pass-through arp events first, then emergency NoteOffs at
// sampleOffset 0, then due echoes in pending-array order -- and the Gradus
// processor forwards the combined span to the host verbatim, with no sort. A
// due echo emitted after a later pass-through arp event therefore produces a
// backwards step in sampleOffset within one block.
//
// Verify-first: this asserts the ordering claim itself, NOT stuck notes. Both
// audit verifiers agreed an echo's own NoteOff can never precede its NoteOn, so
// the hanging-note consequence is unreachable; what remains is cross-event
// timing order, which strict hosts are entitled to expect.

TEST_CASE("MidiNoteDelay: output events are non-decreasing in sampleOffset",
          "[MidiNoteDelay][ordering][F5]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 10.0f;   // 441 samples -- due inside the next block
    config.feedbackCount = 4;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    std::array<ArpEvent, 512> output{};

    // Block 0: a note at offset 0 schedules echoes at 441, 882, ...
    std::array<ArpEvent, 2> first{makeNoteOn(60, 100, 0), ArpEvent{ArpEvent::Type::NoteOff, 60, 0, 1, false}};
    (void)delay.process(ctx, std::span<const ArpEvent>(first.data(), first.size()), first.size(),
                        std::span<ArpEvent>(output.data(), output.size()));

    // Block 1: a pass-through arp event LATE in the block (offset 500) is
    // appended before the echo that is due EARLY in the same block (offset ~441
    // - 512 -> clamped to 0), so the raw stream steps backwards.
    std::array<ArpEvent, 1> second{makeNoteOn(64, 100, 500)};
    const size_t count = delay.process(
        ctx, std::span<const ArpEvent>(second.data(), 1), 1,
        std::span<ArpEvent>(output.data(), output.size()));

    REQUIRE(count >= 2);
    for (size_t i = 1; i < count; ++i) {
        INFO("event " << i << " offset " << output[i].sampleOffset
             << " follows offset " << output[i - 1].sampleOffset);
        CHECK(output[i].sampleOffset >= output[i - 1].sampleOffset);
    }
}

// =============================================================================
// Overflow eviction must never drop a NoteOff obligation (GMF-003)
// =============================================================================
// Eviction on a full pool once took the oldest slot, sounding or not, and dropped
// the NoteOff of every sounded echo after the 16th in one call. Since T2.10 a full
// pool gives up a chain that waits, never an echo that sounds (at most one per
// pitch, so the pool always holds waiting ones when it is full).

constexpr int kSoundingEchoes = 60;       ///< one each on the pitches 0..59
constexpr int32_t kSoundingFrom = 88200;  ///< 2 s: when the echoes of fillPoolWithSoundedEchoes() start ...
constexpr int32_t kSoundingFor = 70560;   ///< ... and how long they sound, as the notes they repeat

ArpEvent makeNoteOff(uint8_t note, int32_t sampleOffset)
{
    return ArpEvent{ArpEvent::Type::NoteOff, note, 0, sampleOffset, false};
}

/// Fills the pool to its last slot: at the front kSoundingEchoes echoes that sound, each on its own pitch (a pitch
/// sounds once, GRA-002) and quieter than all others, behind them chains whose next echo is two seconds away. Step 0
/// echoes once at 2 s, step 1 16 times at 2 s. `run` processes one call of `callLength` samples.
/// @return the samples processed
template <class Run>
int32_t fillPoolWithSoundedEchoes(MidiNoteDelay& delay, const Run& run, int32_t callLength)
{
    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 2000.0f;
    config.feedbackCount = 1;
    config.velocityDecay = 0.0f;
    config.pitchShiftPerRepeat = 0;
    config.gateScaling = 1.0f;
    delay.setStepConfig(0, config);
    config.feedbackCount = 16;
    delay.setStepConfig(1, config);

    // Each source note comes with its own NoteOff, so the pass-through traffic balances itself.
    int32_t position = 0;
    const auto call = [&](const std::vector<ArpEvent>& input) {
        run(std::span<const ArpEvent>(input));
        position += callLength;
    };
    std::vector<ArpEvent> sounding;
    for (int source = 0; source < kSoundingEchoes; ++source) {
        sounding.push_back(makeNoteOn(static_cast<uint8_t>(source), 40, 0));
    }
    call(sounding);
    while (position + callLength <= kSoundingFor) call({});
    std::vector<ArpEvent> ending;
    for (int source = 0; source < kSoundingEchoes; ++source) {
        ending.push_back(makeNoteOff(static_cast<uint8_t>(source), kSoundingFor - position));
    }
    call(ending);
    while (position <= kSoundingFrom) call({});

    while (delay.pendingCount() < MidiNoteDelay::kMaxPendingEchoes) {
        std::vector<ArpEvent> waiting;
        const auto room = static_cast<int32_t>(MidiNoteDelay::kMaxPendingEchoes - delay.pendingCount());
        for (int32_t source = 0; source < std::min(room, int32_t{200}); ++source) {
            waiting.push_back(makeNoteOn(125, 100, source * 2));
            waiting.back().delayStep = 1;
            waiting.push_back(makeNoteOff(125, source * 2 + 1));
        }
        call(waiting);
    }
    return position;
}

TEST_CASE("GMF-003: overflow with >16 sounded echoes never drops a NoteOff",
          "[MidiNoteDelay][overflow][stuck]")
{
    constexpr int32_t kCall = 4096;
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, static_cast<size_t>(kCall));

    std::array<int, 128> ons{};
    std::array<int, 128> offs{};
    std::array<int32_t, 128> lastOff{};
    std::array<ArpEvent, 512> output{};

    int32_t position = 0;
    int offsInCall = 0;
    auto runBlock = [&](std::span<const ArpEvent> input) {
        offsInCall = 0;
        const size_t count = delay.process(
            ctx, input, input.size(),
            std::span<ArpEvent>(output.data(), output.size()));
        REQUIRE(delay.pendingCount() <= MidiNoteDelay::kMaxPendingEchoes);
        for (size_t i = 0; i < count; ++i) {
            const auto& e = output[i];
            if (e.type == ArpEvent::Type::NoteOn) ons[e.note]++;
            else if (e.type == ArpEvent::Type::NoteOff) {
                offs[e.note]++;
                lastOff[e.note] = position + e.sampleOffset;
                ++offsInCall;
            }
        }
        position += kCall;
    };

    (void)fillPoolWithSoundedEchoes(delay, runBlock, kCall);
    REQUIRE(delay.pendingCount() == MidiNoteDelay::kMaxPendingEchoes);
    REQUIRE(position < kSoundingFrom + kSoundingFor);
    for (size_t p = 0; p < kSoundingEchoes; ++p) REQUIRE(ons[p] == offs[p] + 1);  // every one of them sounds

    // Dense burst in ONE block: 40 sources on free pitches, each of which steals a
    // slot, then 20 that strike the pitch of a sounding echo and so end it.
    constexpr int kStealing = 40;
    constexpr int kEnding = 20;
    std::vector<ArpEvent> burst;
    const auto strike = [&burst](int pitch, int32_t at) {
        burst.push_back(makeNoteOn(static_cast<uint8_t>(pitch), 100, at));
        burst.back().delayStep = 1;
        burst.push_back(makeNoteOff(static_cast<uint8_t>(pitch), at + 1));
    };
    for (int n = 0; n < kStealing; ++n) strike(70 + n, 2 * n);
    for (int n = 0; n < kEnding; ++n) strike(n, 200 + 2 * n);
    runBlock(std::span<const ArpEvent>(burst));
    // The sources' own NoteOffs and those of the echoes the strikes ended: more than the emergency queue holds (16).
    // None for the 40 steals, though the echoes that sound are the oldest and the quietest entries.
    REQUIRE(offsInCall == kStealing + kEnding + kEnding);

    // The other sounding echoes end at their own time.
    while (position <= kSoundingFrom + kSoundingFor) runBlock({});
    for (size_t p = kEnding; p < kSoundingEchoes; ++p) {
        INFO("pitch " << p);
        CHECK(lastOff[p] == kSoundingFrom + kSoundingFor);
    }

    // Discharge every remaining obligation, then drain the emergency queue.
    delay.flushWithNoteOffs();
    for (int b = 0; b < 40; ++b) runBlock({});

    for (int p = 0; p < 128; ++p) {
        INFO("pitch " << p << ": on=" << ons[static_cast<size_t>(p)]
                      << " off=" << offs[static_cast<size_t>(p)]);
        CHECK(offs[static_cast<size_t>(p)] == ons[static_cast<size_t>(p)]);
    }
}

// =============================================================================
// Block invariance (block-rate audit BR-196, BR-072 MidiNoteDelay half)
// =============================================================================
// Bar B1 for event output: the same events at the same absolute positions,
// whatever the host's call lengths. Scheduling every NoteOn of a call before any
// echo of the call was emitted or freed made the pool occupancy at each steal --
// and so which echoes were stolen -- depend on the call length (Gradus `ev-cap`:
// 2064 events at block 1, 1936 at 2, 1872 at 16, 1878 at 512).

namespace {

/// Renders `absInput` (sampleOffset = absolute sample, sorted) through a fresh
/// MidiNoteDelay in calls of `sizes` (cycled, last call shortened) with a
/// `outputSpan`-entry output span; returns the output with absolute offsets.
std::vector<ArpEvent> renderMidiDelayStream(const MidiDelayStepConfig& config,
                                            const std::vector<ArpEvent>& absInput,
                                            int64_t totalSamples,
                                            const std::vector<size_t>& sizes,
                                            size_t outputSpan = 512)
{
    MidiNoteDelay delay;
    delay.setStepConfig(0, config);

    std::vector<ArpEvent> stream;
    std::vector<ArpEvent> callInput;
    std::vector<ArpEvent> output(outputSpan);
    int64_t start = 0;
    size_t call = 0;
    size_t next = 0;
    while (start < totalSamples) {
        const auto n = std::min(static_cast<int64_t>(sizes[call % sizes.size()]), totalSamples - start);
        callInput.clear();
        while (next < absInput.size() && absInput[next].sampleOffset < start + n) {
            ArpEvent e = absInput[next++];
            e.sampleOffset -= static_cast<int32_t>(start);
            callInput.push_back(e);
        }
        const auto ctx = makeCtx(44100.0, static_cast<size_t>(n), 120.0);
        const size_t count = delay.process(ctx, std::span<const ArpEvent>(callInput.data(), callInput.size()),
                                           callInput.size(), std::span<ArpEvent>(output.data(), output.size()));
        for (size_t i = 0; i < count; ++i) {
            ArpEvent e = output[i];
            e.sampleOffset += static_cast<int32_t>(start);
            stream.push_back(e);
        }
        start += n;
        ++call;
    }
    return stream;
}

/// Index of the first event that differs (type, note, velocity, absolute
/// position), or -1 when the streams are identical.
std::ptrdiff_t firstStreamDifference(const std::vector<ArpEvent>& a, const std::vector<ArpEvent>& b)
{
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        if (a[i].type != b[i].type || a[i].note != b[i].note || a[i].velocity != b[i].velocity
            || a[i].sampleOffset != b[i].sampleOffset) {
            return static_cast<std::ptrdiff_t>(i);
        }
    }
    return a.size() == b.size() ? -1 : static_cast<std::ptrdiff_t>(n);
}

std::string describeEvent(const std::vector<ArpEvent>& s, std::ptrdiff_t i)
{
    if (i < 0 || static_cast<size_t>(i) >= s.size()) return "<none>";
    const auto& e = s[static_cast<size_t>(i)];
    return std::string(e.type == ArpEvent::Type::NoteOn ? "on" : "off") + " pitch " + std::to_string(e.note)
         + " vel " + std::to_string(e.velocity) + " at " + std::to_string(e.sampleOffset);
}

} // namespace

TEST_CASE("MidiNoteDelay_PoolStealingIsBlockInvariant", "[MidiNoteDelay][block-rate]")
{
    // Synced 1/4 triplet at 120 BPM = 14700 samples, 16 repeats, no decay: a chain
    // lives for 5.3 s, longer than the run, so the 48-note chords fill the pool
    // after 22 of 64 and every later NoteOn steals. Five velocities, so the steals
    // go by velocity and by age.
    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Synced;
    config.noteValueIndex = 12;  // 1/4 T
    config.feedbackCount = 16;
    config.velocityDecay = 0.0f;
    config.gateScaling = 1.0f;

    constexpr int64_t kTotal = 4 * 44100;
    constexpr size_t kOutputSpan = 4096;  // never full, so the events are the pool's alone
    constexpr int32_t kChordPeriod = 2756;  // a 1/16 at 120 BPM, rounded
    constexpr int32_t kChordLength = 1378;
    std::vector<ArpEvent> input;
    for (int32_t t = 0; t < kTotal; t += kChordPeriod) {
        for (int p = 36; p <= 83; ++p) {
            input.push_back(ArpEvent{ArpEvent::Type::NoteOn, static_cast<uint8_t>(p),
                                     static_cast<uint8_t>(60 + 10 * (p % 5)), t, false});
        }
        if (t + kChordLength < kTotal) {
            for (int p = 36; p <= 83; ++p) {
                input.push_back(
                    ArpEvent{ArpEvent::Type::NoteOff, static_cast<uint8_t>(p), 0, t + kChordLength, false});
            }
        }
    }

    REQUIRE(input.size() / 2 > 2 * MidiNoteDelay::kMaxPendingEchoes);  // one chain per NoteOn: half of them steal

    const auto reference =
        renderMidiDelayStream(config, input, kTotal, {Krate::TestSupport::kPartitionReferenceBlock}, kOutputSpan);
    REQUIRE(reference.size() > input.size() + 1000);  // echoes are emitted

    auto plans = Krate::TestSupport::standardPartitions();  // "1" is one of them
    plans.push_back({"2", {2}});
    plans.push_back({"16", {16}});
    for (const auto& plan : plans) {
        const auto stream = renderMidiDelayStream(config, input, kTotal, plan.sizes, kOutputSpan);
        const auto diff = firstStreamDifference(reference, stream);
        INFO("plan " << plan.name << ": " << stream.size() << " events vs " << reference.size()
                     << " at 512; first difference at event " << diff << ": reference "
                     << describeEvent(reference, diff) << ", plan " << describeEvent(stream, diff));
        CHECK(diff == -1);
    }
}

TEST_CASE("MidiNoteDelay_OverflowNoteOffAtStrikeOffset", "[MidiNoteDelay][block-rate]")
{
    // As GMF-003: the front of the pool is full of echoes that sounded and are still open.
    MidiNoteDelay delay;
    const auto ctx = makeCtx(44100.0, 512);
    std::array<ArpEvent, 512> output{};
    auto run = [&](std::span<const ArpEvent> in) {
        return delay.process(ctx, in, in.size(), std::span<ArpEvent>(output.data(), output.size()));
    };

    REQUIRE(fillPoolWithSoundedEchoes(delay, run, 512) + 1024 < kSoundingFrom + kSoundingFor);
    REQUIRE(delay.pendingCount() == MidiNoteDelay::kMaxPendingEchoes);

    // Two NoteOns at offset 300. The first, on a free pitch, steals the slot of a
    // chain that waits: no echo ends for it. The second strikes the pitch of a
    // sounding echo, whose NoteOff belongs at offset 300 of this call.
    std::array<ArpEvent, 2> strikes{makeNoteOn(104, 100, 300), makeNoteOn(20, 100, 300)};
    for (auto& strike : strikes) strike.delayStep = 1;
    const size_t count = run(std::span<const ArpEvent>(strikes.data(), strikes.size()));
    CHECK(delay.pendingCount() == MidiNoteDelay::kMaxPendingEchoes);
    std::vector<int> offsAt300;
    for (size_t i = 0; i < count; ++i) {
        if (output[i].type != ArpEvent::Type::NoteOff) continue;
        CHECK(output[i].sampleOffset == 300);
        offsAt300.push_back(output[i].note);
    }
    CHECK(offsAt300 == std::vector<int>{20});

    // Nothing was deferred to the emergency queue: the next call emits no
    // NoteOff at offset 0 (no echo of this scenario closes there).
    const size_t nextCount = run({});
    int offsAt0 = 0;
    for (size_t i = 0; i < nextCount; ++i) {
        if (output[i].type == ArpEvent::Type::NoteOff && output[i].sampleOffset == 0) ++offsAt0;
    }
    CHECK(offsAt0 == 0);
}

TEST_CASE("MidiNoteDelay_ZeroLengthCallIsInert", "[MidiNoteDelay][block-rate]")
{
    // The overdue echoes of "output-span saturation never strands an echo
    // NoteOff": 16 sources x 8 echoes, then six calls with a 4-entry span.
    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 10.0f;
    config.feedbackCount = 8;
    config.velocityDecay = 0.0f;

    auto build = [&](MidiNoteDelay& delay) {
        delay.setStepConfig(0, config);
        const auto ctx = makeCtx(44100.0, 512);
        std::array<ArpEvent, 512> out{};
        std::array<ArpEvent, 32> sources{};
        for (size_t i = 0; i < 16; ++i) {
            const auto pitch = static_cast<uint8_t>(60 + i);
            sources[i] = makeNoteOn(pitch, 100, 0);
            sources[i + 16] = ArpEvent{ArpEvent::Type::NoteOff, pitch, 0, 352, false};
        }
        (void)delay.process(ctx, std::span<const ArpEvent>(sources.data(), sources.size()), sources.size(),
                            std::span<ArpEvent>(out.data(), out.size()));
        for (int b = 0; b < 6; ++b) {
            (void)delay.process(ctx, std::span<const ArpEvent>(), 0, std::span<ArpEvent>(out.data(), 4));
        }
    };

    MidiNoteDelay tested;
    MidiNoteDelay reference;
    build(tested);
    build(reference);
    REQUIRE(tested.pendingCount() > 0);

    const size_t pendingBefore = tested.pendingCount();
    std::array<ArpEvent, 512> out{};
    const size_t zeroCount = tested.process(makeCtx(44100.0, 0), std::span<const ArpEvent>(), 0,
                                            std::span<ArpEvent>(out.data(), out.size()));
    CHECK(zeroCount == 0);
    CHECK(tested.pendingCount() == pendingBefore);

    // The following calls emit exactly what the reference emits.
    std::array<ArpEvent, 512> refOut{};
    const auto ctx = makeCtx(44100.0, 512);
    for (int b = 0; b < 20; ++b) {
        const size_t a = tested.process(ctx, std::span<const ArpEvent>(), 0, std::span<ArpEvent>(out.data(), out.size()));
        const size_t r =
            reference.process(ctx, std::span<const ArpEvent>(), 0, std::span<ArpEvent>(refOut.data(), refOut.size()));
        INFO("call " << b);
        REQUIRE(a == r);
        for (size_t i = 0; i < a; ++i) {
            INFO("event " << i);
            CHECK(out[i].type == refOut[i].type);
            CHECK(out[i].note == refOut[i].note);
            CHECK(out[i].sampleOffset == refOut[i].sampleOffset);
        }
    }
}

// RULE-1210-OPEN-MIDI-NOTE-DELAY-ROUNDING: each echo is placed at the rounded exact time, never k x a truncated delay.
TEST_CASE("MidiNoteDelay_EchoesAtRoundedExactTime", "[MidiNoteDelay][block-rate]")
{
    MidiNoteDelay delay;
    auto ctx = makeCtx(44100.0, 512, 120.0);

    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Synced;
    config.noteValueIndex = 7;  // 1/16 at 120 BPM = 125 ms = 5512.5 samples
    config.feedbackCount = 4;
    config.velocityDecay = 0.0f;
    delay.setStepConfig(0, config);

    auto noteOn = makeNoteOn(60, 100, 0);
    auto events = collectEchoes(delay, ctx, 60, &noteOn, 0);
    auto noteOns = filterByType(events, ArpEvent::Type::NoteOn);

    REQUIRE(noteOns.size() == 5);
    CHECK(noteOns[1].sampleOffset == 5513);   // llround(5512.5)
    CHECK(noteOns[2].sampleOffset == 11025);  // 2 x 5512.5, not 2 x 5512
    CHECK(noteOns[3].sampleOffset == 16538);  // llround(16537.5)
    CHECK(noteOns[4].sampleOffset == 22050);  // 4 x 5512.5, not 4 x 5512
}

// =============================================================================
// One owner per pitch (Gradus audit GRA-002)
// =============================================================================
// All events leave on one channel without a note id, so a receiver knows a note only by its pitch. An echo used to
// strike a pitch the arp was holding, at the echo's velocity, and its NoteOff cut the arp note struck after it.

namespace {

constexpr int32_t kArpPeriod = 5512;  // 1/16 at 120 BPM, 44.1 kHz
constexpr int32_t kArpGate = 3307;
constexpr uint8_t kArpVelocity = 100;

MidiDelayStepConfig overlapConfig(int noteValueIndex)
{
    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Synced;
    config.noteValueIndex = noteValueIndex;
    config.feedbackCount = 3;
    config.velocityDecay = 0.5f;
    config.gateScaling = 1.0f;
    return config;
}

/// `steps` arp notes, one per 1/16, the pitches taken in turn.
std::vector<ArpEvent> arpNotes(const std::vector<uint8_t>& pitches, int steps)
{
    std::vector<ArpEvent> input;
    for (int i = 0; i < steps; ++i) {
        const uint8_t pitch = pitches[static_cast<size_t>(i) % pitches.size()];
        input.push_back(ArpEvent{ArpEvent::Type::NoteOn, pitch, kArpVelocity, i * kArpPeriod, false});
        input.push_back(ArpEvent{ArpEvent::Type::NoteOff, pitch, 0, i * kArpPeriod + kArpGate, false});
    }
    return input;
}

/// Each pitch alternates NoteOn, NoteOff from start to end: no strike on a sounding note, no NoteOff without a note.
void checkEachPitchAlternates(const std::vector<ArpEvent>& stream)
{
    std::array<bool, 128> sounding{};
    size_t struckWhileSounding = 0;
    size_t offWhileSilent = 0;
    std::string firstFault;
    for (size_t i = 0; i < stream.size(); ++i) {
        bool& open = sounding[stream[i].note];
        const bool isOn = stream[i].type == ArpEvent::Type::NoteOn;
        if (isOn == open) {
            ++(isOn ? struckWhileSounding : offWhileSilent);
            if (firstFault.empty()) firstFault = describeEvent(stream, static_cast<std::ptrdiff_t>(i));
        }
        open = isOn;
    }
    INFO("first fault: " << firstFault);
    CHECK(struckWhileSounding == 0);
    CHECK(offWhileSilent == 0);
    CHECK(std::none_of(sounding.begin(), sounding.end(), [](bool open) { return open; }));
}

/// Every arp note is struck at its own time and velocity, and the next NoteOff of its pitch is its own.
void checkArpNotesKeepTheirLength(const std::vector<ArpEvent>& stream, const std::vector<ArpEvent>& input)
{
    for (const auto& source : input) {
        if (source.type != ArpEvent::Type::NoteOn) continue;
        INFO("arp note " << static_cast<int>(source.note) << " at " << source.sampleOffset);
        const auto on = std::find_if(stream.begin(), stream.end(), [&source](const ArpEvent& e) {
            return e.type == ArpEvent::Type::NoteOn && e.note == source.note && e.velocity == kArpVelocity
                && e.sampleOffset == source.sampleOffset;
        });
        REQUIRE(on != stream.end());
        const auto off = std::find_if(on, stream.end(), [&source](const ArpEvent& e) {
            return e.type == ArpEvent::Type::NoteOff && e.note == source.note;
        });
        REQUIRE(off != stream.end());
        CHECK(off->sampleOffset - on->sampleOffset == kArpGate);
    }
}

/// The echoes in `stream`: every NoteOn that is not an arp note.
std::vector<ArpEvent> echoStrikes(const std::vector<ArpEvent>& stream)
{
    std::vector<ArpEvent> echoes;
    std::copy_if(stream.begin(), stream.end(), std::back_inserter(echoes), [](const ArpEvent& e) {
        return e.type == ArpEvent::Type::NoteOn && e.velocity != kArpVelocity;
    });
    return echoes;
}

} // namespace

TEST_CASE("MidiNoteDelay: one pitch is never struck twice before it ends", "[MidiNoteDelay][overlap]")
{
    constexpr int kSteps = 32;
    constexpr int64_t kTotal = static_cast<int64_t>(kSteps + 16) * kArpPeriod;  // every echo has ended

    SECTION("one repeated pitch, echoes on the grid") {
        const auto config = overlapConfig(10);  // 1/8: each echo falls one to three samples behind an arp strike
        const auto input = arpNotes({60}, kSteps);
        const auto stream = renderMidiDelayStream(config, input, kTotal, {512});
        checkEachPitchAlternates(stream);
        checkArpNotesKeepTheirLength(stream, input);
        CHECK_FALSE(echoStrikes(stream).empty());  // the tail after the last arp note still echoes
        CHECK(firstStreamDifference(stream, renderMidiDelayStream(config, input, kTotal, {1})) == -1);
        CHECK(firstStreamDifference(stream, renderMidiDelayStream(config, input, kTotal, {4097})) == -1);
    }

    SECTION("two pitches in turn, an echo NoteOff falls inside a later arp note") {
        const auto config = overlapConfig(8);  // 1/16 dotted
        const auto input = arpNotes({60, 62}, kSteps);
        const auto stream = renderMidiDelayStream(config, input, kTotal, {512});
        checkEachPitchAlternates(stream);
        checkArpNotesKeepTheirLength(stream, input);
        // One and a half steps after each strike its pitch is free: those echoes stay.
        CHECK(echoStrikes(stream).size() >= static_cast<size_t>(kSteps));
        CHECK(firstStreamDifference(stream, renderMidiDelayStream(config, input, kTotal, {1})) == -1);
        CHECK(firstStreamDifference(stream, renderMidiDelayStream(config, input, kTotal, {4097})) == -1);
    }

    SECTION("two echoes on one pitch at one sample: the louder one plays") {
        // Two strikes of 67 in one step at velocities 90 and 40, both gone before their echoes come.
        const std::vector<ArpEvent> input{{ArpEvent::Type::NoteOn, 67, 90, 0, false},
                                          {ArpEvent::Type::NoteOff, 67, 0, 0, false},
                                          {ArpEvent::Type::NoteOn, 67, 40, 0, false},
                                          {ArpEvent::Type::NoteOff, 67, 0, 100, false}};
        const auto stream = renderMidiDelayStream(overlapConfig(10), input, kTotal, {512});
        checkEachPitchAlternates(stream);
        std::vector<int> velocities;
        for (const auto& e : stream) {
            if (e.type == ArpEvent::Type::NoteOn && e.sampleOffset > 100) velocities.push_back(e.velocity);
        }
        CHECK(velocities == std::vector<int>{45, 23, 11});
    }

    SECTION("an arp note cut off without a NoteOff does not silence later echoes") {
        // Transport stop: the arp forgets its note, the delay is flushed or reset.
        const bool flush = GENERATE(true, false);
        INFO((flush ? "flushWithNoteOffs()" : "reset()"));
        MidiNoteDelay delay;
        auto config = overlapConfig(10);
        delay.setStepConfig(0, config);
        config.pitchShiftPerRepeat = 12;
        config.feedbackCount = 1;
        delay.setStepConfig(1, config);

        std::array<ArpEvent, 64> output{};
        const auto ctx = makeCtx();
        const auto run = [&](const std::vector<ArpEvent>& input) {
            std::vector<ArpEvent> events;
            for (size_t block = 0; block < 100; ++block) {
                const size_t count = delay.process(ctx, std::span<const ArpEvent>(input), block == 0 ? input.size() : 0,
                                                   std::span<ArpEvent>(output));
                for (size_t i = 0; i < count; ++i) {
                    events.push_back(output[i]);
                    events.back().sampleOffset += static_cast<int32_t>(block * ctx.blockSize);
                }
            }
            return events;
        };
        const auto cutNote = makeNoteOn(60, kArpVelocity);
        (void)delay.process(ctx, std::span<const ArpEvent>(&cutNote, 1), 1, std::span<ArpEvent>(output));
        if (flush) {
            delay.flushWithNoteOffs();
        } else {
            delay.reset();
        }

        SECTION("a new note on that pitch") {
            const auto stream = run({makeNoteOn(60, kArpVelocity), {ArpEvent::Type::NoteOff, 60, 0, 300, false}});
            std::vector<int> velocities;
            for (const auto& e : echoStrikes(stream)) velocities.push_back(e.velocity);
            CHECK(velocities == std::vector<int>{50, 25, 13});
        }
        SECTION("an echo that is shifted onto that pitch") {
            ArpEvent low = makeNoteOn(48, kArpVelocity);
            low.delayStep = 1;
            const auto stream = run({low, {ArpEvent::Type::NoteOff, 48, 0, 300, false}});
            const auto echoes = echoStrikes(stream);
            REQUIRE(echoes.size() == 1);
            CHECK(echoes.front().note == 60);
            CHECK(echoes.front().velocity == 50);
        }
    }
}

TEST_CASE("MidiNoteDelay: an echo that gives way frees its slot at once", "[MidiNoteDelay][overlap][block-rate]")
{
    // 100 ms, 1 repeat, 10 % decay. Two strikes of 60 at one sample (50, then 127), others, and last a quiet one of 90
    // fill the pool to its last slot. At 4410 the quiet echo of 60 gives way to the loud one, which lasts 14 samples. The
    // strike at 4420 then finds one free slot whatever the call length and steals nothing; a second strike there
    // steals the quietest chain that waits, the one of 90, though it is the youngest.
    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Free;
    config.delayTimeMs = 100.0f;
    config.feedbackCount = 1;
    config.velocityDecay = 0.1f;
    config.gateScaling = 1.0f;

    constexpr int64_t kTotal = 4 * 4410;
    constexpr size_t kOutputSpan = 8192;  // never full
    std::vector<ArpEvent> input{makeNoteOn(60, 50, 0), makeNoteOff(60, 0), makeNoteOn(60, 127, 0), makeNoteOff(60, 14)};
    for (int32_t i = 0; i < static_cast<int32_t>(MidiNoteDelay::kMaxPendingEchoes) - 3; ++i) {
        const auto pitch = static_cast<uint8_t>(70 + i % 14);
        input.push_back(makeNoteOn(pitch, 100, 15 + 4 * i));
        input.push_back(makeNoteOff(pitch, 16 + 4 * i));
    }
    input.push_back(makeNoteOn(90, 30, 4200));
    input.push_back(makeNoteOff(90, 4201));
    REQUIRE(input[input.size() - 3].sampleOffset < 4200);
    input.push_back(makeNoteOn(100, 100, 4420));
    input.push_back(makeNoteOff(100, 4421));
    std::vector<ArpEvent> oneMore = input;
    oneMore.insert(oneMore.end() - 1, makeNoteOn(101, 100, 4420));
    oneMore.push_back(makeNoteOff(101, 4421));

    // The velocity of the echo on `pitch` that starts at `at`; 0: none
    const auto echoAt = [](const std::vector<ArpEvent>& stream, int pitch, int32_t at) {
        const auto echo = std::find_if(stream.begin(), stream.end(), [pitch, at](const ArpEvent& e) {
            return e.type == ArpEvent::Type::NoteOn && e.note == pitch && e.sampleOffset == at;
        });
        return echo == stream.end() ? 0 : static_cast<int>(echo->velocity);
    };
    const std::vector<size_t> reference512{Krate::TestSupport::kPartitionReferenceBlock};
    const auto reference = renderMidiDelayStream(config, input, kTotal, reference512, kOutputSpan);
    checkEachPitchAlternates(reference);
    CHECK(echoAt(reference, 60, 4410) == 114);  // the loud strike's echo (127 x 0.9), not the quiet one's (45)
    CHECK(echoAt(reference, 90, 8610) == 27);   // kept: the slot was free
    CHECK(echoAt(reference, 100, 8830) == 90);
    const auto full = renderMidiDelayStream(config, oneMore, kTotal, reference512, kOutputSpan);
    CHECK(echoAt(full, 90, 8610) == 0);  // and it was the last one
    CHECK(echoAt(full, 100, 8830) == 90);
    CHECK(echoAt(full, 101, 8830) == 90);

    for (const auto& plan : Krate::TestSupport::standardPartitions()) {
        const auto stream = renderMidiDelayStream(config, input, kTotal, plan.sizes, kOutputSpan);
        const auto diff = firstStreamDifference(reference, stream);
        INFO("plan " << plan.name << ": " << stream.size() << " events vs " << reference.size()
                     << " at 512; first difference at event " << diff << ": reference "
                     << describeEvent(reference, diff) << ", plan " << describeEvent(stream, diff));
        CHECK(diff == -1);
    }
}

// =============================================================================
// Long echo chains, tempo changes and the gate limit (Gradus audit T2.10, T2.11: GRA-003, GRA-023, GRA-004)
// =============================================================================

TEST_CASE("MidiNoteDelay: a 4-note chord at 1/16 keeps all 8 repeats", "[MidiNoteDelay][overflow]")
{
    // 120 BPM: a 1/16 is 5512.5 samples, the delay (1/4) four of them. Every step's chord is held for four steps, and
    // nine chords without a common pitch follow each other, so no echo finds its pitch taken.
    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Synced;
    config.noteValueIndex = 13;  // 1/4
    config.feedbackCount = 8;
    config.velocityDecay = 0.1f;
    config.gateScaling = 0.1f;

    constexpr double kStepSamples = 5512.5;
    constexpr int kSteps = 128;  // 16 s
    constexpr uint8_t kSourceVelocity = 127;  // the echoes are quieter
    std::vector<ArpEvent> input;
    for (int step = 0; step < kSteps; ++step) {
        const auto at = static_cast<int32_t>(std::llround(step * kStepSamples));
        const int chord = (step / 4) % 9;
        for (const auto& [type, offset] : {std::pair{ArpEvent::Type::NoteOn, 0}, std::pair{ArpEvent::Type::NoteOff, 2000}}) {
            for (int note = 0; note < 4; ++note) {
                const auto velocity = type == ArpEvent::Type::NoteOn ? kSourceVelocity : uint8_t{0};
                input.push_back(ArpEvent{type, static_cast<uint8_t>(40 + 9 * note + chord), velocity, at + offset, false});
            }
        }
    }

    // 16 s of notes, the last one's eight quarters and the last gate
    const auto stream = renderMidiDelayStream(config, input, 21 * 44100, {512});

    const auto noteOnsBetween = [&stream](double fromSeconds, double toSeconds, bool echoes) {
        return std::count_if(stream.begin(), stream.end(), [=](const ArpEvent& e) {
            const double at = e.sampleOffset / 44100.0;
            return e.type == ArpEvent::Type::NoteOn && at >= fromSeconds && at < toSeconds
                && (e.velocity != kSourceVelocity) == echoes;
        });
    };
    const auto sources = noteOnsBetween(8.0, 12.0, false);
    REQUIRE(sources == 4 * 32);
    CHECK(noteOnsBetween(8.0, 12.0, true) == 8 * sources);
    CHECK(noteOnsBetween(0.0, 21.0, true) == 8 * 4 * kSteps);  // the whole run, its end too

    checkEachPitchAlternates(stream);  // one NoteOff per NoteOn
}

namespace {

/// One key at 0, held for 0.4 s, with four echoes, a quarter (or 500 ms) apart, a tone higher each time; the tempo of a
/// call follows from its start. Returns every event, at absolute samples.
std::vector<ArpEvent> echoesUnderTempo(TimeMode timeMode, size_t blockSize, int64_t totalSamples,
                                       const std::function<double(int64_t)>& tempoAt, int64_t cutAt)
{
    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = timeMode;
    config.noteValueIndex = 13;  // 1/4
    config.delayTimeMs = 500.0f;
    config.feedbackCount = 4;
    config.velocityDecay = 0.1f;
    config.pitchShiftPerRepeat = 2;
    config.gateScaling = 1.0f;
    MidiNoteDelay delay;
    delay.setStepConfig(0, config);

    constexpr int64_t kKeyEnd = 17640;
    std::vector<ArpEvent> stream;
    std::array<ArpEvent, 64> output{};
    int64_t start = 0;
    while (start < totalSamples) {
        auto n = static_cast<int64_t>(blockSize);
        if (start < cutAt) n = std::min(n, cutAt - start);  // the host cuts its block at the tempo change
        const auto ctx = makeCtx(44100.0, static_cast<size_t>(n), tempoAt(start));
        std::vector<ArpEvent> key;
        if (start == 0) key.push_back(makeNoteOn(60, 100));
        if (kKeyEnd >= start && kKeyEnd < start + n) key.push_back(makeNoteOff(60, static_cast<int32_t>(kKeyEnd - start)));
        const size_t count = delay.process(ctx, std::span<const ArpEvent>(key), key.size(), std::span<ArpEvent>(output));
        for (size_t i = 0; i < count; ++i) {
            stream.push_back(output[i]);
            stream.back().sampleOffset += static_cast<int32_t>(start);
        }
        start += n;
    }
    return stream;
}

/// The echoes' NoteOns (or NoteOffs) come at these samples, each within two.
void checkEchoTimes(const std::vector<ArpEvent>& stream, ArpEvent::Type type, const std::vector<double>& expected)
{
    std::vector<ArpEvent> events = filterByType(stream, type);
    REQUIRE(events.size() == expected.size() + 1);  // the key's own event comes first
    for (size_t k = 0; k < expected.size(); ++k) {
        INFO((type == ArpEvent::Type::NoteOn ? "NoteOn" : "NoteOff") << " of echo " << k + 1 << ": "
             << events[k + 1].sampleOffset / 44100.0 << " s, expected " << expected[k] / 44100.0 << " s");
        CHECK(static_cast<int>(events[k + 1].note) == 60 + 2 * static_cast<int>(k + 1));
        CHECK(std::abs(static_cast<double>(events[k + 1].sampleOffset) - expected[k]) <= 2.0);
    }
}

} // namespace

TEST_CASE("MidiNoteDelay: waiting synced echoes follow a tempo change", "[MidiNoteDelay][tempo]")
{
    constexpr double kRate = 44100.0;
    const size_t blockSize = GENERATE(size_t{64}, size_t{512}, size_t{4096});
    INFO("block size " << blockSize);

    constexpr int64_t kChange = 33075;  // 0.75 s
    const auto halved = [](int64_t at) { return at < kChange ? 120.0 : 60.0; };

    SECTION("Synced 1/4, 120 to 60 BPM at 0.75 s") {
        const auto stream = echoesUnderTempo(TimeMode::Synced, blockSize, 6 * 44100, halved, kChange);
        checkEchoTimes(stream, ArpEvent::Type::NoteOn, {0.5 * kRate, 1.25 * kRate, 2.25 * kRate, 3.25 * kRate});
        // The key was held for 0.8 quarters. Echo 1 sounds at the change: 0.15 s of it are left, which become 0.3 s.
        checkEchoTimes(stream, ArpEvent::Type::NoteOff, {1.05 * kRate, 2.05 * kRate, 3.05 * kRate, 4.05 * kRate});
    }

    SECTION("Free 500 ms: the tempo does not matter") {
        const auto stream = echoesUnderTempo(TimeMode::Free, blockSize, 6 * 44100, halved, kChange);
        checkEchoTimes(stream, ArpEvent::Type::NoteOn, {0.5 * kRate, 1.0 * kRate, 1.5 * kRate, 2.0 * kRate});
        checkEchoTimes(stream, ArpEvent::Type::NoteOff, {0.9 * kRate, 1.4 * kRate, 1.9 * kRate, 2.4 * kRate});
    }

    SECTION("Synced 1/4, a ramp from 120 down to 60 BPM over two seconds") {
        // A new tempo in every call: many small changes add up to no error.
        const auto ramp = [](int64_t at) { return 120.0 - 60.0 * std::min(1.0, static_cast<double>(at) / (2.0 * kRate)); };
        const auto stream = echoesUnderTempo(TimeMode::Synced, blockSize, 6 * 44100, ramp, 0);
        // The sample at which the song has gone on by k quarters, the tempo constant within each call
        std::vector<double> quarters;
        double beats = 0.0;
        for (int64_t start = 0; quarters.size() < 4; start += static_cast<int64_t>(blockSize)) {
            const double beatsPerSample = ramp(start) / 60.0 / kRate;
            const double next = beats + static_cast<double>(blockSize) * beatsPerSample;
            while (quarters.size() < 4 && next > static_cast<double>(quarters.size() + 1)) {
                quarters.push_back(static_cast<double>(start)
                                   + (static_cast<double>(quarters.size() + 1) - beats) / beatsPerSample);
            }
            beats = next;
        }
        checkEchoTimes(stream, ArpEvent::Type::NoteOn, quarters);
    }
}

TEST_CASE("MidiNoteDelay: echo gate stops growing at the gate scale limit", "[MidiNoteDelay][gate]")
{
    // Gate scale 200 % doubled the gate with every repeat: repeat 16 was 52429 delay times long.
    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Synced;
    config.noteValueIndex = 10;  // 1/8 at 120 BPM: 11025 samples
    config.feedbackCount = 16;
    config.velocityDecay = 0.0f;
    config.gateScaling = 2.0f;
    config.pitchShiftPerRepeat = 1;  // every echo on its own pitch
    MidiNoteDelay delay;
    delay.setStepConfig(0, config);

    constexpr int32_t kSourceLength = 400;
    constexpr int32_t kLongestGate = 2 * kSourceLength;
    auto ctx = makeCtx(44100.0, 512, 120.0);
    const auto key = makeNoteOn(60, 127);
    const auto events = collectEchoes(delay, ctx, 30 * 44100 / 512 + 1, &key, 0, kSourceLength);

    size_t echoes = 0;
    for (const auto& on : filterByType(events, ArpEvent::Type::NoteOn)) {
        if (on.note == 60) continue;
        ++echoes;
        const auto off = std::find_if(events.begin(), events.end(), [&on](const ArpEvent& e) {
            return e.type == ArpEvent::Type::NoteOff && e.note == on.note;
        });
        INFO("repeat " << on.note - 60 << " struck at " << on.sampleOffset);
        CHECK(off != events.end());
        if (off == events.end()) continue;
        INFO("its gate is " << off->sampleOffset - on.sampleOffset << " samples");
        CHECK(off->sampleOffset - on.sampleOffset == kLongestGate);  // 200 % from the first repeat on
    }
    CHECK(echoes == 16);
    CHECK(delay.pendingCount() == 0);
}

// =============================================================================
// An echo is as long as the note it repeats (Gradus audit T3.4: GRA-058)
// =============================================================================
// Every echo lasted 80 % of the delay time: a 12.5 ms staccato note came back as 400 ms notes at a 1/4 delay. The user's
// ruling: repeat k lasts the length of its source note times Gate Scale to the power k (at most 200 %, GRA-004). The
// source notes here are the arpeggiator's own, at 48 kHz and 120 BPM: a 1/16 is 6000 samples.

namespace {

struct KeyChange {
    int64_t at;
    uint8_t note;
    bool down;
};

struct NoteSpan {
    int note = 0;
    int64_t on = 0;
    int64_t off = -1;
    [[nodiscard]] int64_t length() const { return off - on; }
};

struct ArpWithEchoes {
    std::vector<ArpEvent> arp;  ///< what the arpeggiator played, at absolute samples
    std::vector<ArpEvent> out;  ///< the same notes and their echoes
};

/// Plays `keys` on the arpeggiator and sends its events through the delay. The calls are `blockSize` long and are cut
/// where a key changes, as the plugin does.
ArpWithEchoes playWithEchoes(const std::function<void(ArpeggiatorCore&)>& setUp, const std::vector<KeyChange>& keys,
                             const MidiDelayStepConfig& config, int64_t totalSamples, size_t blockSize)
{
    ArpeggiatorCore arp;
    arp.prepare(48000.0, blockSize);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setSlideReleasesPrevious(true);
    setUp(arp);
    MidiNoteDelay delay;
    delay.setStepConfig(0, config);

    ArpWithEchoes result;
    std::array<ArpEvent, 128> arpEvents{};
    std::array<ArpEvent, 512> output{};
    const auto append = [](std::vector<ArpEvent>& stream, std::span<const ArpEvent> events, int64_t start) {
        for (const auto& e : events) {
            stream.push_back(e);
            stream.back().sampleOffset += static_cast<int32_t>(start);
        }
    };
    int64_t start = 0;
    while (start < totalSamples) {
        int64_t end = std::min(totalSamples, start + static_cast<int64_t>(blockSize));
        for (const auto& key : keys) {
            if (key.at == start) {
                if (key.down) arp.noteOn(key.note, 100); else arp.noteOff(key.note);
            }
            if (key.at > start) end = std::min(end, key.at);
        }
        const auto ctx = makeCtx(48000.0, static_cast<size_t>(end - start), 120.0);
        const size_t arpCount = arp.processBlock(ctx, arpEvents);
        append(result.arp, std::span<const ArpEvent>(arpEvents).first(arpCount), start);
        const size_t count = delay.process(ctx, std::span<const ArpEvent>(arpEvents), arpCount, std::span<ArpEvent>(output));
        append(result.out, std::span<const ArpEvent>(output).first(count), start);
        start = end;
    }
    return result;
}

/// The notes of a stream; a NoteOff ends the oldest open note of its pitch.
std::vector<NoteSpan> notesOf(const std::vector<ArpEvent>& stream)
{
    std::vector<NoteSpan> notes;
    for (const auto& e : stream) {
        if (e.type == ArpEvent::Type::NoteOn) {
            notes.push_back(NoteSpan{.note = e.note, .on = e.sampleOffset});
        } else if (e.type == ArpEvent::Type::NoteOff) {
            const auto open = std::find_if(notes.begin(), notes.end(),
                                           [&e](const NoteSpan& n) { return n.note == e.note && n.off < 0; });
            if (open != notes.end()) open->off = e.sampleOffset;
        }
    }
    return notes;
}

bool within2(int64_t a, int64_t b) { return std::abs(a - b) <= 2; }

/// Each source note has all its repeats, each as long as the source note times the gate scale of its repeat.
void checkEchoesFollowTheirNotes(const ArpWithEchoes& played, const MidiDelayStepConfig& config, int64_t delaySamples,
                                 size_t expectedSources)
{
    const auto sources = notesOf(played.arp);
    const auto all = notesOf(played.out);
    REQUIRE(sources.size() == expectedSources);
    CHECK(all.size() == sources.size() * static_cast<size_t>(1 + config.feedbackCount));
    for (const auto& source : sources) {
        REQUIRE(source.off > source.on);
        double factor = 1.0;
        for (int k = 1; k <= config.feedbackCount; ++k) {
            factor = std::min(factor * static_cast<double>(config.gateScaling), 2.0);
            const int64_t at = source.on + k * delaySamples;
            const int pitch = source.note + k * config.pitchShiftPerRepeat;
            const auto echo = std::find_if(all.begin(), all.end(),
                                           [&](const NoteSpan& n) { return n.note == pitch && within2(n.on, at); });
            INFO("note " << source.note << " at " << source.on << " lasts " << source.length() << " samples, repeat " << k);
            CHECK(echo != all.end());
            if (echo == all.end()) continue;
            const auto expected = std::llround(static_cast<double>(source.length()) * factor);
            INFO("the echo lasts " << echo->length() << " samples, expected " << expected);
            CHECK(within2(echo->length(), expected));
        }
    }
}

MidiDelayStepConfig echoesEvery(int noteValueIndex, float gateScale, int pitchShift)
{
    MidiDelayStepConfig config;
    config.active = true;
    config.timeMode = TimeMode::Synced;
    config.noteValueIndex = noteValueIndex;
    config.feedbackCount = 3;
    config.velocityDecay = 0.2f;
    config.pitchShiftPerRepeat = pitchShift;
    config.gateScaling = gateScale;
    return config;
}

constexpr int kThirtySecondDelay = 4;  // the delay time's index: 3000 samples
constexpr int kEighthDelay = 10;       // 12000
constexpr int kQuarterDelay = 13;      // 24000
constexpr int kHalfDelay = 16;         // 48000

} // namespace

TEST_CASE("MidiNoteDelay: an echo lasts as long as the note it repeats", "[MidiNoteDelay][gate]")
{
    constexpr int64_t kTotal = 5 * 48000;
    constexpr auto kTied = static_cast<uint8_t>(kStepActive | kStepTie);
    const size_t blockSize = GENERATE(size_t{64}, size_t{512}, size_t{4096});
    INFO("block size " << blockSize);

    SECTION("a staccato 1/16 under a 1/4 delay") {
        const auto config = echoesEvery(kQuarterDelay, 1.0f, 0);
        const auto played = playWithEchoes([](ArpeggiatorCore& arp) { arp.setGateLength(10.0f); },
                                           {{0, 60, true}, {3000, 60, false}}, config, kTotal, blockSize);
        checkEchoesFollowTheirNotes(played, config, 24000, 1);
        CHECK(within2(notesOf(played.arp).front().length(), 600));  // 12.5 ms
    }

    SECTION("the gate lane, at three gate scales") {
        const float gateScale = GENERATE(0.5f, 1.0f, 2.0f);
        INFO("gate scale " << gateScale);
        const auto config = echoesEvery(kHalfDelay, gateScale, 0);
        const auto played = playWithEchoes(
            [](ArpeggiatorCore& arp) {
                arp.setGateLength(50.0f);
                arp.gateLane().setLength(4);
                constexpr std::array<float, 4> kGates{0.2f, 1.0f, 0.4f, 0.6f};
                for (size_t i = 0; i < kGates.size(); ++i) arp.gateLane().setStep(i, kGates[i]);
            },
            {{0, 60, true}, {0, 64, true}, {0, 67, true}, {0, 71, true},
             {22000, 60, false}, {22000, 64, false}, {22000, 67, false}, {22000, 71, false}},
            config, kTotal, blockSize);
        checkEchoesFollowTheirNotes(played, config, 48000, 4);
    }

    SECTION("one pitch with ratchets and long and short notes: each echo has the length of its own note") {
        const auto config = echoesEvery(kHalfDelay, 1.0f, 0);
        const auto played = playWithEchoes(
            [](ArpeggiatorCore& arp) {
                arp.setGateLength(50.0f);
                arp.gateLane().setLength(3);
                arp.gateLane().setStep(0, 0.2f);
                arp.gateLane().setStep(1, 1.0f);
                arp.gateLane().setStep(2, 1.6f);
                arp.ratchetLane().setLength(3);
                arp.ratchetLane().setStep(1, 4);
            },
            {{0, 60, true}, {17500, 60, false}}, config, kTotal, blockSize);
        checkEchoesFollowTheirNotes(played, config, 48000, 6);
    }

    SECTION("a slide ends the note it comes from: its echo is a whole step long") {
        const auto config = echoesEvery(kHalfDelay, 1.0f, 0);
        const auto played = playWithEchoes(
            [](ArpeggiatorCore& arp) {
                arp.setGateLength(50.0f);
                arp.modifierLane().setLength(2);
                arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide));
            },
            {{0, 60, true}, {0, 64, true}, {11000, 60, false}, {11000, 64, false}}, config, kTotal, blockSize);
        checkEchoesFollowTheirNotes(played, config, 48000, 2);
        CHECK(within2(notesOf(played.arp).front().length(), 6000));
    }

    // One note over three tied steps, 18000 samples; the gate alone would end it after 9000
    const auto tieThreeSteps = [](ArpeggiatorCore& arp) {
        arp.setGateLength(150.0f);
        arp.modifierLane().setLength(4);
        arp.modifierLane().setStep(1, kTied);
        arp.modifierLane().setStep(2, kTied);
        arp.modifierLane().setStep(3, uint8_t{0});  // rest
    };
    const std::vector<KeyChange> oneTiedNote{{0, 60, true}, {20000, 60, false}};

    SECTION("a tied note has ended before its echoes come") {
        const auto config = echoesEvery(kHalfDelay, 1.0f, 0);
        const auto played = playWithEchoes(tieThreeSteps, oneTiedNote, config, kTotal, blockSize);
        checkEchoesFollowTheirNotes(played, config, 48000, 1);
        CHECK(within2(notesOf(played.arp).front().length(), 18000));
    }

    SECTION("a tied note ends while its first echo sounds: that echo gets the real length too") {
        const auto config = echoesEvery(kEighthDelay, 1.0f, 1);
        const auto played = playWithEchoes(tieThreeSteps, oneTiedNote, config, kTotal, blockSize);
        checkEchoesFollowTheirNotes(played, config, 12000, 1);
    }

    const auto quarterNote = [](ArpeggiatorCore& arp) {
        arp.setNoteValue(NoteValue::Quarter, NoteModifier::None);
        arp.setGateLength(80.0f);  // 19200 samples
    };

    SECTION("echoes start and end while the note is still held") {
        const auto config = echoesEvery(kThirtySecondDelay, 0.5f, 1);
        const auto played = playWithEchoes(quarterNote, {{0, 60, true}, {20000, 60, false}}, config, kTotal, blockSize);
        checkEchoesFollowTheirNotes(played, config, 3000, 1);
        CHECK(within2(notesOf(played.arp).front().length(), 19200));
    }

    SECTION("the key is released: the echoes that sound get the shorter length") {
        const auto config = echoesEvery(kThirtySecondDelay, 1.0f, 1);
        const auto played = playWithEchoes(quarterNote, {{0, 60, true}, {10000, 60, false}}, config, kTotal, blockSize);
        checkEchoesFollowTheirNotes(played, config, 3000, 1);
        CHECK(within2(notesOf(played.arp).front().length(), 10000));
    }

    SECTION("the key is released: an echo that is too long already ends at once") {
        // Half the length with every repeat: 5000, 2500 and 1250 samples now, planned were 9600, 4800 and 2400.
        // The first two started at 3000 and 6000, so they are over.
        const auto config = echoesEvery(kThirtySecondDelay, 0.5f, 1);
        const auto played = playWithEchoes(quarterNote, {{0, 60, true}, {10000, 60, false}}, config, kTotal, blockSize);
        const auto notes = notesOf(played.out);
        REQUIRE(notes.size() == 4);
        CHECK(within2(notes[0].off, 10000));
        CHECK(within2(notes[1].on, 3000));
        CHECK(within2(notes[1].off, 10000));
        CHECK(within2(notes[2].on, 6000));
        CHECK(within2(notes[2].off, 10000));
        CHECK(within2(notes[3].on, 9000));
        CHECK(within2(notes[3].off, 10250));
    }

    SECTION("an echo still ends when the next one on its pitch comes") {
        // The note holds its pitch until 19200, so the first six echoes are left out.
        auto config = echoesEvery(kThirtySecondDelay, 1.0f, 0);
        config.feedbackCount = 10;
        config.velocityDecay = 0.0f;
        const auto played = playWithEchoes(quarterNote, {{0, 60, true}, {20000, 60, false}}, config, kTotal, blockSize);
        const auto notes = notesOf(played.out);
        REQUIRE(notes.size() == 5);
        for (size_t i = 1; i < notes.size(); ++i) {
            INFO("echo at " << notes[i].on);
            CHECK(within2(notes[i].on, 18000 + static_cast<int64_t>(i) * 3000));
            CHECK(within2(notes[i].length(), i + 1 < notes.size() ? 3000 : 19200));
        }
    }
}

TEST_CASE("MidiNoteDelay: two strikes of one pitch at one sample keep the note's length", "[MidiNoteDelay][gate]")
{
    // The second strike ended the note of the first one after 0 samples. Of their two echoes, equally loud, the older
    // one plays: it lasted one sample. The arp strikes a pitch once per step (GRA-041), so the input is made here.
    const size_t blockSize = GENERATE(size_t{64}, size_t{512}, size_t{4096});
    INFO("block size " << blockSize);
    std::vector<ArpEvent> input{makeNoteOn(60, 100, 700), makeNoteOn(64, 100, 700), makeNoteOn(60, 100, 700)};
    for (auto& strike : input) strike.gateSamples = 4000;
    input.push_back(makeNoteOff(60, 2200));
    input.push_back(makeNoteOff(60, 2200));
    input.push_back(makeNoteOff(64, 3200));
    const auto stream =
        renderMidiDelayStream(echoesEvery(kEighthDelay, 1.0f, 0), input, int64_t{2} * 44100, {blockSize});
    size_t echoes = 0;
    for (const auto& note : notesOf(stream)) {
        if (note.on == 700) continue;
        ++echoes;
        INFO("echo on " << note.note << " at " << note.on);
        CHECK(note.length() == (note.note == 60 ? 1500 : 2500));
    }
    CHECK(echoes == 6);  // three repeats on each pitch
}

// Gradus audit GRA-U09: the step edge lost its rounding rest and the delay was a float in ms, so an echo that belongs
// on a step could fall one sample beside it. One sample early on the pitch that is played there, it was a click: the
// played note ended it at once.
TEST_CASE("MidiNoteDelay: a synced echo that belongs on a step lands on its sample", "[MidiNoteDelay][sync]")
{
    constexpr double kRate = 48000.0;
    constexpr size_t kSteps = 750;
    constexpr int kTempi = 121;  // 60 to 180 BPM
    const size_t blockSize = GENERATE(size_t{512}, size_t{64});
    const int delayValue = GENERATE(kEighthDelay, kQuarterDelay);
    INFO("block size " << blockSize << ", an echo every " << (delayValue == kEighthDelay ? "1/8" : "1/4"));

    std::string shortAt;   // the tempi with a note under 3 ms, and how many
    std::string besideAt;  // the tempi with an echo that is not on the sample of a step
    size_t echoes = 0;
    for (int i = 0; i < kTempi; ++i) {
        const double tempo = 60.0 + i;
        ArpeggiatorCore arp;
        arp.prepare(kRate, blockSize);
        arp.setEnabled(true);
        arp.setMode(ArpMode::Up);
        arp.setOctaveRange(2);  // one key: its two octaves in turn
        arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
        arp.setGateLength(50.0f);
        arp.noteOn(60, 100);
        MidiNoteDelay delay;
        auto config = echoesEvery(delayValue, 1.0f, 0);
        config.feedbackCount = 6;
        delay.setStepConfig(0, config);

        ArpWithEchoes played;
        std::array<ArpEvent, 128> arpEvents{};
        std::array<ArpEvent, 512> output{};
        const auto ctx = makeCtx(kRate, blockSize, tempo);
        const auto total = static_cast<int64_t>(static_cast<double>(kSteps) * kRate * 30.0 / tempo);
        for (int64_t start = 0; start < total; start += static_cast<int64_t>(blockSize)) {
            const auto append = [start](std::vector<ArpEvent>& stream, std::span<const ArpEvent> events) {
                for (ArpEvent e : events) {
                    e.sampleOffset += static_cast<int32_t>(start);
                    stream.push_back(e);
                }
            };
            const size_t arpCount = arp.processBlock(ctx, arpEvents);
            append(played.arp, std::span<const ArpEvent>(arpEvents).first(arpCount));
            const size_t count =
                delay.process(ctx, std::span<const ArpEvent>(arpEvents), arpCount, std::span<ArpEvent>(output));
            append(played.out, std::span<const ArpEvent>(output).first(count));
        }

        std::vector<int64_t> steps;
        for (const auto& note : notesOf(played.arp)) steps.push_back(note.on);
        REQUIRE(steps.size() >= kSteps);
        const auto notes = notesOf(played.out);
        echoes += notes.size() - steps.size();
        const auto tooShort = std::count_if(notes.begin(), notes.end(), [](const NoteSpan& n) {
            return n.off >= 0 && n.length() < 144;  // 3 ms
        });
        const auto beside = std::count_if(notes.begin(), notes.end(), [&steps](const NoteSpan& n) {
            return n.on <= steps.back() && !std::binary_search(steps.begin(), steps.end(), n.on);
        });
        const std::string bpm = std::to_string(60 + i) + " BPM: ";
        if (tooShort > 0) shortAt += bpm + std::to_string(tooShort) + ", ";
        if (beside > 0) besideAt += bpm + std::to_string(beside) + ", ";
    }
    CHECK(shortAt == "");
    CHECK(besideAt == "");
    // Every second 1/8 echo falls on the other octave and sounds; a 1/4 echo always gives way to the played note.
    if (delayValue == kEighthDelay) CHECK(echoes > kSteps * static_cast<size_t>(kTempi) / 2);
}

// At 176 BPM and 44.1 kHz every second 1/8 lies on an exact half sample: the last bit of its computed time decides which
// sample the step takes, and the echo's own last bit could decide for the sample before it.
TEST_CASE("MidiNoteDelay: a synced echo on a half sample never comes just before the played note",
          "[MidiNoteDelay][sync]")
{
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setOctaveRange(2);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.noteOn(60, 100);
    MidiNoteDelay delay;
    auto config = echoesEvery(kEighthDelay, 1.0f, 0);
    config.feedbackCount = 6;
    delay.setStepConfig(0, config);

    std::array<ArpEvent, 128> arpEvents{};
    std::array<ArpEvent, 512> output{};
    std::vector<ArpEvent> played;
    const auto ctx = makeCtx(44100.0, 512, 176.0);
    for (int32_t start = 0; start < 44100 * 120; start += 512) {
        const size_t arpCount = arp.processBlock(ctx, arpEvents);
        const size_t count =
            delay.process(ctx, std::span<const ArpEvent>(arpEvents), arpCount, std::span<ArpEvent>(output));
        for (ArpEvent e : std::span<const ArpEvent>(output).first(count)) {
            e.sampleOffset += start;
            played.push_back(e);
        }
    }
    const auto notes = notesOf(played);
    REQUIRE(notes.size() > 1000u);
    CHECK(std::count_if(notes.begin(), notes.end(), [](const NoteSpan& n) { return n.off >= 0 && n.length() < 132; }) == 0);
}

}} // namespace KRATE_UNITY_ID
