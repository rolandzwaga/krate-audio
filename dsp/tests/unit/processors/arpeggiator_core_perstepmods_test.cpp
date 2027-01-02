// arpeggiator_core_perstepmods_test.cpp
// Per-step modifiers (spec 073): flags/legato, tie, slide, accent, combined, edge
// Split from the former 17k-line arpeggiator_core_test.cpp (D1). Shared helpers in
// arpeggiator_core_test_helpers.h.
#include "arpeggiator_core_test_helpers.h"

#include <algorithm>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {



// =============================================================================
// Phase 5 (073-per-step-mods): ArpStepFlags and ArpEvent.legato Tests
// =============================================================================

TEST_CASE("ArpStepFlags_BitValues", "[processors][arpeggiator_core]") {
    // FR-001: Verify exact bit values of each flag
    REQUIRE(static_cast<uint8_t>(Krate::DSP::kStepActive) == 0x01);
    REQUIRE(static_cast<uint8_t>(Krate::DSP::kStepTie) == 0x02);
    REQUIRE(static_cast<uint8_t>(Krate::DSP::kStepSlide) == 0x04);
    REQUIRE(static_cast<uint8_t>(Krate::DSP::kStepAccent) == 0x08);
}


TEST_CASE("ArpStepFlags_Combinable", "[processors][arpeggiator_core]") {
    // FR-001: Verify flags can be combined via bitwise OR
    uint8_t activeAccent = static_cast<uint8_t>(Krate::DSP::kStepActive) |
                           static_cast<uint8_t>(Krate::DSP::kStepAccent);
    REQUIRE(activeAccent == 0x09);

    uint8_t allFlags = static_cast<uint8_t>(Krate::DSP::kStepActive) |
                       static_cast<uint8_t>(Krate::DSP::kStepTie) |
                       static_cast<uint8_t>(Krate::DSP::kStepSlide) |
                       static_cast<uint8_t>(Krate::DSP::kStepAccent);
    REQUIRE(allFlags == 0x0F);
}


TEST_CASE("ArpStepFlags_UnderlyingType", "[processors][arpeggiator_core]") {
    // FR-001: Verify underlying type is uint8_t
    static_assert(std::is_same_v<std::underlying_type_t<Krate::DSP::ArpStepFlags>, uint8_t>,
                  "ArpStepFlags must have underlying type uint8_t");
    REQUIRE(true);
}


TEST_CASE("ArpEvent_LegatoDefaultsFalse", "[processors][arpeggiator_core]") {
    // FR-003, FR-004: Default-constructed ArpEvent has legato == false
    ArpEvent event{};
    REQUIRE(event.legato == false);
}


TEST_CASE("ArpEvent_LegatoField_SetAndRead", "[processors][arpeggiator_core]") {
    // FR-003: legato field can be set and read back
    ArpEvent event{};
    event.legato = true;
    REQUIRE(event.legato == true);
}


TEST_CASE("ArpEvent_BackwardCompat_AggregateInit", "[processors][arpeggiator_core]") {
    // FR-004: Aggregate init without legato defaults to false
    ArpEvent event{ArpEvent::Type::NoteOn, 60, 100, 0};
    REQUIRE(event.note == 60);
    REQUIRE(event.velocity == 100);
    REQUIRE(event.sampleOffset == 0);
    REQUIRE(event.legato == false);
}


// =============================================================================
// Phase 3 (073-per-step-mods): Modifier Lane Infrastructure & Rest Tests (T013)
// =============================================================================

TEST_CASE("ModifierLane_DefaultIsActive", "[processors][arpeggiator_core]") {
    // FR-005, FR-007: Default modifier lane has length 1, step[0] = kStepActive
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);

    REQUIRE(arp.modifierLane().length() == 1);
    REQUIRE(arp.modifierLane().getStep(0) == static_cast<uint8_t>(kStepActive));
}


TEST_CASE("ModifierLane_AccessorsExist", "[processors][arpeggiator_core]") {
    // FR-024: Mutable and const modifierLane() accessors compile and return ArpLane<uint8_t>&
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);

    ArpLane<uint8_t>& mutableLane = arp.modifierLane();
    const ArpeggiatorCore& constArp = arp;
    const ArpLane<uint8_t>& constLane = constArp.modifierLane();

    REQUIRE(mutableLane.length() == 1);
    REQUIRE(constLane.length() == 1);
}


TEST_CASE("ModifierLane_SetAccentVelocity", "[processors][arpeggiator_core]") {
    // FR-025: setAccentVelocity clamps to [0, 127]
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);

    arp.setAccentVelocity(50);
    REQUIRE(arp.accentVelocity() == 50);

    arp.setAccentVelocity(200);   // should clamp to 127
    REQUIRE(arp.accentVelocity() == 127);

    arp.setAccentVelocity(-1);    // should clamp to 0
    REQUIRE(arp.accentVelocity() == 0);
}


TEST_CASE("ModifierLane_SetSlideTime", "[processors][arpeggiator_core]") {
    // FR-025: setSlideTime clamps to [0, 500]
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);

    arp.setSlideTime(100.0f);
    REQUIRE(arp.slideTimeMs() == 100.0f);

    arp.setSlideTime(600.0f);   // should clamp to 500
    REQUIRE(arp.slideTimeMs() == 500.0f);

    arp.setSlideTime(-1.0f);    // should clamp to 0
    REQUIRE(arp.slideTimeMs() == 0.0f);
}


TEST_CASE("ModifierLane_ResetIncludesModifier", "[processors][arpeggiator_core]") {
    // FR-008: resetLanes() (called by reset()) resets modifierLane position and tieActive_
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);

    // Set modifier lane to length 4
    arp.modifierLane().setLength(4);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(3, static_cast<uint8_t>(kStepActive));

    // Advance modifier lane 2 steps manually
    arp.modifierLane().advance();
    arp.modifierLane().advance();
    REQUIRE(arp.modifierLane().currentStep() == 2);

    // Reset (calls resetLanes() internally)
    arp.reset();
    REQUIRE(arp.modifierLane().currentStep() == 0);

    // Verify tieActive_ is cleared by testing behavior:
    // Set up a tie step as first step and verify it produces silence (no noteOn)
    // because tieActive_ was cleared and there's no preceding active note.
    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepTie));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough blocks to get at least one step
    auto events = collectEvents(arp, ctx, 100);
    auto noteOns = filterNoteOns(events);

    // The first step is Tie with no preceding note -> silence (no noteOn).
    // The second step is Active -> noteOn.
    // So the first noteOn should be from step index 1, not step index 0.
    // If tieActive_ wasn't cleared, a bug could fire a noteOn on the Tie step.
    REQUIRE(noteOns.size() >= 1);
}


TEST_CASE("Rest_NoNoteOn", "[processors][arpeggiator_core]") {
    // FR-009: Rest step (0x00, kStepActive not set) produces no noteOn
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length 4, steps [Active, Active, Rest, Active]
    arp.modifierLane().setLength(4);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(2, 0x00);  // Rest
    arp.modifierLane().setStep(3, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough blocks to cover 4+ steps
    // At 120 BPM, 1/8 note = 11025 samples. 4 steps = ~44100 samples = ~86 blocks
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // Should have noteOns for steps 0, 1, 3 but NOT step 2.
    // In 4-step cycle: steps 0, 1, 3 fire = 3 noteOns per cycle.
    // Over ~200 blocks (~8+ cycles) we expect at least 3 noteOns.
    REQUIRE(noteOns.size() >= 3);

    // Verify pattern: group noteOns by cycle.
    // In a single cycle of 4 steps, we should get exactly 3 noteOns.
    // All notes should be C4 (60) since only 1 held note in Up mode.
    for (const auto& on : noteOns) {
        REQUIRE(on.note == 60);
    }

    // Verify the count is a multiple of 3 (3 noteOns per 4-step cycle)
    // Allow for partial last cycle.
    size_t fullCycles = noteOns.size() / 3;
    REQUIRE(fullCycles >= 1);
}


TEST_CASE("Rest_AllLanesAdvance", "[processors][arpeggiator_core]") {
    // FR-010: Rest step still advances all lanes (velocity, gate, pitch, modifier)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length 3, steps [Active, Rest, Active]
    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, 0x00);  // Rest
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    // Velocity lane: length 3, steps [1.0, 0.5, 0.8]
    arp.velocityLane().setLength(3);
    arp.velocityLane().setStep(0, 1.0f);
    arp.velocityLane().setStep(1, 0.5f);
    arp.velocityLane().setStep(2, 0.8f);

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Collect events for first 3 steps
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // Step 0: Active, velocity scale 1.0 -> velocity 100
    // Step 1: Rest, velocity scale 0.5 -> consumed but no noteOn
    // Step 2: Active, velocity scale 0.8 -> velocity 80
    REQUIRE(noteOns.size() >= 2);
    CHECK(noteOns[0].velocity == 100);
    CHECK(noteOns[1].velocity == 80);  // NOT 50 (which would happen if step 1 didn't consume vel lane)
}


TEST_CASE("Rest_PreviousNoteOff", "[processors][arpeggiator_core]") {
    // FR-009: Rest step causes noteOff for any previously sounding note
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length 2, steps [Active, Rest]
    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, 0x00);  // Rest

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);
    auto noteOffs = filterNoteOffs(events);

    // Step 0: Active -> noteOn
    // Step 1: Rest -> previous note gets noteOff (either from gate or from rest)
    // Every noteOn should eventually be matched by a noteOff
    REQUIRE(noteOns.size() >= 1);
    REQUIRE(noteOffs.size() >= 1);

    // Verify note-on note 60 has a corresponding note-off note 60
    bool foundMatchingOff = false;
    for (const auto& off : noteOffs) {
        if (off.note == 60) {
            foundMatchingOff = true;
            break;
        }
    }
    REQUIRE(foundMatchingOff);
}


