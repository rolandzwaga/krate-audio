// ==============================================================================
// Layer 1: Primitives
// held_note_buffer_test.cpp - Tests for HeldNoteBuffer & NoteSelector
// ==============================================================================
// Constitution Principle VIII: Testing Discipline
// ==============================================================================

#include <catch2/catch_all.hpp>

#include <krate/dsp/primitives/held_note_buffer.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::DSP::HeldNoteBuffer;
using Krate::DSP::HeldNote;
using Krate::DSP::NoteSelector;
using Krate::DSP::ArpMode;
using Krate::DSP::OctaveMode;
using Krate::DSP::ArpNoteResult;
using Krate::DSP::ScaleType;
using Krate::DSP::ScaleHarmonizer;
using Krate::DSP::kMarkovMatrixDim;
using Krate::DSP::kMarkovMatrixSize;

// =============================================================================
// HeldNoteBuffer Tests (User Story 1)
// =============================================================================

TEST_CASE("HeldNoteBuffer - noteOn adds notes", "[held_note_buffer]") {
    HeldNoteBuffer buffer;

    buffer.noteOn(60, 100);  // C3
    buffer.noteOn(64, 90);   // E3
    buffer.noteOn(67, 80);   // G3

    // Verify size
    REQUIRE(buffer.size() == 3);
    REQUIRE_FALSE(buffer.empty());

    // Verify byPitch() returns ascending order
    auto pitched = buffer.byPitch();
    REQUIRE(pitched.size() == 3);
    REQUIRE(pitched[0].note == 60);
    REQUIRE(pitched[1].note == 64);
    REQUIRE(pitched[2].note == 67);

    // Verify velocities are correct
    REQUIRE(pitched[0].velocity == 100);
    REQUIRE(pitched[1].velocity == 90);
    REQUIRE(pitched[2].velocity == 80);

    // Verify byInsertOrder() returns chronological order
    auto ordered = buffer.byInsertOrder();
    REQUIRE(ordered.size() == 3);
    REQUIRE(ordered[0].note == 60);
    REQUIRE(ordered[1].note == 64);
    REQUIRE(ordered[2].note == 67);

    // Verify insertion order counters are monotonically increasing
    REQUIRE(ordered[0].insertOrder < ordered[1].insertOrder);
    REQUIRE(ordered[1].insertOrder < ordered[2].insertOrder);
}

TEST_CASE("HeldNoteBuffer - noteOff removes notes", "[held_note_buffer]") {
    HeldNoteBuffer buffer;

    buffer.noteOn(60, 100);
    buffer.noteOn(64, 90);
    buffer.noteOn(67, 80);

    // Remove the middle note
    buffer.noteOff(64);

    // Verify size decrements
    REQUIRE(buffer.size() == 2);

    // Verify byPitch() excludes removed note, order preserved
    auto pitched = buffer.byPitch();
    REQUIRE(pitched.size() == 2);
    REQUIRE(pitched[0].note == 60);
    REQUIRE(pitched[1].note == 67);

    // Verify byInsertOrder() excludes removed note, relative order preserved
    auto ordered = buffer.byInsertOrder();
    REQUIRE(ordered.size() == 2);
    REQUIRE(ordered[0].note == 60);
    REQUIRE(ordered[1].note == 67);

    // Verify remaining insertion order is still monotonically increasing
    REQUIRE(ordered[0].insertOrder < ordered[1].insertOrder);
}

TEST_CASE("HeldNoteBuffer - noteOn updates existing velocity", "[held_note_buffer]") {
    HeldNoteBuffer buffer;

    buffer.noteOn(60, 100);

    // Send duplicate noteOn with different velocity
    buffer.noteOn(60, 120);

    // Size stays 1 -- no duplicate
    REQUIRE(buffer.size() == 1);

    // Velocity is updated
    auto pitched = buffer.byPitch();
    REQUIRE(pitched[0].note == 60);
    REQUIRE(pitched[0].velocity == 120);

    auto ordered = buffer.byInsertOrder();
    REQUIRE(ordered[0].note == 60);
    REQUIRE(ordered[0].velocity == 120);
}

TEST_CASE("HeldNoteBuffer - capacity limit 32 notes", "[held_note_buffer]") {
    HeldNoteBuffer buffer;

    // Fill buffer to capacity
    for (uint8_t i = 0; i < 32; ++i) {
        buffer.noteOn(i, static_cast<uint8_t>(100));
    }
    REQUIRE(buffer.size() == 32);

    // Attempt to add a 33rd note (new pitch)
    buffer.noteOn(99, 100);

    // Size remains 32
    REQUIRE(buffer.size() == 32);

    // Verify all original 32 notes are still intact
    auto pitched = buffer.byPitch();
    REQUIRE(pitched.size() == 32);
    for (uint8_t i = 0; i < 32; ++i) {
        REQUIRE(pitched[i].note == i);
        REQUIRE(pitched[i].velocity == 100);
    }
}

TEST_CASE("HeldNoteBuffer - noteOff unknown note ignored", "[held_note_buffer]") {
    HeldNoteBuffer buffer;

    // noteOff on empty buffer -- no crash
    buffer.noteOff(99);
    REQUIRE(buffer.size() == 0);
    REQUIRE(buffer.empty());

    // Add a note, then noteOff a different pitch
    buffer.noteOn(60, 100);
    buffer.noteOff(64);
    REQUIRE(buffer.size() == 1);

    // Original note is still there
    auto pitched = buffer.byPitch();
    REQUIRE(pitched[0].note == 60);
}

TEST_CASE("HeldNoteBuffer - clear resets all state", "[held_note_buffer]") {
    HeldNoteBuffer buffer;

    buffer.noteOn(60, 100);
    buffer.noteOn(64, 90);
    buffer.noteOn(67, 80);

    buffer.clear();

    REQUIRE(buffer.empty());
    REQUIRE(buffer.size() == 0);
    REQUIRE(buffer.byPitch().empty());
    REQUIRE(buffer.byInsertOrder().empty());

    // Subsequent noteOn gets insertOrder == 0 (counter reset)
    buffer.noteOn(72, 110);
    auto ordered = buffer.byInsertOrder();
    REQUIRE(ordered.size() == 1);
    REQUIRE(ordered[0].insertOrder == 0);
}

TEST_CASE("HeldNoteBuffer - stress test 1000 operations", "[held_note_buffer]") {
    HeldNoteBuffer buffer;

    // 1000 rapid interleaved noteOn/noteOff operations
    // Pitches cycle through [0-31]
    for (int i = 0; i < 1000; ++i) {
        auto pitch = static_cast<uint8_t>(i % 32);
        if (i % 3 == 0) {
            buffer.noteOff(pitch);
        } else {
            buffer.noteOn(pitch, static_cast<uint8_t>((i % 127) + 1));
        }

        // After every operation, verify buffer integrity
        REQUIRE(buffer.size() <= 32);

        auto pitched = buffer.byPitch();
        auto ordered = buffer.byInsertOrder();

        // Both views must have the same size
        REQUIRE(pitched.size() == buffer.size());
        REQUIRE(ordered.size() == buffer.size());

        // Collect pitches from both views into sorted sets
        std::set<uint8_t> pitchSet;
        std::set<uint8_t> orderSet;
        for (size_t j = 0; j < buffer.size(); ++j) {
            pitchSet.insert(pitched[j].note);
            orderSet.insert(ordered[j].note);
        }

        // Both views contain exactly the same set of note pitches
        REQUIRE(pitchSet == orderSet);

        // Verify pitch-sorted view is actually sorted ascending
        for (size_t j = 1; j < pitched.size(); ++j) {
            REQUIRE(pitched[j - 1].note < pitched[j].note);
        }
    }
}

// =============================================================================
// NoteSelector Directional Mode Tests (User Story 2)
// =============================================================================

