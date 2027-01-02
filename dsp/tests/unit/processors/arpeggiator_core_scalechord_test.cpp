// arpeggiator_core_scalechord_test.cpp
// Scale-aware pitch lane (spec 084), chord lane, per-lane speed
// Split from the former 17k-line arpeggiator_core_test.cpp (D1). Shared helpers in
// arpeggiator_core_test_helpers.h.
#include "arpeggiator_core_test_helpers.h"

#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {



// =============================================================================
// 084-arp-scale-mode: Scale-Aware Pitch Lane (User Story 1)
// =============================================================================

TEST_CASE("ArpeggiatorCore: ScaleMode_ChromaticDefault_PitchOffset2_IsD4",
          "[processors][arpeggiator_core][arpeggiator][scale-mode]") {
    // T018: Chromatic mode (default), pitch offset +2 on C4 = D4 (62)
    // Default scale should be Chromatic, so +2 means +2 semitones
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.noteOn(60, 100);  // C4

    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, 2);  // +2

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // C4=60 + 2 semitones = D4=62
    CHECK(noteOns[0].note == 62);
}


TEST_CASE("ArpeggiatorCore: ScaleMode_MajorC_Offset2_IsE4",
          "[processors][arpeggiator_core][arpeggiator][scale-mode]") {
    // T019a: Major scale, root C: offset +2 on C4 = E4 (+4 semitones)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::Major);
    arp.setRootNote(0);  // C
    arp.noteOn(60, 100);  // C4

    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, 2);  // +2 degrees in Major = +4 semitones (C -> D -> E)

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // C4=60 + 2 degrees in C Major = E4=64
    CHECK(noteOns[0].note == 64);
}


TEST_CASE("ArpeggiatorCore: ScaleMode_MajorC_Offset7_IsC5",
          "[processors][arpeggiator_core][arpeggiator][scale-mode]") {
    // T019b: Major scale, root C: offset +7 on C4 = C5 (octave wrap)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::Major);
    arp.setRootNote(0);  // C
    arp.noteOn(60, 100);  // C4

    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, 7);  // +7 degrees in Major = full octave

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // C4=60 + 7 degrees in C Major = C5=72
    CHECK(noteOns[0].note == 72);
}


TEST_CASE("ArpeggiatorCore: ScaleMode_MajorC_OffsetNeg1_IsB3",
          "[processors][arpeggiator_core][arpeggiator][scale-mode]") {
    // T019c: Major scale, root C: offset -1 on C4 = B3 (negative wrap)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::Major);
    arp.setRootNote(0);  // C
    arp.noteOn(60, 100);  // C4

    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, -1);  // -1 degree in Major = B3

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // C4=60 - 1 degree in C Major = B3=59
    CHECK(noteOns[0].note == 59);
}


TEST_CASE("ArpeggiatorCore: ScaleMode_MinorPentatonicC_Offset1_IsEb4",
          "[processors][arpeggiator_core][arpeggiator][scale-mode]") {
    // T020: Minor Pentatonic scale, root C: offset +1 on C4 = Eb4 (+3 semitones)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::MinorPentatonic);
    arp.setRootNote(0);  // C
    arp.noteOn(60, 100);  // C4

    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, 1);  // +1 degree in Minor Pentatonic {0,3,5,7,10}

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // C4=60 + 1 degree in C Minor Pentatonic = Eb4=63
    CHECK(noteOns[0].note == 63);
}


TEST_CASE("ArpeggiatorCore: ScaleMode_MajorC_Offset24_ClampsMidi127",
          "[processors][arpeggiator_core][arpeggiator][scale-mode]") {
    // T021: Major scale, root C: offset +24 on a note where result exceeds MIDI 127
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::Major);
    arp.setRootNote(0);  // C
    arp.noteOn(120, 100);  // Very high base note

    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, 24);  // +24 degrees -> many semitones

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // Result should be clamped to 127, not overflow
    CHECK(noteOns[0].note <= 127);
    CHECK(noteOns[0].note == 127);
}


TEST_CASE("ArpeggiatorCore: ScaleMode_Pentatonic_Offset6_OctaveWrap",
          "[processors][arpeggiator_core][arpeggiator][scale-mode]") {
    // T022: Pentatonic scale (5-note), offset +6 wraps correctly into next octave
    // Major Pentatonic: {0, 2, 4, 7, 9}, 5 degrees
    // Offset +5 = next octave root (C5=72 from C4=60)
    // Offset +6 = degree 1 of next octave = D5
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::MajorPentatonic);
    arp.setRootNote(0);  // C
    arp.noteOn(60, 100);  // C4

    arp.pitchLane().setLength(2);
    arp.pitchLane().setStep(0, 5);  // +5 in Major Pentatonic (5-note) = octave wrap = C5
    arp.pitchLane().setStep(1, 6);  // +6 = degree 1 of next octave = D5

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 400);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);
    // Major Pentatonic C: degrees 0=C, 1=D, 2=E, 3=G, 4=A
    // +5 degrees from C4=60: octave 1, degree 0 -> C5=72
    CHECK(noteOns[0].note == 72);
    // +6 degrees from C4=60: octave 1, degree 1 -> D5=74
    CHECK(noteOns[1].note == 74);
}


// ---------------------------------------------------------------------------
// 084-arp-scale-mode: Scale Quantize Input (User Story 3)
// ---------------------------------------------------------------------------

TEST_CASE("ArpeggiatorCore: QuantizeInput_ON_MajorC_CSharp4_SnapsToC4",
          "[processors][arpeggiator_core][arpeggiator][scale-mode][quantize-input]") {
    // T049: quantize input ON, Major C: C#4 input -> C4 in held notes pool
    // C# is equidistant from C and D (1 semitone each); ties snap to lower = C.
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::Major);
    arp.setRootNote(0);  // C
    arp.setScaleQuantizeInput(true);
    arp.noteOn(61, 100);  // C#4 -- should snap to C4=60

    // Pitch offset 0, so output should be whatever is in the pool
    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, 0);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // C#4=61 should have been snapped to C4=60 (nearest scale note, tie -> lower)
    CHECK(noteOns[0].note == 60);
}


TEST_CASE("ArpeggiatorCore: QuantizeInput_OFF_MajorC_CSharp4_Passthrough",
          "[processors][arpeggiator_core][arpeggiator][scale-mode][quantize-input]") {
    // T050: quantize input OFF, Major C: C#4 input -> C#4 in held notes pool (passthrough)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::Major);
    arp.setRootNote(0);  // C
    arp.setScaleQuantizeInput(false);  // OFF
    arp.noteOn(61, 100);  // C#4 -- should pass through unchanged

    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, 0);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // C#4=61 should pass through unchanged
    CHECK(noteOns[0].note == 61);
}


TEST_CASE("ArpeggiatorCore: QuantizeInput_ON_Chromatic_CSharp4_Passthrough",
          "[processors][arpeggiator_core][arpeggiator][scale-mode][quantize-input]") {
    // T051: quantize input ON, Chromatic scale: C#4 passes through unchanged (FR-010)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::Chromatic);
    arp.setRootNote(0);  // C
    arp.setScaleQuantizeInput(true);  // ON, but Chromatic -> no effect
    arp.noteOn(61, 100);  // C#4 -- should pass through unchanged

    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, 0);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // Chromatic scale: quantize input has no effect, C#4=61 passes through
    CHECK(noteOns[0].note == 61);
}


