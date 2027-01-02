// ==============================================================================
// Layer 2: Processor - ArpeggiatorCore (Timing & Event Generation)
// ==============================================================================
// Composes HeldNoteBuffer + NoteSelector (Layer 1) with integer sample-accurate
// timing to produce ArpEvent sequences. Header-only, zero heap allocation in
// all methods.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, zero allocation, no locks, no IO)
// - Principle III: Modern C++ (C++20, enum class, constexpr, std::span)
// - Principle IX: Layer 2 (depends on Layer 0: BlockContext, NoteValue;
//                          Layer 1: HeldNoteBuffer, NoteSelector)
//
// Reference: specs/070-arpeggiator-core/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/chord_generator.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/euclidean_pattern.h>
#include <krate/dsp/core/musical_step_clock.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/core/random.h>
#include <krate/dsp/core/scale_harmonizer.h>
#include <krate/dsp/core/transport_sync.h>
#include <krate/dsp/primitives/arp_lane.h>
#include <krate/dsp/primitives/held_note_buffer.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>

namespace Krate::DSP {

// =============================================================================
// ArpStepFlags (073-per-step-mods, FR-001)
// =============================================================================

/// @brief Per-step modifier flags stored as bitmask in modifier lane.
/// Multiple flags can be combined on a single step.
/// If kStepActive is not set, the step is a rest (silence).
enum ArpStepFlags : uint8_t {  // NOLINT(cppcoreguidelines-use-enum-class): OR-ed into a bitmask
    kStepActive = 0x01,   ///< Note fires. Off = Rest.
    kStepTie    = 0x02,   ///< Sustain previous note, no retrigger
    kStepSlide  = 0x04,   ///< Legato noteOn, suppress previous noteOff, portamento
    kStepAccent = 0x08,   ///< Velocity boost by accentVelocity_ amount
};

// =============================================================================
// Enumerations (FR-027, FR-028)
// =============================================================================

/// @brief How the arp handles key release.
enum class LatchMode : uint8_t {
    Off = 0,  ///< Stop when all keys released
    Hold,     ///< Continue playing latched pattern; new keys replace
    Add       ///< Accumulate notes into pattern
};

/// @brief When the arp pattern resets.
/// Named ArpRetriggerMode to avoid ODR conflict with RetriggerMode in envelope_utils.h.
enum class ArpRetriggerMode : uint8_t {
    Off = 0,  ///< Never auto-reset
    Note,     ///< Reset on each incoming noteOn
    Beat      ///< Reset at bar boundaries
};

/// @brief Note-source mode (spec 142, Gradus Sequencer Note lane).
/// Gradus selects between live held-note MIDI input (Live) and the programmed
/// Sequencer Note pattern (Sequencer). Ruinae never uses anything but Live —
/// lane 10 is conditionally inert in Live mode so Ruinae is unaffected.
enum class SourceMode : uint8_t {
    Live = 0,   ///< Live held-note MIDI input drives the arp pipeline (default).
    Sequencer   ///< Programmed Sequencer Note lane pattern drives the pipeline.
};

// =============================================================================
// TrigCondition (076-conditional-trigs, FR-001, FR-002)
// =============================================================================

/// @brief Conditional trigger type for per-step condition evaluation.
/// Each arp step has exactly one condition (not a bitmask).
enum class TrigCondition : uint8_t {
    Always = 0,       ///< Step fires unconditionally (default)
    Prob10,           ///< ~10% probability
    Prob25,           ///< ~25% probability
    Prob50,           ///< ~50% probability
    Prob75,           ///< ~75% probability
    Prob90,           ///< ~90% probability
    Ratio_1_2,        ///< Fire on 1st of every 2 loops
    Ratio_2_2,        ///< Fire on 2nd of every 2 loops
    Ratio_1_3,        ///< Fire on 1st of every 3 loops
    Ratio_2_3,        ///< Fire on 2nd of every 3 loops
    Ratio_3_3,        ///< Fire on 3rd of every 3 loops
    Ratio_1_4,        ///< Fire on 1st of every 4 loops
    Ratio_2_4,        ///< Fire on 2nd of every 4 loops
    Ratio_3_4,        ///< Fire on 3rd of every 4 loops
    Ratio_4_4,        ///< Fire on 4th of every 4 loops
    First,            ///< Fire only on first loop (loopCount == 0)
    Fill,             ///< Fire only when fill mode is active
    NotFill,          ///< Fire only when fill mode is NOT active
    kCount            ///< Sentinel (18). Not a valid condition.
};

// =============================================================================
// ArpEvent (FR-001, FR-002)
// =============================================================================

/// @brief A timestamped MIDI event generated by the arpeggiator.
struct ArpEvent {
    enum class Type : uint8_t { NoteOn, NoteOff, kSkip };

    Type type{Type::NoteOn};
    uint8_t note{0};          ///< MIDI note number (0-127), or step index for kSkip
    uint8_t velocity{0};      ///< MIDI velocity (0-127)
    int32_t sampleOffset{0};  ///< Sample position within block [0, blockSize-1]
    bool legato{false};       ///< When true: suppress envelope retrigger, apply portamento
    uint8_t delayStep{0};     ///< NoteOn: the MIDI Delay lane step the note was generated on (its echo settings)
    uint16_t step{0};         ///< NoteOn: counts the arp's steps, so the notes of one step (a strummed chord) are known
    int32_t gateSamples{0};   ///< NoteOn: the scheduled length; a Tie, a Slide or a key release can move the real end
    double onsetRest{0.0};    ///< NoteOn: the exact time of its step minus the step's sample, which an echo counts from
};

// =============================================================================
// ArpeggiatorCore (FR-003 through FR-032)
// =============================================================================

/// @brief Layer 2 DSP processor: arpeggiator timing and event generation.
///
/// Composes HeldNoteBuffer + NoteSelector (Layer 1) with integer timing
/// to produce sample-accurate ArpEvent sequences. Header-only, zero heap
/// allocation in all methods.
///
/// @par Real-Time Safety
/// All methods are noexcept. Zero heap allocation. No locks, exceptions, or I/O.
///
/// @par Usage
/// @code
/// ArpeggiatorCore arp;
/// arp.prepare(44100.0, 512);
/// arp.setEnabled(true);
/// arp.setMode(ArpMode::Up);
/// arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
/// arp.noteOn(60, 100);
/// arp.noteOn(64, 100);
///
/// std::array<ArpEvent, 128> events;
/// BlockContext ctx;
/// ctx.isPlaying = true;
/// size_t count = arp.processBlock(ctx, events);
/// @endcode
class ArpeggiatorCore {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr size_t kMaxEvents = 128;
    /// Scheduled NoteOffs in flight. Must cover the worst case the parameter
    /// ranges permit, or addPendingNoteOff starts evicting: a full 32-note
    /// chord (HeldNoteBuffer and ArpNoteResult both cap at 32) sustained at up
    /// to kMaxGateLength = 200% overlaps itself across two steps, so 2 x 32.
    /// At 32 the ring overflowed on every step of a big sustained chord, and
    /// each eviction fired that note's NoteOff early at sampleOffset 0 --
    /// cutting notes short and emitting events out of time order.
    static constexpr size_t kMaxPendingNoteOffs = 64;
    /// Output room the three-argument processBlock keeps for one event
    /// position: a step there can release up to 32 sounding notes and strike a
    /// chord of up to 32 NoteOns (HeldNoteBuffer and ArpNoteResult cap at 32).
    /// Below this room the walk stops before the position (BR-030).
    static constexpr size_t kEventHeadroom = 64;
    static_assert(kEventHeadroom <= kMaxEvents);
    /// notifyLoopEndAhead(): the samples before the loop end in which no step starts (the clock's drift, plus one for
    /// the rounding of both positions).
    static constexpr size_t kLoopEndHoldSamples = static_cast<size_t>(MusicalStepClock::kMaxDriftSamples) + 1;
    /// 0=velocity, 1=gate, 2=pitch, 3=modifier, 4=ratchet, 5=condition,
    /// 6=chord, 7=inversion, 8=MIDI delay, 9=sequencer note (spec 142, lane 10).
    /// Lane 9 is conditionally inert in Live mode (`sourceMode_ == Live`).
    static constexpr size_t kNumLanes = 10;
    static constexpr double kMinSampleRate = 1000.0;
    static constexpr float kMinFreeRate = 0.5f;
    static constexpr float kMaxFreeRate = 50.0f;
    static constexpr float kMinRateScale = 0.25f;
    static constexpr float kMaxRateScale = 4.0f;
    static constexpr float kMinGateLength = 1.0f;
    static constexpr float kMaxGateLength = 200.0f;
    static constexpr float kMinSwing = 0.0f;
    static constexpr float kMaxSwing = 75.0f;

    // =========================================================================
    // Construction (072-independent-lanes: lane defaults for SC-002)
    // =========================================================================

    ArpeggiatorCore() noexcept {
        // Set velocity lane default: length=1, step[0]=1.0f (full passthrough)
        // This ensures SC-002 bit-identical backward compat from first use.
        velocityLane_.setStep(0, 1.0f);
        // Set gate lane default: length=1, step[0]=1.0f (pure global gate)
        gateLane_.setStep(0, 1.0f);
        // Set modifier lane default: length=1, step[0]=kStepActive (0x01)
        // ArpLane<uint8_t> zero-initializes steps to 0x00 = Rest. Without this
        // call, the default modifier lane would silence every arp note.
        modifierLane_.setStep(0, static_cast<uint8_t>(kStepActive));
        // Set ratchet lane default: length=1, step[0]=1 (no ratcheting)
        // ArpLane<uint8_t> zero-initializes steps to 0, which for ratchet
        // would mean count 0 (invalid). Must explicitly set to 1 (FR-003).
        ratchetLane_.setStep(0, static_cast<uint8_t>(1));

        // 075-euclidean-timing: initialize pattern from defaults (FR-001)
        // Without this, euclideanPattern_ would be 0 (the member initializer)
        // instead of the correct E(4,8,0) bitmask.
        regenerateEuclideanPattern();

        // 076-conditional-trigs: initialize condition lane default (FR-005)
        // ArpLane<uint8_t> zero-initializes to 0 = TrigCondition::Always,
        // but explicit set for clarity and consistency.
        conditionLane_.setStep(0, static_cast<uint8_t>(TrigCondition::Always));

        // arp-chord-lane: initialize chord/inversion lane defaults
        // ChordType::None (0) and InversionType::Root (0) = single note behavior.
        // ArpLane<uint8_t> zero-initializes to 0, which is correct for both.

        // Until the first Dice, Spice varies the lanes with a fixed roll, the same in every instance, so a preset always
        // sounds the same (GRA-073).
        restoreStartingOverlays();

        // 084-arp-scale-mode: default to Chromatic for backward compatibility (FR-004)
        // ScaleHarmonizer defaults to Major, but the arp must default to Chromatic
        // so existing presets/behavior are unchanged.
        scaleHarmonizer_.setScale(ScaleType::Chromatic);

        // Speed-curve triple buffer: the three slot indices must start DISTINCT
        // (ready=0, writer=1, reader=2) or the writer and the audio thread would
        // begin life aliasing the same staging buffer. Value-initialization
        // would give all three 0.
        laneSpeedCurveWriteSlot_.fill(uint8_t{1});
        laneSpeedCurveReadSlot_.fill(uint8_t{2});
        for (auto& ready : laneSpeedCurveReady_)
            ready.store(uint8_t{0}, std::memory_order_relaxed);

        // Spec 142: Sequencer Note lane defaults. Pitch step[0]=60 (C4), all
        // rest flags=1 (rest) so a fresh pattern is silent until user populates.
        // Expand to full capacity first: ArpLane::setStep clamps its index to
        // length-1, so filling at length 16 would collapse steps 16-31 onto
        // index 15 and leave them at 0 once the lane is later expanded.
        seqNoteLane_.setLength(32);
        for (size_t i = 0; i < 32; ++i) {
            seqNoteLane_.setStep(i, static_cast<uint8_t>(60));
            seqRestFlags_[i].store(1, std::memory_order_relaxed);
        }
        seqNoteLane_.setLength(16);
    }

    // =========================================================================
    // Lifecycle (FR-003, FR-004)
    // =========================================================================

    /// @brief Initialize for processing.
    /// @param sampleRate Sample rate in Hz (clamped to >= 1000)
    /// @param maxBlockSize Maximum block size (for validation)
    ///
    /// Leaves the core as a never-used one is, except its configuration and the Dice overlays (a roll survives a
    /// buffer-size change, ruling R17 (b)): every PRNG starts from its construction seed, then reset() runs.
    void prepare(double sampleRate,
                        [[maybe_unused]] size_t maxBlockSize) noexcept {
        applySampleRate(sampleRate);
        reseedRandomState();
        reset();
    }

    /// @brief Like `prepare()`, but carries an outstanding panic note-off
    /// obligation across the reset.
    ///
    /// Hosts reconfigure with setActive(false) -> setupProcessing() ->
    /// setActive(true). A plain `prepare()` in the middle of that sequence
    /// clears `panicRequested_` *and* the `currentArpNotes_` list the panic
    /// would have released, so notes already emitted to a MIDI *output* bus are
    /// stranded downstream. Call this instead whenever a deactivation flush is
    /// still outstanding: all timing state is reset for the new sample rate, but
    /// the note-off obligation survives to discharge on the next `processBlock`.
    void prepareRetainingPanicNoteOff(double sampleRate,
                                             [[maybe_unused]] size_t maxBlockSize) noexcept {
        applySampleRate(sampleRate);
        resetRetainingPanicNoteOff();
    }

    /// @brief The activation reset: the core starts as a fresh one does (the PRNGs from their construction seeds,
    /// then reset()), keeping only an outstanding panic note-off obligation, which the next `processBlock` discharges:
    /// every note that sounds, and every NoteOff still waiting in either queue (GRA-028). Waiting NoteOns are dropped.
    /// reset() alone keeps the continuous randomness of FR-035 (bar, loop and transport restarts call it).
    void resetRetainingPanicNoteOff() noexcept {
        const bool panic = panicRequested_;
        const bool disableNoteOff = needsDisableNoteOff_;
        const auto savedNotes = currentArpNotes_;
        const size_t savedCount = currentArpNoteCount_;
        const auto savedNoteOffs = pendingNoteOffs_;
        const size_t savedNoteOffCount = pendingNoteOffCount_;
        const auto savedDeferred = deferredEvents_;
        const size_t savedDeferredCount = deferredEventCount_;
        const auto savedStrikes = soundingStrikes_;
        const auto savedReplaced = slideReplacedNotes_;
        const size_t savedReplacedCount = slideReplacedCount_;

        reseedRandomState();
        reset();

        if (panic) {
            currentArpNotes_ = savedNotes;
            currentArpNoteCount_ = savedCount;
            pendingNoteOffs_ = savedNoteOffs;
            pendingNoteOffCount_ = savedNoteOffCount;
            for (size_t i = 0; i < savedDeferredCount; ++i) {
                if (savedDeferred[i].event.type == ArpEvent::Type::NoteOff) {
                    deferredEvents_[deferredEventCount_++] = savedDeferred[i];
                }
            }
            soundingStrikes_ = savedStrikes;
            slideReplacedNotes_ = savedReplaced;
            slideReplacedCount_ = savedReplacedCount;
            panicRequested_ = true;
            needsDisableNoteOff_ = disableNoteOff;
        }
    }

    /// @brief Reset all state to initial values. Configuration preserved.
    void reset() noexcept {
        sampleCounter_ = 0;
        currentStepDuration_ = 0;
        stepClock_.reset();
        swungGridBase_ = 0.0;
        stepEdgeFired_ = false;
        hostSyncedThisBlock_ = false;
        pendingSyncScaledPpq_ = 0.0;
        swingStepCounter_ = 0;
        appliedSwing_ = swing_;
        stepLengthDirty_ = false;
        wasPlaying_ = false;
        firstStepPending_ = true;
        transportLoopPending_ = false;
        idle_ = false;
        currentArpNoteCount_ = 0;
        pendingNoteOffCount_ = 0;
        deferredEventCount_ = 0;
        deferredOverflowCount_ = 0;
        slideReplacedCount_ = 0;
        soundingStrikes_.fill(0);
        needsDisableNoteOff_ = false;
        panicRequested_ = false;
        physicalKeysHeld_ = 0;
        keyDownCount_.fill(0);
        latchActive_ = false;
        selector_.reset();
        heldNotes_.clear();
        resetLanes();
        regenerateEuclideanPattern();  // 075-euclidean-timing: regenerate from current params (FR-014)
    }