TEST_CASE("NoteSelector - Up mode cycles ascending", "[note_selector_directional]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Up);
    selector.setOctaveRange(1);

    // Call advance() 6 times, verify sequence is 60, 64, 67, 60, 64, 67
    std::array<uint8_t, 6> expected = {60, 64, 67, 60, 64, 67};
    for (size_t i = 0; i < 6; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - Down mode cycles descending", "[note_selector_directional]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);
    held.noteOn(64, 90);
    held.noteOn(67, 80);

    NoteSelector selector;
    selector.setMode(ArpMode::Down);
    selector.setOctaveRange(1);

    // Call advance() 6 times, verify sequence is 67, 64, 60, 67, 64, 60
    std::array<uint8_t, 6> expected = {67, 64, 60, 67, 64, 60};
    for (size_t i = 0; i < 6; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - UpDown mode no endpoint repeat", "[note_selector_directional]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);
    held.noteOn(64, 90);
    held.noteOn(67, 80);

    NoteSelector selector;
    selector.setMode(ArpMode::UpDown);
    selector.setOctaveRange(1);

    // Call advance() 8 times, verify: 60, 64, 67, 64, 60, 64, 67, 64
    std::array<uint8_t, 8> expected = {60, 64, 67, 64, 60, 64, 67, 64};
    for (size_t i = 0; i < 8; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - DownUp mode no endpoint repeat", "[note_selector_directional]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);
    held.noteOn(64, 90);
    held.noteOn(67, 80);

    NoteSelector selector;
    selector.setMode(ArpMode::DownUp);
    selector.setOctaveRange(1);

    // Call advance() 8 times, verify: 67, 64, 60, 64, 67, 64, 60, 64
    std::array<uint8_t, 8> expected = {67, 64, 60, 64, 67, 64, 60, 64};
    for (size_t i = 0; i < 8; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - UpDown edge cases 1 and 2 notes", "[note_selector_directional]") {
    SECTION("single note always returns 60") {
        HeldNoteBuffer held;
        held.noteOn(60, 100);

        NoteSelector selector;
        selector.setMode(ArpMode::UpDown);
        selector.setOctaveRange(1);

        for (int i = 0; i < 6; ++i) {
            auto result = selector.advance(held);
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == 60);
        }
    }

    SECTION("two notes gives simple alternation") {
        HeldNoteBuffer held;
        held.noteOn(60, 100);
        held.noteOn(67, 80);

        NoteSelector selector;
        selector.setMode(ArpMode::UpDown);
        selector.setOctaveRange(1);

        // 2-note UpDown: 60, 67, 60, 67
        std::array<uint8_t, 4> expected = {60, 67, 60, 67};
        for (size_t i = 0; i < 4; ++i) {
            auto result = selector.advance(held);
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == expected[i]);
        }
    }
}

// =============================================================================
// NoteSelector Converge/Diverge Mode Tests (User Story 3)
// =============================================================================

TEST_CASE("NoteSelector - Converge mode even count", "[note_selector_converge_diverge]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(62, 90);   // D3
    held.noteOn(64, 80);   // E3
    held.noteOn(67, 70);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Converge);
    selector.setOctaveRange(1);

    // Converge: lowest, highest, second-lowest, second-highest
    // Expected: 60, 67, 62, 64
    std::array<uint8_t, 4> expected = {60, 67, 62, 64};
    for (size_t i = 0; i < 4; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - Converge mode odd count", "[note_selector_converge_diverge]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(62, 90);   // D3
    held.noteOn(64, 80);   // E3

    NoteSelector selector;
    selector.setMode(ArpMode::Converge);
    selector.setOctaveRange(1);

    // Converge with 3 notes: lowest, highest, middle
    // Expected: 60, 64, 62
    std::array<uint8_t, 3> expected = {60, 64, 62};
    for (size_t i = 0; i < 3; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - Converge mode pure wrap", "[note_selector_converge_diverge]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(62, 90);   // D3
    held.noteOn(64, 80);   // E3
    held.noteOn(67, 70);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Converge);
    selector.setOctaveRange(1);

    // Two full cycles: 60, 67, 62, 64, 60, 67, 62, 64
    std::array<uint8_t, 8> expected = {60, 67, 62, 64, 60, 67, 62, 64};
    for (size_t i = 0; i < 8; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - Diverge mode even count", "[note_selector_converge_diverge]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(62, 90);   // D3
    held.noteOn(64, 80);   // E3
    held.noteOn(67, 70);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Diverge);
    selector.setOctaveRange(1);

    // Diverge with 4 notes (even): two center notes first, then expanding outward
    // Pitch-sorted: [60, 62, 64, 67], center = index 2, so center-1=1, center=2
    // Expected: 62, 64, 60, 67
    std::array<uint8_t, 4> expected = {62, 64, 60, 67};
    for (size_t i = 0; i < 4; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - Diverge mode odd count", "[note_selector_converge_diverge]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(62, 90);   // D3
    held.noteOn(64, 80);   // E3

    NoteSelector selector;
    selector.setMode(ArpMode::Diverge);
    selector.setOctaveRange(1);

    // Diverge with 3 notes (odd): center, then expanding outward
    // Pitch-sorted: [60, 62, 64], center = index 1
    // Expected: 62, 60, 64
    std::array<uint8_t, 3> expected = {62, 60, 64};
    for (size_t i = 0; i < 3; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

// =============================================================================
// NoteSelector Random/Walk Mode Tests (User Story 4)
// =============================================================================

TEST_CASE("NoteSelector - Random mode distribution", "[note_selector_random_walk]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector(42);  // Fixed seed for determinism
    selector.setMode(ArpMode::Random);
    selector.setOctaveRange(1);

    // Call advance() 3000 times, count selections per note
    std::array<int, 3> counts = {0, 0, 0};
    const std::array<uint8_t, 3> noteValues = {60, 64, 67};

    for (int i = 0; i < 3000; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);

        // Find which note was selected
        bool found = false;
        for (size_t n = 0; n < 3; ++n) {
            if (result.notes[0] == noteValues[n]) {
                counts[n]++;
                found = true;
                break;
            }
        }
        REQUIRE(found);  // Must be one of the held notes
    }

    // SC-005: Each count should be within 10% of 1000 (expected 33.3%)
    // 10% of 1000 = 100, so each count should be in [900, 1100]
    for (size_t n = 0; n < 3; ++n) {
        INFO("Note " << static_cast<int>(noteValues[n]) << " selected " << counts[n] << " times");
        REQUIRE(counts[n] >= 900);
        REQUIRE(counts[n] <= 1100);
    }
}

TEST_CASE("NoteSelector - Walk mode bounds", "[note_selector_random_walk]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3
    held.noteOn(71, 70);   // B3

    NoteSelector selector(42);  // Fixed seed
    selector.setMode(ArpMode::Walk);
    selector.setOctaveRange(1);

    // SC-006: Call advance() 1000 times, verify every returned note
    // is within [0, 3] index range (i.e., is one of the held notes)
    const std::set<uint8_t> validNotes = {60, 64, 67, 71};

    for (int i = 0; i < 1000; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        INFO("Iteration " << i << ": note = " << static_cast<int>(result.notes[0]));
        REQUIRE(validNotes.count(result.notes[0]) == 1);
    }
}

TEST_CASE("NoteSelector - Walk mode step size always 1", "[note_selector_random_walk]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector(42);  // Fixed seed
    selector.setMode(ArpMode::Walk);
    selector.setOctaveRange(1);

    // Collect 100 results
    const auto pitched = held.byPitch();
    std::vector<size_t> indices;
    indices.reserve(100);

    for (int i = 0; i < 100; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);

        // Find the index of the returned note in byPitch()
        size_t noteIdx = 0;
        for (size_t p = 0; p < pitched.size(); ++p) {
            if (pitched[p].note == result.notes[0]) {
                noteIdx = p;
                break;
            }
        }
        indices.push_back(noteIdx);
    }

    // Verify successive note index differences are 0 or 1 (never >= 2)
    // Difference of 0 can occur from boundary clamping (-1 at index 0 or +1 at max index)
    for (size_t i = 1; i < indices.size(); ++i) {
        size_t diff = (indices[i] > indices[i - 1])
                          ? (indices[i] - indices[i - 1])
                          : (indices[i - 1] - indices[i]);
        INFO("Step " << i << ": index " << indices[i - 1] << " -> " << indices[i]
                     << " (diff = " << diff << ")");
        REQUIRE(diff <= 1);
    }
}

// =============================================================================
// NoteSelector AsPlayed/Chord Mode Tests (User Story 5)
// =============================================================================

TEST_CASE("NoteSelector - AsPlayed mode insertion order", "[note_selector_asplayed_chord]") {
    HeldNoteBuffer held;
    // Press notes in non-pitch order: G3, C3, E3
    held.noteOn(67, 80);   // G3 first
    held.noteOn(60, 100);  // C3 second
    held.noteOn(64, 90);   // E3 third

    NoteSelector selector;
    selector.setMode(ArpMode::AsPlayed);
    selector.setOctaveRange(1);

    // Call advance() 3 times, verify sequence is 67, 60, 64 (insertion order, not pitch order)
    std::array<uint8_t, 3> expected = {67, 60, 64};
    for (size_t i = 0; i < 3; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }

    // Verify wrapping: next 3 should repeat
    for (size_t i = 0; i < 3; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - Chord mode returns all notes", "[note_selector_asplayed_chord]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Chord);
    selector.setOctaveRange(1);

    auto result = selector.advance(held);

    // FR-020: Chord mode returns all notes simultaneously
    REQUIRE(result.count == 3);

    // Notes should be from byPitch() -- verify pitches 60, 64, 67 are present
    REQUIRE(result.notes[0] == 60);
    REQUIRE(result.notes[1] == 64);
    REQUIRE(result.notes[2] == 67);

    // FR-024: Velocities must be correctly populated
    REQUIRE(result.velocities[0] == 100);
    REQUIRE(result.velocities[1] == 90);
    REQUIRE(result.velocities[2] == 80);
}

TEST_CASE("NoteSelector - Chord mode ignores octave range", "[note_selector_asplayed_chord]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3

    NoteSelector selector;
    selector.setMode(ArpMode::Chord);
    selector.setOctaveRange(4);  // FR-020: Chord ignores octave range

    auto result = selector.advance(held);

    // Should still return exactly 2 notes at original pitch, no transposition
    REQUIRE(result.count == 2);
    REQUIRE(result.notes[0] == 60);
    REQUIRE(result.notes[1] == 64);
}

TEST_CASE("NoteSelector - Chord mode repeatable", "[note_selector_asplayed_chord]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Chord);
    selector.setOctaveRange(1);

    // Call advance() 5 times, verify all 5 results have count == 3 with same pitches
    for (int i = 0; i < 5; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 3);
        REQUIRE(result.notes[0] == 60);
        REQUIRE(result.notes[1] == 64);
        REQUIRE(result.notes[2] == 67);
    }
}