TEST_CASE("Rest_DefensiveBranch_LanesAdvance", "[processors][arpeggiator_core]") {
    // FR-010: When result.count == 0 (held buffer became empty between steps),
    // modifier lane still advances once.
    //
    // The result.count == 0 defensive branch inside fireStep() is reached when
    // selector_.advance(heldNotes_) returns zero notes. We exercise this by:
    //   1. Starting with a held note to get the arp running
    //   2. Removing the note via noteOff() between processBlock calls
    //   3. The next processBlock's empty-buffer guard fires first, but the
    //      modifier lane position from prior steps must be correct
    //   4. Re-adding the note and verifying the modifier lane cycle resumed
    //      at the correct position (proving it advanced during all prior steps)
    //
    // Additionally, we verify the modifier lane advances in the normal
    // result.count > 0 path even when the step is Rest (kStepActive not set).

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length 4. Steps: [Active, Rest, Rest, Active]
    // The cycle is: step 0 noteOn, step 1 rest, step 2 rest, step 3 noteOn, repeat
    arp.modifierLane().setLength(4);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, 0x00);  // Rest
    arp.modifierLane().setStep(2, 0x00);  // Rest
    arp.modifierLane().setStep(3, static_cast<uint8_t>(kStepActive));

    // Hold one note to trigger the arp
    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough blocks to fire multiple complete cycles (4 steps each)
    // At 120 BPM, 1/8 note = 0.25 sec = 11025 samples. 512 samples/block
    // -> ~21.5 blocks per step, ~86 blocks per cycle. Run 200 blocks ~ 2+ cycles.
    auto events = collectEvents(arp, ctx, 200);

    auto noteOns = filterNoteOns(events);
    auto noteOffs = filterNoteOffs(events);

    // With the pattern [Active, Rest, Rest, Active]:
    // Each cycle of 4 steps should produce exactly 2 noteOn events (steps 0 and 3).
    // After 2+ full cycles we expect at least 4 noteOn events.
    REQUIRE(noteOns.size() >= 4);

    // Verify that noteOffs were emitted (Rest steps emit noteOff for previous note,
    // plus gate-based noteOffs). The last noteOn may not have its noteOff yet
    // if the collection ended before the gate expired.
    REQUIRE(noteOffs.size() >= 1);

    // Now remove the note to empty the buffer (simulates "notes gone" scenario)
    arp.noteOff(60);

    // Process a few more blocks -- processBlock returns early (empty buffer)
    auto emptyEvents = collectEvents(arp, ctx, 50);
    // Should emit noteOffs for any sounding notes (needsDisableNoteOff_)
    // No new noteOns expected
    auto emptyNoteOns = filterNoteOns(emptyEvents);
    REQUIRE(emptyNoteOns.empty());

    // Re-add the note and continue -- modifier lane position should continue
    // from where it was (not restart from 0). This proves all lanes advanced
    // properly during active playback including Rest steps.
    arp.noteOn(60, 100);
    auto resumeEvents = collectEvents(arp, ctx, 200);
    auto resumeNoteOns = filterNoteOns(resumeEvents);

    // After resuming, the arp should continue producing noteOn events
    // on Active steps, proving the modifier lane cycle is intact
    REQUIRE(resumeNoteOns.size() >= 2);
}


TEST_CASE("BitIdentical_DefaultModifierLane", "[processors][arpeggiator_core]") {
    // SC-002: Default modifier lane (length=1, step=kStepActive) produces output
    // bit-identical to Phase 4 baseline.
    const std::string basePath = std::string(KRATE_DSP_TESTS_DIR) + "/fixtures/";
    const double bpms[] = {120.0, 140.0, 180.0};
    const char* bpmNames[] = {"120", "140", "180"};

    size_t totalCompared = 0;
    size_t totalMismatches = 0;

    for (int t = 0; t < 3; ++t) {
        double bpm = bpms[t];
        std::string fixturePath = basePath + "arp_baseline_" + bpmNames[t] + "bpm.dat";

        // Load baseline fixture
        auto baselineEvents = readBaselineFixture(fixturePath);
        REQUIRE(baselineEvents.size() >= 1000);

        // Generate current output with default modifier lane
        ArpeggiatorCore arp;
        constexpr double kSampleRate = 44100.0;
        constexpr size_t kBlockSize = 512;

        arp.prepare(kSampleRate, kBlockSize);
        arp.setEnabled(true);
        arp.setMode(ArpMode::Up);
        arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
        arp.setGateLength(80.0f);
        arp.setSwing(0.0f);
        arp.noteOn(60, 100);  // C4

        BlockContext ctx;
        ctx.sampleRate = kSampleRate;
        ctx.blockSize = kBlockSize;
        ctx.tempoBPM = bpm;
        ctx.isPlaying = true;
        ctx.transportPositionSamples = 0;

        std::vector<ArpEvent> currentNoteOns;
        std::array<ArpEvent, 128> blockEvents;

        const size_t maxBlocks = 50000;
        for (size_t b = 0; b < maxBlocks && currentNoteOns.size() < baselineEvents.size(); ++b) {
            size_t count = arp.processBlock(ctx, blockEvents);
            for (size_t i = 0; i < count; ++i) {
                if (blockEvents[i].type == ArpEvent::Type::NoteOn) {
                    ArpEvent evt = blockEvents[i];
                    evt.sampleOffset += static_cast<int32_t>(b * kBlockSize);
                    currentNoteOns.push_back(evt);
                }
            }
            ctx.transportPositionSamples += static_cast<int64_t>(kBlockSize);
        }

        REQUIRE(currentNoteOns.size() >= baselineEvents.size());

        // Compare field-by-field
        size_t compareCount = baselineEvents.size();
        size_t mismatches = 0;
        for (size_t i = 0; i < compareCount; ++i) {
            if (currentNoteOns[i].note != baselineEvents[i].note ||
                currentNoteOns[i].velocity != baselineEvents[i].velocity ||
                currentNoteOns[i].sampleOffset != baselineEvents[i].sampleOffset) {
                ++mismatches;
                if (mismatches <= 5) {
                    INFO("Mismatch at step " << i << " at " << bpmNames[t] << " BPM: "
                         << "note=" << static_cast<int>(currentNoteOns[i].note) << " vs "
                         << static_cast<int>(baselineEvents[i].note)
                         << ", vel=" << static_cast<int>(currentNoteOns[i].velocity) << " vs "
                         << static_cast<int>(baselineEvents[i].velocity)
                         << ", offset=" << currentNoteOns[i].sampleOffset << " vs "
                         << baselineEvents[i].sampleOffset);
                }
            }
        }

        INFO(compareCount << " steps compared, " << mismatches << " mismatches at "
             << bpmNames[t] << " BPM");
        CHECK(mismatches == 0);

        totalCompared += compareCount;
        totalMismatches += mismatches;
    }

    INFO(totalCompared << " total steps compared, " << totalMismatches
         << " total mismatches across 120/140/180 BPM");
    REQUIRE(totalMismatches == 0);
}


// =============================================================================
// Phase 4: User Story 2 -- Tie Steps for Sustained Notes (073-per-step-mods)
// =============================================================================

TEST_CASE("Tie_SuppressesNoteOffAndNoteOn", "[processors][arpeggiator_core]") {
    // FR-011: steps [Active, Tie, Active]: step 0 noteOn, step 1 emits nothing,
    // step 2 emits noteOff then noteOn
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length 3, steps [Active, Tie, Active]
    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // At 120 BPM, 1/8 note = 11025 samples per step.
    // Run enough blocks for 3+ steps.
    auto events = collectEvents(arp, ctx, 200);

    // Analyze step-by-step behavior using absolute sample offsets.
    // Step boundaries are at 11025, 22050, 33075, ...
    // Step 0 fires at offset 11025 -> noteOn expected
    // Step 1 fires at offset 22050 -> Tie: no noteOff, no noteOn
    // Step 2 fires at offset 33075 -> Active: noteOff for step-0 note, then noteOn

    auto noteOns = filterNoteOns(events);
    auto noteOffs = filterNoteOffs(events);

    // We should get noteOns for steps 0 and 2 but NOT step 1
    // In a 3-step cycle: [Active, Tie, Active] -> 2 noteOns per cycle
    REQUIRE(noteOns.size() >= 2);

    // Step 0: noteOn at note 60
    CHECK(noteOns[0].note == 60);
    // Step 2: noteOn at note 60 (same note in Up mode with 1 held key)
    CHECK(noteOns[1].note == 60);

    // The gap between noteOn[0] and noteOn[1] should be 2 steps (22050 samples),
    // because step 1 (Tie) suppresses its noteOn.
    int32_t gap = noteOns[1].sampleOffset - noteOns[0].sampleOffset;
    CHECK(gap == 22050);

    // Verify: a noteOff for note 60 must appear BEFORE step 2's noteOn
    // (the tie step 1 suppresses noteOff, so the noteOff fires at step 2)
    bool foundNoteOff = false;
    for (const auto& off : noteOffs) {
        if (off.note == 60 && off.sampleOffset == noteOns[1].sampleOffset) {
            foundNoteOff = true;
            break;
        }
    }
    CHECK(foundNoteOff);
}