    // =========================================================================
    // MIDI Input (FR-005, FR-006, FR-007)
    // =========================================================================

    /// @brief Handle incoming MIDI note-on.
    /// Applies latch logic (replace vs accumulate) and retrigger logic.
    void noteOn(uint8_t note, uint8_t velocity) noexcept {
        // Latch Hold: if currently latched (all keys were released), clear old
        // pattern and start fresh. This replaces the entire latched pattern.
        // Spec 142 FR-022: Latch is inert in Sequencer mode — skip.
        if (sourceMode_ != SourceMode::Sequencer
            && latchMode_ == LatchMode::Hold && latchActive_) {
            heldNotes_.clear();
            latchActive_ = false;
        }
        // Latch Add: always add, never clear (pattern accumulates)
        // Latch Off: standard behavior (just add)

        // Scale quantize input (FR-009): snap note to nearest scale note
        // before entering the held notes buffer.
        // Spec 142 FR-022: ScaleQuantizeInput is inert in Sequencer mode —
        // the pattern is the source, not held-input quantize.
        uint8_t effectiveNote = note;
        if (scaleQuantizeInput_
            && sourceMode_ != SourceMode::Sequencer
            && scaleHarmonizer_.getScale() != ScaleType::Chromatic) {
            effectiveNote = static_cast<uint8_t>(
                std::clamp(scaleHarmonizer_.quantizeToScale(static_cast<int>(note)), 0, 127));
        }

        heldNotes_.noteOn(effectiveNote, velocity);
        if (note < keyDownCount_.size()) {
            if (keyDownCount_[note] < UINT8_MAX) {
                ++keyDownCount_[note];
                ++physicalKeysHeld_;
            }
            keyHeldNote_[note] = effectiveNote;
        }

        if (retriggerMode_ == ArpRetriggerMode::Note) {
            selector_.reset();
            swingStepCounter_ = 0;
            resetLanes();
        }
    }

    /// @brief Handle incoming MIDI note-off.
    /// Behavior depends on latch mode (remove, ignore, or track).
    /// Spec 142 (T030e, FR-022): in Sequencer mode the Latch parameter is
    /// inert — the transposition root must revert on physical key release.
    /// We bypass the switch entirely and always remove the note.
    /// The note that goes is the one the key put there, not the key's own pitch: input quantize may have snapped it
    /// (RUI-001). A note that several keys hold (two MIDI channels, two keys snapped to one pitch) goes with the last
    /// of them (GRA-F301).
    void noteOff(uint8_t note) noexcept {
        // A key that no longer counts (allNotesOff() or reset() while it was down) releases nothing (GRA-F302).
        if (note < keyDownCount_.size() && keyDownCount_[note] > 0) {
            --keyDownCount_[note];
            --physicalKeysHeld_;
        }

        if (sourceMode_ == SourceMode::Sequencer) {
            dropNotesWithoutKey();
            return;
        }

        switch (latchMode_) {
            case LatchMode::Off:
                // Remove from held buffer
                dropNotesWithoutKey();
                // If buffer empty, signal that current arp note needs NoteOff
                if (heldNotes_.empty()) {
                    needsDisableNoteOff_ = true;
                }
                break;

            case LatchMode::Hold:
                // Do NOT remove from heldNotes_ -- notes remain for latched pattern.
                // When all physical keys are released, activate latch.
                if (physicalKeysHeld_ == 0) {
                    latchActive_ = true;
                }
                break;

            case LatchMode::Add:
                // Do NOT remove from heldNotes_ -- pattern accumulates indefinitely.
                break;
        }
    }

    // =========================================================================
    // Configuration (FR-008 through FR-018)
    // =========================================================================

    /// @brief Enable or disable the arpeggiator (FR-008, FR-022).
    /// Disable->enable transition resets all lane positions to step 0.
    void setEnabled(bool enabled) noexcept {
        if (enabled_ && !enabled) {
            needsDisableNoteOff_ = true;
            ratchetSubStepsRemaining_ = 0;  // 074-ratcheting: clear pending sub-steps (FR-026)
            ratchetSubStepCounter_ = 0;
            ratchetSubStepIndex_ = 0;
        }
        if (!enabled_ && enabled) {
            // FR-022: disable/enable transition resets lanes
            resetLanes();
        }
        enabled_ = enabled;
    }

    /// @brief Set arp mode, delegating to NoteSelector (FR-009).
    /// Also resets swingStepCounter_ to 0 so next step gets even timing.
    void setMode(ArpMode mode) noexcept {
        arpMode_ = mode;
        selector_.setMode(mode);  // setMode() calls reset() internally
        swingStepCounter_ = 0;
    }

    /// @brief Set octave range 1-4, delegating to NoteSelector (FR-010).
    void setOctaveRange(int octaves) noexcept {
        selector_.setOctaveRange(std::clamp(octaves, 1, 4));
    }

    /// @brief Set octave traversal mode, delegating to NoteSelector (FR-011).
    void setOctaveMode(OctaveMode mode) noexcept {
        selector_.setOctaveMode(mode);
    }

    /// @brief Toggle tempo sync vs free rate mode (FR-012).
    /// Without a host position the running step takes its new length in the next processBlock (GRA-057); so for
    /// setNoteValue and setFreeRate. With one, the host sync moves the clock.
    void setTempoSync(bool sync) noexcept {
        if (sync != tempoSync_) stepLengthDirty_ = true;
        tempoSync_ = sync;
    }

    /// @brief Set tempo-synced step rate (FR-013).
    void setNoteValue(NoteValue val, NoteModifier mod) noexcept {
        if (tempoSync_ && (val != noteValue_ || mod != noteModifier_)) stepLengthDirty_ = true;
        noteValue_ = val;
        noteModifier_ = mod;
    }

    /// @brief Set free-running rate in Hz, clamped 0.5-50.0 (FR-014).
    /// A non-finite rate keeps the previous one (it feeds a size_t cast).
    void setFreeRate(float hz) noexcept {
        if (!detail::isFinite(hz)) return;
        const float rate = std::clamp(hz, kMinFreeRate, kMaxFreeRate);
        if (!tempoSync_ && rate != freeRateHz_) stepLengthDirty_ = true;
        freeRateHz_ = rate;
    }

    /// @brief Speed factor for the tempo-synced step, clamped 0.25-4 (default 1).
    /// The synced step lasts (note value) / scale and stays on the host grid:
    /// syncToMusicalPosition locks it to scaled PPQ. Free-rate mode ignores it.
    /// A non-finite scale keeps the previous one (it feeds a size_t cast).
    void setRateScale(float scale) noexcept {
        if (!detail::isFinite(scale)) return;
        rateScale_ = std::clamp(scale, kMinRateScale, kMaxRateScale);
    }

    /// @brief Set gate length as percentage 1-200% (FR-015).
    /// A non-finite length keeps the previous one (it feeds a size_t cast).
    void setGateLength(float percent) noexcept {
        if (!detail::isFinite(percent)) return;
        gateLengthPercent_ = std::clamp(percent, kMinGateLength, kMaxGateLength);
    }

    /// @brief Set swing as percentage 0-75% (FR-016).
    /// Stored internally as 0.0-0.75 (divided by 100).
    /// A change applies from the next swing pair on (appliedSwing_).
    void setSwing(float percent) noexcept {
        float clamped = std::clamp(percent, kMinSwing, kMaxSwing);
        swing_ = clamped / 100.0f;
    }

    /// @brief Set latch mode (FR-017). Safe to call on every block: only a change acts.
    /// A change to Off ends the notes that no key holds any more: their releases were used up under Latch, so nothing
    /// else would end them (GRA-U01). After a change to Hold with every key up, the next chord replaces the latched one
    /// (GRA-079).
    void setLatchMode(LatchMode mode) noexcept {
        if (mode == latchMode_) return;
        latchMode_ = mode;
        latchActive_ = mode == LatchMode::Hold && physicalKeysHeld_ == 0 && !heldNotes_.empty();
        if (mode == LatchMode::Off) {
            dropNotesWithoutKey();
            if (heldNotes_.empty()) needsDisableNoteOff_ = true;  // as the last release under Latch Off
        }
    }

    /// @brief Set retrigger mode (FR-018).
    void setRetrigger(ArpRetriggerMode mode) noexcept {
        retriggerMode_ = mode;
    }

    // =========================================================================
    // Lane Accessors (072-independent-lanes, FR-010 through FR-024)
    // =========================================================================

    /// @brief Access velocity lane for configuration.
    ArpLane<float>& velocityLane() noexcept { return velocityLane_; }

    /// @brief Access velocity lane (const).
    [[nodiscard]] const ArpLane<float>& velocityLane() const noexcept {
        return velocityLane_;
    }

    /// @brief Access gate lane for configuration.
    ArpLane<float>& gateLane() noexcept { return gateLane_; }

    /// @brief Access gate lane (const).
    [[nodiscard]] const ArpLane<float>& gateLane() const noexcept {
        return gateLane_;
    }

    /// @brief Access pitch lane for configuration.
    ArpLane<int8_t>& pitchLane() noexcept { return pitchLane_; }

    /// @brief Access pitch lane (const).
    [[nodiscard]] const ArpLane<int8_t>& pitchLane() const noexcept {
        return pitchLane_;
    }

    // =========================================================================
    // Modifier Lane Accessors (073-per-step-mods, FR-024)
    // =========================================================================

    /// @brief Access the modifier lane for reading/writing step values.
    ArpLane<uint8_t>& modifierLane() noexcept { return modifierLane_; }

    /// @brief Const access to the modifier lane.
    [[nodiscard]] const ArpLane<uint8_t>& modifierLane() const noexcept {
        return modifierLane_;
    }

    // =========================================================================
    // Ratchet Lane Accessors (074-ratcheting, FR-006)
    // =========================================================================

    /// @brief Access the ratchet lane for reading/writing step values.
    ArpLane<uint8_t>& ratchetLane() noexcept { return ratchetLane_; }

    /// @brief Const access to the ratchet lane.
    [[nodiscard]] const ArpLane<uint8_t>& ratchetLane() const noexcept {
        return ratchetLane_;
    }

    // =========================================================================
    // Euclidean Timing Setters (075-euclidean-timing, FR-009, FR-010)
    // =========================================================================

    /// @brief Set the number of steps in the Euclidean pattern.
    /// Clamps to [kMinSteps (2), kMaxSteps (32)].
    /// Also re-clamps euclideanHits_ to [0, new step count].
    /// Regenerates the pattern bitmask.
    void setEuclideanSteps(int steps) noexcept {
        euclideanSteps_ = std::clamp(steps,
            EuclideanPattern::kMinSteps, EuclideanPattern::kMaxSteps);
        // Re-clamp hits against new step count
        euclideanHits_ = std::clamp(euclideanHits_, 0, euclideanSteps_);
        regenerateEuclideanPattern();
    }

    /// @brief Set the number of hit pulses in the Euclidean pattern.
    /// Clamps to [0, euclideanSteps_].
    /// Regenerates the pattern bitmask.
    void setEuclideanHits(int hits) noexcept {
        euclideanHits_ = std::clamp(hits, 0, euclideanSteps_);
        regenerateEuclideanPattern();
    }

    /// @brief Set the rotation offset for the Euclidean pattern.
    /// Clamps to [0, kMaxSteps - 1 (31)].
    /// Regenerates the pattern bitmask.
    void setEuclideanRotation(int rotation) noexcept {
        euclideanRotation_ = std::clamp(rotation, 0,
            EuclideanPattern::kMaxSteps - 1);
        regenerateEuclideanPattern();
    }

    /// @brief Enable or disable Euclidean timing mode.
    /// When transitioning from disabled to enabled, resets euclideanPosition_ to 0.
    /// Does NOT clear ratchet sub-step state (in-flight sub-steps complete normally).
    void setEuclideanEnabled(bool enabled) noexcept {
        if (!euclideanEnabled_ && enabled) {
            // Transitioning from disabled to enabled: reset position (FR-010)
            euclideanPosition_ = 0;
            // Do NOT clear ratchet sub-step state -- in-flight sub-steps complete
        }
        euclideanEnabled_ = enabled;
    }

    // =========================================================================
    // Euclidean Timing Getters (075-euclidean-timing, FR-015)
    // =========================================================================

    /// @brief Check if Euclidean timing mode is enabled.
    [[nodiscard]] bool euclideanEnabled() const noexcept {
        return euclideanEnabled_;
    }

    /// @brief Get the number of hit pulses in the Euclidean pattern.
    [[nodiscard]] int euclideanHits() const noexcept {
        return euclideanHits_;
    }

    /// @brief Get the number of steps in the Euclidean pattern.
    [[nodiscard]] int euclideanSteps() const noexcept {
        return euclideanSteps_;
    }

    /// @brief Get the rotation offset for the Euclidean pattern.
    [[nodiscard]] int euclideanRotation() const noexcept {
        return euclideanRotation_;
    }

    // =========================================================================
    // Condition Lane Accessors (076-conditional-trigs, FR-007)
    // =========================================================================

    /// @brief Access the condition lane for reading/writing step values.
    ArpLane<uint8_t>& conditionLane() noexcept { return conditionLane_; }

    /// @brief Const access to the condition lane.
    [[nodiscard]] const ArpLane<uint8_t>& conditionLane() const noexcept {
        return conditionLane_;
    }

    // =========================================================================
    // Chord Lane Accessors (arp-chord-lane)
    // =========================================================================

    /// @brief Access the chord type lane for reading/writing step values.
    ArpLane<uint8_t>& chordLane() noexcept { return chordLane_; }

    /// @brief Const access to the chord type lane.
    [[nodiscard]] const ArpLane<uint8_t>& chordLane() const noexcept {
        return chordLane_;
    }

    /// @brief Access the inversion lane for reading/writing step values.
    ArpLane<uint8_t>& inversionLane() noexcept { return inversionLane_; }

    /// @brief Const access to the inversion lane.
    [[nodiscard]] const ArpLane<uint8_t>& inversionLane() const noexcept {
        return inversionLane_;
    }

    /// @brief The step each lane was on when the most recent kSkip event fired
    /// (read before the lanes advanced). `lane` uses the lane index of
    /// setLaneSpeed(): 0 velocity, 1 gate, 2 pitch, 3 modifier, 4 ratchet,
    /// 5 condition, 6 chord, 7 inversion; out of range returns 0. Updated only
    /// when a step is skipped, so a hit later in the same block leaves it alone.
    [[nodiscard]] uint8_t lastSkipLaneStep(size_t lane) const noexcept {
        return lane < lastSkipLaneSteps_.size() ? lastSkipLaneSteps_[lane] : uint8_t{0};
    }

    /// @brief The step each lane played at the last arp step, for a playhead: currentStep() is already the next one,
    /// because a lane moves on in the sample that plays it (GRA-053). `lane` uses the lane index of setLaneSpeed(),
    /// 0-9; out of range returns 0. Step 0 after a lane reset. Lane 9 keeps its step while the source is Live.
    [[nodiscard]] uint8_t firedLaneStep(size_t lane) const noexcept {
        return lane < firedLaneSteps_.size() ? firedLaneSteps_[lane] : uint8_t{0};
    }

    // =========================================================================
    // MIDI Delay Lane Accessor
    // =========================================================================

    /// @brief Access the MIDI delay step-tracking lane.
    /// The delay lane participates in the same polymetric advancement as the
    /// other 8 lanes — it advances in fireStep with its own speed/swing/jitter.
    /// The actual echo scheduling is handled by the external MidiNoteDelay
    /// post-processor, which reads currentStep() from this lane.
    ArpLane<uint8_t>& midiDelayLane() noexcept { return midiDelayLane_; }

    [[nodiscard]] const ArpLane<uint8_t>& midiDelayLane() const noexcept {
        return midiDelayLane_;
    }

    // =========================================================================
    // Sequencer Note Lane Accessor (spec 142, lane index 9)
    // =========================================================================

    /// @brief Access the Sequencer Note lane (lane 10 — index 9).
    /// Stores per-step MIDI pitches (uint8_t, 0-127). Pairs with
    /// `seqRestFlags()` (separate atomic array) per step. The lane is
    /// conditionally inert in Live mode — `fireStep` skips advance + emission
    /// when `sourceMode_ == SourceMode::Live`.
    ArpLane<uint8_t>& seqNoteLane() noexcept { return seqNoteLane_; }
    [[nodiscard]] const ArpLane<uint8_t>& seqNoteLane() const noexcept {
        return seqNoteLane_;
    }

