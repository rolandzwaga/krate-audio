// ==============================================================================
// Layer 0: Core Utility Tests - Transport Sync
// ==============================================================================
// Tests for calculateMusicalStepPosition() shared utility.
//
// Constitution Compliance:
// - Principle XII: Test-First Development
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <krate/dsp/core/transport_sync.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using Catch::Approx;

// =============================================================================
// Basic Step Calculation
// =============================================================================

TEST_CASE("calculateMusicalStepPosition basic cases", "[transport_sync]") {

    SECTION("PPQ 0.0 is step 0, fraction 0.0") {
        auto pos = calculateMusicalStepPosition(
            0.0, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos.step == 0);
        CHECK(pos.stepFraction == Approx(0.0));
    }

    SECTION("PPQ exactly on step boundary") {
        // Quarter notes, 4 steps: pattern = 4 beats
        // PPQ 1.0 = step 1, PPQ 2.0 = step 2, PPQ 3.0 = step 3
        auto pos1 = calculateMusicalStepPosition(
            1.0, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos1.step == 1);
        CHECK(pos1.stepFraction == Approx(0.0));

        auto pos2 = calculateMusicalStepPosition(
            2.0, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos2.step == 2);
        CHECK(pos2.stepFraction == Approx(0.0));

        auto pos3 = calculateMusicalStepPosition(
            3.0, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos3.step == 3);
        CHECK(pos3.stepFraction == Approx(0.0));
    }

    SECTION("PPQ mid-step gives correct fraction") {
        // Quarter notes: beatsPerStep = 1.0
        // PPQ 0.5 = step 0, fraction 0.5
        auto pos = calculateMusicalStepPosition(
            0.5, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos.step == 0);
        CHECK(pos.stepFraction == Approx(0.5));

        // PPQ 1.75 = step 1, fraction 0.75
        auto pos2 = calculateMusicalStepPosition(
            1.75, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos2.step == 1);
        CHECK(pos2.stepFraction == Approx(0.75));
    }
}

// =============================================================================
// Pattern Wrapping
// =============================================================================

TEST_CASE("calculateMusicalStepPosition wraps around pattern", "[transport_sync]") {

    SECTION("PPQ beyond pattern length wraps") {
        // 4 steps of quarter notes = 4 beats pattern
        // PPQ 5.0 = fmod(5.0, 4.0) = 1.0 -> step 1
        auto pos = calculateMusicalStepPosition(
            5.0, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos.step == 1);
        CHECK(pos.stepFraction == Approx(0.0));

        // PPQ 10.5 = fmod(10.5, 4.0) = 2.5 -> step 2, fraction 0.5
        auto pos2 = calculateMusicalStepPosition(
            10.5, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos2.step == 2);
        CHECK(pos2.stepFraction == Approx(0.5));
    }

    SECTION("PPQ exactly at pattern length goes to step 0") {
        // PPQ 4.0 = fmod(4.0, 4.0) = 0.0 -> step 0
        auto pos = calculateMusicalStepPosition(
            4.0, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos.step == 0);
        CHECK(pos.stepFraction == Approx(0.0));
    }
}

// =============================================================================
// Negative PPQ (pre-count)
// =============================================================================

TEST_CASE("calculateMusicalStepPosition handles negative PPQ", "[transport_sync]") {

    SECTION("Negative PPQ wraps correctly") {
        // Pattern is 4 beats. PPQ = -1.0
        // fmod(-1.0, 4.0) = -1.0 -> + 4.0 = 3.0 -> step 3, fraction 0.0
        auto pos = calculateMusicalStepPosition(
            -1.0, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos.step == 3);
        CHECK(pos.stepFraction == Approx(0.0));
    }

    SECTION("Negative PPQ mid-step") {
        // PPQ = -0.5: fmod(-0.5, 4.0) = -0.5 -> + 4.0 = 3.5
        // step = floor(3.5 / 1.0) % 4 = 3, fraction = 0.5
        auto pos = calculateMusicalStepPosition(
            -0.5, NoteValue::Quarter, NoteModifier::None, 4);
        CHECK(pos.step == 3);
        CHECK(pos.stepFraction == Approx(0.5));
    }
}

// =============================================================================
// Different Note Values
// =============================================================================