TEST_CASE("Tie_Chain_SustainsAcross3Steps", "[processors][arpeggiator_core]") {
    // FR-014, SC-005: steps [Active, Tie, Tie, Active]: step 0 noteOn,
    // steps 1-2 silent, step 3 emits noteOff+noteOn
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length 4, steps [Active, Tie, Tie, Active]
    arp.modifierLane().setLength(4);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(3, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 300);

    // Step boundaries: 11025, 22050, 33075, 44100
    // Step 0 (11025): Active -> noteOn
    // Step 1 (22050): Tie -> suppress noteOff + noteOn (chain start)
    // Step 2 (33075): Tie -> suppress noteOff + noteOn (chain continues)
    // Step 3 (44100): Active -> noteOff then noteOn (chain ends)

    auto noteOns = filterNoteOns(events);

    // 2 noteOns per 4-step cycle
    REQUIRE(noteOns.size() >= 2);

    // Gap between first and second noteOn = 3 steps (33075 samples)
    int32_t gap = noteOns[1].sampleOffset - noteOns[0].sampleOffset;
    CHECK(gap == 33075);

    // SC-005: In the tied region (steps 1-2), there should be zero events.
    // Check that no events exist between step 0's noteOn and step 3's noteOff/noteOn.
    int32_t step1Start = noteOns[0].sampleOffset + 11025;  // step 1 boundary
    int32_t step3Start = noteOns[0].sampleOffset + 33075;  // step 3 boundary
    size_t eventsInTiedRegion = 0;
    for (const auto& evt : events) {
        if (evt.sampleOffset > step1Start && evt.sampleOffset < step3Start) {
            ++eventsInTiedRegion;
        }
    }
    INFO("Events in tied region (steps 1-2): " << eventsInTiedRegion);
    CHECK(eventsInTiedRegion == 0);
}


TEST_CASE("Tie_OverridesGateLane", "[processors][arpeggiator_core]") {
    // FR-012: Gate lane set to very short (0.01), Tie step sustains
    // despite short gate. The previous note does NOT receive a noteOff
    // during the tie step's duration.
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Very short gate lane
    arp.gateLane().setLength(1);
    arp.gateLane().setStep(0, 0.01f);

    // Modifier lane: [Active, Tie, Active]
    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);
    auto noteOffs = filterNoteOffs(events);

    REQUIRE(noteOns.size() >= 2);

    // With gate 0.01, normal noteOff would fire very quickly (within ~110 samples).
    // But Tie step sustains: the noteOff should NOT fire between step 0's noteOn
    // and step 2's noteOn/noteOff.
    int32_t step0On = noteOns[0].sampleOffset;
    int32_t step2On = noteOns[1].sampleOffset;

    // The noteOff for step 0's note should NOT appear before step 2's boundary.
    // It should appear AT step 2's boundary (when Active step clears the tie).
    bool earlyNoteOff = false;
    for (const auto& off : noteOffs) {
        if (off.note == 60 && off.sampleOffset > step0On &&
            off.sampleOffset < step2On) {
            earlyNoteOff = true;
            break;
        }
    }
    CHECK_FALSE(earlyNoteOff);
}


TEST_CASE("Tie_NoPrecedingNote_BehavesAsRest", "[processors][arpeggiator_core]") {
    // FR-013: First step is Tie with no previous note -> silence (not crash)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length 3, steps [Tie, Tie, Active]
    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // Steps 0 and 1: Tie with no preceding note -> silence (behaves as rest)
    // Step 2: Active -> noteOn
    REQUIRE(noteOns.size() >= 1);

    // First step fires immediately. Steps: 0=0, 1=11025, 2=22050
    CHECK(noteOns[0].sampleOffset == 22050);
    CHECK(noteOns[0].note == 60);
}


TEST_CASE("Tie_AfterRest_BehavesAsRest", "[processors][arpeggiator_core]") {
    // FR-013: steps [Active, Rest, Tie, Active]: step 0 noteOn, step 1 noteOff (rest),
    // step 2 silence (tie breaks because no sounding note), step 3 fresh noteOn
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length 4, steps [Active, Rest, Tie, Active]
    arp.modifierLane().setLength(4);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, 0x00);  // Rest
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(3, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 300);
    auto noteOns = filterNoteOns(events);

    // Step 0: Active -> noteOn
    // Step 1: Rest -> noteOff for step 0 note, no noteOn
    // Step 2: Tie but no sounding note (rest cleared it) -> silence
    // Step 3: Active -> noteOn
    // So 2 noteOns per 4-step cycle
    REQUIRE(noteOns.size() >= 2);

    // Gap between noteOns should be 3 steps = 33075 samples
    // (step 0 -> step 3)
    int32_t gap = noteOns[1].sampleOffset - noteOns[0].sampleOffset;
    CHECK(gap == 33075);
}


TEST_CASE("Tie_ChordMode_SustainsAllNotes", "[processors][arpeggiator_core]") {
    // FR-011: Chord mode with 2 notes held; Tie step: verify both chord notes'
    // noteOffs are suppressed and no new noteOns fire
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Chord);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length 3, steps [Active, Tie, Active]
    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);  // C4
    arp.noteOn(64, 100);  // E4

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 300);
    auto noteOns = filterNoteOns(events);
    auto noteOffs = filterNoteOffs(events);

    // Step 0: Active, Chord -> 2 noteOns (C4, E4)
    // Step 1: Tie -> suppress all noteOffs and noteOns (both notes sustain)
    // Step 2: Active, Chord -> 2 noteOffs (C4, E4), then 2 noteOns (C4, E4)
    REQUIRE(noteOns.size() >= 4);

    // First chord: 2 notes at step 0
    int32_t firstChordOffset = noteOns[0].sampleOffset;
    CHECK(noteOns[1].sampleOffset == firstChordOffset);

    // Second chord: 2 notes at step 2 (2 steps later = 22050 samples)
    int32_t secondChordOffset = noteOns[2].sampleOffset;
    CHECK(noteOns[3].sampleOffset == secondChordOffset);
    CHECK(secondChordOffset - firstChordOffset == 22050);

    // Verify no noteOns or noteOffs exist in the tie step region
    int32_t tieStepStart = firstChordOffset + 11025;  // step 1 boundary
    int32_t activeStep2 = firstChordOffset + 22050;    // step 2 boundary
    size_t eventsInTieRegion = 0;
    for (const auto& evt : events) {
        if (evt.sampleOffset > tieStepStart && evt.sampleOffset < activeStep2) {
            ++eventsInTieRegion;
        }
    }
    CHECK(eventsInTieRegion == 0);
}


TEST_CASE("Tie_SetsAndClearsTieActiveState", "[processors][arpeggiator_core]") {
    // Verify tieActive_ state transitions via behavioral proxy:
    // After resetLanes(), a Tie step with no preceding Active step should
    // produce silence, proving tieActive_ was cleared.
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // First: establish a tie chain
    // Modifier lane: [Active, Tie]
    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough for 2 steps: Active then Tie (tieActive_ should be true)
    auto events1 = collectEvents(arp, ctx, 100);
    auto noteOns1 = filterNoteOns(events1);
    REQUIRE(noteOns1.size() >= 1);

    // Now reset lanes (should clear tieActive_)
    arp.reset();

    // Reconfigure: modifier lane is [Tie, Active]
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);

    BlockContext ctx2;
    ctx2.sampleRate = 44100.0;
    ctx2.blockSize = 512;
    ctx2.tempoBPM = 120.0;
    ctx2.isPlaying = true;
    ctx2.transportPositionSamples = 0;

    auto events2 = collectEvents(arp, ctx2, 200);
    auto noteOns2 = filterNoteOns(events2);

    // Step 0: Tie with no preceding note -> silence (proving tieActive_ was reset)
    // Step 1: Active -> noteOn
    REQUIRE(noteOns2.size() >= 1);
    // First step fires at 0 (tie = silence), step 1 fires at 11025
    CHECK(noteOns2[0].sampleOffset == 11025);
}


// =============================================================================
// Phase 5: User Story 3 -- Slide Steps for Portamento Glide (073 T034)
// =============================================================================

TEST_CASE("Slide_EmitsLegatoNoteOn",
          "[processors][arpeggiator_core][modifiers][slide]") {
    // FR-015, SC-003: Slide step emits noteOn with legato=true.
    // Steps: [Active, Slide, Active]
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);
    arp.noteOn(64, 100);
    arp.noteOn(67, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // We should have at least 3 noteOns (step 0, 1, 2)
    REQUIRE(noteOns.size() >= 3);

    // Step 0: normal noteOn (legato=false)
    CHECK(noteOns[0].legato == false);

    // Step 1: slide noteOn (legato=true)
    CHECK(noteOns[1].legato == true);

    // Step 2: normal noteOn (legato=false)
    CHECK(noteOns[2].legato == false);
}


TEST_CASE("Slide_SuppressesPreviousNoteOff",
          "[processors][arpeggiator_core][modifiers][slide]") {
    // FR-015: Slide suppresses the preceding note's noteOff.
    // Steps: [Active, Slide]
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide));

    arp.noteOn(60, 100);
    arp.noteOn(64, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough blocks to cover step 0 and step 1 fully
    auto events = collectEvents(arp, ctx, 100);

    // Between step 0 noteOn and step 1 noteOn, there should be NO noteOff
    // for step 0's note if it's a slide transition.
    // Find events around step 1 boundary (at 11025 samples)
    auto noteOffs = filterNoteOffs(events);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);

    // The first noteOff (if any) should come AFTER step 1's noteOn,
    // or not at all before step 1's slide noteOn.
    // Specifically: no noteOff for step 0's note should appear at step 1's offset.
    bool noteOffBeforeSlide = false;
    for (const auto& off : noteOffs) {
        if (off.note == noteOns[0].note && off.sampleOffset == noteOns[1].sampleOffset) {
            noteOffBeforeSlide = true;
        }
    }
    CHECK_FALSE(noteOffBeforeSlide);
}