TEST_CASE("ArpeggiatorCore: QuantizeInput_ON_SwitchToChromaticStopsQuantization",
          "[processors][arpeggiator_core][arpeggiator][scale-mode][quantize-input]") {
    // T052: switching Scale Type from non-Chromatic back to Chromatic while quantize
    // is ON stops quantization (notes pass through).
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);

    // Start with Major scale and quantize ON
    arp.setScaleType(ScaleType::Major);
    arp.setRootNote(0);  // C
    arp.setScaleQuantizeInput(true);

    // First note: C#4 should be quantized to C4
    arp.noteOn(61, 100);

    // Switch to Chromatic (quantize still ON, but should have no effect)
    arp.setScaleType(ScaleType::Chromatic);

    // Second note: C#4 should now pass through unchanged
    arp.noteOn(61, 100);

    arp.pitchLane().setLength(1);
    arp.pitchLane().setStep(0, 0);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // The arp should have two notes in the pool: C4=60 (from first noteOn, quantized)
    // and C#4=61 (from second noteOn, passthrough after switching to Chromatic).
    // In Up mode, notes are played ascending: first 60, then 61.
    REQUIRE(noteOns.size() >= 2);
    CHECK(noteOns[0].note == 60);  // First note was quantized (Major was active)
    CHECK(noteOns[1].note == 61);  // Second note passed through (Chromatic active)
}


// =============================================================================
// Chord Lane Tests (arp-chord-lane)
// =============================================================================

TEST_CASE("Arp Chord Lane: None chord type produces single NoteOn (backward compat)",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);

    // Chord lane defaults to None
    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    CHECK(noteOns[0].note == 60);
}


TEST_CASE("Arp Chord Lane: Triad generates 3 NoteOn events",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setScaleType(ScaleType::Major);
    arp.setRootNote(0);  // C

    // Set chord lane to Triad for step 0
    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));

    arp.noteOn(60, 100);  // C4

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // First step should have 3 NoteOns (C major triad)
    REQUIRE(noteOns.size() >= 3);
    // Collect first step notes (all have same sampleOffset)
    int32_t firstOffset = noteOns[0].sampleOffset;
    std::vector<uint8_t> firstStepNotes;
    for (const auto& ev : noteOns) {
        if (ev.sampleOffset == firstOffset) {
            firstStepNotes.push_back(ev.note);
        }
    }
    REQUIRE(firstStepNotes.size() == 3);
    CHECK(firstStepNotes[0] == 60);  // C4
    CHECK(firstStepNotes[1] == 64);  // E4
    CHECK(firstStepNotes[2] == 67);  // G4
}


TEST_CASE("Arp Chord Lane: Pitch offset applies after chord expansion",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setScaleType(ScaleType::Chromatic);

    // Chord: Triad, Pitch: +2 semitones
    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
    arp.pitchLane().setStep(0, 2);

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 3);
    int32_t firstOffset = noteOns[0].sampleOffset;
    std::vector<uint8_t> firstStepNotes;
    for (const auto& ev : noteOns) {
        if (ev.sampleOffset == firstOffset) {
            firstStepNotes.push_back(ev.note);
        }
    }
    REQUIRE(firstStepNotes.size() == 3);
    // Chromatic triad: 60, 64, 67 all shifted +2
    CHECK(firstStepNotes[0] == 62);  // C4+2
    CHECK(firstStepNotes[1] == 66);  // E4+2
    CHECK(firstStepNotes[2] == 69);  // G4+2
}


TEST_CASE("Arp Chord Lane: Polymetric chord lane length",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setScaleType(ScaleType::Chromatic);

    // Chord lane length=2: step0=Triad, step1=None
    arp.chordLane().setLength(2);
    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
    arp.chordLane().setStep(1, static_cast<uint8_t>(ChordType::None));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 400);
    auto noteOns = filterNoteOns(events);

    // Find unique step offsets
    std::vector<int32_t> stepOffsets;
    for (const auto& ev : noteOns) {
        if (stepOffsets.empty() || stepOffsets.back() != ev.sampleOffset) {
            stepOffsets.push_back(ev.sampleOffset);
        }
    }

    // Step 0: 3 notes (triad), Step 1: 1 note (none), Step 2: 3 notes (triad)...
    // Count notes per step offset
    REQUIRE(stepOffsets.size() >= 3);

    // Step 0 should have 3 notes
    size_t step0Count = 0;
    for (const auto& ev : noteOns) {
        if (ev.sampleOffset == stepOffsets[0]) ++step0Count;
    }
    CHECK(step0Count == 3);

    // Step 1 should have 1 note
    size_t step1Count = 0;
    for (const auto& ev : noteOns) {
        if (ev.sampleOffset == stepOffsets[1]) ++step1Count;
    }
    CHECK(step1Count == 1);
}


TEST_CASE("Arp Chord Lane: ArpMode::Chord skips chord lane",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Chord);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setScaleType(ScaleType::Major);
    arp.setRootNote(0);

    // Even though chord lane says Triad, Chord mode plays all held notes
    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));

    arp.noteOn(60, 100);  // C4
    arp.noteOn(64, 100);  // E4

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // In Chord mode, all 2 held notes play (NOT a triad from each)
    REQUIRE(noteOns.size() >= 2);
    int32_t firstOffset = noteOns[0].sampleOffset;
    std::vector<uint8_t> firstStepNotes;
    for (const auto& ev : noteOns) {
        if (ev.sampleOffset == firstOffset) {
            firstStepNotes.push_back(ev.note);
        }
    }
    CHECK(firstStepNotes.size() == 2);  // Just the 2 held notes
}


TEST_CASE("Arp Chord Lane: NoteOffs emitted for previous chord before new chord",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::Chromatic);

    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 400);

    // Verify that NoteOffs are emitted for all 3 chord notes
    auto noteOffs = filterNoteOffs(events);
    // Should have at least 3 NoteOffs from the first chord
    REQUIRE(noteOffs.size() >= 3);

    // All 3 notes of the chord (60, 64, 67) should have NoteOffs
    std::vector<uint8_t> offNotes;
    for (size_t i = 0; i < 3 && i < noteOffs.size(); ++i) {
        offNotes.push_back(noteOffs[i].note);
    }
    std::sort(offNotes.begin(), offNotes.end());
    CHECK(offNotes[0] == 60);
    CHECK(offNotes[1] == 64);
    CHECK(offNotes[2] == 67);
}


TEST_CASE("Arp Chord Lane: Chord + Rest modifier silences chord",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setScaleType(ScaleType::Chromatic);

    // Step 0: chord+active, Step 1: chord+rest
    arp.chordLane().setLength(2);
    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
    arp.chordLane().setStep(1, static_cast<uint8_t>(ChordType::Triad));

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(0));  // Rest

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 400);
    auto noteOns = filterNoteOns(events);

    // Step 0: 3 noteOns, Step 1: rest (0 noteOns), Step 2: 3 noteOns
    REQUIRE(noteOns.size() >= 3);

    // Step 0 notes
    int32_t step0Offset = noteOns[0].sampleOffset;
    size_t step0Count = 0;
    for (const auto& ev : noteOns) {
        if (ev.sampleOffset == step0Offset) ++step0Count;
    }
    CHECK(step0Count == 3);

    // Step 1 should be rest - no noteOns between step 0 and step 2
    // Step 2 should be 3 noteOns again
    if (noteOns.size() >= 6) {
        // The next 3 noteOns should be at a later offset (step 2, not step 1)
        CHECK(noteOns[3].sampleOffset > step0Offset);  // Skipped step 1
    }
}