// =============================================================================
// NoteSelector Octave Mode Tests (User Story 6)
// =============================================================================

TEST_CASE("NoteSelector - Sequential octave mode", "[note_selector_octave]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3

    NoteSelector selector;
    selector.setMode(ArpMode::Up);
    selector.setOctaveRange(3);
    selector.setOctaveMode(OctaveMode::Sequential);

    // Sequential: full pattern at octave 0, then octave +1, then octave +2
    // Expected: 60, 64, 72, 76, 84, 88
    std::array<uint8_t, 6> expected = {60, 64, 72, 76, 84, 88};
    for (size_t i = 0; i < 6; ++i) {
        auto result = selector.advance(held);
        INFO("Step " << i << ": expected " << static_cast<int>(expected[i])
                     << ", got " << static_cast<int>(result.notes[0]));
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - Interleaved octave mode", "[note_selector_octave]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3

    NoteSelector selector;
    selector.setMode(ArpMode::Up);
    selector.setOctaveRange(3);
    selector.setOctaveMode(OctaveMode::Interleaved);

    // Interleaved: each note at all octave transpositions before next note
    // Expected: 60, 72, 84, 64, 76, 88
    std::array<uint8_t, 6> expected = {60, 72, 84, 64, 76, 88};
    for (size_t i = 0; i < 6; ++i) {
        auto result = selector.advance(held);
        INFO("Step " << i << ": expected " << static_cast<int>(expected[i])
                     << ", got " << static_cast<int>(result.notes[0]));
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - octave range 1 no transposition", "[note_selector_octave]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Up);
    selector.setOctaveRange(1);  // Default -- no transposition
    selector.setOctaveMode(OctaveMode::Sequential);

    // With octave range 1, all returned notes should be in [60, 64, 67] with no +12 offset
    std::array<uint8_t, 6> expected = {60, 64, 67, 60, 64, 67};
    for (size_t i = 0; i < 6; ++i) {
        auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - Down mode octave range 2 sequential", "[note_selector_octave]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Down);
    selector.setOctaveRange(2);
    selector.setOctaveMode(OctaveMode::Sequential);

    // Down mode with Sequential octave range 2:
    // Descending through upper octave first (octave 1), then lower (octave 0)
    // Upper octave: 67+12=79, 64+12=76, 60+12=72
    // Lower octave: 67, 64, 60
    // Expected: 79, 76, 72, 67, 64, 60
    std::array<uint8_t, 6> expected = {79, 76, 72, 67, 64, 60};
    for (size_t i = 0; i < 6; ++i) {
        auto result = selector.advance(held);
        INFO("Step " << i << ": expected " << static_cast<int>(expected[i])
                     << ", got " << static_cast<int>(result.notes[0]));
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

TEST_CASE("NoteSelector - MIDI note clamped to 127", "[note_selector_octave]") {
    HeldNoteBuffer held;
    held.noteOn(120, 100);

    NoteSelector selector;
    selector.setMode(ArpMode::Up);
    selector.setOctaveRange(4);
    selector.setOctaveMode(OctaveMode::Sequential);

    // FR-028: Note 120, range 4:
    // octave 0: 120
    // octave 1: min(127, 120+12) = 127
    // octave 2: min(127, 120+24) = 127
    // octave 3: min(127, 120+36) = 127
    // Expected: 120, 127, 127, 127
    std::array<uint8_t, 4> expected = {120, 127, 127, 127};
    for (size_t i = 0; i < 4; ++i) {
        auto result = selector.advance(held);
        INFO("Step " << i << ": expected " << static_cast<int>(expected[i])
                     << ", got " << static_cast<int>(result.notes[0]));
        REQUIRE(result.count == 1);
        REQUIRE(result.notes[0] == expected[i]);
    }
}

// Gradus audit GRA-016: the octave the pattern was in stayed when the range no longer held it. The rest of the pass then
// played outside the range (in Down below the held notes), and one key in UpDown / DownUp stayed there for ever.
TEST_CASE("NoteSelector - lowering the octave range takes effect on the next note", "[note_selector_octave]") {
    constexpr std::array<uint8_t, 4> kKeys = {36, 40, 43, 47};

    struct ModeCase {
        ArpMode mode;
        const char* name;
        int sequentialSteps;  // into the third octave pass
    };
    constexpr std::array<ModeCase, 7> kModes = {{{ArpMode::Up, "Up", 9},
                                                 {ArpMode::Down, "Down", 9},
                                                 {ArpMode::UpDown, "UpDown", 13},
                                                 {ArpMode::DownUp, "DownUp", 13},
                                                 {ArpMode::Converge, "Converge", 9},
                                                 {ArpMode::Diverge, "Diverge", 9},
                                                 {ArpMode::AsPlayed, "AsPlayed", 9}}};

    SECTION("four held notes, every ordered mode") {
        for (const auto& c : kModes) {
            for (const auto octaveMode : {OctaveMode::Sequential, OctaveMode::Interleaved}) {
                for (const int newRange : {1, 2}) {
                    INFO(c.name << (octaveMode == OctaveMode::Sequential ? ", Sequential" : ", Interleaved")
                                << ", range 4 to " << newRange);
                    HeldNoteBuffer held;
                    for (const uint8_t key : kKeys) held.noteOn(key, 100);
                    NoteSelector selector;
                    selector.setMode(c.mode);
                    selector.setOctaveRange(4);
                    selector.setOctaveMode(octaveMode);
                    const int steps = octaveMode == OctaveMode::Sequential ? c.sequentialSteps : 2;
                    for (int i = 0; i < steps; ++i) REQUIRE(selector.advance(held).count == 1);
                    {
                        NoteSelector unchanged = selector;  // the pattern is above the held notes now
                        REQUIRE(unchanged.advance(held).notes[0] > kKeys.back());
                    }

                    selector.setOctaveRange(newRange);
                    std::vector<int> played;
                    bool allInRange = true;
                    for (int i = 0; i < 12; ++i) {
                        const auto result = selector.advance(held);
                        REQUIRE(result.count == 1);
                        const int note = result.notes[0];
                        played.push_back(note);
                        allInRange = allInRange && std::ranges::any_of(kKeys, [&](uint8_t key) {
                            return note == key || (newRange == 2 && note == key + 12);
                        });
                    }
                    CAPTURE(played);
                    CHECK(allInRange);
                }
            }
        }
    }

    SECTION("the position in the pattern stays") {
        HeldNoteBuffer held;
        for (const uint8_t key : kKeys) held.noteOn(key, 100);
        NoteSelector selector;
        selector.setMode(ArpMode::Up);
        selector.setOctaveRange(4);
        for (int i = 0; i < 9; ++i) REQUIRE(selector.advance(held).count == 1);  // the last one was key 1, two octaves up
        selector.setOctaveRange(1);
        std::vector<int> played;
        for (int i = 0; i < 4; ++i) played.push_back(selector.advance(held).notes[0]);
        CHECK(played == std::vector<int>{40, 43, 47, 36});
    }

    SECTION("low keys in Down") {
        HeldNoteBuffer held;
        for (const uint8_t key : {uint8_t{24}, uint8_t{28}, uint8_t{31}}) held.noteOn(key, 100);
        NoteSelector selector;
        selector.setMode(ArpMode::Down);
        selector.setOctaveRange(4);
        for (int i = 0; i < 9; ++i) REQUIRE(selector.advance(held).count == 1);  // the lowest octave is next
        selector.setOctaveRange(1);
        std::vector<int> played;
        for (int i = 0; i < 6; ++i) played.push_back(selector.advance(held).notes[0]);
        CHECK(played == std::vector<int>{31, 28, 24, 31, 28, 24});
    }

    SECTION("one key in UpDown and DownUp") {
        for (const auto mode : {ArpMode::UpDown, ArpMode::DownUp}) {
            INFO((mode == ArpMode::UpDown ? "UpDown" : "DownUp"));
            HeldNoteBuffer held;
            held.noteOn(60, 100);
            NoteSelector selector;
            selector.setMode(mode);
            selector.setOctaveRange(3);
            REQUIRE(selector.advance(held).notes[0] == 60);
            REQUIRE(selector.advance(held).notes[0] == 72);
            selector.setOctaveRange(1);
            std::vector<int> played;
            for (int i = 0; i < 20; ++i) played.push_back(selector.advance(held).notes[0]);
            CHECK(played == std::vector<int>(20, 60));
        }
    }
}

// =============================================================================
// NoteSelector Reset Tests (User Story 7 -- FR-025)
// =============================================================================

TEST_CASE("NoteSelector - reset returns Up to start", "[note_selector_reset]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Up);
    selector.setOctaveRange(1);

    // Advance to index 2 (at G3=67)
    auto r0 = selector.advance(held);
    REQUIRE(r0.notes[0] == 60);
    auto r1 = selector.advance(held);
    REQUIRE(r1.notes[0] == 64);
    auto r2 = selector.advance(held);
    REQUIRE(r2.notes[0] == 67);

    // Now noteIndex_ has wrapped to 0, but let's advance once more to be at index 1
    // Actually, after 3 advances in Up mode with 3 notes, noteIndex_ wraps to 0.
    // Let's advance 2 more to be at index 2 again.
    auto r3 = selector.advance(held);
    REQUIRE(r3.notes[0] == 60);
    auto r4 = selector.advance(held);
    REQUIRE(r4.notes[0] == 64);

    // Now we are past the start. Call reset().
    selector.reset();

    // Next advance() should return 60 (start of ascending pattern)
    auto result = selector.advance(held);
    REQUIRE(result.count == 1);
    REQUIRE(result.notes[0] == 60);
}

TEST_CASE("NoteSelector - reset restores UpDown direction", "[note_selector_reset]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::UpDown);
    selector.setOctaveRange(1);

    // UpDown with 3 notes: 60, 64, 67, 64, 60, 64, 67, 64, ...
    // Advance 3 times to reach the descending phase
    auto r0 = selector.advance(held);
    REQUIRE(r0.notes[0] == 60);  // pos=0, ascending
    auto r1 = selector.advance(held);
    REQUIRE(r1.notes[0] == 64);  // pos=1, ascending
    auto r2 = selector.advance(held);
    REQUIRE(r2.notes[0] == 67);  // pos=2, at top
    auto r3 = selector.advance(held);
    REQUIRE(r3.notes[0] == 64);  // pos=3, descending

    // We are now in the descending phase. Call reset().
    selector.reset();

    // Next advance() should return 60 (ascending direction restored, start of pattern)
    auto result = selector.advance(held);
    REQUIRE(result.count == 1);
    REQUIRE(result.notes[0] == 60);
}

TEST_CASE("NoteSelector - reset restores Walk to index 0", "[note_selector_reset]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector(42);  // Fixed seed
    selector.setMode(ArpMode::Walk);
    selector.setOctaveRange(1);

    // Advance walk several times to move away from index 0
    for (int i = 0; i < 20; ++i) {
        (void)selector.advance(held);
    }

    // Call reset()
    selector.reset();

    // After reset, walkIndex_ is 0, so the walk step (-1 or +1) is applied from 0.
    // If step is -1, clamped to 0, so note at index 0 = 60.
    // If step is +1, walkIndex becomes 1, so note at index 1 = 64.
    // Either way, the note should be 60 (index 0, clamped) or 64 (index 1).
    // The key point is that it starts from index 0, not wherever walk had wandered.
    auto result = selector.advance(held);
    REQUIRE(result.count == 1);
    // Walk starts at walkIndex_=0, applies +/-1 step, clamps.
    // Result must be note at index 0 or index 1 (i.e., 60 or 64)
    bool isAtStartRegion = (result.notes[0] == 60 || result.notes[0] == 64);
    INFO("After reset, Walk returned note " << static_cast<int>(result.notes[0])
         << " (expected 60 or 64, starting from walkIndex_=0)");
    REQUIRE(isAtStartRegion);
}

TEST_CASE("NoteSelector - reset resets octave offset", "[note_selector_reset]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3

    NoteSelector selector;
    selector.setMode(ArpMode::Up);
    selector.setOctaveRange(2);
    selector.setOctaveMode(OctaveMode::Sequential);

    // Sequential Up with octave range 2 and 2 notes:
    // 60, 64 (octave 0), 72, 76 (octave 1), 60, 64, ...
    // Advance until we are in octave 1
    auto r0 = selector.advance(held);
    REQUIRE(r0.notes[0] == 60);  // octave 0
    auto r1 = selector.advance(held);
    REQUIRE(r1.notes[0] == 64);  // octave 0
    auto r2 = selector.advance(held);
    REQUIRE(r2.notes[0] == 72);  // octave 1 (60 + 12)

    // Now octaveOffset_ == 1. Call reset().
    selector.reset();

    // Next advance() should return 60 (octave 0, no transposition)
    auto result = selector.advance(held);
    REQUIRE(result.count == 1);
    REQUIRE(result.notes[0] == 60);
}

// =============================================================================
// NoteSelector Edge Case Tests (Phase 10 -- FR-024 through FR-027, FR-029)
// =============================================================================

TEST_CASE("NoteSelector - empty buffer returns count 0 all modes", "[note_selector_edge_cases]") {
    HeldNoteBuffer emptyBuffer;  // No notes added

    // FR-026: advance() with empty buffer must return count==0 for ALL 10 ArpMode values
    const std::array<ArpMode, 10> allModes = {
        ArpMode::Up,
        ArpMode::Down,
        ArpMode::UpDown,
        ArpMode::DownUp,
        ArpMode::Converge,
        ArpMode::Diverge,
        ArpMode::Random,
        ArpMode::Walk,
        ArpMode::AsPlayed,
        ArpMode::Chord
    };

    for (size_t m = 0; m < allModes.size(); ++m) {
        NoteSelector selector(42);
        selector.setMode(allModes[m]);
        auto result = selector.advance(emptyBuffer);
        INFO("Mode index " << m << ": expected count=0, got count=" << result.count);
        REQUIRE(result.count == 0);
    }
}

TEST_CASE("NoteSelector - index clamped on buffer shrink", "[note_selector_edge_cases]") {
    // FR-027: When notes are removed mid-pattern, index is clamped to min(index, newSize-1)
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3
    held.noteOn(64, 90);   // E3
    held.noteOn(67, 80);   // G3

    NoteSelector selector;
    selector.setMode(ArpMode::Up);
    selector.setOctaveRange(1);

    // Advance to index 2 (at G3=67)
    auto r0 = selector.advance(held);
    REQUIRE(r0.notes[0] == 60);
    auto r1 = selector.advance(held);
    REQUIRE(r1.notes[0] == 64);
    auto r2 = selector.advance(held);
    REQUIRE(r2.notes[0] == 67);

    // Now noteIndex_ has wrapped to 0. Advance once more to reach index 1.
    // Actually after 3 advances noteIndex_ wrapped to 0. Advance 2 more to reach index 2.
    auto r3 = selector.advance(held);
    REQUIRE(r3.notes[0] == 60);  // index 0
    auto r4 = selector.advance(held);
    REQUIRE(r4.notes[0] == 64);  // index 1, noteIndex_ will be 2 after this

    // noteIndex_ is now 2 (about to read G3). Remove G3 to shrink buffer to 2 notes.
    held.noteOff(67);
    REQUIRE(held.size() == 2);

    // Next advance() must return a valid note from [60, 64], not crash or go OOB
    auto result = selector.advance(held);
    REQUIRE(result.count == 1);
    bool validNote = (result.notes[0] == 60 || result.notes[0] == 64);
    INFO("After shrink, got note " << static_cast<int>(result.notes[0])
         << " (expected 60 or 64)");
    REQUIRE(validNote);
}

TEST_CASE("NoteSelector - single note all modes", "[note_selector_edge_cases]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // Single note C3

    const std::array<ArpMode, 10> allModes = {
        ArpMode::Up,
        ArpMode::Down,
        ArpMode::UpDown,
        ArpMode::DownUp,
        ArpMode::Converge,
        ArpMode::Diverge,
        ArpMode::Random,
        ArpMode::Walk,
        ArpMode::AsPlayed,
        ArpMode::Chord
    };

    for (size_t m = 0; m < allModes.size(); ++m) {
        NoteSelector selector(42);
        selector.setMode(allModes[m]);
        selector.setOctaveRange(1);

        if (allModes[m] == ArpMode::Chord) {
            // Chord: count == 1, note is 60
            auto result = selector.advance(held);
            INFO("Chord mode: expected count=1, note=60");
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == 60);
        } else {
            // All other modes: advance() 10 times must always return note 60
            for (int i = 0; i < 10; ++i) {
                auto result = selector.advance(held);
                INFO("Mode " << m << ", step " << i
                     << ": expected count=1 note=60, got count="
                     << result.count << " note=" << static_cast<int>(result.notes[0]));
                REQUIRE(result.count == 1);
                REQUIRE(result.notes[0] == 60);
            }
        }
    }
}

TEST_CASE("NoteSelector - all modes with 2 notes", "[note_selector_edge_cases]") {
    // SC-001: Test all 10 modes with exactly 2 notes [60, 67]
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C3 (added first -- insertion order 0)
    held.noteOn(67, 80);   // G3 (added second -- insertion order 1)

    SECTION("Up: 60, 67, 60, 67, 60, 67") {
        NoteSelector selector;
        selector.setMode(ArpMode::Up);
        selector.setOctaveRange(1);

        std::array<uint8_t, 6> expected = {60, 67, 60, 67, 60, 67};
        for (size_t i = 0; i < 6; ++i) {
            auto result = selector.advance(held);
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == expected[i]);
        }
    }

    SECTION("Down: 67, 60, 67, 60, 67, 60") {
        NoteSelector selector;
        selector.setMode(ArpMode::Down);
        selector.setOctaveRange(1);

        std::array<uint8_t, 6> expected = {67, 60, 67, 60, 67, 60};
        for (size_t i = 0; i < 6; ++i) {
            auto result = selector.advance(held);
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == expected[i]);
        }
    }

    SECTION("UpDown: 60, 67, 60, 67, 60, 67 (2-note ping-pong)") {
        NoteSelector selector;
        selector.setMode(ArpMode::UpDown);
        selector.setOctaveRange(1);

        std::array<uint8_t, 6> expected = {60, 67, 60, 67, 60, 67};
        for (size_t i = 0; i < 6; ++i) {
            auto result = selector.advance(held);
            INFO("UpDown step " << i << ": expected " << static_cast<int>(expected[i])
                 << ", got " << static_cast<int>(result.notes[0]));
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == expected[i]);
        }
    }

    SECTION("DownUp: 67, 60, 67, 60, 67, 60 (2-note ping-pong)") {
        NoteSelector selector;
        selector.setMode(ArpMode::DownUp);
        selector.setOctaveRange(1);

        std::array<uint8_t, 6> expected = {67, 60, 67, 60, 67, 60};
        for (size_t i = 0; i < 6; ++i) {
            auto result = selector.advance(held);
            INFO("DownUp step " << i << ": expected " << static_cast<int>(expected[i])
                 << ", got " << static_cast<int>(result.notes[0]));
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == expected[i]);
        }
    }

    SECTION("Converge: 60, 67, 60, 67, 60, 67") {
        NoteSelector selector;
        selector.setMode(ArpMode::Converge);
        selector.setOctaveRange(1);

        std::array<uint8_t, 6> expected = {60, 67, 60, 67, 60, 67};
        for (size_t i = 0; i < 6; ++i) {
            auto result = selector.advance(held);
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == expected[i]);
        }
    }

    SECTION("Diverge: 60, 67, 60, 67, 60, 67") {
        NoteSelector selector;
        selector.setMode(ArpMode::Diverge);
        selector.setOctaveRange(1);

        std::array<uint8_t, 6> expected = {60, 67, 60, 67, 60, 67};
        for (size_t i = 0; i < 6; ++i) {
            auto result = selector.advance(held);
            INFO("Diverge step " << i << ": expected " << static_cast<int>(expected[i])
                 << ", got " << static_cast<int>(result.notes[0]));
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == expected[i]);
        }
    }

    SECTION("Walk: never returns outside [60, 67]") {
        NoteSelector selector(42);
        selector.setMode(ArpMode::Walk);
        selector.setOctaveRange(1);

        for (int i = 0; i < 100; ++i) {
            auto result = selector.advance(held);
            REQUIRE(result.count == 1);
            bool valid = (result.notes[0] == 60 || result.notes[0] == 67);
            INFO("Walk step " << i << ": got " << static_cast<int>(result.notes[0]));
            REQUIRE(valid);
        }
    }

    SECTION("Random: returns only 60 or 67") {
        NoteSelector selector(42);
        selector.setMode(ArpMode::Random);
        selector.setOctaveRange(1);

        for (int i = 0; i < 100; ++i) {
            auto result = selector.advance(held);
            REQUIRE(result.count == 1);
            bool valid = (result.notes[0] == 60 || result.notes[0] == 67);
            INFO("Random step " << i << ": got " << static_cast<int>(result.notes[0]));
            REQUIRE(valid);
        }
    }

    SECTION("AsPlayed: follows insertion order 60, 67, 60, 67, ...") {
        NoteSelector selector;
        selector.setMode(ArpMode::AsPlayed);
        selector.setOctaveRange(1);

        std::array<uint8_t, 6> expected = {60, 67, 60, 67, 60, 67};
        for (size_t i = 0; i < 6; ++i) {
            auto result = selector.advance(held);
            REQUIRE(result.count == 1);
            REQUIRE(result.notes[0] == expected[i]);
        }
    }

    SECTION("Chord: count == 2") {
        NoteSelector selector;
        selector.setMode(ArpMode::Chord);
        selector.setOctaveRange(1);

        auto result = selector.advance(held);
        REQUIRE(result.count == 2);
        REQUIRE(result.notes[0] == 60);
        REQUIRE(result.notes[1] == 67);
    }
}