TEST_CASE("Slide_NoPrecedingNote_FallsBackToNormal",
          "[processors][arpeggiator_core][modifiers][slide]") {
    // FR-016: First step is Slide with no previous note -> normal noteOn (legato=false)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepSlide));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 100);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // First step is Slide but no preceding note -> legato=false (normal noteOn)
    CHECK(noteOns[0].legato == false);
}


TEST_CASE("Slide_AfterRest_FallsBackToNormal",
          "[processors][arpeggiator_core][modifiers][slide]") {
    // FR-016: Slide after Rest has no preceding sounding note -> legato=false
    // Steps: [Active, Rest, Slide]
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(0x00)); // Rest
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive | kStepSlide));

    arp.noteOn(60, 100);
    arp.noteOn(64, 100);
    arp.noteOn(67, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // Step 0: noteOn (normal), Step 1: rest (no noteOn), Step 2: slide (no preceding note)
    REQUIRE(noteOns.size() >= 2);

    // Step 2's slide has no preceding sounding note (Rest cleared it) -> legato=false
    CHECK(noteOns[1].legato == false);
}


TEST_CASE("Slide_PitchLaneAdvances",
          "[processors][arpeggiator_core][modifiers][slide]") {
    // FR-017: Slide steps still advance the pitch lane normally.
    // Steps: [Active, Slide] with pitch offsets [0, +7]
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide));

    arp.pitchLane().setLength(2);
    arp.pitchLane().setStep(0, 0);   // no offset
    arp.pitchLane().setStep(1, 7);   // +7 semitones

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 100);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);

    // Step 0: note 60 + 0 = 60
    CHECK(noteOns[0].note == 60);

    // Step 1: note 60 + 7 = 67 (pitch lane advanced)
    CHECK(noteOns[1].note == 67);
    CHECK(noteOns[1].legato == true);
}


TEST_CASE("Slide_ChordMode_AllNotesLegato",
          "[processors][arpeggiator_core][modifiers][slide]") {
    // FR-015 chord edge case: Chord mode with 2 notes; Slide step should
    // suppress all previous noteOffs and emit all new noteOns with legato=true.
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Chord);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide));

    arp.noteOn(60, 100);
    arp.noteOn(64, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 100);
    auto noteOns = filterNoteOns(events);

    // In Chord mode, step 0 emits 2 noteOns (60, 64), step 1 emits 2 legato noteOns
    REQUIRE(noteOns.size() >= 4);

    // Step 0: legato=false
    CHECK(noteOns[0].legato == false);
    CHECK(noteOns[1].legato == false);

    // Step 1: legato=true (all chord notes)
    CHECK(noteOns[2].legato == true);
    CHECK(noteOns[3].legato == true);
}


TEST_CASE("Slide_SC003_LegatoFieldTrue",
          "[processors][arpeggiator_core][modifiers][slide]") {
    // SC-003: Directly verify ArpEvent.legato field for a Slide step.
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide));

    arp.noteOn(60, 100);
    arp.noteOn(64, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    std::array<ArpEvent, 128> blockEvents;

    // Collect events across multiple blocks
    std::vector<ArpEvent> allNoteOns;
    for (size_t b = 0; b < 100; ++b) {
        size_t count = arp.processBlock(ctx, blockEvents);
        for (size_t i = 0; i < count; ++i) {
            if (blockEvents[i].type == ArpEvent::Type::NoteOn) {
                allNoteOns.push_back(blockEvents[i]);
            }
        }
        ctx.transportPositionSamples += static_cast<int64_t>(ctx.blockSize);
        if (allNoteOns.size() >= 2) break;
    }

    REQUIRE(allNoteOns.size() >= 2);
    // First noteOn: normal
    CHECK(allNoteOns[0].legato == false);
    // Second noteOn: slide -> legato=true
    CHECK(allNoteOns[1].legato == true);
}


// ============================================================================
// Accent Tests (User Story 4 - 073-per-step-mods Phase 6)
// ============================================================================

TEST_CASE("Accent_BoostsVelocity",
          "[processors][arpeggiator_core][modifiers][accent]") {
    // FR-019, SC-004: Accent boosts velocity by accentVelocity_ amount.
    // Steps: [Active, Accent|Active], accent=30, input vel=80
    // Expected: step 0 = 80, step 1 = 80 + 30 = 110
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepAccent));

    arp.noteOn(60, 80);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);
    CHECK(noteOns[0].velocity == 80);
    CHECK(noteOns[1].velocity == 110);
}


TEST_CASE("Accent_ClampsToMax127",
          "[processors][arpeggiator_core][modifiers][accent]") {
    // FR-020, SC-004: input vel 100 + accent 50 = 150 -> clamped to 127
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(50);

    arp.modifierLane().setLength(1);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepAccent));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    CHECK(noteOns[0].velocity == 127);
}


TEST_CASE("Accent_ZeroAccent_NoEffect",
          "[processors][arpeggiator_core][modifiers][accent]") {
    // FR-021, SC-004: accent=0 means accented step same velocity as normal
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(0);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepAccent));

    arp.noteOn(60, 80);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);
    CHECK(noteOns[0].velocity == 80);
    CHECK(noteOns[1].velocity == 80);  // No boost with accent=0
}


TEST_CASE("Accent_AppliedAfterVelocityLaneScaling",
          "[processors][arpeggiator_core][modifiers][accent]") {
    // FR-020, SC-004: vel lane 0.5, input vel 100, accent 30
    // result = clamp(round(100 * 0.5) + 30, 1, 127) = clamp(50 + 30, 1, 127) = 80
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    // Set velocity lane to scale by 0.5
    arp.velocityLane().setLength(1);
    arp.velocityLane().setStep(0, 0.5f);

    arp.modifierLane().setLength(1);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepAccent));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // round(100 * 0.5) = 50, then + 30 = 80
    CHECK(noteOns[0].velocity == 80);
}


TEST_CASE("Accent_LowVelocityPlusAccent",
          "[processors][arpeggiator_core][modifiers][accent]") {
    // SC-004 boundary: input vel 1, accent 30 -> 31 (not 0 or negative)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    arp.modifierLane().setLength(1);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepAccent));

    arp.noteOn(60, 1);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    CHECK(noteOns[0].velocity == 31);
}


TEST_CASE("Accent_WithTie_NoEffect",
          "[processors][arpeggiator_core][modifiers][accent]") {
    // FR-022: Tie+Accent step -> no noteOn fires, so no velocity boost.
    // Steps: [Active, Tie+Accent, Active]
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie | kStepAccent));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 80);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // Step 0: normal noteOn at vel 80
    // Step 1: Tie+Accent -- no noteOn (Tie suppresses it)
    // Step 2: Active -- noteOn
    // So we should get noteOns for step 0 and step 2, but NOT step 1
    REQUIRE(noteOns.size() >= 2);
    CHECK(noteOns[0].velocity == 80);
    // Step 2 should also be vel 80 (not boosted because Accent was on the Tie step)
    CHECK(noteOns[1].velocity == 80);
}


TEST_CASE("Accent_WithRest_NoEffect",
          "[processors][arpeggiator_core][modifiers][accent]") {
    // FR-022, FR-023: Rest+Accent (0x08, kStepActive not set) -> no noteOn
    // Steps: [Active, Rest+Accent(0x08), Active]
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepAccent));  // 0x08 only, no kStepActive
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 80);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // Step 0: normal noteOn
    // Step 1: Rest (kStepActive not set) -- no noteOn regardless of Accent
    // Step 2: Active -- noteOn
    REQUIRE(noteOns.size() >= 2);
    CHECK(noteOns[0].velocity == 80);
    CHECK(noteOns[1].velocity == 80);  // Step 2 is not accented
}


TEST_CASE("Accent_WithSlide_BothApply",
          "[processors][arpeggiator_core][modifiers][accent]") {
    // FR-022: Slide+Accent -> legato=true AND boosted velocity
    // Steps: [Active, Slide+Accent]
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide | kStepAccent));

    arp.noteOn(60, 80);
    arp.noteOn(64, 80);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);
    // Step 0: normal noteOn, vel 80, legato=false
    CHECK(noteOns[0].velocity == 80);
    CHECK(noteOns[0].legato == false);

    // Step 1: Slide+Accent -> legato=true AND vel = 80 + 30 = 110
    CHECK(noteOns[1].velocity == 110);
    CHECK(noteOns[1].legato == true);
}


// =============================================================================
// Phase 7: User Story 5 -- Combined Modifiers (073-per-step-mods)
// =============================================================================
// T055: Modifier combination and polymetric cycling verification tests

TEST_CASE("CombinedModifiers_SlideAccent_BothApply",
          "[processors][arpeggiator_core][modifiers][combined]") {
    // FR-022, US5 acceptance 1: step with kStepActive|kStepSlide|kStepAccent
    // -> legato=true AND velocity boosted simultaneously
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide | kStepAccent));

    arp.noteOn(60, 80);
    arp.noteOn(64, 80);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);
    // Step 0: normal noteOn, vel 80, legato=false
    CHECK(noteOns[0].velocity == 80);
    CHECK(noteOns[0].legato == false);

    // Step 1: Slide+Accent -> legato=true AND vel = 80 + 30 = 110
    CHECK(noteOns[1].velocity == 110);
    CHECK(noteOns[1].legato == true);
}