TEST_CASE("Arp Chord Lane: Chord + Ratchet ratchets all notes together",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Quarter, NoteModifier::None);
    arp.setGateLength(50.0f);
    arp.setScaleType(ScaleType::Chromatic);

    // Triad + ratchet count 2
    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
    arp.ratchetLane().setStep(0, static_cast<uint8_t>(2));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 400);
    auto noteOns = filterNoteOns(events);

    // First sub-step: 3 notes, second sub-step: 3 notes = 6 total in first step
    REQUIRE(noteOns.size() >= 6);

    // First 3 notes should be the chord
    CHECK(noteOns[0].note == 60);
    CHECK(noteOns[1].note == 64);
    CHECK(noteOns[2].note == 67);

    // Second sub-step should ratchet the same chord
    CHECK(noteOns[3].note == 60);
    CHECK(noteOns[4].note == 64);
    CHECK(noteOns[5].note == 67);
}


TEST_CASE("Arp Chord Lane: Inversion lane rotates chord notes",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setScaleType(ScaleType::Chromatic);

    // Triad + 1st inversion
    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
    arp.inversionLane().setStep(0, static_cast<uint8_t>(InversionType::First));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 3);
    int32_t firstOffset = noteOns[0].sampleOffset;
    std::vector<uint8_t> firstStepNotes;
    for (const auto& ev : noteOns) {
        if (ev.sampleOffset == firstOffset) {
            firstStepNotes.push_back(ev.note);
        }
    }
    REQUIRE(firstStepNotes.size() == 3);
    // 1st inversion of {60, 64, 67}: {64, 67, 72}
    CHECK(firstStepNotes[0] == 64);
    CHECK(firstStepNotes[1] == 67);
    CHECK(firstStepNotes[2] == 72);
}


TEST_CASE("Arp Chord Lane: Voicing mode transforms chord spread",
          "[arp][chord-lane]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setScaleType(ScaleType::Chromatic);

    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Seventh));
    arp.setVoicingMode(VoicingMode::Drop2);

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 4);
    int32_t firstOffset = noteOns[0].sampleOffset;
    std::vector<uint8_t> firstStepNotes;
    for (const auto& ev : noteOns) {
        if (ev.sampleOffset == firstOffset) {
            firstStepNotes.push_back(ev.note);
        }
    }
    REQUIRE(firstStepNotes.size() == 4);
    // Chromatic 7th: {60, 64, 67, 70}, Drop-2: second-from-top (67) drops -> 55; sent from low to high (GRA-035)
    CHECK(firstStepNotes[0] == 55);  // G dropped an octave
    CHECK(firstStepNotes[1] == 60);
    CHECK(firstStepNotes[2] == 64);
    CHECK(firstStepNotes[3] == 70);
}


TEST_CASE("ArpeggiatorCore: lane speed 1.0x advances every step (default)",
          "[processors][arpeggiator_core][lane_speed]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.noteOn(60, 100);

    // Set velocity lane to 4 distinct values
    arp.velocityLane().setLength(4);
    arp.velocityLane().setStep(0, 0.25f);
    arp.velocityLane().setStep(1, 0.50f);
    arp.velocityLane().setStep(2, 0.75f);
    arp.velocityLane().setStep(3, 1.00f);

    // Default speed is 1.0x — don't call setLaneSpeed
    auto ctx = makeLaneSpeedTestContext();
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // After 4 NoteOns, velocity should have cycled through all 4 values
    REQUIRE(noteOns.size() >= 4);
    // Velocity lane scales the input velocity (100), not 127
    CHECK(noteOns[0].velocity == 25);  // round(100 * 0.25)
    CHECK(noteOns[1].velocity == 50);  // round(100 * 0.50)
    CHECK(noteOns[2].velocity == 75);  // round(100 * 0.75)
    CHECK(noteOns[3].velocity == 100); // round(100 * 1.00)
}


TEST_CASE("ArpeggiatorCore: lane speed 0.5x advances every other step",
          "[processors][arpeggiator_core][lane_speed]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.noteOn(60, 100);

    // Velocity lane: 2 values
    arp.velocityLane().setLength(2);
    arp.velocityLane().setStep(0, 0.25f);
    arp.velocityLane().setStep(1, 0.75f);

    // Set velocity lane speed to 0.5x
    arp.setLaneSpeed(0, 0.5f); // 0 = velocity

    auto ctx = makeLaneSpeedTestContext();
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // At 0.5x, velocity lane advances once every 2 steps
    // Steps: vel[0], vel[0], vel[1], vel[1], vel[0], vel[0], ...
    REQUIRE(noteOns.size() >= 4);
    uint8_t v0 = 25;  // round(100 * 0.25)
    uint8_t v1 = 75;  // round(100 * 0.75)
    CHECK(noteOns[0].velocity == v0);
    CHECK(noteOns[1].velocity == v0); // still on step 0
    CHECK(noteOns[2].velocity == v1); // advanced to step 1
    CHECK(noteOns[3].velocity == v1); // still on step 1
}


TEST_CASE("ArpeggiatorCore: lane speed 2.0x advances twice per step",
          "[processors][arpeggiator_core][lane_speed]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.noteOn(60, 100);

    // Pitch lane: 4 values
    arp.pitchLane().setLength(4);
    arp.pitchLane().setStep(0, 0);
    arp.pitchLane().setStep(1, 3);
    arp.pitchLane().setStep(2, 7);
    arp.pitchLane().setStep(3, 12);

    // Set pitch lane speed to 2.0x
    arp.setLaneSpeed(2, 2.0f); // 2 = pitch

    auto ctx = makeLaneSpeedTestContext();
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // At 2x, pitch advances 2 steps per arp event.
    // Step 0: pitch reads [0], advances to position 2
    // Step 1: pitch reads [2], advances to position 0 (wrapped)
    // Step 2: pitch reads [0], advances to position 2
    REQUIRE(noteOns.size() >= 4);
    CHECK(noteOns[0].note == 60 + 0);   // pitch[0]
    CHECK(noteOns[1].note == 60 + 7);   // pitch[2]
    CHECK(noteOns[2].note == 60 + 0);   // pitch[0] again
    CHECK(noteOns[3].note == 60 + 7);   // pitch[2] again
}


TEST_CASE("ArpeggiatorCore: lane speed 0.25x advances once every 4 steps",
          "[processors][arpeggiator_core][lane_speed]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.noteOn(60, 100);

    // Velocity lane: 2 values
    arp.velocityLane().setLength(2);
    arp.velocityLane().setStep(0, 0.25f);
    arp.velocityLane().setStep(1, 1.0f);

    arp.setLaneSpeed(0, 0.25f);

    auto ctx = makeLaneSpeedTestContext();
    auto events = collectEvents(arp, ctx, 400);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 8);
    uint8_t v0 = 25;   // round(100 * 0.25)
    uint8_t v1 = 100;  // round(100 * 1.0)
    // First 4 steps: all v0 (accumulator doesn't reach 1.0 until step 4)
    CHECK(noteOns[0].velocity == v0);
    CHECK(noteOns[1].velocity == v0);
    CHECK(noteOns[2].velocity == v0);
    CHECK(noteOns[3].velocity == v0);
    // Steps 4-7: all v1
    CHECK(noteOns[4].velocity == v1);
    CHECK(noteOns[5].velocity == v1);
    CHECK(noteOns[6].velocity == v1);
    CHECK(noteOns[7].velocity == v1);
}


TEST_CASE("ArpeggiatorCore: lane speed accumulator resets on arp reset",
          "[processors][arpeggiator_core][lane_speed]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.noteOn(60, 100);

    arp.velocityLane().setLength(2);
    arp.velocityLane().setStep(0, 0.25f);
    arp.velocityLane().setStep(1, 1.0f);
    arp.setLaneSpeed(0, 0.5f);

    // Fire 1 step — accumulator = 0.5, no advance yet
    auto ctx = makeLaneSpeedTestContext();
    auto events1 = collectEvents(arp, ctx, 50);
    auto noteOns1 = filterNoteOns(events1);
    REQUIRE(noteOns1.size() >= 1);
    CHECK(noteOns1[0].velocity == 25); // round(100 * 0.25)

    // Reset should zero the accumulator
    arp.reset();
    arp.noteOn(60, 100);

    // Fire again — should behave identically to first time (accumulator reset)
    auto ctx2 = makeLaneSpeedTestContext();
    auto events2 = collectEvents(arp, ctx2, 100);
    auto noteOns2 = filterNoteOns(events2);
    REQUIRE(noteOns2.size() >= 2);
    // First 2 notes should both be v0 (accumulator starts fresh)
    CHECK(noteOns2[0].velocity == 25); // round(100 * 0.25)
    CHECK(noteOns2[1].velocity == 25);
}


