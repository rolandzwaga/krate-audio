// ==============================================================================
// MidiNoteDelay - MIDI echo post-processor for arpeggiator (Layer 2 Processor)
// ==============================================================================
// Spec: Gradus MIDI Delay Lane
//
// Post-processes ArpEvent output from ArpeggiatorCore, generating delayed
// echo copies of NoteOn events with per-step configurable delay time,
// feedback count, velocity decay, pitch shift, and gate scaling.
//
// Constitution Compliance:
// - Principle II:  Real-Time Safety (noexcept, zero allocation, fixed buffers)
// - Principle III: Modern C++ (C++20, std::array, std::span)
// - Principle IX:  Layer 2 (depends on Layer 0 core utilities + Layer 1 ArpEvent)
// ==============================================================================

#pragma once

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/processors/arpeggiator_core.h> // ArpEvent

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace Krate::DSP {

// =============================================================================
// MidiDelayStepConfig
// =============================================================================

/// @brief Per-step delay configuration for MIDI echo generation.
struct MidiDelayStepConfig {
    bool active{false};            ///< Per-step enable (false = no echoes, skip entirely)
    TimeMode timeMode{TimeMode::Synced};
    float delayTimeMs{250.0f};     ///< Used when timeMode == Free (10-2000ms)
    int noteValueIndex{10};        ///< Used when timeMode == Synced (0-29, default 1/8)
    int feedbackCount{3};          ///< Number of echo repeats (0 = off, max 16)
    float velocityDecay{0.5f};     ///< Velocity multiplier decay per echo (0-1)
    int pitchShiftPerRepeat{0};    ///< Semitones added per echo (-24..+24)
    float gateScaling{1.0f};       ///< Gate duration multiplier per echo (0.1-2.0)
};

// =============================================================================
// MidiNoteDelay (Layer 2 Processor)
// =============================================================================

/// @brief MIDI echo post-processor for arpeggiator output.
///
/// Receives ArpEvents from ArpeggiatorCore and generates delayed echo copies
/// based on per-step delay configuration. Echoes that extend beyond the current
/// process block are queued in a fixed-size buffer for future blocks.
///
/// A source note is one waiting entry, its next repeat; that repeat, when it is
/// taken, moves the entry on to the one after it and, while it sounds, has an
/// entry of its own until its NoteOff. So a full pool never costs a chain its
/// near repeats (GRA-003). Synced echoes follow a tempo change while they wait
/// and while they sound (GRA-023).
///
/// Each pending echo tracks two countdowns:
/// - noteOnRemaining: samples until the NoteOn event fires
/// - noteOffRemaining: samples until the NoteOff event fires (noteOn + gate)
///
/// Both countdowns are decremented by blockSize each process call. Events are
/// emitted when their countdown falls within [0, blockSize).
///
/// @par Real-Time Safety
/// All methods are noexcept. Zero heap allocation. Fixed-size pending buffer
/// that, when full, drops the chain with the quietest next repeat.
///
/// @par Echo length
/// Repeat k lasts as long as the note it repeats times the gate scale to the
/// power k (GRA-058). It starts with the length the arp has scheduled
/// (ArpEvent::gateSamples); when that note ends, all echoes of it that have not
/// ended take its real length, and one that is too long by then ends at once.
///
/// @par One owner per pitch
/// The events carry no note id, so a receiver knows a note only by its pitch.
/// The arp note has priority: an echo due on a pitch the arp is sounding is
/// dropped, and an arp NoteOn first ends the echo that sounds on its pitch. An
/// echo ends the one before it on its pitch; of several due at one sample the
/// loudest plays. Overlaps the arp makes itself pass through unchanged.
class MidiNoteDelay {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr size_t kMaxPendingEchoes = 1024;
    static constexpr size_t kMaxSteps = 32;
    static constexpr int kMaxFeedback = 16;
    static constexpr float kMinDelayTimeMs = 10.0f;
    static constexpr float kMaxDelayTimeMs = 2000.0f;
    static constexpr float kMinGateScaling = 0.1f;
    static constexpr float kMaxGateScaling = 2.0f;
    /// A step on an exact half sample (1/8 at 176 BPM and 44.1 kHz) is rounded by the last bit of its time, either way.
    /// The synced echo that belongs there takes the later sample: behind the played note it gives way, ahead it clicks.
    static constexpr double kHalfSampleNudge = 1e-6;

    // =========================================================================
    // Configuration
    // =========================================================================

    /// @brief Set delay configuration for a specific step.
    void setStepConfig(size_t step, const MidiDelayStepConfig& config) noexcept
    {
        if (step < kMaxSteps) {
            stepConfigs_[step] = config;
        }
    }

    /// @brief Get delay configuration for a specific step (read-only).
    [[nodiscard]] const MidiDelayStepConfig& getStepConfig(size_t step) const noexcept
    {
        return stepConfigs_[std::min(step, kMaxSteps - 1)];
    }

    /// @brief Clear all pending echoes and reset state.
    void reset() noexcept
    {
        pendingCount_ = 0;
        emergencyNoteOffCount_ = 0;
        arpNotes_.fill({});
        tempoBPM_ = 0.0;
    }

    /// @brief Drop pending echoes but keep every outstanding NoteOff obligation.
    ///
    /// Use instead of reset() whenever the host is still listening (transport
    /// changes, deactivation): reset() discards echoes whose NoteOn already
    /// reached the output, hanging those notes downstream. Echoes that never
    /// sounded owe nothing and are discarded; the rest are retained with their
    /// NoteOff immediately due, so the next process() emits it at offset 0.
    /// The sounding arp notes are forgotten as in reset(): the arp may restart
    /// without their NoteOffs, and a pitch left marked would never echo again.
    void flushWithNoteOffs() noexcept
    {
        arpNotes_.fill({});
        size_t writeIdx = 0;
        for (size_t i = 0; i < pendingCount_; ++i) {
            auto& echo = pendingEchoes_[i];
            if (!echo.noteOnEmitted || echo.noteOffEmitted) continue;
            echo.noteOffRemaining = 0;
            echo.noteOffFraction = 0.0;
            if (writeIdx != i) {
                pendingEchoes_[writeIdx] = pendingEchoes_[i];
            }
            ++writeIdx;
        }
        pendingCount_ = writeIdx;
    }

    /// @brief Get current number of pool entries: a chain that waits for its next
    ///        repeat and an echo that sounds are one each (for diagnostics/testing).
    [[nodiscard]] size_t pendingCount() const noexcept { return pendingCount_; }

    // =========================================================================
    // Processing
    // =========================================================================

    /// @brief Process a block: pass through input events, schedule new echoes,
    ///        emit due echoes, advance time.
    ///
    /// The call is walked in time order, so what it emits does not depend on
    /// how the host cuts its blocks (block-rate audit BR-196). At each sample
    /// that holds an event, in this fixed order: (1) the echo NoteOffs due there
    /// are emitted and their echoes leave the pool at once; (2) the input events
    /// at that sample pass through in input order, a NoteOn scheduling its first
    /// echo, behind the NoteOff of an echo sounding on its pitch; (3) the echo
    /// NoteOns due there are emitted in pool order, except those that give way on
    /// their pitch, and each one taken schedules the next of its chain. The pool
    /// occupancy at every scheduling instant is therefore a function of absolute
    /// time only. A new tempo applies from the first sample of its call: the time
    /// left to every synced echo is scaled there.
    ///
    /// Last resorts, used only when the output span is full: input events keep
    /// their slots (pool events never take a slot a later input needs); a due
    /// echo event that does not fit stays pending and goes out at offset 0 of the
    /// next call; a stolen echo's NoteOff goes to the emergency queue, emitted at
    /// offset 0 of the next call; an echo sounding on the pitch of an arp NoteOn
    /// keeps its own NoteOff. A zero-length call passes its inputs through (with
    /// the NoteOffs they cause) and schedules their echoes at offset 0, but emits
    /// no due echo and advances nothing.
    ///
    /// @param ctx              Block context (tempo, sample rate, block size)
    /// @param inputEvents      ArpEvent span from ArpeggiatorCore output
    /// @param inputCount       Number of valid events in inputEvents
    /// @param outputEvents     Output span for combined events (pass-through + echoes)
    /// @return Number of events written to outputEvents
    /// @note A NoteOn is echoed with the settings of its own delay lane step, ArpEvent::delayStep (the arp stamps it
    ///       when it fires the step; one step for the whole block echoed every note with the lane's LAST position)
    size_t process(
        const BlockContext& ctx,
        std::span<const ArpEvent> inputEvents,
        size_t inputCount,
        std::span<ArpEvent> outputEvents) noexcept
    {
        const size_t maxOutput = outputEvents.size();
        const size_t numInputs = std::min(inputCount, inputEvents.size());
        size_t outCount = 0;
        followTempo(ctx.tempoBPM);

        // --- Zero-length call: inputs only, the pool neither emits nor advances ---
        if (ctx.blockSize == 0) {
            for (size_t i = 0; i < numInputs; ++i) {
                passInput(ctx, inputEvents[i], 0, 0, numInputs - 1 - i, outputEvents, outCount);
            }
            sortBySampleOffset(outputEvents, outCount);
            return outCount;
        }

        const auto blockSize = static_cast<int64_t>(ctx.blockSize);
        const auto inputTime = [&](size_t i) {
            return std::clamp(static_cast<int64_t>(inputEvents[i].sampleOffset), int64_t{0}, blockSize - 1);
        };
        size_t inputsLeft = numInputs;
        // Output slots pool events may use: every input not yet walked keeps one.
        const auto poolLimit = [&]() { return maxOutput - std::min(maxOutput, inputsLeft); };

        // --- 1. Stolen echoes' NoteOffs the previous call had no room for ---
        emitEmergencyNoteOffs(outputEvents, outCount, poolLimit());

        // --- 2. Walk the call in time order ---
        int64_t from = 0;
        while (from < blockSize) {
            const bool poolRoom = outCount < poolLimit();
            int64_t t = blockSize;
            for (size_t i = 0; i < numInputs; ++i) {
                const int64_t ti = inputTime(i);
                if (ti >= from) t = std::min(t, ti);
            }
            if (poolRoom) {
                t = nextDueTime(from, t);
            }
            if (t >= blockSize) break;

            if (poolRoom) {
                emitDueNoteOffs(t, outputEvents, outCount, poolLimit());
            }
            for (size_t i = 0; i < numInputs; ++i) {
                if (inputTime(i) != t) continue;
                --inputsLeft;
                passInput(ctx, inputEvents[i], static_cast<int64_t>(inputEvents[i].sampleOffset),
                          static_cast<int32_t>(t), inputsLeft, outputEvents, outCount);
            }
            if (outCount < poolLimit()) {
                emitDueNoteOns(t, outputEvents, outCount, poolLimit());
            }
            from = t + 1;
        }

        // --- 3. Restore non-decreasing sampleOffset order ---
        // The walk emits in time order; only the last-resort events (emergency
        // NoteOffs and inputs whose sampleOffset lies outside [0, blockSize))
        // can be out of place. Hosts are entitled to a monotonic event stream.
        sortBySampleOffset(outputEvents, outCount);

        // --- 4. Advance time (and apply the starvation safety) ---
        advanceAndCompact(ctx.blockSize);

        return outCount;
    }

private:
    // =========================================================================
    // Internal Types
    // =========================================================================

    /// The next repeat of a source note (noteOnEmitted false), or an echo that sounds.
    struct PendingEcho {
        uint8_t note{0};
        uint8_t velocity{0};
        int64_t noteOnRemaining{0};    ///< Samples until NoteOn (from block start)
        int64_t noteOffRemaining{0};   ///< Samples until NoteOff (from block start)
        bool noteOnEmitted{false};
        bool noteOffEmitted{false};

        // The chain the repeat belongs to
        uint64_t source{0};            ///< Which note of the arp it repeats (ArpNote::source)
        uint8_t sourceNote{0};
        uint8_t sourceVelocity{0};
        double sourceLength{1.0};      ///< Samples: the scheduled length, from the note's end on the real one
        int repeat{0};                 ///< 1 = the first echo
        int feedbackCount{0};
        int pitchShift{0};
        float velocityRetain{0.0f};
        float velocityFactor{1.0f};    ///< velocityRetain ^ repeat
        float gateScale{1.0f};
        float gateFactor{1.0f};        ///< gateScale ^ repeat, at most kMaxGateScaling
        bool synced{false};            ///< The delay is a note value: it follows the tempo
        double delaySamples{0.0};      ///< Exact; every repeat's time is rounded from repeat x this
        int64_t origin{0};             ///< The source note (from block start), plus originFraction
        double originFraction{0.0};    ///< ArpEvent::onsetRest, then what a tempo change left over: no error adds up
        double noteOffFraction{0.0};   ///< The same for the NoteOff of an echo that sounds
    };

    /// The arp note that sounds on a pitch: it passed through and its NoteOff has not.
    struct ArpNote {
        uint64_t source{0};            ///< Counts the notes, so that a repeated pitch keeps its chains apart; 0: none
        int64_t struckAt{0};           ///< From block start
    };

    // =========================================================================
    // Echo Scheduling
    // =========================================================================

    /// @brief Pass one input event through at sample `now` of the call; a NoteOn
    ///        schedules its echoes from `echoOrigin` (samples from the call start).
    ///
    /// An input with no output slot left is dropped and echoes nothing. The
    /// NoteOffs of an echo sounding on a NoteOn's pitch and of the echoes it
    /// steals go out ahead of it, in the slots this input and the `inputsAfter`
    /// later inputs do not need.
    void passInput(
        const BlockContext& ctx,
        const ArpEvent& event,
        int64_t echoOrigin,
        int32_t now,
        size_t inputsAfter,
        std::span<ArpEvent> outputEvents,
        size_t& outCount) noexcept
    {
        const size_t maxOutput = outputEvents.size();
        if (outCount >= maxOutput) return;
        if (event.type == ArpEvent::Type::NoteOn) {
            const size_t stealLimit = maxOutput - std::min(maxOutput, inputsAfter + 1);
            if (endSoundingEchoes(event.note, now, outputEvents, outCount, stealLimit)) {
                removeFinishedEchoes();
            }
            strikeSource(event.note, echoOrigin);
            scheduleEchoes(ctx, event, event.delayStep, echoOrigin, now, outputEvents, outCount, stealLimit);
        } else if (event.type == ArpEvent::Type::NoteOff) {
            endSource(event.note, echoOrigin);
        }
        outputEvents[outCount++] = event;
    }

    /// @brief The arp strikes `note` at sample `at`, which ends the note before it on
    ///        that pitch. A second strike at the same sample is the same note: both end
    ///        together, and so do the chains of both.
    void strikeSource(uint8_t note, int64_t at) noexcept
    {
        if (note >= arpNotes_.size()) return;
        if (arpNotes_[note].source != 0 && arpNotes_[note].struckAt == at) return;
        endSource(note, at);
        arpNotes_[note] = ArpNote{.source = ++lastSource_, .struckAt = at};
    }

    /// @brief The arp note on `note` ends at sample `at`: its echoes that have not
    ///        ended take its real length (one that is too long already ends now).
    void endSource(uint8_t note, int64_t at) noexcept
    {
        if (note >= arpNotes_.size()) return;
        const ArpNote ended = std::exchange(arpNotes_[note], ArpNote{});
        if (ended.source == 0) return;
        for (size_t i = 0; i < pendingCount_; ++i) {
            auto& echo = pendingEchoes_[i];
            if (echo.source != ended.source || echo.noteOffEmitted) continue;
            echo.sourceLength = static_cast<double>(std::max(int64_t{1}, at - ended.struckAt));
            if (echo.noteOnEmitted) {
                echo.noteOffRemaining = std::max(at, echo.noteOnRemaining + echoLength(echo));
                echo.noteOffFraction = 0.0;
            } else {
                placeRepeat(echo);
            }
        }
    }

    void scheduleEchoes(
        const BlockContext& ctx,
        const ArpEvent& sourceEvent,
        size_t delayStep,
        int64_t echoOrigin,
        int32_t now,
        std::span<ArpEvent> outputEvents,
        size_t& outCount,
        size_t outputLimit) noexcept
    {
        const auto& config = stepConfigs_[std::min(delayStep, kMaxSteps - 1)];
        if (!config.active || config.feedbackCount <= 0) return;

        // Exact delay stays in double: every echo's time is rounded from k x exact, never k x a rounded delay.
        const double delayExact = calculateDelaySamples(config, ctx);
        if (std::llround(delayExact) <= 0) return;

        PendingEcho echo{
            .source = sourceEvent.note < arpNotes_.size() ? arpNotes_[sourceEvent.note].source : 0,
            .sourceNote = sourceEvent.note,
            .sourceVelocity = sourceEvent.velocity,
            .sourceLength = static_cast<double>(std::max(sourceEvent.gateSamples, int32_t{1})),
            .feedbackCount = std::clamp(config.feedbackCount, 0, kMaxFeedback),
            .pitchShift = std::clamp(config.pitchShiftPerRepeat, -24, 24),
            .velocityRetain = 1.0f - std::clamp(config.velocityDecay, 0.0f, 1.0f),
            .gateScale = std::clamp(config.gateScaling, kMinGateScaling, kMaxGateScaling),
            .synced = config.timeMode != TimeMode::Free,
            .delaySamples = delayExact,
            .origin = echoOrigin,
            // Counted from the exact time of the step, a synced echo rounds to the sample of the step it belongs on
            .originFraction = config.timeMode == TimeMode::Free ? 0.0 : sourceEvent.onsetRest + kHalfSampleNudge};
        if (toNextRepeat(echo)) {
            (void)addPendingEcho(echo, now, outputEvents, outCount, outputLimit);
        }
    }

    /// @brief Turn `echo` into the next repeat of its chain.
    /// @return false when the chain has ended: all repeats done, or too quiet to sound
    static bool toNextRepeat(PendingEcho& echo) noexcept
    {
        if (echo.repeat >= echo.feedbackCount) return false;
        ++echo.repeat;
        // Iterative multiplication avoids std::pow on audio thread
        // float-state-ok: once per repeat, at most 16 times a chain
        echo.velocityFactor *= echo.velocityRetain;
        // At most kMaxGateScaling: no echo is longer than twice its note (GRA-004)
        // float-state-ok: as above
        echo.gateFactor = std::min(echo.gateFactor * echo.gateScale, kMaxGateScaling);

        const int velocity = static_cast<int>(
            std::round(static_cast<float>(echo.sourceVelocity) * echo.velocityFactor));
        if (velocity < 1) return false;
        echo.velocity = static_cast<uint8_t>(velocity);
        echo.note = static_cast<uint8_t>(
            std::clamp(static_cast<int>(echo.sourceNote) + echo.repeat * echo.pitchShift, 0, 127));
        placeRepeat(echo);
        return true;
    }

    /// @brief The length of a repeat: its source note's times the gate scale it has reached.
    [[nodiscard]] static int64_t echoLength(const PendingEcho& echo) noexcept
    {
        return std::max(int64_t{1}, static_cast<int64_t>(std::llround(
                                        echo.sourceLength * static_cast<double>(echo.gateFactor))));
    }

    /// @brief Set the NoteOn and NoteOff time of a waiting repeat from its chain.
    static void placeRepeat(PendingEcho& echo) noexcept
    {
        echo.noteOnRemaining = echo.origin
                             + static_cast<int64_t>(std::llround(
                                   echo.originFraction + static_cast<double>(echo.repeat) * echo.delaySamples));
        echo.noteOffRemaining = echo.noteOnRemaining + echoLength(echo);
    }

    /// @brief Leave a waiting repeat out: its entry goes on to the next one, or is finished without an event.
    static void skipRepeat(PendingEcho& echo) noexcept
    {
        if (!toNextRepeat(echo)) {
            echo.noteOnEmitted = true;
            echo.noteOffEmitted = true;
        }
    }

    /// @brief Scale the time left to every synced echo when the tempo is not the last call's (GRA-023).
    void followTempo(double tempoBPM) noexcept
    {
        if (!detail::isFinite(tempoBPM) || tempoBPM <= 0.0) return;
        const double previous = std::exchange(tempoBPM_, tempoBPM);
        if (previous <= 0.0 || previous == tempoBPM) return;
        // The range calculateDelaySamples() clamps to
        const double ratio = std::clamp(previous, kMinTempoSyncBPM, kMaxTempoSyncBPM)
                           / std::clamp(tempoBPM, kMinTempoSyncBPM, kMaxTempoSyncBPM);
        const auto scale = [ratio](int64_t& samples, double& fraction) {
            const double exact = (static_cast<double>(samples) + fraction) * ratio;
            samples = static_cast<int64_t>(std::llround(exact));
            fraction = exact - static_cast<double>(samples);
        };
        for (size_t i = 0; i < pendingCount_; ++i) {
            auto& echo = pendingEchoes_[i];
            if (!echo.synced) continue;
            if (echo.noteOnEmitted) {
                scale(echo.noteOffRemaining, echo.noteOffFraction);
            } else {
                scale(echo.origin, echo.originFraction);
                echo.delaySamples *= ratio;
                echo.sourceLength *= ratio;
                placeRepeat(echo);
            }
        }
    }

    /// @brief The exact delay. A note value is computed in the order of the arp's own step length, never through a
    ///        float in ms: that alone put an echo beside its step at some tempi (GRA-U09).
    [[nodiscard]] static double calculateDelaySamples(
        const MidiDelayStepConfig& config,
        const BlockContext& ctx) noexcept
    {
        if (config.timeMode == TimeMode::Free) {
            return static_cast<double>(std::clamp(config.delayTimeMs, kMinDelayTimeMs, kMaxDelayTimeMs))
                 * ctx.sampleRate / 1000.0;
        }
        const auto value = getNoteValueFromDropdown(config.noteValueIndex);
        return 60.0 / std::clamp(ctx.tempoBPM, kMinTempoSyncBPM, kMaxTempoSyncBPM)
             * static_cast<double>(getBeatsForNote(value.note, value.modifier)) * ctx.sampleRate;
    }

    // =========================================================================
    // Echo Emission
    // =========================================================================

    /// @brief The earliest sample in [from, bound) at which a pending echo has an
    ///        event due, or `bound` when none. An overdue event (left by a full
    ///        output span) is due at `from`.
    [[nodiscard]] int64_t nextDueTime(int64_t from, int64_t bound) const noexcept
    {
        int64_t t = bound;
        for (size_t i = 0; i < pendingCount_; ++i) {
            const auto& echo = pendingEchoes_[i];
            if (!echo.noteOnEmitted) {
                t = std::min(t, std::max(echo.noteOnRemaining, from));
            } else if (!echo.noteOffEmitted) {
                t = std::min(t, std::max(echo.noteOffRemaining, from));
            }
        }
        return t;
    }

    /// @brief Emit, at sample `t`, the NoteOff of every sounded echo due by then,
    ///        and free its slot at once (pool order kept).
    void emitDueNoteOffs(
        int64_t t,
        std::span<ArpEvent> outputEvents,
        size_t& outCount,
        size_t outputLimit) noexcept
    {
        size_t writeIdx = 0;
        for (size_t i = 0; i < pendingCount_; ++i) {
            const auto& echo = pendingEchoes_[i];
            if (echo.noteOnEmitted && !echo.noteOffEmitted && echo.noteOffRemaining <= t
                && outCount < outputLimit) {
                outputEvents[outCount++] = ArpEvent{
                    .type = ArpEvent::Type::NoteOff,
                    .note = echo.note,
                    .velocity = 0,
                    .sampleOffset = static_cast<int32_t>(t),
                    .legato = false};
                continue;
            }
            if (writeIdx != i) {
                pendingEchoes_[writeIdx] = pendingEchoes_[i];
            }
            ++writeIdx;
        }
        pendingCount_ = writeIdx;
    }

    /// @brief Emit, at sample `t`, the NoteOff of each echo sounding on `note`
    ///        and mark it finished; the caller then calls removeFinishedEchoes().
    /// @return true when an echo was ended
    bool endSoundingEchoes(
        uint8_t note,
        int32_t t,
        std::span<ArpEvent> outputEvents,
        size_t& outCount,
        size_t outputLimit) noexcept
    {
        bool endedAny = false;
        for (size_t i = 0; i < pendingCount_ && outCount < outputLimit; ++i) {
            auto& echo = pendingEchoes_[i];
            if (echo.note != note || !echo.noteOnEmitted || echo.noteOffEmitted) continue;
            outputEvents[outCount++] = ArpEvent{
                .type = ArpEvent::Type::NoteOff,
                .note = echo.note,
                .velocity = 0,
                .sampleOffset = t,
                .legato = false};
            echo.noteOffEmitted = true;
            endedAny = true;
        }
        return endedAny;
    }

    /// @brief Free the slots of the echoes whose NoteOff is out or that were
    ///        dropped (pool order kept).
    void removeFinishedEchoes() noexcept
    {
        size_t writeIdx = 0;
        for (size_t i = 0; i < pendingCount_; ++i) {
            if (pendingEchoes_[i].noteOffEmitted) continue;
            if (writeIdx != i) {
                pendingEchoes_[writeIdx] = pendingEchoes_[i];
            }
            ++writeIdx;
        }
        pendingCount_ = writeIdx;
    }

    /// @brief Settle who strikes the pitch of the echo `index`, due at sample
    ///        `t`: the echoes that give way are left out (skipRepeat).
    ///
    /// An echo gives way to a sounding arp note, and to a louder echo due on the
    /// same pitch (the older one on a tie). This runs before any of them is
    /// struck: an echo already struck can no longer give way to a louder one.
    /// @param gaveWay  set when an echo gave way: when it was the last of its chain,
    ///                 the caller frees its slot with removeFinishedEchoes() before
    ///                 the next input is walked, so that the pool a later NoteOn
    ///                 finds is the same at every call length
    /// @return true when this echo is the one to strike
    bool claimPitch(size_t index, int64_t t, bool& gaveWay) noexcept
    {
        auto& echo = pendingEchoes_[index];
        if (arpNotes_[echo.note].source != 0) {
            skipRepeat(echo);
            gaveWay = true;
            return false;
        }
        for (size_t i = index + 1; i < pendingCount_; ++i) {
            auto& other = pendingEchoes_[i];
            while (other.note == echo.note && !other.noteOnEmitted && other.noteOnRemaining <= t) {
                gaveWay = true;
                if (other.velocity > echo.velocity) {
                    skipRepeat(echo);
                    return false;
                }
                skipRepeat(other);
            }
        }
        return true;
    }

    /// @brief Emit, at sample `t`, the NoteOn of every echo due by then that keeps
    ///        its pitch (claimPitch), in pool order, behind the NoteOff of the echo
    ///        it takes over from. An echo whose NoteOff is overdue as well (both
    ///        were starved by a full output span) closes right behind its NoteOn.
    ///        The entry of an echo taken goes on to the next repeat of its chain.
    void emitDueNoteOns(
        int64_t t,
        std::span<ArpEvent> outputEvents,
        size_t& outCount,
        size_t outputLimit) noexcept
    {
        bool closedAny = false;
        size_t i = 0;
        while (i < pendingCount_ && outCount < outputLimit) {
            auto& echo = pendingEchoes_[i];
            if (echo.noteOnEmitted || echo.noteOnRemaining > t) {
                ++i;
                continue;
            }

            if (!claimPitch(i, t, closedAny)) continue;  // the entry went on: look at it again
            if (endSoundingEchoes(echo.note, static_cast<int32_t>(t), outputEvents, outCount, outputLimit)) {
                closedAny = true;
            }
            if (outCount >= outputLimit) break;  // the NoteOn stays due for the next call

            outputEvents[outCount++] = ArpEvent{
                .type = ArpEvent::Type::NoteOn,
                .note = echo.note,
                .velocity = echo.velocity,
                .sampleOffset = static_cast<int32_t>(t),
                .legato = false};
            PendingEcho sounding = echo;
            sounding.noteOnEmitted = true;

            // The next repeat; one that is overdue too gives way on the pitch just struck
            skipRepeat(echo);
            while (!echo.noteOnEmitted && echo.noteOnRemaining <= t && echo.note == sounding.note) {
                skipRepeat(echo);
            }

            if (sounding.noteOffRemaining <= t && outCount < outputLimit) {
                outputEvents[outCount++] = ArpEvent{
                    .type = ArpEvent::Type::NoteOff,
                    .note = sounding.note,
                    .velocity = 0,
                    .sampleOffset = static_cast<int32_t>(t),
                    .legato = false};
                closedAny = true;
            } else if (echo.noteOnEmitted) {
                echo = sounding;  // the chain has ended: its entry holds the last echo
            } else if (addPendingEcho(sounding, static_cast<int32_t>(t), outputEvents, outCount, outputLimit) < i) {
                --i;  // the steal moved this entry down
            }
        }
        if (closedAny) {
            removeFinishedEchoes();
        }
    }

    // =========================================================================
    // Output Ordering
    // =========================================================================

    /// @brief Stable in-place sort of the emitted span by sampleOffset.
    ///
    /// Insertion sort: allocation-free (std::stable_sort allocates), and the
    /// span is nearly sorted already -- the pass-through events are in order
    /// and only the echoes are out of place -- so it runs close to linear.
    /// Stability matters: events sharing a sampleOffset keep their emission
    /// order, which is what keeps an echo's own NoteOn ahead of its NoteOff.
    static void sortBySampleOffset(std::span<ArpEvent> events, size_t count) noexcept
    {
        for (size_t i = 1; i < count; ++i) {
            const ArpEvent key = events[i];
            size_t j = i;
            while (j > 0 && events[j - 1].sampleOffset > key.sampleOffset) {
                events[j] = events[j - 1];
                --j;
            }
            events[j] = key;
        }
    }

    // =========================================================================
    // Time Advancement & Compaction
    // =========================================================================

    void advanceAndCompact(size_t blockSize) noexcept
    {
        const auto bs = static_cast<int64_t>(blockSize);
        for (ArpNote& note : arpNotes_) {
            note.struckAt -= bs;
        }
        size_t writeIdx = 0;

        for (size_t i = 0; i < pendingCount_; ++i) {
            auto& echo = pendingEchoes_[i];

            echo.noteOnRemaining -= bs;
            echo.noteOffRemaining -= bs;
            echo.origin -= bs;

            // Remove fully completed echoes (both events emitted)
            if (echo.noteOnEmitted && echo.noteOffEmitted) {
                continue;
            }
            // Safety: an echo whose NoteOff is more than a block overdue was
            // starved by a saturated output span. If its NoteOn already reached
            // the output it still owes a NoteOff, so it must be retained (with
            // the NoteOff forced immediately due) rather than discarded --
            // dropping it here would leave the note sounding forever. Echoes
            // that never emitted their NoteOn owe nothing and are left out.
            while (!echo.noteOnEmitted && echo.noteOffRemaining < -bs) {
                skipRepeat(echo);
            }
            if (echo.noteOffEmitted) continue;
            if (echo.noteOffRemaining < -bs) {
                echo.noteOffRemaining = 0;
            }

            if (writeIdx != i) {
                pendingEchoes_[writeIdx] = pendingEchoes_[i];
            }
            ++writeIdx;
        }
        pendingCount_ = writeIdx;
    }

    // =========================================================================
    // Pending Echo Management
    // =========================================================================

    /// @brief Put `echo` at the end of the pool. A full pool gives up the waiting
    ///        chain with the quietest next repeat, the oldest on a tie; an echo that
    ///        sounds only when none waits, and its NoteOff then goes out at `now`.
    /// @return the index freed for it, kMaxPendingEchoes when there was room. The
    ///         entries behind a freed index moved down by one.
    size_t addPendingEcho(
        const PendingEcho& echo,
        int32_t now,
        std::span<ArpEvent> outputEvents,
        size_t& outCount,
        size_t outputLimit) noexcept
    {
        size_t freed = kMaxPendingEchoes;
        if (pendingCount_ >= kMaxPendingEchoes) {
            for (size_t i = 0; i < pendingCount_; ++i) {
                const auto& candidate = pendingEchoes_[i];
                if (candidate.noteOffEmitted) {  // finished, and not removed yet
                    freed = i;
                    break;
                }
                if (!candidate.noteOnEmitted
                    && (freed == kMaxPendingEchoes || candidate.velocity < pendingEchoes_[freed].velocity)) {
                    freed = i;
                }
            }
            if (freed == kMaxPendingEchoes) {
                // Every entry sounds: the oldest one ends now, at the steal's sample; only when the output
                // span has no room is its NoteOff queued for offset 0 of the next call.
                freed = 0;
                const auto& evicted = pendingEchoes_[0];
                if (outCount < outputLimit) {
                    outputEvents[outCount++] = ArpEvent{
                        .type = ArpEvent::Type::NoteOff,
                        .note = evicted.note,
                        .velocity = 0,
                        .sampleOffset = now,
                        .legato = false};
                } else if (emergencyNoteOffCount_ >= kMaxEmergencyNoteOffs) {
                    // Back-pressure. With the output span full the queue only
                    // drains at the next call, so within one call it can
                    // saturate, and any further eviction of a sounded echo
                    // would discard its NoteOff outright and hang the note.
                    // Refuse the incoming echo instead and leave the sounded
                    // one in place for a later call: dropping a NoteOn that
                    // never sounded is strictly better than dropping a NoteOff
                    // for one that did.
                    return kMaxPendingEchoes;
                } else {
                    emergencyNoteOffs_[emergencyNoteOffCount_++] = evicted.note;
                }
            }
            for (size_t i = freed + 1; i < pendingCount_; ++i) {
                pendingEchoes_[i - 1] = pendingEchoes_[i];
            }
            --pendingCount_;
        }

        pendingEchoes_[pendingCount_] = echo;
        ++pendingCount_;
        return freed;
    }

    /// @brief Emit emergency NoteOffs at sampleOffset 0 for stolen echoes (the
    ///        ones an earlier call had no output room for).
    void emitEmergencyNoteOffs(
        std::span<ArpEvent> outputEvents,
        size_t& outCount,
        size_t outputLimit) noexcept
    {
        size_t emitted = 0;
        for (; emitted < emergencyNoteOffCount_ && outCount < outputLimit; ++emitted) {
            outputEvents[outCount++] = ArpEvent{
                .type = ArpEvent::Type::NoteOff,
                .note = emergencyNoteOffs_[emitted],
                .velocity = 0,
                .sampleOffset = 0,
                .legato = false};
        }
        // Keep whatever did not fit in this block's output span -- clearing the
        // queue unconditionally would drop the note-off obligation entirely and
        // strand the note (same failure mode as discarding a starved echo).
        for (size_t i = emitted; i < emergencyNoteOffCount_; ++i) {
            emergencyNoteOffs_[i - emitted] = emergencyNoteOffs_[i];
        }
        emergencyNoteOffCount_ -= emitted;
    }

    // =========================================================================
    // State
    // =========================================================================

    static constexpr size_t kMaxEmergencyNoteOffs = 16;

    std::array<MidiDelayStepConfig, kMaxSteps> stepConfigs_{};
    std::array<PendingEcho, kMaxPendingEchoes> pendingEchoes_{};
    size_t pendingCount_{0};
    std::array<uint8_t, kMaxEmergencyNoteOffs> emergencyNoteOffs_{};
    size_t emergencyNoteOffCount_{0};
    std::array<ArpNote, 128> arpNotes_{};  ///< Per pitch
    uint64_t lastSource_{0};               ///< ArpNote::source of the last note struck
    double tempoBPM_{0.0};                 ///< The last call's tempo (followTempo); 0: none yet
};

} // namespace Krate::DSP