// =============================================================================
// Markov Mode (v1.7)
// =============================================================================

namespace {

// Build a row-stochastic uniform matrix (every cell = 1/7).
inline std::array<float, kMarkovMatrixSize> makeUniformMatrix() {
    std::array<float, kMarkovMatrixSize> m{};
    for (auto& c : m) c = 1.0f / static_cast<float>(kMarkovMatrixDim);
    return m;
}

// Build a matrix where row `fromDegree` → col `toDegree` has ~90% probability,
// everything else is small uniform fill.
inline std::array<float, kMarkovMatrixSize> makeBiasedMatrix(int fromDegree, int toDegree) {
    std::array<float, kMarkovMatrixSize> m{};
    for (auto& c : m) c = 0.017f;  // ~0.017 * 6 = 0.1, + 0.9 = 1.0
    m[static_cast<size_t>(fromDegree) * kMarkovMatrixDim + static_cast<size_t>(toDegree)] = 0.9f;
    return m;
}

} // namespace

TEST_CASE("NoteSelector - Markov mode emits a held note", "[note_selector_markov]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // C4 — degree 0 in C Major
    held.noteOn(64, 100);  // E4 — degree 2
    held.noteOn(67, 100);  // G4 — degree 4

    NoteSelector selector(42);
    selector.setMarkovMatrix(makeUniformMatrix());
    selector.setMarkovScaleContext(ScaleType::Major, 0);
    selector.setMode(ArpMode::Markov);
    selector.setOctaveRange(1);

    auto result = selector.advance(held);
    REQUIRE(result.count == 1);
    // Must be one of the held notes
    const uint8_t n = result.notes[0];
    CHECK((n == 60 || n == 64 || n == 67));
}