    /// @brief Access the per-step rest flags for the Sequencer Note lane.
    /// rest=1 suppresses note-on for that step; the playhead still advances
    /// (FR-019). Stored as `std::atomic<uint8_t>` so the controller's UI
    /// thread can write the flags and the audio thread reads them.
    std::array<std::atomic<uint8_t>, 32>& seqRestFlags() noexcept {
        return seqRestFlags_;
    }
    [[nodiscard]] const std::array<std::atomic<uint8_t>, 32>&
    seqRestFlags() const noexcept { return seqRestFlags_; }

    /// @brief Set the note-source mode (Live vs Sequencer). Spec 142.
    /// Lane playheads are NOT reset on mode change (per spec Q5-A); the notes
    /// of the keys that are down also remain in `heldNotes_` (single source of
    /// truth). Latched notes without a key go on the change to Sequencer, where
    /// Latch is inert: they would transpose the pattern (GRA-049). Safe to call
    /// on every block: only a change acts.
    void setSourceMode(SourceMode mode) noexcept {
        if (mode == sourceMode_) return;
        sourceMode_ = mode;
        if (mode == SourceMode::Sequencer) {
            dropNotesWithoutKey();
            latchActive_ = false;
        }
    }

    /// @brief Get the current note-source mode.
    [[nodiscard]] SourceMode sourceMode() const noexcept { return sourceMode_; }

    /// @brief Request a panic note-off for any currently sounding arp note.
    /// On the next `processBlock`, all notes in `currentArpNotes_` (plus any
    /// still-pending NoteOffs) emit at sample offset 0. Lane playheads are NOT
    /// touched. Spec 142 uses this on source-mode toggle, and Gradus uses it on
    /// deactivation, to avoid stuck notes.
    ///
    /// @note This discharges unconditionally at the top of the next
    /// processBlock -- regardless of enabled state, transport, source mode, or
    /// whether keys are still held. `needsDisableNoteOff_` alone is only
    /// consumed on the disabled and empty-held-buffer paths, so a panic
    /// requested while a chord was still held would otherwise never fire.
    void requestPanicNoteOff() noexcept {
        needsDisableNoteOff_ = true;
        panicRequested_ = true;
    }

    /// @brief All Notes Off (GRA-F302): no key counts as down any more, nothing stays latched, and the next
    /// `processBlock` releases every note that sounds. The pattern of Sequencer mode goes on.
    void allNotesOff() noexcept {
        heldNotes_.clear();
        physicalKeysHeld_ = 0;
        keyDownCount_.fill(0);
        latchActive_ = false;
        requestPanicNoteOff();
    }

    // =========================================================================
    // HeldNoteBuffer Accessor (read-only; spec 142 transposition root needs it)
    // =========================================================================

    /// @brief Read-only access to the held-note buffer.
    /// Used by tests (and downstream code) to introspect the most-recently-held
    /// note for transposition-root determination in Sequencer mode.
    [[nodiscard]] const HeldNoteBuffer& heldNotes() const noexcept {
        return heldNotes_;
    }

    /// @brief Whether a Slide step sends the NoteOffs of the notes it slides from.
    /// Off (the default): it sends only legato NoteOns, for a host synth that glides the sounding voice itself
    /// (Ruinae). On: for a plain MIDI output (Gradus), where nothing else would ever end those notes (GRA-001).
    /// Configuration, not state: prepare() and reset() leave it alone.
    void setSlideReleasesPrevious(bool on) noexcept { slideReleasesPrevious_ = on; }

    /// @brief Set the global voicing mode.
    void setVoicingMode(VoicingMode mode) noexcept { voicingMode_ = mode; }

    /// @brief Get the current voicing mode.
    [[nodiscard]] VoicingMode voicingMode() const noexcept { return voicingMode_; }

    /// @brief Set per-lane speed multiplier.
    /// Lane indices: 0=velocity, 1=gate, 2=pitch, 3=modifier, 4=ratchet,
    ///               5=condition, 6=chord, 7=inversion
    void setLaneSpeed(size_t laneIndex, float speed) noexcept {
        // A non-finite speed keeps the previous one: a NaN step accumulator
        // never crosses its threshold again and the lane freezes.
        if (laneIndex < kNumLanes && detail::isFinite(speed))
            laneSpeedMultipliers_[laneIndex] = std::clamp(speed, 0.25f, 4.0f);
    }

    /// @brief Stage a baked speed curve lookup table for a lane.
    /// Safe to call from the message thread while the audio thread runs: the
    /// table is written into the staging slot the audio thread is NOT reading,
    /// and only then published via an atomic release.
    /// @param laneIndex Lane 0-7
    /// @param table 256-entry table with values in [0, 1] (0.5 = center)
    void setLaneSpeedCurveTable(size_t laneIndex,
                                const std::array<float, 256>& table) noexcept {
        if (laneIndex >= kNumLanes) return;
        // Triple-buffer publish. Fill the slot this thread owns, then swap it
        // into `ready` and take whatever was there as the next write target.
        // The reader owns its own slot for as long as it is copying, so writer
        // and reader can never touch the same buffer.
        uint8_t& writeSlot = laneSpeedCurveWriteSlot_[laneIndex];
        laneSpeedCurveTablesStaging_[laneIndex][writeSlot] = table;
        const uint8_t prev = laneSpeedCurveReady_[laneIndex].exchange(
            static_cast<uint8_t>(writeSlot | kCurveDirtyBit),
            std::memory_order_acq_rel);
        writeSlot = static_cast<uint8_t>(prev & kCurveSlotMask);
    }

    /// @brief Consume pending curve table updates. Call from audio thread only
    /// (e.g., at the start of process()).
    /// @note Spec 142 (T029): iteration upper bound corrected from a hardcoded
    /// `8` to `kNumLanes` — the previous loop silently skipped lanes 8+ (MIDI
    /// delay, sequencer note), so their curve tables would never be activated
    /// even when staged from the controller.
    void consumePendingCurveTables() noexcept {
        for (size_t i = 0; i < kNumLanes; ++i) {
            if ((laneSpeedCurveReady_[i].load(std::memory_order_acquire)
                 & kCurveDirtyBit) == 0)
                continue;
            // Hand our old slot back and take ownership of the published one.
            // The exchange clears the dirty bit (our slot index carries none),
            // and the writer's next target becomes the slot we just released --
            // so the buffer we are about to copy stays ours for the whole copy.
            uint8_t& readSlot = laneSpeedCurveReadSlot_[i];
            const uint8_t prev = laneSpeedCurveReady_[i].exchange(
                readSlot, std::memory_order_acq_rel);
            readSlot = static_cast<uint8_t>(prev & kCurveSlotMask);
            laneSpeedCurveTables_[i] = laneSpeedCurveTablesStaging_[i][readSlot];
            laneCurveMeans_[i].length = 0;  // of the old table
        }
    }

    /// @brief Set speed curve depth for a lane (0 = off, 1 = full range). The curve moves the steps inside the loop;
    /// the loop takes length / speed arp steps at every depth (GRA-031, ruling T3.2 (a)).
    void setLaneSpeedCurveDepth(size_t laneIndex, float depth) noexcept {
        if (laneIndex < kNumLanes)
            laneSpeedCurveDepths_[laneIndex].store(std::clamp(depth, 0.0f, 1.0f),
                                                  std::memory_order_relaxed);
    }

    /// @brief Enable/disable speed curve for a lane. Thread-safe (atomic store).
    void setLaneSpeedCurveEnabled(size_t laneIndex, bool enabled) noexcept {
        if (laneIndex < kNumLanes)
            laneSpeedCurveEnabled_[laneIndex].store(enabled, std::memory_order_relaxed);
    }

    // =========================================================================
    // Per-Lane Modulator Accessors (spec 142 T029 — round-trip introspection)
    // =========================================================================

    /// @brief Read per-lane speed multiplier (returns 1.0 if out of bounds).
    [[nodiscard]] float laneSpeed(size_t laneIndex) const noexcept {
        return laneIndex < kNumLanes ? laneSpeedMultipliers_[laneIndex] : 1.0f;
    }

    /// @brief Read per-lane swing as a 0..1 fraction (returns 0 if OOB).
    [[nodiscard]] float laneSwing(size_t laneIndex) const noexcept {
        return laneIndex < kNumLanes ? laneSwingAmounts_[laneIndex] : 0.0f;
    }

    /// @brief Read per-lane length jitter (returns 0 if OOB).
    [[nodiscard]] int laneLengthJitter(size_t laneIndex) const noexcept {
        return laneIndex < kNumLanes ? laneLengthJitters_[laneIndex] : 0;
    }

    /// @brief Read per-lane speed-curve depth (returns 0 if OOB).
    [[nodiscard]] float laneSpeedCurveDepth(size_t laneIndex) const noexcept {
        return laneIndex < kNumLanes
            ? laneSpeedCurveDepths_[laneIndex].load(std::memory_order_relaxed)
            : 0.0f;
    }

    /// @brief Read per-lane speed-curve enabled flag (returns false if OOB).
    [[nodiscard]] bool laneSpeedCurveEnabled(size_t laneIndex) const noexcept {
        return laneIndex < kNumLanes
            && laneSpeedCurveEnabled_[laneIndex].load(std::memory_order_relaxed);
    }

    /// @brief Read per-lane speed-curve table (returns lane 0 if OOB).
    /// @note Call `consumePendingCurveTables()` first to pull staged updates.
    [[nodiscard]] const std::array<float, 256>&
    laneSpeedCurveTable(size_t laneIndex) const noexcept {
        return laneSpeedCurveTables_[laneIndex < kNumLanes ? laneIndex : 0];
    }

    // =========================================================================
    // Fill Mode (076-conditional-trigs, FR-020, FR-021)
    // =========================================================================

    /// @brief Set fill mode active state. Real-time safe, no side effects.
    void setFillActive(bool active) noexcept { fillActive_ = active; }

    /// @brief Get current fill mode state.
    [[nodiscard]] bool fillActive() const noexcept { return fillActive_; }

    /// @brief Set the accent velocity boost amount.
    /// @param amount Additive velocity boost for accented steps (0-127).
    void setAccentVelocity(int amount) noexcept {
        accentVelocity_ = std::clamp(amount, 0, 127);
    }

    /// @brief Set the slide portamento time.
    /// @param ms Portamento duration in milliseconds (0-500).
    void setSlideTime(float ms) noexcept {
        slideTimeMs_ = std::clamp(ms, 0.0f, 500.0f);
    }

    /// @brief Get the current accent velocity boost amount.
    /// @return Clamped accent velocity value in [0, 127].
    [[nodiscard]] int accentVelocity() const noexcept {
        return accentVelocity_;
    }

    /// @brief Get the current slide portamento time.
    /// @return Clamped slide time in milliseconds in [0, 500].
    [[nodiscard]] float slideTimeMs() const noexcept {
        return slideTimeMs_;
    }

    /// @brief Set ratchet swing as percentage 50-75%.
    /// Controls the long-short ratio within ratcheted sub-step pairs.
    /// 50% = equal spacing (default), 67% = triplet feel, 75% = dotted feel.
    /// Stored internally as 0.50-0.75 (divided by 100).
    void setRatchetSwing(float percent) noexcept {
        ratchetSwing_ = std::clamp(percent, 50.0f, 75.0f) / 100.0f;
    }

    /// @brief Set ratchet velocity decay as percentage 0-100%.
    /// Each subdivision's velocity is multiplied by (1 - decay)^subIndex,
    /// producing a bouncing-ball falloff. 0% = flat velocity, 100% = rapid decay.
    /// Stored internally as 0.0-1.0 (divided by 100).
    void setRatchetDecay(float percent) noexcept {
        ratchetDecay_ = std::clamp(percent, 0.0f, 100.0f) / 100.0f;
    }

    /// @brief Set strum time in milliseconds (0-100ms).
    /// Spreads chord note-on events in time for a guitar strum effect.
    /// 0ms = no strum (all notes simultaneous).
    void setStrumTime(float ms) noexcept {
        strumTimeMs_ = std::clamp(ms, 0.0f, 100.0f);
    }

    /// @brief Set strum direction: 0=Up, 1=Down, 2=Random, 3=Alternate.
    void setStrumDirection(int direction) noexcept {
        strumDirection_ = std::clamp(direction, 0, 3);
    }

    /// @brief Set per-lane swing as percentage 0-75%.
    /// laneIndex: 0=velocity, 1=gate, 2=pitch, 3=modifier,
    ///            4=ratchet, 5=condition, 6=chord, 7=inversion
    /// Skews each lane's advance timing independently: odd advances are
    /// delayed (even ones advanced) by the swing amount, rounded to whole arp
    /// steps. A lane at speed 1 or above has no room for it and plays straight.
    void setLaneSwing(size_t laneIndex, float percent) noexcept {
        if (laneIndex >= kNumLanes) return;
        laneSwingAmounts_[laneIndex] = std::clamp(percent, 0.0f, 75.0f) / 100.0f;
    }

    /// @brief Set velocity curve type: 0=Linear, 1=Exponential, 2=Logarithmic, 3=S-Curve.
    void setVelocityCurveType(int type) noexcept {
        velocityCurveType_ = std::clamp(type, 0, 3);
    }

    /// @brief Set velocity curve amount as percentage 0-100%.
    /// 0% = no curve (linear passthrough), 100% = maximum curve shaping.
    void setVelocityCurveAmount(float percent) noexcept {
        velocityCurveAmount_ = std::clamp(percent, 0.0f, 100.0f) / 100.0f;
    }

    /// @brief Set global transpose in semitones (-24 to +24).
    /// When a non-chromatic scale is active, the transpose is quantized
    /// through the scale so the result always stays in key.
    void setTranspose(int semitones) noexcept {
        transpose_ = std::clamp(semitones, -24, 24);
    }

    /// @brief Set note range floor (MIDI 0-127).
    void setRangeLow(int midiNote) noexcept {
        rangeLow_ = std::clamp(midiNote, 0, 127);
    }

    /// @brief Set note range ceiling (MIDI 0-127).
    void setRangeHigh(int midiNote) noexcept {
        rangeHigh_ = std::clamp(midiNote, 0, 127);
    }

    /// @brief Set note range mode: 0=Wrap, 1=Clamp, 2=Skip.
    void setRangeMode(int mode) noexcept {
        rangeMode_ = std::clamp(mode, 0, 2);
    }

    /// @brief Set the global pin note (MIDI 0-127). All pinned steps
    /// emit this note instead of the arp-pattern note.
    void setPinNote(int midiNote) noexcept {
        pinNote_ = static_cast<uint8_t>(std::clamp(midiNote, 0, 127));
    }

    /// @brief Set per-step pin flag (0-31). When a step is pinned, the
    /// output note is overridden to the current pinNote_ (bypasses the
    /// arp pattern, octave, pitch offset, transpose, and range mapping).
    void setStepPinned(size_t stepIndex, bool pinned) noexcept {
        if (stepIndex < 32) pinFlags_[stepIndex] = pinned;
    }

    /// @brief Set per-lane length jitter in steps (0-4).
    /// Each time the given lane wraps, jitter randomly extends or shortens
    /// its effective length by up to +/- `steps` to create evolving patterns.
    /// laneIndex: 0=velocity, 1=gate, 2=pitch, 3=modifier,
    ///            4=ratchet, 5=condition, 6=chord, 7=inversion
    void setLaneLengthJitter(size_t laneIndex, int steps) noexcept {
        if (laneIndex >= kNumLanes) return;
        laneLengthJitters_[laneIndex] = std::clamp(steps, 0, 4);
    }

    // =========================================================================
    // Spice/Dice & Humanize (077-spice-dice-humanize)
    // =========================================================================

    /// Set Spice blend amount (0.0 = original, 1.0 = full overlay).
    void setSpice(float value) noexcept {
        spice_ = std::clamp(value, 0.0f, 1.0f);
    }

    /// Get current Spice blend amount.
    [[nodiscard]] float spice() const noexcept { return spice_; }

    /// Set Humanize amount (0.0 = quantized, 1.0 = max variation).
    void setHumanize(float value) noexcept {
        humanize_ = std::clamp(value, 0.0f, 1.0f);
    }

    /// Get current Humanize amount.
    [[nodiscard]] float humanize() const noexcept { return humanize_; }