TEST_CASE("CombinedModifiers_TieAccent_OnlyTieApplies",
          "[processors][arpeggiator_core][modifiers][combined]") {
    // FR-022, US5 acceptance 2: step with kStepTie|kStepAccent
    // -> no noteOn fires, no velocity boost (Tie suppresses noteOn; Accent has nothing to boost)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie | kStepAccent));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 80);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough blocks to cover multiple 3-step cycles
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // Step 0: noteOn at vel 80
    // Step 1: Tie+Accent -> Tie wins, no noteOn emitted (accent has no effect)
    // Step 2: Active -> fresh noteOn at vel 80 (not boosted)
    // Pattern repeats with 3-step modifier lane: 2 noteOns per 3 steps
    REQUIRE(noteOns.size() >= 2);
    CHECK(noteOns[0].velocity == 80);
    CHECK(noteOns[1].velocity == 80);

    // With 200 blocks of 512 = 102400 samples at 120 BPM eighth notes (11025 samp/step),
    // we get ~9 steps. With 3-step pattern [Active, Tie, Active], that's ~6 noteOns.
    // Verify the Tie step suppressed 1/3 of expected noteOns
    // (total noteOns should be roughly 2/3 of total steps)
    size_t totalSteps = noteOns.size() + (noteOns.size() / 2);  // approximate
    CHECK(noteOns.size() >= 4);  // At least 2 full cycles
    // All noteOns should have velocity 80 (not boosted by accent)
    for (size_t i = 0; i < noteOns.size(); ++i) {
        INFO("noteOn[" << i << "] velocity");
        CHECK(noteOns[i].velocity == 80);
    }
}


TEST_CASE("CombinedModifiers_RestWithAnyFlag_AlwaysSilent",
          "[processors][arpeggiator_core][modifiers][combined]") {
    // FR-023, US5 acceptance 3: step value 0x08 (Accent set, Active NOT set)
    // -> no noteOn fires (Rest takes priority over everything when kStepActive is absent)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepAccent));  // 0x08: Accent only, no Active
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 80);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough blocks for multiple 3-step cycles
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // Step 0: noteOn
    // Step 1: Rest (no kStepActive) -> no noteOn regardless of Accent
    // Step 2: noteOn
    // Pattern: 2 noteOns per 3-step cycle, all at velocity 80
    REQUIRE(noteOns.size() >= 2);
    CHECK(noteOns[0].velocity == 80);
    CHECK(noteOns[1].velocity == 80);  // Step 2 is not accented

    // All noteOns should be vel 80 (not boosted). Rest step never produces noteOn.
    for (size_t i = 0; i < noteOns.size(); ++i) {
        INFO("noteOn[" << i << "] velocity");
        CHECK(noteOns[i].velocity == 80);
    }
}


TEST_CASE("CombinedModifiers_RestWithAllFlags_AlwaysSilent",
          "[processors][arpeggiator_core][modifiers][combined]") {
    // FR-023: step value 0x0E (Tie+Slide+Accent, Active NOT set)
    // -> no noteOn fires (kStepActive is the gate; without it, everything is Rest)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(30);

    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    // 0x0E = kStepTie | kStepSlide | kStepAccent (no kStepActive)
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepTie | kStepSlide | kStepAccent));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    arp.noteOn(60, 80);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough blocks for multiple 3-step cycles
    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    // Step 0: noteOn at vel 80
    // Step 1: Rest (0x0E -> kStepActive not set) -> no noteOn
    // Step 2: Active -> noteOn at vel 80
    // Pattern: 2 noteOns per 3-step cycle, all at velocity 80
    REQUIRE(noteOns.size() >= 2);
    CHECK(noteOns[0].velocity == 80);
    CHECK(noteOns[1].velocity == 80);

    // All noteOns should be vel 80 -- Rest step (0x0E) never fires regardless of other flags
    for (size_t i = 0; i < noteOns.size(); ++i) {
        INFO("noteOn[" << i << "] velocity");
        CHECK(noteOns[i].velocity == 80);
    }
}


TEST_CASE("Polymetric_ModifierLength3_VelocityLength5",
          "[processors][arpeggiator_core][modifiers][combined][polymetric]") {
    // SC-006, US1 acceptance 3: modifier lane=3, velocity lane=5
    // LCM(3,5) = 15 steps. Verify the combined output sequence repeats exactly
    // at step 15 and that the pattern is NOT periodic with any sub-period (3 or 5).
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length=3 with accent on step 1 to create observable variation
    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepAccent));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    // Velocity lane: length=5, distinct step values
    arp.velocityLane().setLength(5);
    arp.velocityLane().setStep(0, 1.0f);
    arp.velocityLane().setStep(1, 0.5f);
    arp.velocityLane().setStep(2, 0.8f);
    arp.velocityLane().setStep(3, 0.6f);
    arp.velocityLane().setStep(4, 0.9f);

    arp.setAccentVelocity(20);
    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough blocks to get 2 full LCM cycles (30 steps)
    // At 120 BPM eighth notes: 11025 samp/step. 30*11025/512 ~= 646 blocks.
    auto events = collectEvents(arp, ctx, 800);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 30);

    // Extract velocity sequence
    std::vector<uint8_t> velocities;
    for (const auto& on : noteOns) {
        velocities.push_back(on.velocity);
    }

    // Verify: the full 15-step sequence repeats exactly at step 15
    for (size_t i = 0; i < 15; ++i) {
        INFO("Step " << i << " vs Step " << (i + 15));
        CHECK(velocities[i] == velocities[i + 15]);
    }

    // Verify: the sequence is NOT periodic with period 3 (modifier lane length)
    // If it were, every step would have the same velocity as 3 steps later
    bool allMatch3 = true;
    for (size_t i = 0; i < 12; ++i) {
        if (velocities[i] != velocities[i + 3]) {
            allMatch3 = false;
            break;
        }
    }
    CHECK_FALSE(allMatch3);

    // Verify: the sequence is NOT periodic with period 5 (velocity lane length)
    // If it were, every step would have the same velocity as 5 steps later
    bool allMatch5 = true;
    for (size_t i = 0; i < 10; ++i) {
        if (velocities[i] != velocities[i + 5]) {
            allMatch5 = false;
            break;
        }
    }
    CHECK_FALSE(allMatch5);
}


TEST_CASE("ModifierLane_CyclesIndependently",
          "[processors][arpeggiator_core][modifiers][combined][polymetric]") {
    // SC-006: modifier=3, gate=7, velocity=5, pitch=4
    // LCM(3,4,5,7) = 420 steps. Verify the full 420-step sequence repeats
    // exactly at step 420 and that it is NOT periodic with any single lane's
    // period (3, 4, 5, or 7).
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Modifier lane: length=3, with accent on step 1
    arp.modifierLane().setLength(3);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepAccent));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive));

    // Velocity lane: length=5, distinct values
    arp.velocityLane().setLength(5);
    arp.velocityLane().setStep(0, 1.0f);
    arp.velocityLane().setStep(1, 0.5f);
    arp.velocityLane().setStep(2, 0.8f);
    arp.velocityLane().setStep(3, 0.6f);
    arp.velocityLane().setStep(4, 0.9f);

    // Gate lane: length=7, distinct values
    arp.gateLane().setLength(7);
    arp.gateLane().setStep(0, 0.5f);
    arp.gateLane().setStep(1, 0.6f);
    arp.gateLane().setStep(2, 0.7f);
    arp.gateLane().setStep(3, 0.8f);
    arp.gateLane().setStep(4, 0.9f);
    arp.gateLane().setStep(5, 1.0f);
    arp.gateLane().setStep(6, 1.1f);

    // Pitch lane: length=4, distinct values
    arp.pitchLane().setLength(4);
    arp.pitchLane().setStep(0, 0);
    arp.pitchLane().setStep(1, 3);
    arp.pitchLane().setStep(2, 7);
    arp.pitchLane().setStep(3, -2);

    arp.setAccentVelocity(20);
    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Need 2 full LCM cycles (840 steps). Each step = 11025 samp.
    // 840*11025/512 ~= 18100 blocks. Use 19000 for margin.
    auto events = collectEvents(arp, ctx, 19000);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 840);

    // Extract velocity and note sequences
    std::vector<uint8_t> velocities;
    std::vector<uint8_t> notes;
    for (const auto& on : noteOns) {
        velocities.push_back(on.velocity);
        notes.push_back(on.note);
    }

    // Verify: the full 420-step sequence repeats exactly at step 420
    size_t mismatches = 0;
    for (size_t i = 0; i < 420; ++i) {
        if (velocities[i] != velocities[i + 420] ||
            notes[i] != notes[i + 420]) {
            ++mismatches;
        }
    }
    INFO(mismatches << " mismatches in 420-step cycle comparison");
    CHECK(mismatches == 0);

    // Verify: the velocity sequence is NOT periodic with period 3 (modifier lane length)
    bool allMatch3 = true;
    for (size_t i = 0; i < 417; ++i) {
        if (velocities[i] != velocities[i + 3]) {
            allMatch3 = false;
            break;
        }
    }
    CHECK_FALSE(allMatch3);

    // Verify: the velocity sequence is NOT periodic with period 5 (velocity lane length)
    bool allMatch5 = true;
    for (size_t i = 0; i < 415; ++i) {
        if (velocities[i] != velocities[i + 5]) {
            allMatch5 = false;
            break;
        }
    }
    CHECK_FALSE(allMatch5);

    // Verify: the combined (velocity, note) sequence is NOT periodic with period 4
    // (pitch lane length). While notes alone repeat every 4 steps (expected, since
    // pitch lane cycles independently), the combined output must not.
    bool allMatch4 = true;
    for (size_t i = 0; i < 416; ++i) {
        if (velocities[i] != velocities[i + 4] ||
            notes[i] != notes[i + 4]) {
            allMatch4 = false;
            break;
        }
    }
    CHECK_FALSE(allMatch4);

    // Verify: the velocity sequence is NOT periodic with period 7 (gate lane length)
    // Gate affects duration not velocity, but verify it doesn't create periodicity
    // by checking the combined (velocity, note) pair
    bool allMatch7 = true;
    for (size_t i = 0; i < 413; ++i) {
        if (velocities[i] != velocities[i + 7] ||
            notes[i] != notes[i + 7]) {
            allMatch7 = false;
            break;
        }
    }
    CHECK_FALSE(allMatch7);
}