TEST_CASE("NoteSelector - Markov uniform matrix gives balanced distribution",
          "[note_selector_markov]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // degree 0
    held.noteOn(62, 100);  // degree 1
    held.noteOn(64, 100);  // degree 2
    held.noteOn(65, 100);  // degree 3
    held.noteOn(67, 100);  // degree 4
    held.noteOn(69, 100);  // degree 5
    held.noteOn(71, 100);  // degree 6

    NoteSelector selector(12345);
    selector.setMarkovMatrix(makeUniformMatrix());
    selector.setMarkovScaleContext(ScaleType::Major, 0);
    selector.setMode(ArpMode::Markov);
    selector.setOctaveRange(1);

    std::array<int, 7> counts{};
    constexpr int iterations = 7000;
    for (int i = 0; i < iterations; ++i) {
        auto r = selector.advance(held);
        REQUIRE(r.count == 1);
        // Map the emitted MIDI note back to its degree within our test set
        const int midi = r.notes[0];
        const int deg = ScaleHarmonizer::noteToScaleDegree(ScaleType::Major, 0, midi);
        REQUIRE(deg >= 0);
        REQUIRE(deg < 7);
        ++counts[static_cast<size_t>(deg)];
    }
    // Each bucket should be ~1000; allow 30% tolerance for RNG variance
    for (int c : counts) {
        CHECK(c > 700);
        CHECK(c < 1300);
    }
}