    /// The seed of this instance's random choices, all of them but the starting Spice pattern (GRA-066). 0, the default,
    /// keeps the construction seeds, so cores that never set one choose alike. Safe to call on every block: only a
    /// change acts, and it restarts every generator, as the next activation does.
    void setRandomSeed(uint32_t seed) noexcept {
        if (seed == randomSeed_) return;
        randomSeed_ = seed;
        reseedRandomState();
    }

    /// Generate new random overlay values for all four lanes (FR-005).
    /// Real-time safe: no allocation, no exceptions, no I/O.
    void triggerDice() noexcept { rollOverlays(spiceDiceRng_); }

    /// The overlays of a new core again, the fixed roll that Spice uses before the first Dice (GRA-U10). Its own
    /// generator: the next Dice rolls what it would have rolled without this call. Real-time safe.
    void restoreStartingOverlays() noexcept {
        Xorshift32 startingRng{kStartingOverlaySeed};
        rollOverlays(startingRng);
    }

    // =========================================================================
    // Scale Mode (084-arp-scale-mode)
    // =========================================================================

    /// Set the scale type for pitch lane interpretation.
    /// When non-Chromatic, pitch lane values are interpreted as scale degree offsets.
    /// When Chromatic, pitch lane values remain as semitone offsets (backward compatible).
    /// Does NOT reset arp state; safe to call unconditionally every block.
    void setScaleType(ScaleType type) noexcept {
        scaleHarmonizer_.setScale(type);
        // v1.7: Mirror into NoteSelector for Markov mode's scale-degree mapping.
        selector_.setMarkovScaleContext(type, scaleHarmonizer_.getKey());
    }

    /// Set the root note for the scale (0=C through 11=B).
    /// Does NOT reset arp state; safe to call unconditionally every block.
    void setRootNote(int rootNote) noexcept {
        scaleHarmonizer_.setKey(rootNote);
        // v1.7: Mirror into NoteSelector for Markov mode's scale-degree mapping.
        selector_.setMarkovScaleContext(scaleHarmonizer_.getScale(), rootNote);
    }

    /// v1.7: Set the 7x7 Markov transition matrix for ArpMode::Markov.
    /// Safe to call every block; no reset.
    void setMarkovMatrix(const std::array<float, kMarkovMatrixSize>& matrix) noexcept {
        selector_.setMarkovMatrix(matrix);
    }

    /// Enable/disable input note quantization.
    /// When enabled and scale is non-Chromatic, incoming noteOn pitches are
    /// snapped to the nearest scale note before entering the note pool.
    /// Does NOT reset arp state; safe to call unconditionally every block.
    void setScaleQuantizeInput(bool enabled) noexcept { scaleQuantizeInput_ = enabled; }

    // =========================================================================
    // Transport Sync
    // =========================================================================

    /// @brief Notify the arp that the DAW transport has looped (PPQ jumped
    /// backward). This triggers a clean restart: NoteOffs for sounding notes,
    /// lane/selector reset, and immediate step 0 firing — all within the
    /// same processBlock() call. In Sequencer mode on the host's grid the song
    /// position names the step instead (seekToSongPosition, GRA-021).
    ///
    /// Call from the processor when a backward PPQ jump is detected,
    /// BEFORE calling processBlock().
    void notifyTransportLoop() noexcept {
        transportLoopPending_ = true;
    }

    /// @brief Tell the next processBlock() call (that one only) that the transport loops `samples` samples after its
    /// start, in the call or after it. The step clock rounds its edges and may drift from the host by up to
    /// MusicalStepClock::kMaxDriftSamples, so the step on the loop end can land just before the restart. Inside that
    /// window no step or bar line fires: notifyTransportLoop()'s step 0 is the downbeat, played once (GRA-013).
    void notifyLoopEndAhead(size_t samples) noexcept { loopEndAhead_ = samples; }

    /// @brief Sync arp step clock to host musical position (PPQ).
    /// Call at block start when transport is playing and tempo sync is enabled.
    /// Records the position; the next processBlock() syncs the step clock
    /// (a MusicalStepClock) to it with THAT call's tempo, so a tempo change
    /// re-derives the next step edge at the new tempo (BR-140). A sync of a
    /// locked clock changes nothing: a step due exactly at the previous call's
    /// end fires at offset 0 and is never lost or repeated (BR-172).
    /// Does NOT change which note the arp is playing (NoteSelector state is
    /// preserved) — only the timing of the step edges is adjusted. In
    /// Sequencer mode with Retrigger Off a position that jumped (a locate)
    /// also moves the pattern there (GRA-021).
    ///
    /// With a rate scale s (setRateScale) the step grid runs on scaled PPQ:
    /// PPQ * s from the transport start or loop, so a constant scale keeps
    /// the steps on the host grid. A scale change re-anchors the mapping at
    /// the current PPQ, so the scaled position stays continuous: PPQ * s
    /// itself would jump by PPQ * (change) and scatter the steps whenever a
    /// route moves the scale.
    ///
    /// With swing the grid period is a pair of steps (long, short) and the
    /// sync also sets the swing parity (syncSwingPair); without swing it is
    /// one straight step.
    void syncToMusicalPosition(double projectTimeMusic) noexcept {
        if (!wasPlaying_ || transportLoopPending_) {
            rateAnchorPpq_ = 0.0;
            rateAnchorScaledPpq_ = 0.0;
            syncedRateScale_ = rateScale_;
        } else if (rateScale_ != syncedRateScale_) {
            rateAnchorScaledPpq_ +=
                (projectTimeMusic - rateAnchorPpq_) * static_cast<double>(syncedRateScale_);
            rateAnchorPpq_ = projectTimeMusic;
            syncedRateScale_ = rateScale_;
        }
        // The clock takes its step length from the tempo, so a sync before the first step (after prepare or
        // reset(), as Gradus resets on the play edge) is valid too (RULE-1203-ARP-PLAY-EDGE).
        if (!tempoSync_) return;
        hostSyncedThisBlock_ = true;

        // For the arp, we only care about position within a single step
        // (not a multi-step pattern), because the arp doesn't have a fixed
        // pattern length — it advances through held notes via NoteSelector.
        // At scale 1 with no re-anchor this is PPQ itself, exactly.
        pendingSyncScaledPpq_ = rateAnchorScaledPpq_
            + (projectTimeMusic - rateAnchorPpq_) * static_cast<double>(rateScale_);
    }

    // =========================================================================
    // Processing (FR-019 through FR-024)
    // =========================================================================

    /// @brief Process one audio block, generating arp events.
    /// @param ctx Block context (tempo, sample rate, transport state)
    /// @param outputEvents Caller-owned span to receive events
    /// @return Number of events written to outputEvents
    ///
    /// Walks the whole call whatever the span holds: every sample is added to the
    /// step clock, the pending NoteOffs, the ratchet counter and the deferred
    /// queue (BR-030). Once the span (at most kMaxEvents) is full, NoteOns and
    /// skips that do not fit are dropped, and due NoteOffs and deferred events
    /// wait and go out at offset 0 of the next call. Plugins use the
    /// three-argument overload, which never drops.
    ///
    /// @post All events have sampleOffset in [0, ctx.blockSize-1]
    size_t processBlock(const BlockContext& ctx,
                               std::span<ArpEvent> outputEvents) noexcept;

    /// @brief Process one audio block without losing events at the span cap.
    /// @param consumedSamples Set to the samples of the call this call walked.
    ///        When the span's remaining room falls below kEventHeadroom at an
    ///        event position, the walk stops BEFORE that position:
    ///        consumedSamples is the position (every counter advanced to it,
    ///        nothing at it handled yet) and is < ctx.blockSize. The caller
    ///        hands the returned events on and calls again with a fresh span and
    ///        ctx advanced by consumedSamples (blockSize, transportPositionSamples,
    ///        and projectTimeMusic when valid), without a second
    ///        syncToMusicalPosition. Otherwise consumedSamples == ctx.blockSize.
    ///        Time is never discarded.
    /// @return Number of events written to outputEvents
    ///
    /// @pre outputEvents.size() >= kEventHeadroom
    /// @post All events have sampleOffset in [0, consumedSamples) (offset 0 when
    ///       consumedSamples is 0)
    size_t processBlock(const BlockContext& ctx, std::span<ArpEvent> outputEvents,
                        size_t& consumedSamples) noexcept;

    /// @brief Events due after the sample that emitted them that found the
    /// deferred queue full and were written at that sample instead (a
    /// diagnostic for tests).
    [[nodiscard]] size_t deferredOverflowCount() const noexcept { return deferredOverflowCount_; }

private:
    // =========================================================================
    // Internal Types
    // =========================================================================

    /// @brief Tracks a pending NoteOff that spans across block boundaries.
    struct PendingNoteOff {
        uint8_t note{0};
        size_t samplesRemaining{0};
    };

    /// @brief An event a step emitted for a later sample (a strummed or humanized
    /// NoteOn, or the release at the humanized offset): it waits here and is
    /// emitted at its true sample, in whichever call holds it (BR-071, BR-078).
    struct DeferredArpEvent {
        ArpEvent event{};
        size_t samplesRemaining{0};
    };

    /// @brief The walk both processBlock overloads share. stopAtHeadroom: return
    /// before an event position once the room left is below kEventHeadroom.
    size_t processBlockImpl(const BlockContext& ctx, std::span<ArpEvent> outputEvents,
                            bool stopAtHeadroom, size_t& consumedSamples) noexcept;

    // =========================================================================
    // Internal Methods
    // =========================================================================

    /// @brief Remove from heldNotes_ every note that no pressed key stands for: its last key went up, now or
    /// while it was latched.
    void dropNotesWithoutKey() noexcept {
        std::array<bool, 256> hasKey{};
        for (size_t key = 0; key < keyDownCount_.size(); ++key) {
            if (keyDownCount_[key] > 0) hasKey[keyHeldNote_[key]] = true;
        }
        // From the back: noteOff() moves the later entries down.
        for (size_t i = heldNotes_.size(); i-- > 0;) {
            const uint8_t note = heldNotes_.byInsertOrder()[i].note;
            if (!hasKey[note]) heldNotes_.noteOff(note);
        }
    }

    /// @brief Tempo-synced step length in samples before rounding (no swing).
    double exactBaseStepSamples(double tempoBPM, double ctxSampleRate) const noexcept {
        // (f) Double-precision: cast getBeatsForNote() to double before multiply
        double beatsPerStep = static_cast<double>(
            getBeatsForNote(noteValue_, noteModifier_));
        double secondsPerBeat = 60.0 / tempoBPM;
        return secondsPerBeat * beatsPerStep * ctxSampleRate / static_cast<double>(rateScale_);
    }

    /// @brief The exact (unrounded) length of a step in samples: tempo-synced or free rate, and with swing the
    /// long half (evenStep) base x (1 + swing) or the short half 2 x base - long, so a pair spans exactly 2 x base.
    /// The step clock rounds the accumulated position, never the length (BR-075).
    double exactStepSamplesFor(double tempoBPM, double ctxSampleRate, bool evenStep) const noexcept {
        const double base = tempoSync_ ? exactBaseStepSamples(tempoBPM, ctxSampleRate)
                                       : sampleRate_ / static_cast<double>(freeRateHz_);
        if (appliedSwing_ <= 0.0f) return base;
        const double longHalf = base * (1.0 + static_cast<double>(appliedSwing_));
        return evenStep ? longHalf : 2.0 * base - longHalf;
    }

    /// @brief The samples to the next step the clock has not fired yet: 0 = a step is due now.
    [[nodiscard]] size_t samplesUntilNextStep() const noexcept {
        const size_t toEdge = stepClock_.samplesToNextStep();
        return (toEdge == 0 && stepEdgeFired_) ? stepClock_.currentStepSamples() : toEdge;
    }

    /// @brief A step falls on this sample and has not fired.
    [[nodiscard]] bool stepDueNow() const noexcept {
        return stepClock_.samplesToNextStep() == 0 && !stepEdgeFired_;
    }

    /// @brief A step starts on the clock's current edge: give the clock its exact length (the half named by
    /// swingStepCounter_) and size the running step from the edges, llround(next edge) - llround(this edge).
    /// A changed Swing is taken over here, where a pair starts: a pair's start does not depend on the swing, so no
    /// onset moves into the past (lost) or comes a second time (GRA-056).
    void beginStepAtEdge(bool hostSynced) noexcept {
        if (swing_ != appliedSwing_) {
            // The straight sync does not set the swing parity: on the host's grid the clock's step index names it.
            if (hostSynced && appliedSwing_ <= 0.0f && stepClock_.stepIndex() % 2 != swingStepCounter_ % 2) {
                ++swingStepCounter_;
            }
            if (swingStepCounter_ % 2 == 0) appliedSwing_ = swing_;
        }
        sampleCounter_ = 0;
        stepClock_.setStepSamples(exactStepSamplesFor(syncTempoBPM_, syncSampleRate_, swingStepCounter_ % 2 == 0));
        currentStepDuration_ = stepClock_.currentStepSamples();
        stepEdgeFired_ = true;
    }

    /// @brief Restart the step clock with an immediate step at the current sample (transport start or loop,
    /// R-071's idle restart without host sync). Unsynced until a host sync re-anchors it: on a host-synced call,
    /// processBlock applies the sync right after that step, in the same call (RULE-1203-ARP-PLAY-EDGE).
    void restartStepClock() noexcept {
        appliedSwing_ = swing_;
        swungGridBase_ = 0.0;
        stepClock_.reset();
        stepClock_.setStepSamples(exactStepSamplesFor(syncTempoBPM_, syncSampleRate_, swingStepCounter_ % 2 == 0));
        stepEdgeFired_ = false;
    }

    /// @brief Sync the step clock to the PPQ syncToMusicalPosition recorded, at this call's tempo (BR-140).
    /// The clock grid runs on scaled PPQ: steps of (note value) / scale quarters, so the PPQ handed to the clock
    /// is scaledPpq / scale (exactly the host PPQ at scale 1).
    void applyHostSync() noexcept {
        const double scale = static_cast<double>(rateScale_);
        const double quartersPerStep = static_cast<double>(getBeatsForNote(noteValue_, noteModifier_)) / scale;
        const double clockPpq = pendingSyncScaledPpq_ / scale;
        if (appliedSwing_ > 0.0f) {
            syncSwingPair(clockPpq, quartersPerStep);
            return;
        }
        // Moves the clock only on a jump, a drift above 2 samples or a new step length (tempo, rate, scale).
        MusicalStepClock grid = stepClock_;
        grid.syncToPpq(clockPpq, quartersPerStep, syncTempoBPM_);
        // A moved grid is rounded afresh, so its onset may lie a sample or two beside the clock's. An onset between
        // the two is played once, neither again nor not at all (RUI-027; with swing: syncSwingPair).
        if (stepClock_.currentStepSamples() > 0 && grid.currentStepSamples() > 0) {
            constexpr auto kDrift = static_cast<size_t>(MusicalStepClock::kMaxDriftSamples);
            const size_t gridNext = grid.samplesToNextStep();
            const size_t clockNext = samplesUntilNextStep();
            // The grid's next onset is the one the clock fired sampleCounter_ samples ago.
            if (clockNext > kDrift && sampleCounter_ + gridNext <= kDrift) {
                if (gridNext == 0) {
                    stepClock_ = grid;
                    stepEdgeFired_ = true;
                }
                return;  // an onset still ahead: the next sync, past it, takes the grid over
            }
            // The grid's last onset was a sample or two ago and the clock fires it next.
            if (gridNext > kDrift && clockNext + (grid.currentStepSamples() - gridNext) <= kDrift) return;
        }
        stepClock_ = grid;
    }

    /// @brief Whether the host went elsewhere since the last synced call instead of playing on: a locate, or a loop
    /// nobody announced. Remembers this call's position. The tempo may have changed anywhere in between, so every
    /// position between the ones the two tempos lead to counts as playing on.
    bool hostPositionJumped() noexcept {
        const double ppq = pendingSyncScaledPpq_ / static_cast<double>(rateScale_);
        const double quartersPerSample = syncTempoBPM_ / (60.0 * syncSampleRate_);
        const double previous = std::exchange(lastSyncQuartersPerSample_, quartersPerSample);
        const double moved = ppq - std::exchange(lastSyncPpq_, ppq);
        const auto samples = static_cast<double>(std::exchange(samplesSinceSync_, size_t{0}));
        const double slower = std::min(previous, quartersPerSample);
        const double faster = std::max(previous, quartersPerSample);
        constexpr double kDrift = MusicalStepClock::kMaxDriftSamples;
        return moved < samples * slower - kDrift * faster || moved > (samples + kDrift) * faster;
    }