TEST_CASE("calculateMusicalStepPosition with different note values", "[transport_sync]") {

    SECTION("Sixteenth notes (0.25 beats per step)") {
        // 16 steps * 0.25 = 4 beats pattern
        // PPQ 1.0 = posInPattern 1.0, step = floor(1.0/0.25) % 16 = 4
        auto pos = calculateMusicalStepPosition(
            1.0, NoteValue::Sixteenth, NoteModifier::None, 16);
        CHECK(pos.step == 4);
        CHECK(pos.stepFraction == Approx(0.0));
    }

    SECTION("Eighth notes (0.5 beats per step)") {
        // 8 steps * 0.5 = 4 beats pattern
        // PPQ 1.5 = posInPattern 1.5, step = floor(1.5/0.5) % 8 = 3
        auto pos = calculateMusicalStepPosition(
            1.5, NoteValue::Eighth, NoteModifier::None, 8);
        CHECK(pos.step == 3);
        CHECK(pos.stepFraction == Approx(0.0));
    }

    SECTION("Dotted eighth (0.75 beats per step)") {
        // 4 steps * 0.75 = 3.0 beats pattern
        // PPQ 0.75 = step 1, fraction 0.0
        auto pos = calculateMusicalStepPosition(
            0.75, NoteValue::Eighth, NoteModifier::Dotted, 4);
        CHECK(pos.step == 1);
        CHECK(pos.stepFraction == Approx(0.0));

        // PPQ 0.375 = step 0, fraction 0.5
        auto pos2 = calculateMusicalStepPosition(
            0.375, NoteValue::Eighth, NoteModifier::Dotted, 4);
        CHECK(pos2.step == 0);
        CHECK(pos2.stepFraction == Approx(0.5));
    }

    SECTION("Triplet quarter (0.667 beats per step)") {
        // beatsPerStep ≈ 0.6667
        // PPQ 0.6667 = step 1
        const double beatsPerStep = static_cast<double>(
            getBeatsForNote(NoteValue::Quarter, NoteModifier::Triplet));
        auto pos = calculateMusicalStepPosition(
            beatsPerStep, NoteValue::Quarter, NoteModifier::Triplet, 4);
        CHECK(pos.step == 1);
        CHECK(pos.stepFraction == Approx(0.0).margin(1e-9));
    }
}

// =============================================================================
// Single-Step Pattern (Arp Use Case)
// =============================================================================

TEST_CASE("calculateMusicalStepPosition with numSteps=1", "[transport_sync]") {

    SECTION("Step is always 0, fraction tracks position within one step") {
        // numSteps = 1, quarter note: pattern = 1 beat
        // PPQ 0.25 -> step 0, fraction 0.25
        auto pos = calculateMusicalStepPosition(
            0.25, NoteValue::Quarter, NoteModifier::None, 1);
        CHECK(pos.step == 0);
        CHECK(pos.stepFraction == Approx(0.25));

        // PPQ 0.99 -> step 0, fraction 0.99
        auto pos2 = calculateMusicalStepPosition(
            0.99, NoteValue::Quarter, NoteModifier::None, 1);
        CHECK(pos2.step == 0);
        CHECK(pos2.stepFraction == Approx(0.99));

        // PPQ 1.5 wraps: fmod(1.5, 1.0) = 0.5 -> step 0, fraction 0.5
        auto pos3 = calculateMusicalStepPosition(
            1.5, NoteValue::Quarter, NoteModifier::None, 1);
        CHECK(pos3.step == 0);
        CHECK(pos3.stepFraction == Approx(0.5));
    }
}

// =============================================================================
// Edge Cases
// =============================================================================

TEST_CASE("calculateMusicalStepPosition edge cases", "[transport_sync]") {

    SECTION("numSteps <= 0 returns default") {
        auto pos = calculateMusicalStepPosition(
            1.0, NoteValue::Quarter, NoteModifier::None, 0);
        CHECK(pos.step == 0);
        CHECK(pos.stepFraction == 0.0);

        auto pos2 = calculateMusicalStepPosition(
            1.0, NoteValue::Quarter, NoteModifier::None, -1);
        CHECK(pos2.step == 0);
        CHECK(pos2.stepFraction == 0.0);
    }

    SECTION("Large PPQ values don't break") {
        // PPQ at 1000 bars of 4/4 = 4000.0
        auto pos = calculateMusicalStepPosition(
            4000.0, NoteValue::Sixteenth, NoteModifier::None, 16);
        // 16 * 0.25 = 4 beats pattern, fmod(4000, 4) = 0 -> step 0
        CHECK(pos.step == 0);
        CHECK(pos.stepFraction == Approx(0.0));
    }
}

// =============================================================================
// ppqToSamples
// =============================================================================