TEST_CASE("NoteSelector - Markov biased matrix favors target degree",
          "[note_selector_markov]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // deg 0
    held.noteOn(62, 100);  // deg 1
    held.noteOn(64, 100);  // deg 2
    held.noteOn(65, 100);  // deg 3
    held.noteOn(67, 100);  // deg 4
    held.noteOn(69, 100);  // deg 5
    held.noteOn(71, 100);  // deg 6

    // Matrix biases every row strongly toward degree 3 (IV, note F = MIDI 65).
    std::array<float, kMarkovMatrixSize> m{};
    for (size_t row = 0; row < 7; ++row) {
        for (size_t col = 0; col < 7; ++col) {
            m[row * 7 + col] = 0.017f;
        }
        m[row * 7 + 3] = 0.9f;
    }

    NoteSelector selector(7);
    selector.setMarkovMatrix(m);
    selector.setMarkovScaleContext(ScaleType::Major, 0);
    selector.setMode(ArpMode::Markov);
    selector.setOctaveRange(1);

    int hits = 0;
    constexpr int iterations = 1000;
    for (int i = 0; i < iterations; ++i) {
        auto r = selector.advance(held);
        if (r.notes[0] == 65) ++hits;  // F4 = degree 3
    }
    // ~90% expected, allow 5% tolerance
    CHECK(hits > 850);
    CHECK(hits < 950);
}

TEST_CASE("NoteSelector - Markov falls back to held-note indexing in Chromatic",
          "[note_selector_markov]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);
    held.noteOn(61, 100);
    held.noteOn(63, 100);

    NoteSelector selector(1);
    selector.setMarkovMatrix(makeUniformMatrix());
    selector.setMarkovScaleContext(ScaleType::Chromatic, 0);
    selector.setMode(ArpMode::Markov);
    selector.setOctaveRange(1);

    // With uniform matrix and Chromatic fallback, every note should still be
    // one of the 3 held notes (no crash, no out-of-range index).
    for (int i = 0; i < 100; ++i) {
        auto r = selector.advance(held);
        REQUIRE(r.count == 1);
        const uint8_t n = r.notes[0];
        CHECK((n == 60 || n == 61 || n == 63));
    }
}

TEST_CASE("NoteSelector - Markov handles single held note without transition",
          "[note_selector_markov]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);

    NoteSelector selector;
    selector.setMarkovMatrix(makeUniformMatrix());
    selector.setMarkovScaleContext(ScaleType::Major, 0);
    selector.setMode(ArpMode::Markov);
    selector.setOctaveRange(1);

    for (int i = 0; i < 20; ++i) {
        auto r = selector.advance(held);
        REQUIRE(r.count == 1);
        CHECK(r.notes[0] == 60);
    }
}

TEST_CASE("NoteSelector - Markov handles empty buffer gracefully",
          "[note_selector_markov]") {
    HeldNoteBuffer held;

    NoteSelector selector;
    selector.setMarkovMatrix(makeUniformMatrix());
    selector.setMarkovScaleContext(ScaleType::Major, 0);
    selector.setMode(ArpMode::Markov);
    selector.setOctaveRange(1);

    auto r = selector.advance(held);
    CHECK(r.count == 0);
}