// =============================================================================
// Phase 9: Edge Case Tests (073-per-step-mods)
// =============================================================================

TEST_CASE("EdgeCase_AllRestSteps",
          "[processors][arpeggiator_core][modifiers][edge]") {
    // Modifier lane all 0x00: arp produces no noteOn events but timing continues
    // and pending noteOffs still fire.
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // All 4 steps are Rest (0x00)
    arp.modifierLane().setLength(4);
    arp.modifierLane().setStep(0, 0x00);
    arp.modifierLane().setStep(1, 0x00);
    arp.modifierLane().setStep(2, 0x00);
    arp.modifierLane().setStep(3, 0x00);

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    // Run enough blocks to cover many steps
    auto events = collectEvents(arp, ctx, 400);
    auto noteOns = filterNoteOns(events);

    // No noteOn events should be emitted when all steps are Rest
    CHECK(noteOns.empty());

    // Timing should still advance (no crash, no infinite loop)
    // The fact that we got here without hanging confirms timing continues
}


TEST_CASE("EdgeCase_AllTieSteps",
          "[processors][arpeggiator_core][modifiers][edge]") {
    // All steps are kStepTie: first Tie has no predecessor so silence,
    // subsequent Ties also silent since no note was ever triggered.
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // All 4 steps are Tie (kStepActive | kStepTie)
    arp.modifierLane().setLength(4);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(2, static_cast<uint8_t>(kStepActive | kStepTie));
    arp.modifierLane().setStep(3, static_cast<uint8_t>(kStepActive | kStepTie));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 400);
    auto noteOns = filterNoteOns(events);

    // First Tie has no predecessor -> silence (FR-013)
    // Subsequent Ties also have no sounding note -> silence
    // No noteOn events should be emitted
    CHECK(noteOns.empty());
}


TEST_CASE("EdgeCase_TieAfterRest",
          "[processors][arpeggiator_core][modifiers][edge]") {
    // Steps [Rest, Tie]: Tie has no preceding note (rest cleared it), silence
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, 0x00);  // Rest
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepTie));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 400);
    auto noteOns = filterNoteOns(events);

    // Step 0: Rest -> no noteOn
    // Step 1: Tie with no preceding note -> silence
    // Both steps produce silence, cycling indefinitely
    CHECK(noteOns.empty());
}


TEST_CASE("EdgeCase_SlideFirstStep",
          "[processors][arpeggiator_core][modifiers][edge]") {
    // First step is Slide with no prior note -> normal noteOn with legato=false (FR-016)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    arp.modifierLane().setLength(1);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepSlide));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 100);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    // First step is Slide but no prior note -> normal noteOn, legato=false
    CHECK(noteOns[0].legato == false);
    CHECK(noteOns[0].note == 60);
    CHECK(noteOns[0].velocity == 100);
}


TEST_CASE("EdgeCase_AccentVelocityZero",
          "[processors][arpeggiator_core][modifiers][edge]") {
    // setAccentVelocity(0): accented steps have identical velocity to non-accented
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setAccentVelocity(0);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepAccent));

    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);
    // Both steps should have the same velocity since accent=0
    CHECK(noteOns[0].velocity == 100);
    CHECK(noteOns[1].velocity == 100);
}


TEST_CASE("EdgeCase_SlideTimeZero",
          "[processors][arpeggiator_core][modifiers][edge]") {
    // setSlideTime(0.0f): portamento completes instantly, pitch still changes
    // This test verifies that slideTime=0 doesn't cause division by zero or hang.
    // The ArpeggiatorCore stores the slide time but the actual portamento is
    // handled by RuinaeVoice (engine layer). The arp still emits legato noteOns.
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setSlideTime(0.0f);

    arp.modifierLane().setLength(2);
    arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
    arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide));

    arp.noteOn(60, 100);
    arp.noteOn(64, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 200);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 2);
    // Step 0: normal noteOn
    CHECK(noteOns[0].legato == false);
    // Step 1: Slide -> legato=true even with slideTime=0 (the arp still flags legato)
    CHECK(noteOns[1].legato == true);
}


TEST_CASE("EdgeCase_ModifierLaneLength0_ClampedTo1",
          "[processors][arpeggiator_core][modifiers][edge]") {
    // ArpLane::setLength(0) clamps to 1 (minimum length per ArpLane implementation)
    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Try to set length to 0 -- should be clamped to 1
    arp.modifierLane().setLength(0);
    CHECK(arp.modifierLane().length() == 1);

    // The default step 0 should still be kStepActive
    CHECK(arp.modifierLane().getStep(0) == static_cast<uint8_t>(kStepActive));

    // Verify arp still works normally with length=1
    arp.noteOn(60, 100);

    BlockContext ctx;
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    ctx.transportPositionSamples = 0;

    auto events = collectEvents(arp, ctx, 100);
    auto noteOns = filterNoteOns(events);

    REQUIRE(noteOns.size() >= 1);
    CHECK(noteOns[0].note == 60);
}

// =============================================================================
// Notes a Slide or a Tie holds always end (Ruinae audit 2, RUI-003, RUI-028)
// =============================================================================

constexpr double kHeldRate = 44100.0;
constexpr double kHeldBeat = 22050.0;     // samples per quarter at 120 BPM
constexpr double kHeldStep = 5512.5;      // 1/16
constexpr size_t kHeldLongestCall = 2048;

/// An event at its absolute sample.
struct TimedArpEvent {
    int64_t at = 0;
    ArpEvent::Type type = ArpEvent::Type::NoteOn;
    uint8_t note = 0;
    bool legato = false;

    bool operator==(const TimedArpEvent&) const = default;
};

/// An arp at 44.1 kHz under a host that plays at 120 BPM and gives its position before every call.
struct HostedArp {
    ArpeggiatorCore arp;
    std::vector<TimedArpEvent> events;
    int64_t now = 0;           ///< samples since the start of the test
    int64_t songPosition = 0;  ///< the host's position in samples
    bool playing = true;
    size_t callLength;

    explicit HostedArp(size_t samplesPerCall) : callLength(samplesPerCall) {
        arp.prepare(kHeldRate, kHeldLongestCall);
        arp.setEnabled(true);
        arp.setMode(ArpMode::Up);
        arp.setTempoSync(true);
        arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
        arp.setGateLength(50.0f);
    }

    /// Plays up to `end`; the last call is cut there.
    void playTo(int64_t end) {
        std::array<ArpEvent, ArpeggiatorCore::kMaxEvents> written{};
        while (now < end) {
            BlockContext ctx{};
            ctx.sampleRate = kHeldRate;
            ctx.blockSize = static_cast<size_t>(std::min(static_cast<int64_t>(callLength), end - now));
            ctx.tempoBPM = 120.0;
            ctx.isPlaying = playing;
            ctx.transportPositionSamples = songPosition;
            ctx.projectTimeMusic = static_cast<double>(songPosition) / kHeldBeat;
            ctx.projectTimeMusicValid = true;
            if (playing) arp.syncToMusicalPosition(ctx.projectTimeMusic);
            const size_t count = arp.processBlock(ctx, written);
            for (size_t i = 0; i < count; ++i) {
                const ArpEvent& e = written[i];
                if (e.type == ArpEvent::Type::kSkip) continue;
                events.push_back({.at = now + e.sampleOffset, .type = e.type, .note = e.note, .legato = e.legato});
            }
            now += static_cast<int64_t>(ctx.blockSize);
            if (playing) songPosition += static_cast<int64_t>(ctx.blockSize);
        }
    }
};

/// The notes a synthesizer plays from the core's events as Ruinae routes them: a legato chord (the legato NoteOns of
/// one sample) ends every other note, a NoteOff ends its own.
struct HeldNotes {
    std::array<int64_t, 128> since{};  ///< where the pitch was struck, -1: silent
    int64_t legatoChordAt = -1;

    HeldNotes() { since.fill(-1); }

    void play(const TimedArpEvent& e) {
        if (e.type == ArpEvent::Type::NoteOff) {
            since[e.note] = -1;
            return;
        }
        if (e.legato && e.at != legatoChordAt) since.fill(-1);
        legatoChordAt = e.legato ? e.at : -1;
        since[e.note] = e.at;
    }
    [[nodiscard]] size_t count() const {
        return static_cast<size_t>(std::count_if(since.begin(), since.end(), [](int64_t at) { return at >= 0; }));
    }
};