    /// @brief The song position names the step (GRA-021, ruling T2.9 (a)): put the step clock on the host's grid and
    /// every lane on the first step at or after the recorded position. Call after resetLanes().
    /// @return true: the clock starts that step at its own grid line, silent until then. false: the step began up to
    /// kMaxDriftSamples before this sample (the host rounds a loop start to whole samples), so the caller starts it now.
    bool seekToSongPosition() noexcept;

    /// @brief Put every lane where `step` arp steps from step 0 leave it, as fireStep() advances them. A negative
    /// step counts the pattern backwards, so that it stands at its beginning on step 0 (GRA-U06). Length jitter and
    /// speed curves are left out: they vary the pattern by design.
    void seekLanesToStep(int64_t step) noexcept;

    /// @brief The host sync with swing (R-066). The swung grid repeats every PAIR of steps: the step that starts a
    /// pair runs long and the next one short (R-199). The host's grid is built in a MusicalStepClock of its own: the
    /// pair edges at llround(j x 2 x base) from the host's ppq 0, then the half that contains the call start from
    /// its exact start, as the running clock gives each half its length. The grid replaces the running clock, and
    /// swingStepCounter_ names the half whose onset is next on the grid, except:
    /// - a clock that took over this grid before is kept while its next onset is the grid's and lies within
    ///   MusicalStepClock::kMaxDriftSamples of it (a host position whose rounding wavers). After a restart or with a
    ///   new step length the clock is not on the grid yet, and a sample beside it would part the steps from the bar
    ///   lines of Retrigger Beat (RUI-004);
    /// - an onset that one of the two fires a sample or two before the other is played once.
    void syncSwingPair(double clockPpq, double quartersPerStep) noexcept {
        MusicalStepClock grid;
        grid.prepare(sampleRate_);
        grid.syncToPpq(clockPpq, 2.0 * quartersPerStep, syncTempoBPM_);
        if (grid.currentStepSamples() == 0) return;  // invalid tempo: no grid
        const double base = quartersPerStep * (60.0 / syncTempoBPM_) * sampleRate_;
        const double longHalf = base * (1.0 + static_cast<double>(appliedSwing_));
        const size_t toPair = grid.samplesToNextStep();
        const size_t sincePair = toPair == 0 ? 0 : grid.currentStepSamples() - toPair;
        grid.setStepSamples(longHalf);
        const size_t toLongEnd = grid.samplesToNextStep();
        const size_t sinceHalf = toLongEnd == 0 ? 0 : grid.currentStepSamples() - toLongEnd;
        // Past the long half's end the clock stands on a later edge: the short half runs.
        const bool shortHalf = sinceHalf != sincePair;
        if (shortHalf) grid.setStepSamples(2.0 * base - longHalf);
        const size_t gridNext = grid.samplesToNextStep();
        // The onset the grid fires next (now when gridNext is 0) is the long half when it starts a pair.
        const bool gridNextEven = (gridNext == 0) ? !shortHalf : shortHalf;

        if (stepClock_.currentStepSamples() > 0) {
            constexpr auto kDrift = static_cast<size_t>(MusicalStepClock::kMaxDriftSamples);
            const size_t clockNext = samplesUntilNextStep();
            const bool clockNextEven = swingStepCounter_ % 2 == 0;
            const size_t apart = clockNext > gridNext ? clockNext - gridNext : gridNext - clockNext;
            const bool onGrid = swungGridBase_ == base;
            // The same onset next
            if (clockNextEven == gridNextEven && onGrid && apart <= kDrift) return;
            if (clockNextEven != gridNextEven) {
                // The grid's next onset is the one the clock fired sampleCounter_ samples ago.
                if (sampleCounter_ + gridNext <= kDrift) {
                    if (gridNext == 0 && !onGrid) {
                        stepClock_ = grid;
                        stepEdgeFired_ = true;
                        swungGridBase_ = base;
                    }
                    return;
                }
                // The grid's last onset was a sample or two ago and the clock fires it next.
                if (gridNext > 0 && (grid.currentStepSamples() - gridNext) + clockNext <= kDrift) return;
            }
        }

        stepClock_ = grid;
        swungGridBase_ = base;
        stepEdgeFired_ = false;
        if ((swingStepCounter_ % 2 == 0) != gridNextEven) ++swingStepCounter_;
        sampleCounter_ = gridNext == 0 ? 0 : grid.currentStepSamples() - gridNext;
    }

    /// @brief Detect if a bar boundary falls within the current block (FR-023), in musical time (BR-077, BR-138).
    /// @return Offset within block (0 to blockSize-1) of the bar boundary,
    ///         or SIZE_MAX if no bar boundary falls within this block.
    /// With a valid PPQ the bar lines are samplesToNextBoundary's: llround of k bars (numerator x 4 / denominator
    /// quarters) from ppq 0, rounded as the step clock rounds its edges, so a bar line and the step on it coincide.
    /// When the host says where its bar started (barPositionMusic), the k bars count from there, by the same rounding:
    /// multiples from ppq 0 are bar lines only in a song with one meter (GRA-054).
    /// Without one (a free-running count in ctx.transportPositionSamples) bar k is at llround(k x
    /// samplesPerBarExact()). The truncated samplesPerBar() put bar k k x 3.5 samples early at 128 BPM / 44.1 kHz.
    static size_t detectBarBoundary(const BlockContext& ctx) noexcept {
        if (ctx.timeSignatureNumerator == 0 || ctx.timeSignatureDenominator == 0) {
            return SIZE_MAX;  // no bar
        }

        int64_t barBoundarySample = -1;
        if (ctx.projectTimeMusicValid) {
            const double quartersPerBar = static_cast<double>(ctx.timeSignatureNumerator) * 4.0 /
                                          static_cast<double>(ctx.timeSignatureDenominator);
            if (ctx.barPositionMusicValid) {
                const int64_t blockStart = ppqToSamples(ctx.projectTimeMusic, ctx.tempoBPM, ctx.sampleRate);
                // A bar INDEX estimate; the edges below are llround of their exact position
                const double barIndex = std::floor((ctx.projectTimeMusic - ctx.barPositionMusic) / quartersPerBar);
                for (int i = -1; i <= 2; ++i) {
                    const int64_t edge =
                        ppqToSamples(ctx.barPositionMusic + (barIndex + static_cast<double>(i)) * quartersPerBar,
                                     ctx.tempoBPM, ctx.sampleRate);
                    if (edge >= blockStart) {
                        barBoundarySample = edge - blockStart;
                        break;
                    }
                }
            } else {
                barBoundarySample = samplesToNextBoundary(ctx.projectTimeMusic, quartersPerBar, ctx.tempoBPM,
                                                          ctx.sampleRate);
            }
        } else {
            const double barSamples = ctx.samplesPerBarExact();
            const int64_t blockStart = ctx.transportPositionSamples;
            if (!(barSamples > 0.0) || blockStart < 0) {
                return SIZE_MAX;  // no bar length or no position
            }
            // musical-time-truncation-ok: a bar INDEX estimate; the edges below are llround of their exact position
            const double barIndex = std::floor(static_cast<double>(blockStart) / barSamples);
            for (int i = -1; i <= 2; ++i) {
                const auto edge = static_cast<int64_t>(
                    std::llround((barIndex + static_cast<double>(i)) * barSamples));
                if (edge >= blockStart) {
                    barBoundarySample = edge - blockStart;
                    break;
                }
            }
        }

        // Check if bar boundary falls within [0, blockSize)
        if (barBoundarySample >= 0 &&
            std::cmp_less(barBoundarySample, ctx.blockSize)) {
            return static_cast<size_t>(barBoundarySample);
        }

        return SIZE_MAX;  // No bar boundary in this block
    }

    /// @brief Calculate gate duration in samples from current step duration.
    /// Gate duration = stepDuration * gateLengthPercent / 100 * gateLaneValue,
    /// clamped to minimum 1 sample (FR-014: ensures NoteOff always fires).
    /// @param gateLaneValue Gate lane multiplier (default 1.0f for backward compat)
    size_t calculateGateDuration(float gateLaneValue = 1.0f) const noexcept {
        return std::max(size_t{1}, static_cast<size_t>(
            static_cast<double>(currentStepDuration_) *
            static_cast<double>(gateLengthPercent_) / 100.0 *
            static_cast<double>(gateLaneValue)));
    }

    /// @brief The length of a note that gets no gate NoteOff because the next step is a Tie or a Slide: the `rest` of
    /// its own step and the Tie steps after it, at the modifier lane's speed (ArpEvent::gateSamples).
    [[nodiscard]] size_t heldLength(size_t rest) const noexcept {
        constexpr auto kTied = static_cast<uint8_t>(kStepActive | kStepTie);
        const size_t laneLength = modifierLane_.length();
        size_t ties = 0;
        while (ties < laneLength &&
               (modifierLane_.getStep((modifierLane_.currentStep() + ties) % laneLength) & kTied) == kTied) {
            ++ties;
        }
        return rest + static_cast<size_t>(static_cast<double>(ties * currentStepDuration_) /
                                          static_cast<double>(laneSpeedMultipliers_[3]));
    }

    /// @brief A note length as ArpEvent::gateSamples carries it.
    [[nodiscard]] static int32_t gateSamplesOf(size_t length) noexcept {
        return static_cast<int32_t>(std::min(length, static_cast<size_t>(std::numeric_limits<int32_t>::max())));
    }

    /// @brief Compute per-sub-step durations and gate durations with ratchet swing.
    /// Groups sub-steps into consecutive pairs and applies swingRatio to each pair.
    /// Odd remainder (count 3) keeps baseDuration for the last sub-step.
    /// Every sub-step but the last strikes its notes again when it ends, so its gate lasts that long at most (GRA-U05).
    void computeSwungSubStepDurations(
        size_t stepDuration, uint8_t ratchetCount,
        float gateScale, float gateOffsetRatio) noexcept
    {
        const size_t baseDuration = stepDuration / static_cast<size_t>(ratchetCount);
        const size_t numPairs = static_cast<size_t>(ratchetCount) / 2;
        const bool hasRemainder = (ratchetCount % 2) != 0;

        for (size_t pair = 0; pair < numPairs; ++pair) {
            const size_t pairDuration = 2 * baseDuration;
            const size_t longDur = static_cast<size_t>(
                std::round(static_cast<double>(pairDuration) *
                           static_cast<double>(ratchetSwing_)));
            const size_t shortDur = pairDuration - longDur;

            const size_t evenIdx = pair * 2;
            const size_t oddIdx = evenIdx + 1;

            ratchetSubStepDurations_[evenIdx] = (longDur > 0) ? longDur : 1;
            ratchetSubStepDurations_[oddIdx] = (shortDur > 0) ? shortDur : 1;

            // Gate for each sub-step: subStepDuration * gate% / 100 * gateScale
            auto computeGate = [&](size_t dur) -> size_t {
                size_t gate = std::max(size_t{1}, static_cast<size_t>(
                    static_cast<double>(dur) *
                    static_cast<double>(gateLengthPercent_) / 100.0 *
                    static_cast<double>(gateScale)));
                // Apply humanize gate offset
                int32_t humanizedGate = static_cast<int32_t>(gate)
                    + static_cast<int32_t>(static_cast<float>(gate) * gateOffsetRatio);
                return static_cast<size_t>(std::max(int32_t{1}, humanizedGate));
            };
            ratchetGateDurations_[evenIdx] = computeGate(longDur > 0 ? longDur : 1);
            ratchetGateDurations_[oddIdx] = computeGate(shortDur > 0 ? shortDur : 1);
        }

        if (hasRemainder) {
            const size_t lastIdx = static_cast<size_t>(ratchetCount) - 1;
            ratchetSubStepDurations_[lastIdx] = (baseDuration > 0) ? baseDuration : 1;
            size_t gate = std::max(size_t{1}, static_cast<size_t>(
                static_cast<double>(baseDuration) *
                static_cast<double>(gateLengthPercent_) / 100.0 *
                static_cast<double>(gateScale)));
            int32_t humanizedGate = static_cast<int32_t>(gate)
                + static_cast<int32_t>(static_cast<float>(gate) * gateOffsetRatio);
            ratchetGateDurations_[lastIdx] = static_cast<size_t>(
                std::max(int32_t{1}, humanizedGate));
        }

        for (size_t i = 0; i + 1 < static_cast<size_t>(ratchetCount); ++i) {
            ratchetGateDurations_[i] = std::min(ratchetGateDurations_[i], ratchetSubStepDurations_[i]);
        }
    }

    /// @brief Decrement all pending NoteOff and deferred-event samplesRemaining by given amount.
    void decrementPendingNoteOffs(size_t samples) noexcept {
        for (size_t i = 0; i < pendingNoteOffCount_; ++i) {
            if (pendingNoteOffs_[i].samplesRemaining >= samples) {
                pendingNoteOffs_[i].samplesRemaining -= samples;
            } else {
                pendingNoteOffs_[i].samplesRemaining = 0;
            }
        }
        for (size_t i = 0; i < deferredEventCount_; ++i) {
            auto& remaining = deferredEvents_[i].samplesRemaining;
            remaining = (remaining >= samples) ? remaining - samples : 0;
        }
    }

    /// @brief Samples to the earliest deferred event (SIZE_MAX: none).
    [[nodiscard]] size_t samplesUntilDeferred() const noexcept {
        size_t until = SIZE_MAX;
        for (size_t i = 0; i < deferredEventCount_; ++i) {
            until = std::min(until, deferredEvents_[i].samplesRemaining);
        }
        return until;
    }

    /// @brief Emit, in insertion order, every deferred event due at this sample
    /// (span permitting; one that does not fit stays due for the next call).
    void emitDueDeferredEvents(int32_t sampleOffset, std::span<ArpEvent> outputEvents,
                               size_t& eventCount, size_t maxEvents) noexcept {
        size_t kept = 0;
        bool slideArrived = false;
        for (size_t i = 0; i < deferredEventCount_; ++i) {
            if (deferredEvents_[i].samplesRemaining == 0 && eventCount < maxEvents) {
                ArpEvent e = deferredEvents_[i].event;
                e.sampleOffset = sampleOffset;
                outputEvents[eventCount++] = e;
                // The legato NoteOns of one sample end the notes they replace
                if (e.legato && !std::exchange(slideArrived, true)) slideReplacedCount_ = 0;
                // A later Slide step already waits to replace this note
                if (e.type == ArpEvent::Type::NoteOn && !slideReleasesPrevious_ && !isTracked(e.note)) {
                    keepSlideReplacedNote(e.note);
                }
            } else {
                deferredEvents_[kept++] = deferredEvents_[i];
            }
        }
        deferredEventCount_ = kept;
    }

    /// @brief Write `event` now when its sampleOffset is the walk's position,
    /// or queue it for its later sample (R11 (a): a step never emits early).
    /// A full queue writes it now and counts the overflow.
    /// @return false when the event was dropped (the output span is full).
    bool emitOrDefer(const ArpEvent& event, size_t position, std::span<ArpEvent> outputEvents,
                     size_t& eventCount, size_t maxEvents) noexcept {
        const auto offset = static_cast<size_t>(std::max(event.sampleOffset, int32_t{0}));
        if (offset > position) {
            if (deferredEventCount_ < deferredEvents_.size()) {
                deferredEvents_[deferredEventCount_++] =
                    DeferredArpEvent{.event = event, .samplesRemaining = offset - position};
                return true;
            }
            ++deferredOverflowCount_;
        }
        if (eventCount >= maxEvents) return false;
        ArpEvent now = event;
        now.sampleOffset = static_cast<int32_t>(position);
        outputEvents[eventCount++] = now;
        if (now.legato) slideReplacedCount_ = 0;
        return true;
    }

    /// @brief NoteOns of `note` sent without a NoteOff after them, `written` (this call's events so far) included.
    [[nodiscard]] size_t strikesSounding(uint8_t note, std::span<const ArpEvent> written) const noexcept {
        size_t strikes = soundingStrikes_[note];
        for (const ArpEvent& e : written) {
            if (e.note != note) continue;
            if (e.type == ArpEvent::Type::NoteOn) {
                ++strikes;
            } else if (e.type == ArpEvent::Type::NoteOff && strikes > 0) {
                --strikes;
            }
        }
        return strikes;
    }