// A host PPQ that sits on an integer sample must convert back to that sample. Truncating ppq * 60 / bpm * sr (what
// Ruinae's transport position did) returned pos - 1 at 40 of the 704 64-sample block starts of this second, so a
// bar boundary detected from it moved by a sample with the buffer size.
TEST_CASE("ppqToSamples returns the integer sample a PPQ position sits on", "[transport_sync][regression]") {
    size_t misses = 0;
    for (const auto [bpm, sr] : {std::pair{120.0, 44100.0}, std::pair{140.0, 48000.0}, std::pair{97.0, 44100.0},
                                 std::pair{128.0, 48000.0}, std::pair{150.0, 96000.0}}) {
        for (int64_t pos = 0; pos < static_cast<int64_t>(2.0 * sr); pos += 64) {
            const double ppq = static_cast<double>(pos) / sr * (bpm / 60.0);  // what a host reports at pos
            const int64_t got = ppqToSamples(ppq, bpm, sr);
            if (got != pos) {
                ++misses;
                INFO(bpm << " BPM, " << sr << " Hz: pos " << pos << " -> " << got);
                CHECK(got == pos);
            }
        }
    }
    CHECK(misses == 0);
    CHECK(ppqToSamples(-1.0, 120.0, 44100.0) == -22050);  // pre-roll stays negative
    CHECK(ppqToSamples(1.0, 0.0, 44100.0) == 0);          // no tempo: no position
}

// =============================================================================
// samplesToNextBoundary (block-rate audit T2.9, design 2.11)
// =============================================================================

namespace {

/// llround(num / den) for num >= 0, den > 0, in integers: the exact boundary sample, half away from zero.
std::int64_t roundedRatio(std::int64_t num, std::int64_t den) {
    return (2 * num + den) / (2 * den);
}

/// The PPQ a host reports for a block that starts at `sample`.
double hostPpqAt(std::int64_t sample, double fs, double tempo) {
    return static_cast<double>(sample) / fs * tempo / 60.0;
}

constexpr std::int64_t kSixRates[] = {44100, 48000, 88200, 96000, 176400, 192000};

} // namespace

// A bar line is llround of its exact position from ppq 0, never truncated: at 128 BPM / 44.1 kHz a bar is 82687.5
// samples, so every odd bar ends on a half sample (BR-077 / BR-138 truncated it to 82684 through the beat).
TEST_CASE("samplesToNextBoundary_EqualsLlroundOfExactBoundary", "[core][musical-time][transport_sync]") {
    std::size_t misses = 0;
    std::size_t checks = 0;
    for (const std::int64_t tempo : {std::int64_t{128}, std::int64_t{140}}) {
        for (const std::int64_t fs : kSixRates) {
            for (std::int64_t k = 1; k <= 64; ++k) {
                // Bar k of 4/4 sits at k x 4 quarters = k x 240 x fs / tempo samples.
                const std::int64_t edge = roundedRatio(k * 4 * 60 * fs, tempo);
                for (const std::int64_t d : {std::int64_t{0}, std::int64_t{1}, std::int64_t{300}, std::int64_t{511},
                                             std::int64_t{4095}}) {
                    const std::int64_t start = edge - d;
                    const double ppq = hostPpqAt(start, static_cast<double>(fs), static_cast<double>(tempo));
                    const std::int64_t got =
                        samplesToNextBoundary(ppq, 4.0, static_cast<double>(tempo), static_cast<double>(fs));
                    ++checks;
                    if (got != edge - start) {
                        ++misses;
                        INFO(tempo << " BPM, " << fs << " Hz, bar " << k << ", d " << d << ": got " << got);
                        CHECK(got == edge - start);
                    }
                }
            }
        }
    }
    CHECK(checks == 2 * 6 * 64 * 5);
    CHECK(misses == 0);

    // The half-sample bars at 128 BPM / 44.1 kHz: bar 1 at 82687.5 -> 82688, bar 2 at 165375, bar 3 at 248062.5.
    CHECK(roundedRatio(1 * 240 * 44100, 128) == 82688);
    CHECK(samplesToNextBoundary(hostPpqAt(82688 - 300, 44100.0, 128.0), 4.0, 128.0, 44100.0) == 300);
    CHECK(samplesToNextBoundary(hostPpqAt(82688, 44100.0, 128.0), 4.0, 128.0, 44100.0) == 0);
    CHECK(samplesToNextBoundary(hostPpqAt(82689, 44100.0, 128.0), 4.0, 128.0, 44100.0) == 165375 - 82689);
    CHECK(samplesToNextBoundary(hostPpqAt(248063 - 1, 44100.0, 128.0), 4.0, 128.0, 44100.0) == 1);

    // A block that starts exactly on a boundary, or an ulp either side of its PPQ, reads 0.
    for (const double ppq : {8.0, std::nextafter(8.0, 0.0), std::nextafter(8.0, 16.0)}) {
        CHECK(samplesToNextBoundary(ppq, 4.0, 140.0, 48000.0) == 0);
    }
    // Other units: 7/8 bars (3.5 quarters) and 1/16 steps, pre-roll included.
    CHECK(samplesToNextBoundary(0.0, 3.5, 140.0, 48000.0) == 0);
    CHECK(samplesToNextBoundary(hostPpqAt(1, 48000.0, 140.0), 3.5, 140.0, 48000.0) == 72000 - 1);
    CHECK(samplesToNextBoundary(hostPpqAt(-100, 44100.0, 120.0), 0.25, 120.0, 44100.0) == 100);
}