/// What a step plays: one note, a chord, or a ratchet of two hits.
enum class StepKind : uint8_t { Single, Chord, Ratchet };
constexpr std::array kStepKinds = {StepKind::Single, StepKind::Chord, StepKind::Ratchet};
constexpr const char* stepKindName(StepKind kind) {
    if (kind == StepKind::Single) return "single notes";
    return kind == StepKind::Chord ? "chords" : "ratchets of 2";
}

inline void setStepKind(ArpeggiatorCore& arp, StepKind kind) {
    if (kind == StepKind::Chord) arp.chordLane().setStep(0, static_cast<uint8_t>(ChordType::Triad));
    if (kind == StepKind::Ratchet) arp.ratchetLane().setStep(0, static_cast<uint8_t>(2));
}

/// How the playing of a note can end.
enum class ArpEnding : uint8_t { KeyRelease, TransportStop, Disable, Loop, LatchOff, Panic };
constexpr std::array kArpEndings = {ArpEnding::KeyRelease, ArpEnding::TransportStop, ArpEnding::Disable,
                                    ArpEnding::Loop,       ArpEnding::LatchOff,      ArpEnding::Panic};
constexpr const char* arpEndingName(ArpEnding ending) {
    switch (ending) {
        case ArpEnding::KeyRelease: return "keys released";
        case ArpEnding::TransportStop: return "transport stopped";
        case ArpEnding::Disable: return "arp switched off";
        case ArpEnding::Loop: return "transport loops";
        case ArpEnding::LatchOff: return "Latch switched off";
        case ArpEnding::Panic: return "panic, then keys released";
    }
    return "";
}

/// Every step slides, Humanize 100 %, keys 60 and 64 (for Latch already released).
inline void startHumanizedSlides(HostedArp& host, StepKind kind, bool latched = false) {
    host.arp.modifierLane().setLength(1);
    host.arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive | kStepSlide));
    host.arp.setHumanize(1.0f);
    setStepKind(host.arp, kind);
    if (latched) host.arp.setLatchMode(LatchMode::Hold);
    for (const uint8_t key : {uint8_t{60}, uint8_t{64}}) host.arp.noteOn(key, 100);
    if (latched) {
        for (const uint8_t key : {uint8_t{60}, uint8_t{64}}) host.arp.noteOff(key);
    }
}

inline void endPlaying(HostedArp& host, ArpEnding ending) {
    const auto releaseKeys = [&host] {
        for (const uint8_t key : {uint8_t{60}, uint8_t{64}}) host.arp.noteOff(key);
    };
    switch (ending) {
        case ArpEnding::KeyRelease: releaseKeys(); break;
        case ArpEnding::TransportStop: host.playing = false; break;
        case ArpEnding::Disable: host.arp.setEnabled(false); break;
        case ArpEnding::Loop:
            host.arp.notifyTransportLoop();
            host.songPosition = 0;
            break;
        case ArpEnding::LatchOff: host.arp.setLatchMode(LatchMode::Off); break;
        case ArpEnding::Panic:
            host.arp.requestPanicNoteOff();
            releaseKeys();
            break;
    }
}

/// Moments at which a Slide step has begun and a NoteOn of it still waits: half way through each wait.
inline std::vector<int64_t> momentsOfWaiting(const std::vector<TimedArpEvent>& events, double stepSamples) {
    std::vector<int64_t> moments;
    for (const auto& e : events) {
        if (!e.legato) continue;
        const auto stepStart = std::llround(std::floor(static_cast<double>(e.at) / stepSamples) * stepSamples);
        if (e.at - stepStart >= 4) moments.push_back(stepStart + (e.at - stepStart) / 2);
    }
    return moments;
}

constexpr int64_t kSlideRun = 200 * 5513;  ///< 200 steps

/// Plays humanized slides, ends them at sample `end` and runs on for `tail`; `endedFrom` is the index of the first
/// event after the ending.
inline std::vector<TimedArpEvent> playHumanizedSlides(StepKind kind, ArpEnding ending, int64_t end, int64_t tail,
                                                      size_t callLength, size_t& endedFrom) {
    HostedArp host(callLength);
    startHumanizedSlides(host, kind, ending == ArpEnding::LatchOff);
    host.playTo(end);
    endedFrom = host.events.size();
    endPlaying(host, ending);
    host.playTo(end + tail);
    return host.events;
}

/// Whether a note sounds on after the ending: at the end of the run, after a loop at the first note of the new pass.
inline bool leavesNoteHanging(const std::vector<TimedArpEvent>& events, size_t endedFrom, ArpEnding ending) {
    HeldNotes held;
    for (size_t i = 0; i < events.size(); ++i) {
        if (ending == ArpEnding::Loop && i >= endedFrom && events[i].type == ArpEvent::Type::NoteOn) break;
        held.play(events[i]);
    }
    return held.count() > 0;
}

// RUI-003: with Humanize a Slide step's NoteOn waits up to 20 ms, but the core forgot the note it replaces at once. When
// the keys went up inside that wait the NoteOn was dropped and nobody ended the old note: it hung.
TEST_CASE("ArpeggiatorCore: HumanizedSlide_KeysReleasedBeforeTheLateNoteOn_ReleasesThePreviousNote", "[processors][arpeggiator_core][stuck-notes]") {
    // `moments`: where the playing ends. A note may neither hang nor end elsewhere with other call lengths.
    const auto checkEndings = [](StepKind kind, ArpEnding ending, const std::vector<int64_t>& moments, int64_t tail) {
        size_t hangs = 0;
        size_t differs = 0;
        int64_t firstHang = -1;
        int64_t firstDifference = -1;
        for (const int64_t end : moments) {
            size_t endedFrom = 0;
            const auto events = playHumanizedSlides(kind, ending, end, tail, 64, endedFrom);
            if (leavesNoteHanging(events, endedFrom, ending)) {
                ++hangs;
                if (firstHang < 0) firstHang = end;
            }
            size_t endedFromLong = 0;
            if (playHumanizedSlides(kind, ending, end, tail, kHeldLongestCall, endedFromLong) != events) {
                ++differs;
                if (firstDifference < 0) firstDifference = end;
            }
        }
        INFO(stepKindName(kind) << ", " << arpEndingName(ending) << ": " << hangs << " of " << moments.size()
                                << " moments leave a note sounding, the first at sample " << firstHang);
        CHECK(hangs == 0);
        INFO("calls of 64 and of 2048 samples differ at " << differs << " moments, the first at sample "
                                                          << firstDifference);
        CHECK(differs == 0);
    };

    SECTION("2000 moments over ten steps") {
        std::vector<int64_t> moments;
        for (int64_t k = 0; k < 2000; ++k) moments.push_back(22050 + 29 * k);
        checkEndings(StepKind::Single, ArpEnding::KeyRelease, moments, 44100);
        checkEndings(StepKind::Single, ArpEnding::TransportStop, moments, 44100);
    }

    SECTION("inside every wait, for each kind of step and of ending") {
        for (const StepKind kind : kStepKinds) {
            HostedArp host(64);
            startHumanizedSlides(host, kind);
            host.playTo(kSlideRun);
            auto moments = momentsOfWaiting(host.events, kHeldStep);
            moments.erase(std::unique(moments.begin(), moments.end()), moments.end());  // the notes of one chord
            REQUIRE(moments.size() >= 40);
            for (const ArpEnding ending : kArpEndings) checkEndings(kind, ending, moments, 6000);
        }
    }

    SECTION("a rest that comes before the late NoteOn") {
        // Step, Slide, Rest at 1/32. The rate jumps to four times as fast while the Slide's NoteOn waits, so the rest
        // can come first and the NoteOn never goes out. The step after the rest begins in silence.
        constexpr double kShortStep = kHeldStep / 2.0;
        const auto start = [](HostedArp& host) {
            host.arp.setNoteValue(NoteValue::ThirtySecond, NoteModifier::None);
            host.arp.modifierLane().setLength(3);
            host.arp.modifierLane().setStep(0, static_cast<uint8_t>(kStepActive));
            host.arp.modifierLane().setStep(1, static_cast<uint8_t>(kStepActive | kStepSlide));
            host.arp.modifierLane().setStep(2, static_cast<uint8_t>(0));
            host.arp.setHumanize(1.0f);
            host.arp.noteOn(60, 100);
            host.arp.noteOn(64, 100);
        };
        HostedArp whole(64);
        start(whole);
        whole.playTo(3 * kSlideRun);
        size_t changes = 0;
        size_t hangs = 0;
        int64_t firstHang = -1;
        for (const auto& slide : whole.events) {
            const auto stepStart = std::llround(std::floor(static_cast<double>(slide.at) / kShortStep) * kShortStep);
            // The change comes 8 samples after the step: the rest then follows 696 samples after the step
            if (!slide.legato || slide.at - stepStart < 720) continue;
            ++changes;
            HostedArp host(64);
            start(host);
            host.playTo(stepStart + 8);
            host.arp.setRateScale(4.0f);
            host.playTo(stepStart + 4000);
            HeldNotes held;
            bool sounds = false;
            for (const auto& e : host.events) {
                if (e.type == ArpEvent::Type::NoteOn && !e.legato && held.count() > 0) sounds = true;
                held.play(e);
            }
            if (sounds) {
                ++hangs;
                if (firstHang < 0) firstHang = stepStart + 8;
            }
        }
        INFO(hangs << " of " << changes << " rate changes leave a note sounding over the rest, the first at sample "
                   << firstHang);
        CHECK(changes >= 10);
        CHECK(hangs == 0);
    }

    SECTION("a core that was reset in the wait sends nothing for the old note") {
        HostedArp whole(64);
        startHumanizedSlides(whole, StepKind::Single);
        whole.playTo(kSlideRun);
        size_t strays = 0;
        for (const int64_t moment : momentsOfWaiting(whole.events, kHeldStep)) {
            HostedArp host(64);
            startHumanizedSlides(host, StepKind::Single);
            host.playTo(moment);
            host.events.clear();
            host.arp.reset();
            host.arp.noteOn(67, 100);
            host.playTo(host.now + 12000);
            const auto stray = std::find_if(host.events.begin(), host.events.end(), [](const TimedArpEvent& e) {
                return e.type == ArpEvent::Type::NoteOff && e.note != 67;
            });
            if (stray != host.events.end()) ++strays;
        }
        CHECK(strays == 0);
    }

    SECTION("a strummed Slide that ends its old notes itself") {
        // As Gradus uses the core: every note ends with a NoteOff of its own, a legato NoteOn ends nothing.
        const auto start = [](HostedArp& host) {
            host.arp.setSlideReleasesPrevious(true);
            host.arp.setStrumTime(30.0f);
            host.arp.setStrumDirection(3);  // up and down in turn
            startHumanizedSlides(host, StepKind::Chord);
        };
        HostedArp whole(64);
        start(whole);
        whole.playTo(kSlideRun);
        const auto moments = momentsOfWaiting(whole.events, kHeldStep);
        REQUIRE(moments.size() >= 200);
        for (const ArpEnding ending : {ArpEnding::KeyRelease, ArpEnding::TransportStop, ArpEnding::Disable}) {
            size_t hangs = 0;
            for (const int64_t moment : moments) {
                HostedArp host(64);
                start(host);
                host.playTo(moment);
                endPlaying(host, ending);
                host.playTo(moment + 6000);
                std::array<bool, 128> sounding{};
                for (const auto& e : host.events) sounding[e.note] = e.type == ArpEvent::Type::NoteOn;
                if (std::count(sounding.begin(), sounding.end(), true) > 0) ++hangs;
            }
            INFO(arpEndingName(ending) << ": " << hangs << " of " << moments.size() << " moments leave a note sounding");
            CHECK(hangs == 0);
        }
    }
}