    /// @brief Take a finished call's events into soundingStrikes_.
    void countStrikes(std::span<const ArpEvent> written) noexcept {
        for (const ArpEvent& e : written) {
            uint8_t& strikes = soundingStrikes_[e.note];
            if (e.type == ArpEvent::Type::NoteOn) {
                if (strikes < UINT8_MAX) ++strikes;
            } else if (e.type == ArpEvent::Type::NoteOff && strikes > 0) {
                --strikes;
            }
        }
    }

    /// @brief Whether `note` has a strike, sent or waiting, that no waiting release ends: only then is a NoteOff due.
    [[nodiscard]] bool needsNoteOff(uint8_t note, std::span<const ArpEvent> written) const noexcept {
        size_t strikes = strikesSounding(note, written);
        size_t releases = 0;
        for (size_t i = 0; i < deferredEventCount_; ++i) {
            const ArpEvent& e = deferredEvents_[i].event;
            if (e.note != note) continue;
            if (e.type == ArpEvent::Type::NoteOn) ++strikes;
            if (e.type == ArpEvent::Type::NoteOff) ++releases;
        }
        return strikes > releases;
    }

    /// @brief Release a tracked note at `offset` (>= position). A NoteOn of that
    /// note still deferred to the release sample or later has not sounded and
    /// is dropped, so a release can never precede its own NoteOn and strand the
    /// note. It takes its NoteOff with it: one is sent only when the pitch also
    /// sounds from an earlier strike (GRA-076). When that NoteOn was the last one
    /// of a Slide step, the notes the step replaces end here too (RUI-003).
    /// @return false when the NoteOff was dropped (the output span is full).
    bool releaseArpNote(uint8_t note, int32_t offset, size_t position, std::span<ArpEvent> outputEvents,
                        size_t& eventCount, size_t maxEvents) noexcept {
        dropUnsoundedNoteOns(note, offset, position);
        const auto release = [&](uint8_t ending) noexcept {
            return !needsNoteOff(ending, outputEvents.first(eventCount)) ||
                   emitOrDefer(ArpEvent{.type = ArpEvent::Type::NoteOff, .note = ending, .velocity = 0, .sampleOffset = offset},
                               position, outputEvents, eventCount, maxEvents);
        };
        const bool released = release(note);
        if (released) dropSlideReplacedNote(note);
        while (slideReplacedCount_ > 0 && !slideWaits() && release(slideReplacedNotes_[slideReplacedCount_ - 1])) {
            --slideReplacedCount_;
        }
        return released;
    }

    /// @brief Whether a legato NoteOn has still to go out.
    [[nodiscard]] bool slideWaits() const noexcept {
        for (size_t i = 0; i < deferredEventCount_; ++i) {
            if (deferredEvents_[i].event.legato) return true;
        }
        return false;
    }

    /// @brief Whether `note` is in currentArpNotes_.
    [[nodiscard]] bool isTracked(uint8_t note) const noexcept {
        for (size_t i = 0; i < currentArpNoteCount_; ++i) {
            if (currentArpNotes_[i] == note) return true;
        }
        return false;
    }

    /// @brief Remember a note that sounds until the waiting Slide step's NoteOn ends it.
    void keepSlideReplacedNote(uint8_t note) noexcept {
        dropSlideReplacedNote(note);
        if (slideReplacedCount_ < slideReplacedNotes_.size()) slideReplacedNotes_[slideReplacedCount_++] = note;
    }

    /// @brief Forget a note of slideReplacedNotes_ that got its NoteOff.
    void dropSlideReplacedNote(uint8_t note) noexcept {
        for (size_t i = 0; i < slideReplacedCount_; ++i) {
            if (slideReplacedNotes_[i] == note) {
                slideReplacedNotes_[i] = slideReplacedNotes_[--slideReplacedCount_];
                return;
            }
        }
    }

    /// @brief A Slide step whose NoteOns go out from `offset` (>= position) on replaces currentArpNotes_, and the
    /// receiver ends those notes at the first of its NoteOns: remember them until then, for a NoteOn that is dropped
    /// (RUI-003). One that has not sounded by then never starts: after that NoteOn nobody would end it.
    void holdSlideReplacedNotes(int32_t offset, size_t position) noexcept {
        for (size_t i = 0; i < currentArpNoteCount_; ++i) {
            dropUnsoundedNoteOns(currentArpNotes_[i], offset, position);
            if (!strikeWaits(currentArpNotes_[i])) keepSlideReplacedNote(currentArpNotes_[i]);
        }
    }

    /// @brief Release every tracked note without a scheduled NoteOff: one that is held for a Tie or Slide step.
    void releaseNotesWithoutGate(int32_t offset, size_t position, std::span<ArpEvent> outputEvents, size_t& eventCount,
                                 size_t maxEvents) noexcept {
        size_t kept = 0;
        for (size_t i = 0; i < currentArpNoteCount_; ++i) {
            const uint8_t note = currentArpNotes_[i];
            bool endsByItself = false;
            for (size_t j = 0; j < pendingNoteOffCount_ && !endsByItself; ++j) {
                endsByItself = pendingNoteOffs_[j].note == note;
            }
            // A note whose release the span cap stopped stays tracked
            if (endsByItself || !releaseArpNote(note, offset, position, outputEvents, eventCount, maxEvents)) {
                currentArpNotes_[kept++] = note;
            }
        }
        currentArpNoteCount_ = kept;
    }

    /// @brief Drop every NoteOn of `note` that is still deferred to `offset` (>= position) or later.
    void dropUnsoundedNoteOns(uint8_t note, int32_t offset, size_t position) noexcept {
        const auto at = static_cast<size_t>(std::max(offset, int32_t{0}));
        const size_t delay = (at > position) ? at - position : 0;
        size_t kept = 0;
        for (size_t i = 0; i < deferredEventCount_; ++i) {
            const auto& d = deferredEvents_[i];
            const bool unsounded =
                d.event.type == ArpEvent::Type::NoteOn && d.event.note == note && d.samplesRemaining >= delay;
            if (!unsounded) deferredEvents_[kept++] = d;
        }
        deferredEventCount_ = kept;
    }

    /// @brief Emit at offset 0 every deferred release whose note was not just
    /// released from currentArpNotes_ (a deferred release belongs to a sounding
    /// note), then clear the queue: deferred NoteOns are dropped, their notes are
    /// in currentArpNotes_. The notes that a dropped Slide NoteOn would have ended
    /// end here (RUI-003). Call before currentArpNoteCount_ is cleared.
    void flushDeferredEvents(std::span<ArpEvent> outputEvents, size_t& eventCount, size_t maxEvents) noexcept {
        for (size_t i = 0; i < deferredEventCount_ && eventCount < maxEvents; ++i) {
            const auto& e = deferredEvents_[i].event;
            if (e.type != ArpEvent::Type::NoteOff) continue;
            bool alreadyEmitted = false;
            for (size_t j = 0; j < currentArpNoteCount_; ++j) {
                if (currentArpNotes_[j] == e.note) {
                    alreadyEmitted = true;
                    break;
                }
            }
            if (!alreadyEmitted) {
                outputEvents[eventCount++] =
                    ArpEvent{.type = ArpEvent::Type::NoteOff, .note = e.note, .velocity = 0, .sampleOffset = 0};
            }
        }
        for (size_t i = 0; i < slideReplacedCount_ && eventCount < maxEvents; ++i) {
            const uint8_t note = slideReplacedNotes_[i];
            if (isTracked(note) || strikesSounding(note, outputEvents.first(eventCount)) == 0) continue;
            outputEvents[eventCount++] =
                ArpEvent{.type = ArpEvent::Type::NoteOff, .note = note, .velocity = 0, .sampleOffset = 0};
        }
        slideReplacedCount_ = 0;
        deferredEventCount_ = 0;
    }

    /// @brief Whether a deferred NoteOn of `note` has still to go out.
    [[nodiscard]] bool strikeWaits(uint8_t note) const noexcept {
        for (size_t i = 0; i < deferredEventCount_; ++i) {
            const auto& e = deferredEvents_[i].event;
            if (e.type == ArpEvent::Type::NoteOn && e.note == note) return true;
        }
        return false;
    }

    /// @brief Emit all pending NoteOffs whose samplesRemaining == 0.
    /// Removes them from the array by compacting.
    void emitDuePendingNoteOffs(int32_t sampleOffset,
                                        std::span<ArpEvent> outputEvents,
                                        size_t& eventCount,
                                        size_t maxEvents) noexcept {
        size_t i = 0;
        while (i < pendingNoteOffCount_ && eventCount < maxEvents) {
            if (pendingNoteOffs_[i].samplesRemaining == 0) {
                // Emit NoteOff event
                outputEvents[eventCount++] = ArpEvent{
                    .type = ArpEvent::Type::NoteOff,
                    .note = pendingNoteOffs_[i].note,
                    .velocity = 0,
                    .sampleOffset = sampleOffset};

                // Remove from currentArpNotes_ tracking. A pitch that a later ratchet hit strikes again stays: a Tie
                // or Slide step cancels that hit's NoteOff and releases the pitch by its tracking (GRA-U03)
                if (!strikeWaits(pendingNoteOffs_[i].note)) removeFromCurrentArpNotes(pendingNoteOffs_[i].note);

                // Compact: move last element to this slot
                pendingNoteOffs_[i] = pendingNoteOffs_[pendingNoteOffCount_ - 1];
                --pendingNoteOffCount_;
                // Don't increment i -- re-check the swapped element
            } else {
                ++i;
            }
        }
    }

    /// @brief Add a pending NoteOff to the array.
    /// If at capacity, emit the oldest one at sampleOffset 0 (overflow handling).
    void addPendingNoteOff(uint8_t note, size_t samplesRemaining,
                                   std::span<ArpEvent> outputEvents,
                                   size_t& eventCount,
                                   size_t maxEvents) noexcept {
        if (pendingNoteOffCount_ >= kMaxPendingNoteOffs) {
            // Overflow: emit oldest (first entry) at sampleOffset 0
            if (eventCount < maxEvents) {
                outputEvents[eventCount++] = ArpEvent{
                    .type = ArpEvent::Type::NoteOff,
                    .note = pendingNoteOffs_[0].note,
                    .velocity = 0,
                    .sampleOffset = 0};
                if (!strikeWaits(pendingNoteOffs_[0].note)) removeFromCurrentArpNotes(pendingNoteOffs_[0].note);
            }
            // Compact: shift everything down
            for (size_t i = 1; i < pendingNoteOffCount_; ++i) {
                pendingNoteOffs_[i - 1] = pendingNoteOffs_[i];
            }
            --pendingNoteOffCount_;
        }

        pendingNoteOffs_[pendingNoteOffCount_] = PendingNoteOff{.note = note, .samplesRemaining = samplesRemaining};
        ++pendingNoteOffCount_;
    }

    /// @brief Apply a curve transform to a normalized 0-1 velocity value.
    /// Returns the curved value (also 0-1). (v1.5 Velocity Curve)
    [[nodiscard]] float applyVelocityCurve(float x) const noexcept {
        x = std::clamp(x, 0.0f, 1.0f);
        switch (velocityCurveType_) {
            case 1: // Exponential — slow rise, fast end (x^2)
                return x * x;
            case 2: // Logarithmic — fast rise, slow end (sqrt)
                return std::sqrt(x);
            case 3: // S-Curve — smooth ease in/out (smoothstep)
                return x * x * (3.0f - 2.0f * x);
            case 0:
            default:
                return x; // Linear (no change)
        }
    }

    /// @brief Precompute per-note strum offsets into strumOffsets_ for a chord.
    /// Called ONCE at the start of each chord emission. Direction is picked
    /// once per chord (important for Random/Alternate modes). (v1.5 Strum Mode)
    /// @param strikeDuration The time the chord has to itself: the step, or the shortest sub-step of a ratchet (every
    ///        hit uses these offsets). A strum longer than 3/4 of it, less `delay`, is shortened to that, so the last
    ///        note starts before the next strike, which would drop it (GRA-032).
    /// @param delay The chord's humanize delay in samples, >= 0
    void prepareStrumOffsets(size_t noteCount, size_t strikeDuration, int32_t delay) noexcept {
        // Clear first
        strumOffsets_.fill(0);

        if (strumTimeMs_ <= 0.0f || noteCount <= 1) return;

        const float longestStrum =
            std::max(0.0f, 0.75f * static_cast<float>(strikeDuration) - static_cast<float>(delay));
        const float totalSamples = std::min(strumTimeMs_ * 0.001f
            * static_cast<float>(sampleRate_), longestStrum);
        const float perNoteSamples = totalSamples
            / static_cast<float>(noteCount - 1);

        // Pick a single direction for this entire chord
        int direction = strumDirection_;
        if (direction == 3) {
            // Alternate: flip between Up and Down on each chord
            direction = (strumAlternateCounter_++ & 1u) == 0u ? 0 : 1;
        } else if (direction == 2) {
            // Random: xorshift to pick Up or Down
            uint32_t& s = strumRandomState_;
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            direction = (s & 1u) == 0u ? 0 : 1;
        }

        for (size_t i = 0; i < noteCount && i < 32; ++i) {
            float index = (direction == 0)
                ? static_cast<float>(i)                   // Up
                : static_cast<float>(noteCount - 1 - i);  // Down
            strumOffsets_[i] = static_cast<int32_t>(index * perNoteSamples);
        }
    }

    /// @brief Get precomputed strum offset for a note index (after prepareStrumOffsets).
    [[nodiscard]] int32_t strumOffsetFor(size_t noteIndex) const noexcept {
        return (noteIndex < 32) ? strumOffsets_[noteIndex] : 0;
    }

    /// @brief Fire a ratchet sub-step: emit noteOn(s), schedule noteOff, advance state.
    /// Called from processBlock() when NextEvent::SubStep fires or when a NoteOff
    /// coincides with a sub-step boundary. (074-ratcheting, FR-015)
    void fireSubStep([[maybe_unused]] const BlockContext& ctx,
                             int32_t sampleOffset,
                             std::span<ArpEvent> outputEvents,
                             size_t& eventCount,
                             size_t maxEvents) noexcept;

    // =========================================================================
    // Condition Evaluation (076-conditional-trigs, FR-013)
    // =========================================================================

    /// @brief Evaluate a TrigCondition for the current step.
    /// @param condition The condition to evaluate (TrigCondition enum as uint8_t)
    /// @return true if the step should fire, false if it should be treated as rest
    /// Consumes conditionRng_ only for probability conditions (Prob10-Prob90).
    /// Uses loopCount_ for A:B ratio and First conditions; the ratios count on backwards before cycle 0.
    /// Uses fillActive_ for Fill/NotFill conditions.
    /// Values >= kCount are treated as Always (defensive fallback).
    bool evaluateCondition(uint8_t condition) noexcept {
        const auto cond = static_cast<TrigCondition>(condition);
        const auto cycle = [this](int64_t ratioLength) noexcept {
            const int64_t rest = loopCount_ % ratioLength;
            return rest < 0 ? rest + ratioLength : rest;
        };
        switch (cond) {
            case TrigCondition::Always:
                return true;
            case TrigCondition::Prob10:
                return conditionRng_.nextUnipolar() < 0.10f;
            case TrigCondition::Prob25:
                return conditionRng_.nextUnipolar() < 0.25f;
            case TrigCondition::Prob50:
                return conditionRng_.nextUnipolar() < 0.50f;
            case TrigCondition::Prob75:
                return conditionRng_.nextUnipolar() < 0.75f;
            case TrigCondition::Prob90:
                return conditionRng_.nextUnipolar() < 0.90f;
            case TrigCondition::Ratio_1_2:
                return cycle(2) == 0;
            case TrigCondition::Ratio_2_2:
                return cycle(2) == 1;
            case TrigCondition::Ratio_1_3:
                return cycle(3) == 0;
            case TrigCondition::Ratio_2_3:
                return cycle(3) == 1;
            case TrigCondition::Ratio_3_3:
                return cycle(3) == 2;
            case TrigCondition::Ratio_1_4:
                return cycle(4) == 0;
            case TrigCondition::Ratio_2_4:
                return cycle(4) == 1;
            case TrigCondition::Ratio_3_4:
                return cycle(4) == 2;
            case TrigCondition::Ratio_4_4:
                return cycle(4) == 3;
            case TrigCondition::First:
                return loopCount_ == 0;
            case TrigCondition::Fill:
                return fillActive_;
            case TrigCondition::NotFill:
                return !fillActive_;
            default:
                return true;  // Out-of-range: treat as Always (defensive)
        }
    }