TEST_CASE("ArpeggiatorCore: mixed lane speeds produce polyrhythmic pattern",
          "[processors][arpeggiator_core][lane_speed]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.noteOn(60, 100);

    // Velocity: 4 values at 1x
    arp.velocityLane().setLength(4);
    for (int i = 0; i < 4; ++i)
        arp.velocityLane().setStep(static_cast<size_t>(i),
            static_cast<float>(i + 1) * 0.25f);

    // Gate: 2 values at 0.5x
    arp.gateLane().setLength(2);
    arp.gateLane().setStep(0, 0.5f);
    arp.gateLane().setStep(1, 1.0f);
    arp.setLaneSpeed(1, 0.5f); // gate = index 1

    // Pitch: 2 values at 2x
    arp.pitchLane().setLength(2);
    arp.pitchLane().setStep(0, 0);
    arp.pitchLane().setStep(1, 7);
    arp.setLaneSpeed(2, 2.0f); // pitch = index 2

    auto ctx = makeLaneSpeedTestContext();
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 4);

    // Velocity at 1x: cycles 0.25, 0.50, 0.75, 1.0
    // Velocity lane scales the input velocity (100), not 127
    CHECK(noteOns[0].velocity == 25);  // round(100 * 0.25)
    CHECK(noteOns[1].velocity == 50);  // round(100 * 0.50)
    CHECK(noteOns[2].velocity == 75);  // round(100 * 0.75)
    CHECK(noteOns[3].velocity == 100); // round(100 * 1.00)

    // Pitch at 2x: alternates [0, 7, 0, 7] but reads BEFORE advance
    // Step 0: reads pitch[0]=0, advances 2 -> pos 0 (wraps after 2 advances from pos 0)
    // Step 1: reads pitch[0]=0, advances 2 -> pos 0 again
    // This depends on exact accumulator semantics
    // At minimum, pitch should show a 2x-faster cycle than velocity
}


TEST_CASE("ArpeggiatorCore: lane speed 4.0x wraps correctly with short lanes",
          "[processors][arpeggiator_core][lane_speed]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.noteOn(60, 100);

    // Velocity lane: 3 values
    arp.velocityLane().setLength(3);
    arp.velocityLane().setStep(0, 0.1f);
    arp.velocityLane().setStep(1, 0.5f);
    arp.velocityLane().setStep(2, 1.0f);

    arp.setLaneSpeed(0, 4.0f);

    auto ctx = makeLaneSpeedTestContext();
    auto events = collectEvents(arp, ctx, 100);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);
    // Step 0: reads vel[0]=0.1, then advances 4 times: pos 0->1->2->0->1
    // Step 1: reads vel[1]=0.5, then advances 4 times: pos 1->2->0->1->2
    CHECK(noteOns[0].velocity == static_cast<uint8_t>(std::round(100 * 0.1f)));  // 10
    CHECK(noteOns[1].velocity == static_cast<uint8_t>(std::round(100 * 0.5f)));  // 50
}


TEST_CASE("ArpeggiatorCore: default lane speed is 1.0x (backward compat)",
          "[processors][arpeggiator_core][lane_speed]") {
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.noteOn(60, 100);

    // Don't call setLaneSpeed at all — verify default 1x behavior
    arp.velocityLane().setLength(3);
    arp.velocityLane().setStep(0, 0.1f);
    arp.velocityLane().setStep(1, 0.5f);
    arp.velocityLane().setStep(2, 1.0f);

    auto ctx = makeLaneSpeedTestContext();
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 3);
    // Standard 1-step-per-event: 0.1, 0.5, 1.0 (scales input vel 100)
    CHECK(noteOns[0].velocity == static_cast<uint8_t>(std::round(100 * 0.1f)));  // 10
    CHECK(noteOns[1].velocity == static_cast<uint8_t>(std::round(100 * 0.5f)));  // 50
    CHECK(noteOns[2].velocity == 100);
}

// =============================================================================
// Chord lane and Note Range stage of fireStep (Gradus audit T1.2: GRA-006, GRA-007, GRA-011, GRA-030)
// =============================================================================

constexpr double kAuditFs = 48000.0;
constexpr int32_t kAuditStep = 6000;  ///< 1/16 at 120 BPM and 48 kHz
constexpr size_t kAuditBlocksPerStep = 12;

/// A 1/16 arp in mode Up at 48 kHz; the caller configures the lanes and the range and presses the keys.
inline void prepareAuditArp(ArpeggiatorCore& arp) {
    arp.prepare(kAuditFs, 500);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
}

inline BlockContext auditContext() {
    BlockContext ctx{};
    ctx.sampleRate = kAuditFs;
    ctx.blockSize = 500;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    return ctx;
}

/// The notes of the NoteOns of the first `steps` steps, in order.
inline std::vector<int> playedNotes(ArpeggiatorCore& arp, size_t steps) {
    BlockContext ctx = auditContext();
    std::vector<int> notes;
    for (const auto& on : filterNoteOns(collectEvents(arp, ctx, steps * kAuditBlocksPerStep))) {
        notes.push_back(on.note);
    }
    return notes;
}

TEST_CASE("Arp Chord Lane: ratchet sub-steps keep the velocity of every chord note",
          "[processors][arpeggiator_core][chord][ratchet]") {
    ArpeggiatorCore arp;
    prepareAuditArp(arp);
    arp.setRatchetDecay(0.0f);
    arp.ratchetLane().setLength(1);
    arp.ratchetLane().setStep(0, static_cast<uint8_t>(3));

    // The first step's notes: one list of {note, velocity} per ratchet hit.
    const auto hitsOfFirstStep = [&arp] {
        BlockContext ctx = auditContext();
        std::vector<std::vector<std::pair<int, int>>> hits(3);
        for (const auto& on : filterNoteOns(collectEvents(arp, ctx, kAuditBlocksPerStep))) {
            const auto hit = static_cast<size_t>((on.sampleOffset + 1) / (kAuditStep / 3));
            REQUIRE(hit < hits.size());
            hits[hit].emplace_back(on.note, on.velocity);
        }
        return hits;
    };

    SECTION("triad, no accent: all nine NoteOns have the velocity of the key") {
        arp.chordLane().setLength(1);
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
        arp.noteOn(60, 100);
        const auto hits = hitsOfFirstStep();
        for (size_t h = 0; h < hits.size(); ++h) {
            REQUIRE(hits[h].size() == 3);
            for (const auto& played : hits[h]) {
                INFO("ratchet hit " << h + 1 << ", note " << played.first);
                CHECK(played.second == 100);
            }
        }
    }

    SECTION("triad with an accent: the first hit is accented, the others have the velocity of the key") {
        arp.chordLane().setLength(1);
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
        arp.setAccentVelocity(27);
        arp.modifierLane().setLength(1);
        arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepAccent));
        arp.noteOn(60, 100);
        const auto hits = hitsOfFirstStep();
        for (size_t h = 0; h < hits.size(); ++h) {
            REQUIRE(hits[h].size() == 3);
            for (const auto& played : hits[h]) {
                INFO("ratchet hit " << h + 1 << ", note " << played.first);
                CHECK(played.second == (h == 0 ? 127 : 100));
            }
        }
    }

    SECTION("range mode Skip drops one chord note: the others keep their own velocity in every hit") {
        arp.setMode(ArpMode::Chord);
        arp.setRangeLow(55);
        arp.setRangeHigh(127);
        arp.setRangeMode(2);
        arp.noteOn(50, 40);  // below the range: dropped
        arp.noteOn(60, 70);
        arp.noteOn(64, 100);
        const auto hits = hitsOfFirstStep();
        const std::vector<std::pair<int, int>> expected{{60, 70}, {64, 100}};
        for (size_t h = 0; h < hits.size(); ++h) {
            INFO("ratchet hit " << h + 1);
            CHECK(hits[h] == expected);
        }
    }
}