// Every bar line inside a block is found at the same absolute sample however the host cuts the transport, once.
TEST_CASE("samplesToNextBoundary_IsCutInvariant", "[core][musical-time][transport_sync]") {
    auto plans = Krate::TestSupport::standardPartitions();
    plans.push_back({"512", {512}});
    plans.push_back({"2048", {2048}});
    for (const auto [tempo, fs] : {std::pair{std::int64_t{128}, std::int64_t{44100}},
                                   std::pair{std::int64_t{140}, std::int64_t{48000}}}) {
        constexpr std::int64_t kBars = 12;
        const std::int64_t total = roundedRatio(kBars * 240 * fs, tempo) + 1000;
        std::vector<std::int64_t> expected;
        for (std::int64_t k = 0; k <= kBars; ++k) expected.push_back(roundedRatio(k * 240 * fs, tempo));

        for (const auto& plan : plans) {
            std::vector<std::int64_t> found;
            std::int64_t start = 0;
            std::size_t call = 0;
            while (start < total) {
                const auto n = static_cast<std::int64_t>(
                    std::min<std::size_t>(plan.sizes[call++ % plan.sizes.size()], static_cast<std::size_t>(total - start)));
                const std::int64_t offset = samplesToNextBoundary(
                    hostPpqAt(start, static_cast<double>(fs), static_cast<double>(tempo)), 4.0,
                    static_cast<double>(tempo), static_cast<double>(fs));
                if (offset < 0) FAIL("no boundary reported for a playing host at sample " << start);
                if (offset < n) found.push_back(start + offset);
                start += n;
            }
            INFO(tempo << " BPM, " << fs << " Hz, plan " << plan.name);
            CHECK(found == expected);
        }
    }
}

TEST_CASE("samplesToNextBoundary_InvalidInput", "[core][musical-time][transport_sync]") {
    volatile std::uint64_t nanBits = 0x7FF8000000000000ull;
    const double nan = std::bit_cast<double>(static_cast<std::uint64_t>(nanBits));
    volatile std::uint64_t infBits = 0x7FF0000000000000ull;
    const double inf = std::bit_cast<double>(static_cast<std::uint64_t>(infBits));

    CHECK(samplesToNextBoundary(1.0, 4.0, 0.0, 44100.0) == -1);
    CHECK(samplesToNextBoundary(1.0, 4.0, -120.0, 44100.0) == -1);
    CHECK(samplesToNextBoundary(1.0, 4.0, nan, 44100.0) == -1);
    CHECK(samplesToNextBoundary(1.0, 4.0, inf, 44100.0) == -1);
    CHECK(samplesToNextBoundary(1.0, 4.0, 120.0, 0.0) == -1);
    CHECK(samplesToNextBoundary(1.0, 4.0, 120.0, nan) == -1);
    CHECK(samplesToNextBoundary(1.0, 0.0, 120.0, 44100.0) == -1);
    CHECK(samplesToNextBoundary(1.0, -4.0, 120.0, 44100.0) == -1);
    CHECK(samplesToNextBoundary(1.0, nan, 120.0, 44100.0) == -1);
    CHECK(samplesToNextBoundary(nan, 4.0, 120.0, 44100.0) == -1);
    CHECK(samplesToNextBoundary(1.0, 4.0, 120.0, 44100.0) == 66150);  // and a valid call is not -1
}

}} // namespace KRATE_UNITY_ID