TEST_CASE("NoteSelector - Markov normalizes rows with user-edited cells",
          "[note_selector_markov]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // deg 0
    held.noteOn(64, 100);  // deg 2
    held.noteOn(67, 100);  // deg 4

    // Unnormalized matrix: row 0 has weights 0.0, 0.0, 5.0, 0.0, 5.0, 0.0, 0.0
    // (user cranked cells without normalizing). Should still sample fairly
    // between degrees 2 and 4.
    std::array<float, kMarkovMatrixSize> m{};
    for (size_t row = 0; row < 7; ++row) {
        m[row * 7 + 2] = 5.0f;
        m[row * 7 + 4] = 5.0f;
    }

    NoteSelector selector(999);
    selector.setMarkovMatrix(m);
    selector.setMarkovScaleContext(ScaleType::Major, 0);
    selector.setMode(ArpMode::Markov);
    selector.setOctaveRange(1);

    int deg2Hits = 0;
    int deg4Hits = 0;
    constexpr int iterations = 1000;
    for (int i = 0; i < iterations; ++i) {
        auto r = selector.advance(held);
        if (r.notes[0] == 64) ++deg2Hits;
        else if (r.notes[0] == 67) ++deg4Hits;
    }
    // Should be ~50/50 split between degrees 2 and 4
    CHECK(deg2Hits > 400);
    CHECK(deg2Hits < 600);
    CHECK(deg4Hits > 400);
    CHECK(deg4Hits < 600);
    CHECK((deg2Hits + deg4Hits) == iterations);
}

TEST_CASE("NoteSelector - Markov handles degenerate all-zero row",
          "[note_selector_markov]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);
    held.noteOn(64, 100);
    held.noteOn(67, 100);

    std::array<float, kMarkovMatrixSize> m{};  // all zeros
    NoteSelector selector(555);
    selector.setMarkovMatrix(m);
    selector.setMarkovScaleContext(ScaleType::Major, 0);
    selector.setMode(ArpMode::Markov);
    selector.setOctaveRange(1);

    // Should fall back to uniform random — must never crash, must always
    // return a valid held note.
    for (int i = 0; i < 50; ++i) {
        auto r = selector.advance(held);
        REQUIRE(r.count == 1);
        const uint8_t n = r.notes[0];
        CHECK((n == 60 || n == 64 || n == 67));
    }
}

TEST_CASE("NoteSelector - Markov nearest-degree fallback when degree not held",
          "[note_selector_markov]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);  // deg 0 (I)
    held.noteOn(67, 100);  // deg 4 (V)
    // Note: no degree 3 (IV) held

    // Force the matrix to always transition to degree 3 (IV).
    std::array<float, kMarkovMatrixSize> m{};
    for (size_t row = 0; row < 7; ++row) {
        m[row * 7 + 3] = 1.0f;
    }

    NoteSelector selector(321);
    selector.setMarkovMatrix(m);
    selector.setMarkovScaleContext(ScaleType::Major, 0);
    selector.setMode(ArpMode::Markov);
    selector.setOctaveRange(1);

    // The sampler wants degree 3, but it's not held. Nearest held degrees
    // are 0 and 4; distance 3 to 4 is 1, distance 3 to 0 is 3 → pick 4 (G).
    for (int i = 0; i < 10; ++i) {
        auto r = selector.advance(held);
        REQUIRE(r.count == 1);
        CHECK(r.notes[0] == 67);  // G4
    }
}

TEST_CASE("NoteSelector - Markov resets degree state on setMode",
          "[note_selector_markov]") {
    HeldNoteBuffer held;
    held.noteOn(60, 100);
    held.noteOn(64, 100);
    held.noteOn(67, 100);

    NoteSelector selector(1);
    selector.setMarkovMatrix(makeUniformMatrix());
    selector.setMarkovScaleContext(ScaleType::Major, 0);
    selector.setMode(ArpMode::Markov);

    // Advance a few times to build up state
    for (int i = 0; i < 5; ++i) {
        (void)selector.advance(held);
    }

    // Switch mode and switch back — degree state should reset
    selector.setMode(ArpMode::Up);
    selector.setMode(ArpMode::Markov);

    // Should not crash, should emit a valid note
    auto r = selector.advance(held);
    REQUIRE(r.count == 1);
}

// Block-rate audit T6.5 (BR-199): ArpeggiatorCore::prepare() puts the selector's PRNG back at its construction seed.
TEST_CASE("NoteSelector: reseed restarts the random sequence", "[primitives][held_note_buffer][BR-199]") {
    HeldNoteBuffer held;
    for (int i = 0; i < 8; ++i) held.noteOn(static_cast<uint8_t>(60 + 2 * i), 100);

    auto picks = [&held](NoteSelector& selector) {
        std::vector<uint8_t> out;
        for (int i = 0; i < 64; ++i) {
            const auto r = selector.advance(held);
            REQUIRE(r.count == 1);
            out.push_back(r.notes[0]);
        }
        return out;
    };

    NoteSelector selector(42);
    selector.setMode(ArpMode::Random);
    selector.setOctaveRange(1);
    const auto first = picks(selector);

    selector.reset();
    const auto continued = picks(selector);
    CHECK(continued != first);  // reset() alone keeps the sequence running

    selector.reset();
    selector.reseed(42);
    const auto reseeded = picks(selector);
    CHECK(reseeded == first);

    NoteSelector fresh(42);
    fresh.setMode(ArpMode::Random);
    fresh.setOctaveRange(1);
    CHECK(picks(fresh) == first);
}

// Gradus audit GRA-046: each degree kept one held note, Chromatic only the first seven keys, and the eighth degree of
// the diminished scales was refused, so keys the player held stayed silent.
TEST_CASE("NoteSelector - Markov reaches every held note", "[note_selector_markov]") {
    struct HeldSet {
        const char* name;
        ScaleType scale;
        std::vector<uint8_t> keys;
    };
    const std::vector<HeldSet> sets{
        {"Major, an octave doubling", ScaleType::Major, {60, 72}},
        {"Major, a triad with its octave", ScaleType::Major, {60, 64, 67, 72}},
        {"Major, a key outside the scale", ScaleType::Major, {60, 61}},
        {"Chromatic, nine keys", ScaleType::Chromatic, {60, 62, 64, 65, 67, 69, 71, 72, 74}},
        {"Diminished W-H, all eight degrees", ScaleType::DiminishedWH, {60, 62, 63, 65, 66, 68, 69, 71}},
    };
    for (const auto& set : sets) {
        HeldNoteBuffer held;
        for (const uint8_t key : set.keys) held.noteOn(key, 100);

        NoteSelector selector(42);
        selector.setMarkovMatrix(makeUniformMatrix());
        selector.setMarkovScaleContext(set.scale, 0);
        selector.setMode(ArpMode::Markov);
        selector.setOctaveRange(1);

        std::array<int, 128> plays{};
        for (int i = 0; i < 7000; ++i) {
            const auto r = selector.advance(held);
            REQUIRE(r.count == 1);
            ++plays[r.notes[0]];
        }
        for (const uint8_t key : set.keys) {
            INFO(set.name << ": key " << static_cast<int>(key));
            CHECK(plays[key] >= 200);
        }
    }
}

// Gradus audit GRA-014: the note nearest to the last one was the last one itself, so the mode never moved.
TEST_CASE("NoteSelector - Gravity visits every held note, nearest first", "[note_selector_gravity]") {
    const auto play = [](const std::vector<uint8_t>& keys, int steps) {
        HeldNoteBuffer held;
        for (const uint8_t key : keys) held.noteOn(key, 100);
        NoteSelector selector(42);
        selector.setMode(ArpMode::Gravity);
        selector.setOctaveRange(1);
        std::vector<int> notes;
        for (int i = 0; i < steps; ++i) {
            const auto r = selector.advance(held);
            REQUIRE(r.count == 1);
            notes.push_back(r.notes[0]);
        }
        return notes;
    };

    SECTION("a triad") {
        CHECK(play({60, 64, 67}, 9) == std::vector<int>{60, 64, 67, 64, 60, 64, 67, 64, 60});
    }
    SECTION("seven keys") {
        const std::vector<uint8_t> keys{48, 50, 55, 62, 64, 69, 71};
        const auto notes = play(keys, 70);
        for (const uint8_t key : keys) {
            INFO("key " << static_cast<int>(key));
            CHECK(std::count(notes.begin(), notes.end(), static_cast<int>(key)) >= 5);
        }
        CHECK(std::adjacent_find(notes.begin(), notes.end()) == notes.end());  // never twice in a row
    }
    SECTION("one key repeats") {
        CHECK(play({60}, 5) == std::vector<int>(5, 60));
    }
}