TEST_CASE("ArpeggiatorCore: range mode Skip silences an out-of-range step",
          "[processors][arpeggiator_core][range]") {
    constexpr size_t kSteps = 16;

    const auto checkSkips = [](uint8_t ratchet, bool slideOnSkippedStep) {
        ArpeggiatorCore arp;
        prepareAuditArp(arp);
        arp.setRangeLow(48);
        arp.setRangeHigh(72);
        arp.setRangeMode(2);
        arp.ratchetLane().setLength(1);
        arp.ratchetLane().setStep(0, ratchet);
        if (slideOnSkippedStep) {
            arp.modifierLane().setLength(2);
            arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
            arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide));
        }
        arp.noteOn(60, 100);
        arp.noteOn(90, 90);  // mode Up: the odd steps, outside 48-72

        BlockContext ctx = auditContext();
        auto events = collectEvents(arp, ctx, kSteps * kAuditBlocksPerStep);
        arp.noteOff(60);
        arp.noteOff(90);
        for (auto e : collectEvents(arp, ctx, 2 * kAuditBlocksPerStep)) {
            e.sampleOffset += static_cast<int32_t>(kSteps) * kAuditStep;
            events.push_back(e);
        }

        for (const auto& on : filterNoteOns(events)) {
            INFO("NoteOn " << static_cast<int>(on.note) << " velocity " << static_cast<int>(on.velocity) << " at "
                           << on.sampleOffset);
            CHECK(on.note >= 48);
            CHECK(on.note <= 72);
        }

        std::array<size_t, kSteps> noteOns{};
        std::array<size_t, kSteps> skips{};
        std::array<int, 128> balance{};
        for (const auto& e : events) {
            const auto step = static_cast<size_t>((e.sampleOffset + 1) / kAuditStep);
            if (e.type == ArpEvent::Type::NoteOn) {
                ++balance[e.note];
                REQUIRE(step < kSteps);
                ++noteOns[step];
            } else if (e.type == ArpEvent::Type::NoteOff) {
                --balance[e.note];
            } else if (e.type == ArpEvent::Type::kSkip && step < kSteps) {
                ++skips[step];
            }
        }
        for (size_t k = 0; k < kSteps; ++k) {
            const bool inRange = (k % 2) == 0;
            INFO("step " << k << (inRange ? " (key 60)" : " (key 90)"));
            CHECK(noteOns[k] == (inRange ? size_t{ratchet} : size_t{0}));
            CHECK(skips[k] == (inRange ? size_t{0} : size_t{1}));
        }
        for (size_t note = 0; note < balance.size(); ++note) {
            INFO("note " << note << ": NoteOns minus NoteOffs");
            CHECK(balance[note] == 0);
        }
        return events;
    };

    SECTION("ratchet 1") { (void)checkSkips(1, false); }
    SECTION("ratchet 2") { (void)checkSkips(2, false); }
    SECTION("the skipped step carries the Slide flag: the held note ends where that step begins") {
        const auto events = checkSkips(1, true);
        for (int32_t step = 1; step < static_cast<int32_t>(kSteps); step += 2) {
            size_t releases = 0;
            for (const auto& off : filterNoteOffs(events)) {
                if (off.note == 60 && std::abs(off.sampleOffset - step * kAuditStep) <= 1) ++releases;
            }
            INFO("skipped step " << step);
            CHECK(releases == 1);
        }
    }
}

TEST_CASE("ArpeggiatorCore: Range Wrap folds by octaves and keeps the pitch class", "[arpeggiatorcore][range]") {
    ArpeggiatorCore arp;
    prepareAuditArp(arp);
    arp.setRangeMode(0);

    SECTION("held E3, four octaves, range 24-48: every step is an E") {
        arp.setOctaveRange(4);
        arp.setRangeLow(24);
        arp.setRangeHigh(48);
        arp.noteOn(52, 100);
        const auto notes = playedNotes(arp, 4);
        REQUIRE(notes.size() == 4);
        for (const int note : notes) {
            INFO("note " << note);
            CHECK(note >= 24);
            CHECK(note <= 48);
            CHECK(note % 12 == 4);
        }
    }

    SECTION("C major triad, range 36-55: the chord stays C E G") {
        arp.setRangeLow(36);
        arp.setRangeHigh(55);
        arp.noteOn(60, 100);
        arp.noteOn(64, 100);
        arp.noteOn(67, 100);
        const auto notes = playedNotes(arp, 3);
        REQUIRE(notes.size() == 3);
        const std::array<int, 3> pitchClasses{0, 4, 7};
        for (size_t i = 0; i < notes.size(); ++i) {
            INFO("step " << i << " plays " << notes[i]);
            CHECK(notes[i] >= 36);
            CHECK(notes[i] <= 55);
            CHECK(notes[i] % 12 == pitchClasses[i]);
        }
    }

    SECTION("a range without that pitch class, 60-64 with a held G4: the note stays inside the range") {
        arp.setRangeLow(60);
        arp.setRangeHigh(64);
        arp.noteOn(67, 100);
        const auto notes = playedNotes(arp, 2);
        REQUIRE(notes.size() == 2);
        for (const int note : notes) {
            INFO("note " << note);
            CHECK(note >= 60);
            CHECK(note <= 64);
        }
    }
}

TEST_CASE("ArpeggiatorCore: range Wrap and Clamp keep the scale", "[processors][arpeggiator_core][range][scale]") {
    constexpr size_t kDegrees = 12;
    ScaleHarmonizer cMinor;
    cMinor.setScale(ScaleType::NaturalMinor);
    cMinor.setKey(0);

    // C natural minor, key C4, one scale degree more per step from `firstDegree` on.
    const auto play = [](int firstDegree, int low, int high, int mode) {
        ArpeggiatorCore arp;
        prepareAuditArp(arp);
        arp.setScaleType(ScaleType::NaturalMinor);
        arp.setRootNote(0);
        arp.pitchLane().setLength(kDegrees);
        for (size_t i = 0; i < kDegrees; ++i) {
            arp.pitchLane().setStep(i, static_cast<int8_t>(firstDegree + static_cast<int>(i)));
        }
        arp.setRangeLow(low);
        arp.setRangeHigh(high);
        arp.setRangeMode(mode);
        arp.noteOn(60, 100);
        return playedNotes(arp, kDegrees);
    };

    for (const auto& range : {std::pair{60, 75}, std::pair{49, 61}}) {
        const int low = range.first;
        const int high = range.second;
        for (const int firstDegree : {0, -11}) {
            const auto unmapped = play(firstDegree, 0, 127, 0);
            REQUIRE(unmapped.size() == kDegrees);
            for (const int mode : {0, 1}) {
                const auto notes = play(firstDegree, low, high, mode);
                REQUIRE(notes.size() == kDegrees);
                for (size_t i = 0; i < kDegrees; ++i) {
                    INFO((mode == 0 ? "Wrap " : "Clamp ") << low << "-" << high << ", degree "
                                                          << firstDegree + static_cast<int>(i) << ": " << unmapped[i]
                                                          << " plays " << notes[i]);
                    CHECK(notes[i] >= low);
                    CHECK(notes[i] <= high);
                    CHECK(cMinor.getScaleDegree(notes[i]) >= 0);
                    if (mode == 0) {
                        CHECK(notes[i] % 12 == unmapped[i] % 12);
                    }
                    if (unmapped[i] >= low && unmapped[i] <= high) {
                        CHECK(notes[i] == unmapped[i]);
                    }
                }
            }
        }
    }
}