    /// @brief What a lane's speed curve makes of its speed at a lane step: a table value of 0.5 leaves it, 0 takes
    /// the depth off and 1 adds it. At least a tenth of the speed is left.
    [[nodiscard]] float laneCurveFactor(size_t laneIdx, size_t step, size_t length, float depth) const noexcept {
        const float loopPos = static_cast<float>(step) / std::max(1.0f, static_cast<float>(length));
        const auto tableIdx = static_cast<size_t>(std::clamp(static_cast<int>(loopPos * 255.0f), 0, 255));
        const float offset = (laneSpeedCurveTables_[laneIdx][tableIdx] - 0.5f) * 2.0f * depth;
        return 1.0f + std::max(-0.9f, offset);
    }

    /// @brief The mean time the lane steps of one loop take under the curve, in units of the time at the lane's own
    /// speed. The lane stays longer on its slow steps, so without this factor in the speed every curve would slow the
    /// loop down. Audio thread; at most 32 table reads, when the table, the depth or the length has changed.
    [[nodiscard]] float laneCurveMean(size_t laneIdx, size_t length, float depth) noexcept {
        LaneCurveMean& cached = laneCurveMeans_[laneIdx];
        if (cached.length != length || cached.depth != depth) {
            float sum = 0.0f;
            for (size_t step = 0; step < length; ++step) sum += 1.0f / laneCurveFactor(laneIdx, step, length, depth);
            cached = {.length = length, .depth = depth, .mean = sum / static_cast<float>(length)};
        }
        return cached.mean;
    }

    /// @brief The timing deviation of the next humanized note, in [-1, 1]: a slow drift plus a smaller random part, both
    /// from the step's one draw (GRA-069). Players drift: the deviations of neighbouring notes correlate by 0.2 to 0.8
    /// (Datseris et al., Does it Swing?, 2019, arXiv 1904.03442, Table 1), over many notes (Sogorski, Geisel, Priesemann,
    /// Correlated Microtiming Deviations in Jazz and Rock Music, 2017, arXiv 1710.05608). With these two amounts the late
    /// notes correlate by about 0.6. What passes the range turns back at its end, so every deviation in it stays as
    /// likely as with independent draws, and none piles up at the 20 ms.
    /// @param draw Uniform in [-1, 1]. Either sign of it would do; with the minus the notes after an activation soon drift
    /// late instead of staying on the grid.
    [[nodiscard]] float nextHumanizeTiming(float draw) noexcept {
        constexpr float kDriftStep = 0.5f;
        constexpr float kRandomPart = 0.8f;
        const auto turnBack = [](float x) noexcept {
            if (x > 1.0f) return 2.0f - x;
            return x < -1.0f ? -2.0f - x : x;
        };
        const float timing = turnBack(humanizeDrift_ - kRandomPart * draw);
        humanizeDrift_ = turnBack(humanizeDrift_ - kDriftStep * draw);  // float-state-ok: once per arp step, a random walk
        return timing;
    }

    /// @brief Fire a step: advance NoteSelector, emit NoteOn, schedule NoteOff.
    void fireStep(const BlockContext& ctx,
                          int32_t sampleOffset,
                          std::span<ArpEvent> outputEvents,
                          size_t& eventCount,
                          size_t maxEvents,
                          [[maybe_unused]] size_t samplesProcessed,
                          [[maybe_unused]] size_t blockSize) noexcept;

    /// @brief Emit NoteOffs at sampleOffset 0 for every sounding arp note and
    /// every still-pending NoteOff, then clear both trackers and the running
    /// step's remaining ratchet hits. A note whose NoteOn still waits gets no
    /// NoteOff: flushDeferredEvents drops that NoteOn (GRA-076).
    /// Shared by the disabled path, the empty-held-buffer path, the transport
    /// stop, the transport loop and the unconditional panic discharge.
    void emitPanicNoteOffs(std::span<ArpEvent> outputEvents,
                                  size_t& eventCount,
                                  size_t maxEvents) noexcept {
        for (size_t i = 0; i < currentArpNoteCount_ && eventCount < maxEvents; ++i) {
            if (strikesSounding(currentArpNotes_[i], outputEvents.first(eventCount)) == 0) continue;
            outputEvents[eventCount++] = ArpEvent{
                .type = ArpEvent::Type::NoteOff, .note = currentArpNotes_[i],
                .velocity = 0, .sampleOffset = 0};
        }
        // Pending NoteOffs track notes that are also in currentArpNotes_, so
        // skip any we just emitted (FR-027, 082-presets-polish).
        for (size_t i = 0; i < pendingNoteOffCount_ && eventCount < maxEvents; ++i) {
            bool alreadyEmitted = strikesSounding(pendingNoteOffs_[i].note, outputEvents.first(eventCount)) == 0;
            for (size_t j = 0; j < currentArpNoteCount_; ++j) {
                if (pendingNoteOffs_[i].note == currentArpNotes_[j]) {
                    alreadyEmitted = true;
                    break;
                }
            }
            if (!alreadyEmitted) {
                outputEvents[eventCount++] = ArpEvent{
                    .type = ArpEvent::Type::NoteOff, .note = pendingNoteOffs_[i].note,
                    .velocity = 0, .sampleOffset = 0};
            }
        }
        // Deferred releases go out with them; deferred NoteOns are dropped (BR-071).
        flushDeferredEvents(outputEvents, eventCount, maxEvents);
        currentArpNoteCount_ = 0;
        pendingNoteOffCount_ = 0;
        soundingStrikes_.fill(0);
        needsDisableNoteOff_ = false;
        panicRequested_ = false;
        // The running step's ratchet hits end with its notes: left armed, they played before the next key's first
        // step (GRA-022).
        ratchetSubStepsRemaining_ = 0;
        ratchetSubStepCounter_ = 0;
        ratchetSubStepIndex_ = 0;
    }

    /// @brief Drop the first `releasedCount` tracked notes, keeping the rest.
    ///
    /// The chord/ratchet replace loops stop at the output-span cap, so they can
    /// release only a prefix of `currentArpNotes_`. Zeroing the count regardless
    /// would erase the un-released remainder from tracking: after a Tie/Slide
    /// step (which schedules no pending NoteOff) those notes would have no
    /// output NoteOff, no pending NoteOff and no tracking entry, leaving them
    /// unreleasable even by a panic flush.
    void retainUnreleasedArpNotes(size_t releasedCount) noexcept {
        if (releasedCount >= currentArpNoteCount_) {
            currentArpNoteCount_ = 0;
            return;
        }
        const size_t remaining = currentArpNoteCount_ - releasedCount;
        for (size_t i = 0; i < remaining; ++i) {
            currentArpNotes_[i] = currentArpNotes_[releasedCount + i];
        }
        currentArpNoteCount_ = remaining;
    }

    /// @brief Remove a note from the currentArpNotes_ tracking array.
    void removeFromCurrentArpNotes(uint8_t note) noexcept {
        for (size_t i = 0; i < currentArpNoteCount_; ++i) {
            if (currentArpNotes_[i] == note) {
                // Compact: move last to this slot
                currentArpNotes_[i] = currentArpNotes_[currentArpNoteCount_ - 1];
                --currentArpNoteCount_;
                return;
            }
        }
    }

    /// @brief Cancel all pending noteOffs for currently sounding notes.
    /// Used by Tie evaluation to override gate-based noteOff scheduling (FR-012).
    void cancelPendingNoteOffsForCurrentNotes() noexcept {
        for (size_t n = 0; n < currentArpNoteCount_; ++n) {
            cancelPendingNoteOffsFor(currentArpNotes_[n]);
        }
    }

    /// @brief Remove every pending noteOff for one pitch.
    /// @return true if at least one was removed.
    bool cancelPendingNoteOffsFor(uint8_t note) noexcept {
        bool removed = false;
        size_t i = 0;
        while (i < pendingNoteOffCount_) {
            if (pendingNoteOffs_[i].note == note) {
                pendingNoteOffs_[i] = pendingNoteOffs_[pendingNoteOffCount_ - 1];
                --pendingNoteOffCount_;
                removed = true;
            } else {
                ++i;
            }
        }
        return removed;
    }

    /// @brief Process pending NoteOffs for the entire block when no new steps fire.
    /// Used when heldNotes_ is empty but pending NoteOffs remain.
    void processPendingNoteOffsForBlock(
        size_t blockSize,
        std::span<ArpEvent> outputEvents,
        size_t& eventCount,
        size_t maxEvents) noexcept {
        // Process pending NoteOffs that fire within this block
        for (size_t i = 0; i < pendingNoteOffCount_;) {
            if (pendingNoteOffs_[i].samplesRemaining < blockSize &&
                eventCount < maxEvents) {
                int32_t offset = static_cast<int32_t>(
                    pendingNoteOffs_[i].samplesRemaining);
                outputEvents[eventCount++] = ArpEvent{
                    .type = ArpEvent::Type::NoteOff,
                    .note = pendingNoteOffs_[i].note,
                    .velocity = 0,
                    .sampleOffset = offset};
                removeFromCurrentArpNotes(pendingNoteOffs_[i].note);
                // Compact
                pendingNoteOffs_[i] = pendingNoteOffs_[pendingNoteOffCount_ - 1];
                --pendingNoteOffCount_;
            } else {
                pendingNoteOffs_[i].samplesRemaining -= blockSize;
                ++i;
            }
        }
    }

    // =========================================================================
    // Euclidean Pattern Helper (075-euclidean-timing, FR-008)
    // =========================================================================

    /// @brief Regenerate the Euclidean pattern bitmask from current parameters.
    /// Called by setters and constructor to keep euclideanPattern_ in sync.
    void regenerateEuclideanPattern() noexcept {
        euclideanPattern_ = EuclideanPattern::generate(
            euclideanHits_, euclideanSteps_, euclideanRotation_);
    }

    // =========================================================================
    // Lifecycle helpers (block-rate audit T6.5, BR-199)
    // =========================================================================

    /// @brief The rate part of prepare() and prepareRetainingPanicNoteOff().
    void applySampleRate(double sampleRate) noexcept {
        sampleRate_ = (sampleRate >= kMinSampleRate) ? sampleRate : kMinSampleRate;
        stepClock_.prepare(sampleRate_);
    }

    /// @brief New values in all four overlays, drawn from `rng`.
    void rollOverlays(Xorshift32& rng) noexcept {
        // Velocity: 32 unipolar floats in [0.0, 1.0]
        for (auto& v : velocityOverlay_) {
            v = rng.nextUnipolar();
        }
        // Gate: 32 unipolar floats in [0.0, 1.0]
        for (auto& g : gateOverlay_) {
            g = rng.nextUnipolar();
        }
        // Ratchet: 32 values in [1, 4]
        for (auto& r : ratchetOverlay_) {
            r = static_cast<uint8_t>(rng.next() % 4 + 1);
        }
        // Condition: 32 values in [0, 17]
        for (auto& c : conditionOverlay_) {
            c = static_cast<uint8_t>(rng.next() % static_cast<uint32_t>(TrigCondition::kCount));
        }
    }

    /// @brief Every PRNG back at its construction seed, or at the one derived from it and randomSeed_, and the Humanize
    /// drift at 0, as on a fresh object. The Dice overlays, spice_, humanize_ and fillActive_ are left alone (R17 (b),
    /// FR-022).
    void reseedRandomState() noexcept {
        const auto seedOf = [this](uint32_t constructionSeed) noexcept {
            return randomSeed_ == 0 ? constructionSeed : deriveStreamSeed(randomSeed_, constructionSeed);
        };
        selector_.reseed(seedOf(kSelectorSeed));
        strumRandomState_ = seedOf(kStrumSeed);
        lengthJitterRng_ = seedOf(kLengthJitterSeed);
        conditionRng_.seed(seedOf(kConditionSeed));
        spiceDiceRng_.seed(seedOf(kSpiceDiceSeed));
        humanizeRng_.seed(seedOf(kHumanizeSeed));
        humanizeDrift_ = 0.0f;
    }

    // =========================================================================
    // Lane Reset (072-independent-lanes)
    // =========================================================================

    /// @brief Reset all lane positions to step 0.
    /// Called from reset(), retrigger, and transport restart points.
    void resetLanes() noexcept {
        velocityLane_.reset();
        gateLane_.reset();
        pitchLane_.reset();
        modifierLane_.reset();   // 073-per-step-mods: reset modifier lane position
        tieActive_ = false;       // 073-per-step-mods: reset tie chain state
        releaseHeldNotes_ = true;  // the Tie or Slide step they were held for may not come now (RUI-028)
        ratchetLane_.reset();              // 074-ratcheting: reset ratchet lane position
        ratchetSubStepsRemaining_ = 0;     // 074-ratcheting: clear sub-step state
        ratchetSubStepCounter_ = 0;
        ratchetSubStepIndex_ = 0;
        euclideanPosition_ = 0;            // 075-euclidean-timing: reset Euclidean position (FR-013)
        conditionLane_.reset();              // 076-conditional-trigs: reset condition lane position
        chordLane_.reset();                  // arp-chord-lane: reset chord lane position
        inversionLane_.reset();              // arp-chord-lane: reset inversion lane position
        midiDelayLane_.reset();              // MIDI delay lane: reset position
        seqNoteLane_.reset();                // Spec 142: Sequencer Note lane (lane 10) playhead reset
        loopCount_ = 0;                      // 076-conditional-trigs: reset loop counter
        // fillActive_ intentionally NOT reset (FR-022: performance control)
        // conditionRng_ intentionally NOT reset (FR-035: continuous randomness)
        // 077-spice-dice-humanize: overlays/Spice/Humanize intentionally NOT reset (FR-025-029)
        // velocityOverlay_, gateOverlay_, ratchetOverlay_, conditionOverlay_ preserved
        // spice_, humanize_ preserved (user-controlled parameters)
        // spiceDiceRng_, humanizeRng_ preserved (continuous randomness, like conditionRng_)
        // prepare() and resetRetainingPanicNoteOff() reseed these generators (B4, BR-199); the overlays stay (R17 (b))
        firedLaneSteps_.fill(0);
        // Reset lane speed accumulators
        laneAccumulators_.fill(0.0f);
        // v1.5: Reset per-lane swing phase counters (net-zero drift after reset)
        laneSwingCounters_.fill(0);
        // v1.5 Part 2: Reset length jitter state
        lanePendingSkips_.fill(0);
    }

    // =========================================================================
    // Construction seeds of the PRNGs (reseedRandomState() puts them back)
    // =========================================================================

    static constexpr uint32_t kSelectorSeed = 42;
    static constexpr uint32_t kStrumSeed = 0xABCDEF01u;
    static constexpr uint32_t kLengthJitterSeed = 0xFEEDBEEFu;
    static constexpr uint32_t kConditionSeed = 7919;
    static constexpr uint32_t kSpiceDiceSeed = 31337;
    static constexpr uint32_t kHumanizeSeed = 48271;
    /// The roll before the first Dice. A lane plays only the first values of its overlay, by default one, so this seed is
    /// one whose first step is mild (velocity 0.72, gate 0.67, one hit, condition Always), and no condition of it is
    /// First or Fill, which would leave a short condition lane silent.
    static constexpr uint32_t kStartingOverlaySeed = 687531;
    uint32_t randomSeed_ = 0;  ///< setRandomSeed(); 0: the construction seeds themselves

    // =========================================================================
    // Composed Components (Layer 1)
    // =========================================================================

    HeldNoteBuffer heldNotes_;
    NoteSelector selector_{kSelectorSeed};  ///< Seed 42 for deterministic random

    // =========================================================================
    // Lane Containers (072-independent-lanes, Layer 1)
    // =========================================================================

    ArpLane<float> velocityLane_;   ///< Velocity multiplier per step (default: length=1, step[0]=1.0f)
    ArpLane<float> gateLane_;       ///< Gate duration multiplier per step (default: length=1, step[0]=1.0f)
    ArpLane<int8_t> pitchLane_;    ///< Semitone offset per step (default: length=1, step[0]=0)
    ArpLane<uint8_t> modifierLane_; ///< Bitmask per step (default: length=1, step[0]=kStepActive)
    ArpLane<uint8_t> ratchetLane_;  ///< Per-step ratchet count 1-4 (default: length=1, step[0]=1)

    // =========================================================================
    // Chord Lane Containers (arp-chord-lane)
    // =========================================================================