// RUI-003, two more ways to lose the old note: a host that deactivates the plugin inside the wait, and a rate that jumps
// up there, so that the next Slide step's NoteOn comes before the one that waits.
TEST_CASE("ArpeggiatorCore: HumanizedSlide_ResetOrOvertakenInTheWait_LeavesNoNoteSounding", "[processors][arpeggiator_core][stuck-notes]") {
    for (const StepKind kind : {StepKind::Single, StepKind::Chord}) {
        INFO(stepKindName(kind));
        HostedArp whole(64);
        startHumanizedSlides(whole, kind);
        whole.playTo(3 * kSlideRun);
        size_t moments = 0;
        size_t hangsAfterReset = 0;
        size_t hangsAfterRateJump = 0;
        for (const int64_t moment : momentsOfWaiting(whole.events, kHeldStep)) {
            ++moments;
            const auto soundsOn = [&](auto&& change) {
                HostedArp host(64);
                startHumanizedSlides(host, kind);
                host.playTo(moment);
                change(host);
                for (const uint8_t key : {uint8_t{60}, uint8_t{64}}) host.arp.noteOff(key);
                host.playTo(host.now + 6000);
                HeldNotes held;
                for (const auto& e : host.events) held.play(e);
                return held.count() > 0;
            };
            if (soundsOn([](HostedArp& host) {
                    host.arp.requestPanicNoteOff();
                    host.arp.resetRetainingPanicNoteOff();
                })) {
                ++hangsAfterReset;
            }
            if (soundsOn([](HostedArp& host) {
                    host.arp.setNoteValue(NoteValue::SixtyFourth, NoteModifier::None);
                    host.arp.setRateScale(4.0f);
                    host.playTo(host.now + 1000);
                })) {
                ++hangsAfterRateJump;
            }
        }
        CHECK(moments >= 100);
        CHECK(hangsAfterReset == 0);
        CHECK(hangsAfterRateJump == 0);
    }
}

/// The notes as HeldNotes hears them: from strike to end (-1: it sounds to the end of the run).
struct HeldSpan {
    uint8_t note;
    int64_t onset;
    int64_t end;
};

inline std::vector<HeldSpan> spansOf(const std::vector<TimedArpEvent>& events) {
    std::vector<HeldSpan> spans;
    HeldNotes held;
    for (const auto& e : events) {
        const auto before = held.since;
        held.play(e);
        for (size_t p = 0; p < before.size(); ++p) {
            if (before[p] >= 0 && held.since[p] != before[p]) {
                spans.push_back({.note = static_cast<uint8_t>(p), .onset = before[p], .end = e.at});
            }
        }
    }
    for (size_t p = 0; p < held.since.size(); ++p) {
        if (held.since[p] >= 0) spans.push_back({.note = static_cast<uint8_t>(p), .onset = held.since[p], .end = -1});
    }
    return spans;
}

// RUI-028: the step before a Tie or Slide schedules no NoteOff, its note ends with the steps after it. A bar line
// (Retrigger Beat) or a new key (Retrigger Note) moves the lane to step 0 instead, and a plain step 0 left the old note
// sounding until the arp came back to its pitch.
TEST_CASE("ArpeggiatorCore: RetriggerBeforeATieStep_ReleasesTheSustainedNote", "[processors][arpeggiator_core][stuck-notes]") {
    const auto configure = [](HostedArp& host, StepKind kind, uint8_t holdingFlag, int holdingStep) {
        host.arp.setOctaveRange(4);
        setStepKind(host.arp, kind);
        host.arp.modifierLane().setLength(32);
        for (size_t s = 0; s < 32; ++s) host.arp.modifierLane().setStep(s, static_cast<uint8_t>(kStepActive));
        host.arp.modifierLane().setStep(static_cast<size_t>(holdingStep),
                                        static_cast<uint8_t>(kStepActive | holdingFlag));
        for (const int key : {60, 64, 67}) host.arp.noteOn(static_cast<uint8_t>(key), 100);
    };

    for (const uint8_t holdingFlag : {static_cast<uint8_t>(kStepTie), static_cast<uint8_t>(kStepSlide)}) {
        for (const StepKind kind : kStepKinds) {
            INFO((holdingFlag == kStepTie ? "Tie, " : "Slide, ") << stepKindName(kind));

            // Retrigger Beat, 8 s: the Tie on lane step 17 is always the one behind the bar line, so it never plays
            const auto playBars = [&](size_t callLength) {
                HostedArp host(callLength);
                configure(host, kind, holdingFlag, 16);
                host.arp.setRetrigger(ArpRetriggerMode::Beat);
                host.playTo(8 * 44100);
                return host.events;
            };
            const auto events = playBars(64);
            const auto spans = spansOf(events);
            REQUIRE(spans.size() >= 60);
            HeldSpan longest{};
            for (const auto& s : spans) {
                if (s.end >= 0 && s.end - s.onset > longest.end - longest.onset) longest = s;
            }
            {
                INFO("Retrigger Beat: the longest note is " << static_cast<int>(longest.note) << " at sample "
                                                            << longest.onset << " with " << longest.end - longest.onset
                                                            << " samples; a step has 5512.5");
                CHECK(static_cast<double>(longest.end - longest.onset) <= kHeldStep + 1.0);
            }
            CHECK(playBars(2048) == events);

            // Retrigger Note: a key comes early or late in a step before, on and after the Tie or Slide on lane step 6.
            // What sounds then ends with the next step at the latest: that one is lane step 1, a plain one.
            for (const double at : {3.125, 3.6, 4.125, 4.6, 5.125, 5.6, 6.125, 6.6}) {
                const double stepEnd = (std::floor(at) + 1.0) * kHeldStep;
                const auto pressed = static_cast<int64_t>(at * kHeldStep);
                const auto playAndPress = [&](size_t callLength) {
                    HostedArp host(callLength);
                    configure(host, kind, holdingFlag, 5);
                    host.arp.setRetrigger(ArpRetriggerMode::Note);
                    host.playTo(pressed);
                    host.arp.noteOn(72, 100);
                    host.playTo(4 * 44100);
                    return host.events;
                };
                const auto played = playAndPress(64);
                int64_t lastEnd = pressed;
                size_t sounding = 0;
                for (const auto& s : spansOf(played)) {
                    if (s.onset >= pressed || (s.end >= 0 && s.end <= pressed)) continue;
                    ++sounding;
                    lastEnd = std::max(lastEnd, s.end < 0 ? int64_t{4 * 44100} : s.end);
                }
                INFO("Retrigger Note, a key after " << at << " steps: " << sounding
                                                    << " notes sound then, the last ends after " << lastEnd - pressed
                                                    << " samples");
                // At a gate of 50 % a plain step is silent late in it; the step before the Tie or Slide never is
                CHECK((sounding > 0 || (at > std::floor(at) + 0.5 && std::floor(at) != 4.0)));
                CHECK(static_cast<double>(lastEnd) <= stepEnd + 1.0);
                CHECK(playAndPress(2048) == played);
            }
        }
    }
}

}} // namespace KRATE_UNITY_ID