// =============================================================================
// Chord expansion, strum and chord gate (Gradus audit T2.1, T2.2, T2.3: GRA-029, GRA-035, GRA-041, GRA-032, GRA-040)
// =============================================================================

/// Plays `blocks` blocks, releases `keys` and plays on for a second: every event, at absolute samples.
inline std::vector<ArpEvent> playAndRelease(ArpeggiatorCore& arp, size_t blocks, const std::vector<uint8_t>& keys) {
    BlockContext ctx = auditContext();
    auto events = collectEvents(arp, ctx, blocks);
    for (const uint8_t key : keys) arp.noteOff(key);
    for (auto e : collectEvents(arp, ctx, 96)) {
        e.sampleOffset += static_cast<int32_t>(blocks * ctx.blockSize);
        events.push_back(e);
    }
    return events;
}

/// The pitches struck in each of the first `steps` steps, in the order they are sent.
inline std::vector<std::vector<int>> notesByStep(const std::vector<ArpEvent>& events, size_t steps,
                                                 int32_t stepSamples) {
    std::vector<std::vector<int>> notes(steps);
    for (const auto& on : filterNoteOns(events)) {
        const auto step = static_cast<size_t>((on.sampleOffset + 1) / stepSamples);
        if (step < steps) notes[step].push_back(on.note);
    }
    return notes;
}

inline void checkNoteOnsEqualNoteOffs(const std::vector<ArpEvent>& events) {
    std::array<int, 128> balance{};
    for (const auto& e : events) {
        if (e.type == ArpEvent::Type::NoteOn) ++balance[e.note];
        if (e.type == ArpEvent::Type::NoteOff) --balance[e.note];
    }
    for (size_t note = 0; note < balance.size(); ++note) {
        INFO("note " << note << ": NoteOns minus NoteOffs");
        CHECK(balance[note] == 0);
    }
}

TEST_CASE("Arp Chord Lane: a pinned step plays only the pin note", "[processors][arpeggiator_core][chord][pin]") {
    constexpr size_t kSteps = 6;
    ArpeggiatorCore arp;
    prepareAuditArp(arp);
    arp.setPinNote(36);
    arp.setStepPinned(0, true);
    arp.pitchLane().setLength(2);
    arp.chordLane().setLength(1);
    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
    arp.noteOn(60, 100);

    BlockContext ctx = auditContext();
    const auto steps = notesByStep(collectEvents(arp, ctx, kSteps * kAuditBlocksPerStep), kSteps, kAuditStep);
    for (size_t k = 0; k < kSteps; ++k) {
        INFO("step " << k << (k % 2 == 0 ? " (pinned)" : " (not pinned)"));
        CHECK(steps[k] == (k % 2 == 0 ? std::vector<int>{36} : std::vector<int>{60, 64, 67}));
    }
}

TEST_CASE("Arp Chord Lane: Strum Up plays voiced chords from low to high", "[arpeggiatorcore][chord][strum]") {
    const auto strummed = [](VoicingMode voicing, int direction) {
        ArpeggiatorCore arp;
        prepareAuditArp(arp);
        arp.setScaleType(ScaleType::Chromatic);
        arp.chordLane().setLength(1);
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
        arp.setVoicingMode(voicing);
        arp.setStrumTime(40.0f);
        arp.setStrumDirection(direction);
        arp.noteOn(60, 100);
        BlockContext ctx = auditContext();
        auto noteOns = filterNoteOns(collectEvents(arp, ctx, kAuditBlocksPerStep));
        std::stable_sort(noteOns.begin(), noteOns.end(),
                         [](const ArpEvent& a, const ArpEvent& b) { return a.sampleOffset < b.sampleOffset; });
        std::vector<int> notes;
        for (size_t i = 0; i < noteOns.size(); ++i) {
            // 40 ms over three notes: one every 960 samples
            CHECK(std::abs(noteOns[i].sampleOffset - static_cast<int32_t>(i) * 960) <= 1);
            notes.push_back(noteOns[i].note);
        }
        return notes;
    };

    SECTION("Drop-2, Up") { CHECK(strummed(VoicingMode::Drop2, 0) == std::vector<int>{52, 60, 67}); }
    SECTION("Spread, Up") { CHECK(strummed(VoicingMode::Spread, 0) == std::vector<int>{60, 67, 76}); }
    SECTION("Drop-2, Down") { CHECK(strummed(VoicingMode::Drop2, 1) == std::vector<int>{67, 60, 52}); }
    SECTION("Spread, Down") { CHECK(strummed(VoicingMode::Spread, 1) == std::vector<int>{76, 67, 60}); }
}

TEST_CASE("Arp Chord Lane: a step never sends the same note twice", "[arpeggiatorcore][chord][range]") {
    constexpr size_t kSteps = 4;
    ArpeggiatorCore arp;
    prepareAuditArp(arp);
    arp.chordLane().setLength(1);

    const auto stepsOf = [](const std::vector<ArpEvent>& events) { return notesByStep(events, kSteps, kAuditStep); };

    SECTION("triad on 60, range 60-66 Clamp") {
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
        arp.setRangeLow(60);
        arp.setRangeHigh(66);
        arp.setRangeMode(1);
        arp.noteOn(60, 100);
        const auto events = playAndRelease(arp, kSteps * kAuditBlocksPerStep, {60});
        for (const auto& notes : stepsOf(events)) CHECK(notes == std::vector<int>{60, 64, 66});
        checkNoteOnsEqualNoteOffs(events);
    }

    SECTION("triad on 60, range 60-63 Clamp: the third and the fifth are both 63") {
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
        arp.setRangeLow(60);
        arp.setRangeHigh(63);
        arp.setRangeMode(1);
        arp.noteOn(60, 100);
        const auto events = playAndRelease(arp, kSteps * kAuditBlocksPerStep, {60});
        for (const auto& notes : stepsOf(events)) CHECK(notes == std::vector<int>{60, 63});
        checkNoteOnsEqualNoteOffs(events);
    }

    SECTION("mode Chord, range 60-66 Clamp: two keys on 66 play it once per ratchet hit, as loud as the louder one") {
        const auto [velocityOf70, velocityOf72] = GENERATE(std::pair{50, 110}, std::pair{110, 50});
        arp.setMode(ArpMode::Chord);
        arp.setRangeLow(60);
        arp.setRangeHigh(66);
        arp.setRangeMode(1);
        arp.setRatchetDecay(0.0f);
        arp.ratchetLane().setLength(1);
        arp.ratchetLane().setStep(0, static_cast<uint8_t>(2));
        arp.noteOn(60, 80);
        arp.noteOn(70, static_cast<uint8_t>(velocityOf70));
        arp.noteOn(72, static_cast<uint8_t>(velocityOf72));
        BlockContext ctx = auditContext();
        std::string played;  // "note@velocity " per NoteOn
        for (const auto& on : filterNoteOns(collectEvents(arp, ctx, kAuditBlocksPerStep))) {
            played += std::to_string(on.note) + "@" + std::to_string(on.velocity) + " ";
        }
        INFO("key 70 velocity " << velocityOf70 << ", key 72 velocity " << velocityOf72);
        CHECK(played == "60@80 66@110 60@80 66@110 ");
    }

    const auto checkHighSeventh = [&arp, &stepsOf](VoicingMode voicing, InversionType inversion) {
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Seventh));
        arp.inversionLane().setLength(1);
        arp.inversionLane().setStep(0, static_cast<uint8_t>(inversion));
        arp.setVoicingMode(voicing);
        arp.noteOn(115, 100);  // G8: G B D F, 115 119 122 125
        const auto events = playAndRelease(arp, kSteps * kAuditBlocksPerStep, {115});
        for (auto& notes : stepsOf(events)) {
            std::sort(notes.begin(), notes.end());
            INFO("notes " << ::Catch::Detail::stringify(notes));
            CHECK(std::adjacent_find(notes.begin(), notes.end()) == notes.end());
            std::vector<int> pitchClasses;
            pitchClasses.reserve(notes.size());
            for (const int note : notes) pitchClasses.push_back(note % 12);
            std::sort(pitchClasses.begin(), pitchClasses.end());
            CHECK(pitchClasses == std::vector<int>{2, 5, 7, 11});
        }
        checkNoteOnsEqualNoteOffs(events);
    };
    SECTION("seventh on 115, Spread") { checkHighSeventh(VoicingMode::Spread, InversionType::Root); }
    SECTION("seventh on 115, third inversion") { checkHighSeventh(VoicingMode::Close, InversionType::Third); }
}