    ArpLane<uint8_t> chordLane_;     ///< Per-step ChordType (default: length=1, step[0]=0=None)
    ArpLane<uint8_t> inversionLane_; ///< Per-step InversionType (default: length=1, step[0]=0=Root)
    ArpLane<uint8_t> midiDelayLane_; ///< MIDI delay step tracking (lane index 8)
    /// Sequencer Note lane (spec 142 — lane index 9). Stores 32 MIDI pitches.
    /// Conditionally inert in Live mode: fireStep skips advance + emission.
    ArpLane<uint8_t> seqNoteLane_;
    /// Per-step rest flags for the Sequencer Note lane (FR-019). Atomic so
    /// the controller's UI thread can update; the audio thread reads on each
    /// step boundary. Default = 1 (rest) so a fresh pattern is silent until
    /// the user populates it.
    std::array<std::atomic<uint8_t>, 32> seqRestFlags_{};
    /// Note source mode (spec 142). Default Live — Ruinae never overrides.
    SourceMode sourceMode_{SourceMode::Live};
    VoicingMode voicingMode_{VoicingMode::Close}; ///< Global voicing mode

    // =========================================================================
    // Per-Lane Speed Multipliers
    // =========================================================================
    // Lane index: 0=velocity, 1=gate, 2=pitch, 3=modifier, 4=ratchet,
    //             5=condition, 6=chord, 7=inversion, 8=midiDelay, 9=seqNote (spec 142)
    std::array<float, kNumLanes> laneSpeedMultipliers_{
        {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}};
    std::array<float, kNumLanes> laneAccumulators_{
        {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};

    // =========================================================================
    // Per-Lane Speed Curves
    // =========================================================================
    // Baked 256-entry lookup tables modulate the speed multiplier over one loop
    // cycle. curveDepths_ controls the offset range; curveEnabled_ gates the
    // effect. Tables are sent from the controller via IMessage.
    //
    // Thread safety: tables are handed from the message thread (via notify())
    // to the audio thread through a per-lane TRIPLE buffer, then copied into the
    // active table in consumePendingCurveTables().
    //
    // Three slots, not one and not two. One was a plain data race: a 1 KB copy
    // is nowhere near atomic, so a second publish landing mid-copy rewrote the
    // bytes the audio thread was reading (ThreadSanitizer flags it directly).
    // Two is still not enough -- while the reader holds the published slot, two
    // further publishes wrap the writer straight back onto it. With three, the
    // writer and reader each own a slot outright and `ready` holds the third, so
    // the two never alias. Ownership rotates through the exchange below; the
    // low bits carry the slot index and the top bit marks unread data.
    static constexpr uint8_t kCurveSlotMask = 0x03;
    static constexpr uint8_t kCurveDirtyBit = 0x80;
    std::array<std::array<float, 256>, kNumLanes> laneSpeedCurveTables_{};
    std::array<std::array<std::array<float, 256>, 3>, kNumLanes>
        laneSpeedCurveTablesStaging_{};
    /// Published slot + dirty bit. Starts at slot 0, clean.
    std::array<std::atomic<uint8_t>, kNumLanes> laneSpeedCurveReady_{};
    /// Writer-owned slot (message thread only). Starts at 1.
    std::array<uint8_t, kNumLanes> laneSpeedCurveWriteSlot_{};
    /// Reader-owned slot (audio thread only). Starts at 2.
    std::array<uint8_t, kNumLanes> laneSpeedCurveReadSlot_{};
    // Written from the host message thread (Gradus routes depth through
    // Processor::notify), read on the audio thread every block -- atomic for
    // the same reason as laneSpeedCurveEnabled_ below.
    std::array<std::atomic<float>, kNumLanes> laneSpeedCurveDepths_{};
    std::array<std::atomic<bool>, kNumLanes> laneSpeedCurveEnabled_{};
    /// laneCurveMean() and what it was worked out for (audio thread only). Length 0: not yet.
    struct LaneCurveMean {
        size_t length = 0;
        float depth = 0.0f;
        float mean = 1.0f;
    };
    std::array<LaneCurveMean, kNumLanes> laneCurveMeans_{};

    // =========================================================================
    // Modifier Configuration (073-per-step-mods)
    // =========================================================================

    int accentVelocity_{30};        ///< Additive velocity boost for accented steps (0-127)
    float slideTimeMs_{60.0f};      ///< Portamento duration (0-500ms). Stored for API symmetry.
    bool tieActive_{false};         ///< True when in a tie chain. Cleared by resetLanes().
    /// The lanes were put back to step 0: the next step that strikes ends the notes held for a Tie or Slide step.
    bool releaseHeldNotes_{false};
    bool slideReleasesPrevious_{false}; ///< setSlideReleasesPrevious(); not cleared by reset() or prepare()

    // =========================================================================
    // Ratchet Sub-Step State (074-ratcheting, FR-011)
    // =========================================================================

    uint8_t ratchetSubStepsRemaining_{0};      ///< Sub-steps left to fire (0 = inactive)
    std::array<size_t, 4> ratchetSubStepDurations_{}; ///< Per-sub-step durations in samples
    std::array<size_t, 4> ratchetGateDurations_{};    ///< Per-sub-step gate durations
    uint8_t ratchetSubStepIndex_{0};           ///< Which sub-step we're counting through
    uint8_t ratchetTotalSubSteps_{0};          ///< Total ratchet count for current step
    size_t ratchetSubStepCounter_{0};          ///< Sample counter within current sub-step
    uint8_t ratchetNote_{0};                   ///< MIDI note for retriggers (single note)
    uint8_t ratchetVelocity_{0};               ///< Non-accented velocity for retriggers
    bool ratchetIsLastSubStep_{false};         ///< True when firing last sub-step (for look-ahead)
    std::array<uint8_t, 32> ratchetNotes_{};   ///< Chord mode note numbers
    std::array<uint8_t, 32> ratchetVelocities_{}; ///< Chord mode velocities
    size_t ratchetNoteCount_{0};               ///< Chord mode note count
    uint8_t stepDelayStep_{0};                 ///< MIDI Delay lane step of the step being fired (ArpEvent::delayStep)
    uint16_t stepNumber_{0};                   ///< Counts the steps that fire notes (ArpEvent::step)
    double stepOnsetRest_{0.0};                ///< Sub-sample rest of the step being fired (ArpEvent::onsetRest)
    std::array<uint8_t, 8> lastSkipLaneSteps_{}; ///< Lanes 0-7's steps at the last kSkip (lastSkipLaneStep())
    std::array<uint8_t, kNumLanes> firedLaneSteps_{}; ///< Every lane's step at the last arp step (firedLaneStep())
    float ratchetSwing_{0.50f};                ///< Ratchet swing ratio 0.50-0.75
    float ratchetDecay_{0.0f};                 ///< Ratchet velocity decay 0.0-1.0 (v1.5)

    // v1.5: Strum Mode state
    float strumTimeMs_{0.0f};                  ///< Strum time in milliseconds
    int strumDirection_{0};                    ///< 0=Up, 1=Down, 2=Random, 3=Alternate
    uint32_t strumAlternateCounter_{0};        ///< For Alternate direction
    uint32_t strumRandomState_{kStrumSeed};   ///< Xorshift state for Random
    std::array<int32_t, 32> strumOffsets_{};   ///< Per-chord precomputed offsets

    // v1.5: Per-lane swing
    std::array<float, kNumLanes> laneSwingAmounts_{
        {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};
    std::array<uint8_t, kNumLanes> laneSwingCounters_{
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};

    // v1.5 Part 2
    int velocityCurveType_{0};        ///< 0=Linear, 1=Exp, 2=Log, 3=S-Curve
    float velocityCurveAmount_{0.0f}; ///< 0.0-1.0 blend amount
    int transpose_{0};                ///< -24 to +24 semitones
    std::array<int, kNumLanes> laneLengthJitters_{};    ///< Per-lane jitter amount (0-4 steps)
    std::array<int8_t, kNumLanes> lanePendingSkips_{};  ///< N > 0: skip the next N advances; < 0: end this cycle N steps early
    uint32_t lengthJitterRng_{kLengthJitterSeed};     ///< Xorshift state for jitter re-rolls

    // v1.5 Part 3: Note Range Mapping
    int rangeLow_{0};    ///< MIDI floor (0-127)
    int rangeHigh_{127}; ///< MIDI ceiling (0-127)
    int rangeMode_{1};   ///< 0=Wrap, 1=Clamp, 2=Skip

    // v1.5 Part 3: Step Pinning
    uint8_t pinNote_{60};               ///< MIDI note for pinned steps
    std::array<bool, 32> pinFlags_{};   ///< Per-step pin state (indexed by pitch lane step)

    // =========================================================================
    // Euclidean Timing State (075-euclidean-timing, FR-001)
    // =========================================================================

    bool euclideanEnabled_{false};        ///< Whether Euclidean gating is active
    int euclideanHits_{4};                ///< Number of pulses (k), range [0, 32]
    int euclideanSteps_{8};               ///< Number of steps (n), range [2, 32]
    int euclideanRotation_{0};            ///< Rotation offset, range [0, 31]
    size_t euclideanPosition_{0};         ///< Current position in Euclidean pattern
    uint32_t euclideanPattern_{0};        ///< Pre-computed bitmask from generate()

    // =========================================================================
    // Condition State (076-conditional-trigs)
    // =========================================================================

    ArpLane<uint8_t> conditionLane_;     ///< Per-step condition (TrigCondition as uint8_t)
    int64_t loopCount_{0};               ///< Condition lane cycle counter; negative before step 0 of the song
    bool fillActive_{false};             ///< Fill mode performance toggle
    Xorshift32 conditionRng_{kConditionSeed};      ///< Dedicated PRNG for probability (prime seed)

    // =========================================================================
    // Spice/Dice State (077-spice-dice-humanize)
    // =========================================================================

    /// Variation overlay arrays generated by triggerDice(); before the first one, the roll of restoreStartingOverlays().
    /// Indexed by each lane's own step position (polymetric-aware).
    std::array<float, 32> velocityOverlay_{};    ///< [0.0, 1.0] velocity scaling
    std::array<float, 32> gateOverlay_{};        ///< [0.0, 1.0] gate scaling
    std::array<uint8_t, 32> ratchetOverlay_{};   ///< [1, 4] ratchet count
    std::array<uint8_t, 32> conditionOverlay_{}; ///< [0, 17] TrigCondition value

    float spice_{0.0f};                          ///< Blend amount [0, 1]
    float humanize_{0.0f};                       ///< Humanize amount [0, 1]
    Xorshift32 spiceDiceRng_{kSpiceDiceSeed};             ///< PRNG for overlay generation
    Xorshift32 humanizeRng_{kHumanizeSeed};              ///< PRNG for per-step offsets
    float humanizeDrift_{0.0f};                  ///< Slow part of the timing deviation [-1, 1] (nextHumanizeTiming)

    // =========================================================================
    // Configuration State
    // =========================================================================

    bool enabled_ = false;
    ArpMode arpMode_ = ArpMode::Up;  ///< Cached arp mode for chord lane skip check
    LatchMode latchMode_ = LatchMode::Off;
    ArpRetriggerMode retriggerMode_ = ArpRetriggerMode::Off;
    bool tempoSync_ = true;
    NoteValue noteValue_ = NoteValue::Eighth;
    NoteModifier noteModifier_ = NoteModifier::None;
    float freeRateHz_ = 4.0f;
    float rateScale_ = 1.0f;        ///< Tempo-synced step speed factor (setRateScale)
    float syncedRateScale_ = 1.0f;  ///< rateScale_ at the last syncToMusicalPosition
    double rateAnchorPpq_ = 0.0;        ///< Host PPQ where the scaled grid was last re-anchored
    double rateAnchorScaledPpq_ = 0.0;  ///< Scaled PPQ at rateAnchorPpq_
    double syncTempoBPM_ = 0.0;    ///< Tempo of the current processBlock (the host sync and the step lengths)
    double syncSampleRate_ = 0.0;  ///< Sample rate of the current processBlock (the step lengths)
    float gateLengthPercent_ = 80.0f;
    float swing_ = 0.0f;  ///< Stored as 0.0-0.75 (user-facing 0-75% divided by 100)
    float appliedSwing_ = 0.0f;  ///< The swing the running pair of steps plays with (beginStepAtEdge takes swing_ over)

    // =========================================================================
    // Timing State
    // =========================================================================

    double sampleRate_ = 44100.0;
    /// The step clock (design 2.11 / 2.15): it alone decides WHEN a step fires. Edges are llround of the exact
    /// accumulated position, so they do not depend on how the host cuts its calls (BR-038, BR-075, BR-172).
    MusicalStepClock stepClock_;
    /// The step on the clock's current edge has fired (cleared when the clock moves on).
    bool stepEdgeFired_ = false;
    /// The straight step length (samples) of the swung host grid the clock runs on (syncSwingPair); 0 = not on one.
    double swungGridBase_ = 0.0;
    /// Note value, tempo sync or free rate changed the step length since the last processBlock.
    bool stepLengthDirty_ = false;
    /// Scaled PPQ recorded by syncToMusicalPosition; processBlock syncs the clock to it at its own tempo.
    double pendingSyncScaledPpq_ = 0.0;
    /// The last host-synced call, for hostPositionJumped(): its position, its tempo and the samples walked since.
    double lastSyncPpq_ = 0.0;
    double lastSyncQuartersPerSample_ = 0.0;
    size_t samplesSinceSync_ = 0;
    size_t sampleCounter_ = 0;      ///< Samples since the running step fired
    size_t currentStepDuration_ = 0;  ///< Integer length of the running step (sizes gate and ratchet)
    size_t swingStepCounter_ = 0;
    bool wasPlaying_ = false;
    bool firstStepPending_ = true;
    bool transportLoopPending_ = false;
    size_t loopEndAhead_ = SIZE_MAX;  ///< notifyLoopEndAhead(), for one processBlock; SIZE_MAX: none
    /// syncToMusicalPosition recorded a position since the last processBlock:
    /// the host's musical position drives the step clock this block (R-071).
    bool hostSyncedThisBlock_ = false;
    /// processBlock returned on an empty held buffer: the step clock is idle,
    /// and the next held key restarts it with an immediate step (R-071).
    bool idle_ = false;

    // =========================================================================
    // Latch State
    // =========================================================================

    size_t physicalKeysHeld_ = 0;  ///< The sum of keyDownCount_
    std::array<uint8_t, 128> keyDownCount_{};  ///< Per key: presses without a release (two channels may hold one pitch)
    std::array<uint8_t, 128> keyHeldNote_{};   ///< Per key that is down: its note in heldNotes_ (input quantize snaps it)
    bool latchActive_ = false;

    // =========================================================================
    // NoteOff Tracking (FR-025, FR-026)
    // =========================================================================

    std::array<uint8_t, 32> currentArpNotes_{};
    size_t currentArpNoteCount_ = 0;
    // Sized from the capacity constant, not a literal: addPendingNoteOff bounds
    // itself on kMaxPendingNoteOffs, so a hardcoded size here means raising the
    // constant writes past the end of this array.
    std::array<PendingNoteOff, kMaxPendingNoteOffs> pendingNoteOffs_{};
    size_t pendingNoteOffCount_ = 0;
    /// Events a step emitted for a later sample, in insertion order (BR-071).
    std::array<DeferredArpEvent, kMaxPendingNoteOffs> deferredEvents_{};
    size_t deferredEventCount_ = 0;
    /// The notes that sound until the NoteOn of a humanized Slide step goes out, which ends them in the receiver
    /// (setSlideReleasesPrevious off). currentArpNotes_ holds the step's own notes by then.
    std::array<uint8_t, 32> slideReplacedNotes_{};
    size_t slideReplacedCount_ = 0;
    size_t deferredOverflowCount_ = 0;
    /// Per pitch: NoteOns sent without a NoteOff after them, up to the end of the last processBlock. A note in
    /// currentArpNotes_ may still wait for its NoteOn; this tells whether it sounds (GRA-076).
    std::array<uint8_t, 256> soundingStrikes_{};

    // =========================================================================
    // Disable Transition (FR-008)
    // =========================================================================

    bool needsDisableNoteOff_ = false;
    /// Set only by requestPanicNoteOff(); discharged unconditionally at the top
    /// of processBlock (see that method's note).
    bool panicRequested_ = false;

    // =========================================================================
    // Scale Mode (084-arp-scale-mode)
    // =========================================================================

    ScaleHarmonizer scaleHarmonizer_;       ///< Scale calculator for pitch lane and input quantization
    bool scaleQuantizeInput_ = false;       ///< Whether to snap incoming notes to scale
};

} // namespace Krate::DSP