// =============================================================================
// Octave Range and Octave Mode in Random, Walk, Gravity and Markov (Gradus audit T3.1: GRA-033, GRA-047)
// =============================================================================

namespace {

HeldNoteBuffer holdKeys(const std::vector<int>& keys) {
    HeldNoteBuffer held;
    for (const int key : keys) held.noteOn(static_cast<uint8_t>(key), 100);
    return held;
}

/// The next `steps` notes of `selector`, one per step.
std::vector<int> playSteps(NoteSelector& selector, const HeldNoteBuffer& held, int steps) {
    std::vector<int> notes;
    for (int i = 0; i < steps; ++i) {
        const auto result = selector.advance(held);
        REQUIRE(result.count == 1);
        notes.push_back(result.notes[0]);
    }
    return notes;
}

/// From each degree: itself, the one above and the one below; the top and the bottom degree are neighbours.
std::array<float, kMarkovMatrixSize> makeRingMatrix(float stay, float up, float down) {
    std::array<float, kMarkovMatrixSize> m{};
    for (size_t d = 0; d < kMarkovMatrixDim; ++d) {
        m[d * kMarkovMatrixDim + d] = stay;
        m[d * kMarkovMatrixDim + (d + 1) % kMarkovMatrixDim] = up;
        m[d * kMarkovMatrixDim + (d + kMarkovMatrixDim - 1) % kMarkovMatrixDim] = down;
    }
    return m;
}

} // namespace

// The octave went round by one on every call, on top of the walk over the held notes: with Octave Range 2 each step
// leapt about an octave.
TEST_CASE("NoteSelector - Walk moves one rung at a time over the octave range", "[note_selector_random_walk]") {
    const auto held = holdKeys({60, 64, 67});
    NoteSelector selector(42);
    selector.setMode(ArpMode::Walk);
    selector.setOctaveMode(OctaveMode::Sequential);
    selector.setOctaveRange(2);

    const std::vector<int> ladder{60, 64, 67, 72, 76, 79};
    std::vector<int> visits(ladder.size(), 0);
    size_t previous = 0;  // the walk starts from the lowest note
    int leaps = 0;
    for (const int note : playSteps(selector, held, 1000)) {
        const auto at = std::find(ladder.begin(), ladder.end(), note);
        REQUIRE(at != ladder.end());
        const auto rung = static_cast<size_t>(at - ladder.begin());
        ++visits[rung];
        if (rung > previous + 1 || previous > rung + 1) ++leaps;
        previous = rung;
    }
    CHECK(leaps == 0);
    for (size_t rung = 0; rung < ladder.size(); ++rung) {
        INFO("note " << ladder[rung]);
        CHECK(visits[rung] > 0);
    }

    // Down to one octave: the walk goes on inside the held notes
    selector.setOctaveRange(1);
    for (const int note : playSteps(selector, held, 50)) CHECK(note <= 67);
}

// The user's ruling (a): Markov changes the octave only when the chain passes the top or the bottom degree. The octave
// went round on every step, so a degree that repeated itself leapt by an octave.
TEST_CASE("NoteSelector - Markov changes the octave only past the top or bottom degree", "[note_selector_markov]") {
    const auto held = holdKeys({60, 62, 64, 65, 67, 69, 71});
    const auto play = [&held](const std::array<float, kMarkovMatrixSize>& matrix, int steps) {
        NoteSelector selector(42);
        selector.setMarkovMatrix(matrix);
        selector.setMarkovScaleContext(ScaleType::Major, 0);
        selector.setMode(ArpMode::Markov);
        selector.setOctaveMode(OctaveMode::Sequential);
        selector.setOctaveRange(2);
        return playSteps(selector, held, steps);
    };

    SECTION("always one degree up: a scale over two octaves") {
        CHECK(play(makeRingMatrix(0.0f, 1.0f, 0.0f), 13) ==
              std::vector<int>{62, 64, 65, 67, 69, 71, 72, 74, 76, 77, 79, 81, 83});
    }

    SECTION("repeats and steps to the neighbours") {
        const auto notes = play(makeRingMatrix(0.5f, 0.25f, 0.25f), 2000);
        int repeatsInOtherOctave = 0;
        int stepsInOtherOctave = 0;
        for (size_t i = 1; i < notes.size(); ++i) {
            if (notes[i] / 12 == notes[i - 1] / 12) continue;
            const int from = notes[i - 1] % 12;
            const int to = notes[i] % 12;
            const bool pastTheEnd = (from == 11 && to == 0) || (from == 0 && to == 11);
            if (from == to) {
                ++repeatsInOtherOctave;
            } else if (!pastTheEnd) {
                ++stepsInOtherOctave;
            }
        }
        CHECK(repeatsInOtherOctave == 0);
        CHECK(stepsInOtherOctave == 0);
        CHECK(std::set<int>(notes.begin(), notes.end()).size() == 14);  // every note of both octaves is played
    }
}

// Both octave modes stepped the octave and chose a new note on every call, so Octave Mode did nothing in these four
// modes. Interleaved plays a note at every octave before the next one (specs/_archive2_/069-held-note-buffer, FR-023).
TEST_CASE("NoteSelector - Interleaved repeats each random pick at every octave", "[note_selector_octave]") {
    struct ModeCase {
        ArpMode mode;
        const char* name;
    };
    constexpr std::array<ModeCase, 4> kModes{{{ArpMode::Random, "Random"},
                                              {ArpMode::Walk, "Walk"},
                                              {ArpMode::Gravity, "Gravity"},
                                              {ArpMode::Markov, "Markov"}}};
    const auto makeSelector = [](ArpMode mode, OctaveMode octaveMode, int range) {
        NoteSelector selector(42);
        selector.setMarkovMatrix(makeUniformMatrix());
        selector.setMarkovScaleContext(ScaleType::Chromatic, 0);
        selector.setMode(mode);
        selector.setOctaveMode(octaveMode);
        selector.setOctaveRange(range);
        return selector;
    };
    const auto isKey = [](int note) { return note == 60 || note == 64 || note == 67; };

    for (const auto& c : kModes) {
        INFO(c.name);
        auto held = holdKeys({60, 64, 67});
        auto selector = makeSelector(c.mode, OctaveMode::Interleaved, 3);
        const auto notes = playSteps(selector, held, 60);
        CAPTURE(notes);
        std::vector<int> expected;
        for (size_t k = 0; k < notes.size(); k += 3) {
            expected.insert(expected.end(), {notes[k], notes[k] + 12, notes[k] + 24});
            CHECK(isKey(notes[k]));
        }
        CHECK(notes == expected);
        CHECK(std::set<int>(notes.begin(), notes.end()).size() == 9);  // every key gets its turn

        // A key is released after its first octave: another key follows, from its first octave
        const int released = playSteps(selector, held, 1).front();
        held.noteOff(static_cast<uint8_t>(released));
        const auto rest = playSteps(selector, held, 3);
        CAPTURE(released, rest);
        CHECK(rest[0] != released);
        CHECK(isKey(rest[0]));
        CHECK(rest == std::vector<int>{rest[0], rest[0] + 12, rest[0] + 24});

        // With one octave the two modes are the same
        const auto all = holdKeys({60, 64, 67});
        auto sequential = makeSelector(c.mode, OctaveMode::Sequential, 1);
        auto interleaved = makeSelector(c.mode, OctaveMode::Interleaved, 1);
        CHECK(playSteps(interleaved, all, 30) == playSteps(sequential, all, 30));
    }

    // Sequential in Random stays: the octave goes round, with a new key on every step
    auto random = makeSelector(ArpMode::Random, OctaveMode::Sequential, 3);
    CHECK(playSteps(random, holdKeys({60, 64, 67}), 12) ==
          std::vector<int>{60, 76, 84, 67, 72, 84, 60, 76, 88, 67, 76, 88});
}

}} // namespace KRATE_UNITY_ID