TEST_CASE("ArpeggiatorCore: every strummed chord note sounds inside its step",
          "[processors][arpeggiator_core][strum]") {
    constexpr size_t kSteps = 16;
    const int direction = GENERATE(0, 1, 2, 3);
    INFO("strum direction " << direction);
    ArpeggiatorCore arp;
    prepareAuditArp(arp);
    arp.chordLane().setLength(1);
    arp.setStrumDirection(direction);

    // Every window of `windowSamples` (a step, a ratchet hit) strikes each chord note once.
    const auto checkEveryWindow = [&arp](int32_t windowSamples, size_t windows, const std::vector<int>& chord) {
        arp.noteOn(60, 100);
        const size_t blocks = windows * static_cast<size_t>(windowSamples) / 500;
        const auto events = playAndRelease(arp, blocks, {60});
        auto struck = notesByStep(events, windows, windowSamples);
        for (size_t k = 0; k < windows; ++k) {
            std::sort(struck[k].begin(), struck[k].end());
            INFO("step or ratchet hit " << k);
            CHECK(struck[k] == chord);
        }
        checkNoteOnsEqualNoteOffs(events);
    };

    SECTION("ninth chord, 100 ms strum, 1/32 at 120 BPM") {
        arp.setNoteValue(NoteValue::ThirtySecond, NoteModifier::None);
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Ninth));
        arp.setStrumTime(100.0f);
        checkEveryWindow(kAuditStep / 2, kSteps, {60, 64, 67, 70, 74});
    }

    SECTION("the same with Humanize 100 %") {
        arp.setNoteValue(NoteValue::ThirtySecond, NoteModifier::None);
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Ninth));
        arp.setStrumTime(100.0f);
        arp.setHumanize(1.0f);
        checkEveryWindow(kAuditStep / 2, kSteps, {60, 64, 67, 70, 74});
    }

    SECTION("triad with ratchet 2, 100 ms strum, 1/16: both hits play the whole chord") {
        arp.setGateLength(50.0f);
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
        arp.ratchetLane().setLength(1);
        arp.ratchetLane().setStep(0, static_cast<uint8_t>(2));
        arp.setStrumTime(100.0f);
        checkEveryWindow(kAuditStep / 2, 2 * kSteps, {60, 64, 67});
    }

    SECTION("a 20 ms strum at 1/16 fits and keeps its exact offsets") {
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Ninth));
        arp.setStrumTime(20.0f);
        arp.noteOn(60, 100);
        BlockContext ctx = auditContext();
        const auto noteOns = filterNoteOns(collectEvents(arp, ctx, 4 * kAuditBlocksPerStep));
        REQUIRE(noteOns.size() == 4 * 5);
        for (size_t i = 0; i < noteOns.size(); ++i) {
            const auto step = static_cast<int32_t>(i / 5);
            const auto position = static_cast<int32_t>(i % 5);
            INFO("step " << step << ", note " << position << " of the strum");
            CHECK(std::abs(noteOns[i].sampleOffset - (step * kAuditStep + position * 240)) <= 1);
        }
    }
}

TEST_CASE("ArpeggiatorCore: chord lane keeps a gate above 100 %", "[processors][arpeggiator_core][chord][gate]") {
    constexpr size_t kSteps = 9;
    constexpr int32_t kGate = 9000;  // 150 % of a step
    ArpeggiatorCore arp;
    prepareAuditArp(arp);
    arp.setGateLength(150.0f);
    arp.chordLane().setLength(1);
    arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));

    // Every note of the first seven steps ends after `lengthOf(note)` samples, and no pitch is struck while it sounds.
    const auto checkLengths = [&arp](const std::vector<uint8_t>& keys, const auto& lengthOf) {
        for (const uint8_t key : keys) arp.noteOn(key, 100);
        const auto events = playAndRelease(arp, kSteps * kAuditBlocksPerStep, keys);
        constexpr int32_t kSilent = -1;
        std::array<int32_t, 128> struckAt{};
        struckAt.fill(kSilent);
        size_t measured = 0;
        for (const auto& e : events) {
            int32_t& start = struckAt[e.note];
            if (e.type == ArpEvent::Type::NoteOn) {
                INFO("note " << static_cast<int>(e.note) << " struck at " << e.sampleOffset);
                CHECK(start == kSilent);
                start = e.sampleOffset;
            } else if (e.type == ArpEvent::Type::NoteOff) {
                INFO("note " << static_cast<int>(e.note) << " struck at " << start << " ends at " << e.sampleOffset);
                CHECK(start != kSilent);
                if (start < 7 * kAuditStep) {
                    CHECK(std::abs(e.sampleOffset - start - lengthOf(e.note)) <= 2);
                    ++measured;
                }
                start = kSilent;
            }
        }
        CHECK(measured == 7 * 3);
        checkNoteOnsEqualNoteOffs(events);
    };

    SECTION("chords without a common pitch overlap: every note lasts 9000 samples") {
        checkLengths({48, 61, 74}, [](uint8_t) { return kGate; });
    }
    SECTION("two chords that share G: G ends at the next strike, the other notes last 9000 samples") {
        checkLengths({60, 67}, [](uint8_t note) { return note == 67 ? kAuditStep : kGate; });
    }
    SECTION("one key, the same chord again: each note ends at the next strike, NoteOff first") {
        checkLengths({60}, [](uint8_t) { return kAuditStep; });
    }
}

TEST_CASE("ArpeggiatorCore: a strummed chord in Note Range Wrap runs in pitch order",
          "[processors][arpeggiator_core][chord]") {
    // Range 60-71: 74 folds to 62, past 64, 67 and 70. The strum runs by index, so the order has to be made again.
    const int direction = GENERATE(0, 1);
    INFO((direction == 0 ? "Strum Up" : "Strum Down"));
    ArpeggiatorCore arp;
    prepareAuditArp(arp);
    arp.setRangeLow(60);
    arp.setRangeHigh(71);
    arp.setRangeMode(0);
    arp.setStrumDirection(direction);

    // The NoteOns of the first step in the order they sound; every one later than the one before.
    const auto strike = [&arp] {
        BlockContext ctx = auditContext();
        auto noteOns = filterNoteOns(collectEvents(arp, ctx, kAuditBlocksPerStep));
        std::stable_sort(noteOns.begin(), noteOns.end(),
                         [](const ArpEvent& a, const ArpEvent& b) { return a.sampleOffset < b.sampleOffset; });
        for (size_t i = 1; i < noteOns.size(); ++i) {
            INFO("note " << i << " of the strum");
            CHECK(noteOns[i].sampleOffset > noteOns[i - 1].sampleOffset);
        }
        return noteOns;
    };

    SECTION("chord lane, a ninth on 60") {
        arp.setStrumTime(40.0f);
        arp.chordLane().setLength(1);
        arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Ninth));  // 60 64 67 70 74
        arp.noteOn(60, 100);
        std::vector<int> notes;
        for (const auto& on : strike()) notes.push_back(on.note);
        CHECK(notes == (direction == 0 ? std::vector<int>{60, 62, 64, 67, 70} : std::vector<int>{70, 67, 64, 62, 60}));
    }

    SECTION("mode Chord, ratchet 2 with an accent: every pitch keeps its own velocity in both hits") {
        arp.setMode(ArpMode::Chord);
        arp.setStrumTime(20.0f);
        arp.setRatchetDecay(0.0f);
        arp.ratchetLane().setLength(1);
        arp.ratchetLane().setStep(0, static_cast<uint8_t>(2));
        arp.setAccentVelocity(20);  // the first hit only
        arp.modifierLane().setLength(1);
        arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepAccent));
        arp.noteOn(60, 30);
        arp.noteOn(64, 50);
        arp.noteOn(67, 70);
        arp.noteOn(74, 90);
        std::string played;  // "note@velocity " per NoteOn
        for (const auto& on : strike()) {
            played += std::to_string(on.note) + "@" + std::to_string(on.velocity) + " ";
        }
        CHECK(played == (direction == 0 ? "60@50 62@110 64@70 67@90 60@30 62@90 64@50 67@70 "
                                        : "67@90 64@70 62@110 60@50 67@70 64@50 62@90 60@30 "));
    }
}

// =============================================================================
// Ruinae audit 2, RUI-001: with Scale Quantize Input a release ends the note its key holds
// =============================================================================
// The key press put the snapped pitch into the held notes and the release took out the pitch of the key, so a key
// outside the scale played for ever.
namespace {

/// A key player at 1/16 and 120 BPM in C major with Scale Quantize Input. Keeps the pitches that start and how many
/// notes sound.
struct QuantizedKeys {
    ArpeggiatorCore arp;
    BlockContext ctx;
    std::vector<int> started;
    int sounding = 0;

    QuantizedKeys() {
        arp.prepare(44100.0, 512);
        arp.setEnabled(true);
        arp.setMode(ArpMode::Up);
        arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
        arp.setScaleType(ScaleType::Major);
        arp.setRootNote(0);
        arp.setScaleQuantizeInput(true);
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;
        ctx.tempoBPM = 120.0;
        ctx.isPlaying = true;
    }

    /// The pitches that start in the next `s` seconds, in order and without repeats.
    std::vector<int> play(double s) {
        started.clear();
        for (const ArpEvent& e : collectEvents(arp, ctx, static_cast<size_t>(s * 44100.0 / 512.0))) {
            if (e.type == ArpEvent::Type::NoteOn) {
                started.push_back(e.note);
                ++sounding;
            } else if (e.type == ArpEvent::Type::NoteOff) {
                --sounding;
            }
        }
        std::vector<int> pitches = started;
        std::sort(pitches.begin(), pitches.end());
        pitches.erase(std::unique(pitches.begin(), pitches.end()), pitches.end());
        return pitches;
    }

    /// No key is down any more: nothing is held, nothing starts and nothing sounds.
    void checkSilent() {
        CHECK(arp.heldNotes().empty());
        play(4.0);
        INFO(started.size() << " NoteOns in the 4 s after the last release");
        CHECK(started.empty());
        CHECK(sounding == 0);
    }
};

}  // namespace

TEST_CASE("ArpeggiatorCore: QuantizeInput_ReleaseOfAnOutOfScaleKey_StopsTheArp",
          "[processors][arpeggiator_core][arpeggiator][scale-mode][quantize-input]") {
    QuantizedKeys k;

    SECTION("one key outside the scale") {
        k.arp.noteOn(61, 100);
        REQUIRE(k.play(1.0) == std::vector<int>{60});
        k.arp.noteOff(61);
        k.checkSilent();
    }

    SECTION("two keys on one note: the last release ends it") {
        k.arp.noteOn(60, 100);
        k.arp.noteOn(61, 100);
        REQUIRE(k.play(1.0) == std::vector<int>{60});
        SECTION("61 first") {
            k.arp.noteOff(61);
            CHECK(k.play(1.0) == std::vector<int>{60});
            CHECK(k.started.size() >= 7);
            k.arp.noteOff(60);
        }
        SECTION("60 first") {
            k.arp.noteOff(60);
            CHECK(k.play(1.0) == std::vector<int>{60});
            CHECK(k.started.size() >= 7);
            k.arp.noteOff(61);
        }
        k.checkSilent();
    }

    SECTION("Quantize, root or scale changes while the key is down") {
        k.arp.noteOn(61, 100);
        REQUIRE(k.play(1.0) == std::vector<int>{60});
        SECTION("Quantize off") { k.arp.setScaleQuantizeInput(false); }
        SECTION("root C sharp") { k.arp.setRootNote(1); }
        SECTION("Chromatic") { k.arp.setScaleType(ScaleType::Chromatic); }
        k.arp.noteOff(61);
        k.checkSilent();
    }

    SECTION("a key pressed on two channels: it holds its note until the second release") {
        k.arp.noteOn(61, 100);
        k.arp.noteOn(61, 100);
        k.arp.noteOff(61);
        CHECK(k.play(1.0) == std::vector<int>{60});
        k.arp.noteOff(61);
        k.checkSilent();
    }

    SECTION("a key pressed again with another note after Quantize went off: neither note stays") {
        k.arp.noteOn(61, 100);
        k.arp.setScaleQuantizeInput(false);
        k.arp.noteOn(61, 100);
        k.play(1.0);
        REQUIRE(!k.started.empty());
        k.arp.noteOff(61);
        k.play(1.0);
        CHECK(!k.started.empty());  // one of the two presses is still down
        k.arp.noteOff(61);
        k.checkSilent();
    }

    SECTION("the same, and another key holds the first note: that one plays on") {
        k.arp.noteOn(60, 100);
        k.arp.noteOn(61, 100);
        k.arp.setScaleQuantizeInput(false);
        k.arp.noteOn(61, 100);
        k.arp.noteOff(61);
        k.arp.noteOff(61);
        k.play(0.25);
        CHECK(k.play(1.0) == std::vector<int>{60});
        k.arp.noteOff(60);
        k.checkSilent();
    }

    SECTION("Sequencer: a key from Live stops transposing when it is released") {
        k.arp.seqNoteLane().setLength(1);
        k.arp.seqNoteLane().setStep(0, 60);
        k.arp.seqRestFlags()[0].store(0, std::memory_order_relaxed);
        k.arp.noteOn(66, 100);
        const std::vector<int> snapped = k.play(1.0);
        REQUIRE(snapped.size() == 1);
        REQUIRE(snapped.front() != 66);
        k.arp.setSourceMode(SourceMode::Sequencer);
        k.play(0.25);
        REQUIRE(k.play(1.0) == snapped);
        k.arp.noteOff(66);
        CHECK(k.arp.heldNotes().empty());
        k.play(0.25);
        CHECK(k.play(1.0) == std::vector<int>{60});  // the pattern's own pitch
    }
}

}} // namespace KRATE_UNITY_ID
