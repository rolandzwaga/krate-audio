// arpeggiator_core.cpp
// Out-of-line definitions for the three largest ArpeggiatorCore methods
// (processBlock, fireSubStep, fireStep), moved out of the header (D4) to shrink a
// 2900-line header-only file and cut its compile cost. Layer-2, .cpp precedent:
// core/spectral_simd.cpp. These functions are far too large to inline anyway, so
// moving them out has no runtime cost.
#include <krate/dsp/processors/arpeggiator_core.h>

namespace Krate::DSP {

namespace {

/// A lane accumulator this close below its threshold has reached it, so rounding never holds a step back (GRA-074).
constexpr float kLaneAdvanceTolerance = 1e-4f;

/// What a lane's accumulator must reach to leave lane step `counter`, in lane steps: 1 + swing for the even ones and
/// 1 - swing for the odd ones, with the swing rounded to whole arp steps and the short half at least one arp step
/// long. A lane is read once per arp step, so a finer swing would skip lane steps; at speed 1 and above nothing is
/// left of it (GRA-008, ruling T1.4 (a)).
[[nodiscard]] float laneAdvanceThreshold(float speed, float swing, uint8_t counter) noexcept {
    if (swing <= 0.0f) return 1.0f;
    const float wholeSteps =
        std::clamp(std::round((1.0f + swing) / speed) * speed - 1.0f, 0.0f, std::max(0.0f, 1.0f - speed));
    return (counter & 1u) == 0u ? 1.0f + wholeSteps : 1.0f - wholeSteps;
}

/// Where a lane stands after a number of arp steps from step 0: the lane steps it left and what its accumulator holds.
struct LanePhase {
    uint64_t advances;
    float accumulator;
};

/// The closed form of fireStep()'s lane advance at a constant speed: two lane steps take two units whatever the swing.
[[nodiscard]] LanePhase lanePhaseAfter(uint64_t steps, float speed, float swing) noexcept {
    const double total = static_cast<double>(steps) * static_cast<double>(speed);
    const double pairs = std::floor((total + static_cast<double>(kLaneAdvanceTolerance)) / 2.0);
    auto rest = static_cast<float>(total - 2.0 * pairs);
    const float longHalf = laneAdvanceThreshold(speed, swing, 0);
    const bool pastLongHalf = rest + kLaneAdvanceTolerance >= longHalf;
    if (pastLongHalf) rest -= longHalf;
    return {.advances = 2 * static_cast<uint64_t>(pairs) + (pastLongHalf ? 1u : 0u), .accumulator = std::max(0.0f, rest)};
}

}  // namespace

size_t ArpeggiatorCore::processBlock(const BlockContext& ctx,
                               std::span<ArpEvent> outputEvents) noexcept {
    size_t consumed = 0;
    const size_t written = processBlockImpl(ctx, outputEvents, false, consumed);
    samplesSinceSync_ += consumed;
    countStrikes(outputEvents.first(written));
    return written;
}

size_t ArpeggiatorCore::processBlock(const BlockContext& ctx, std::span<ArpEvent> outputEvents,
                                     size_t& consumedSamples) noexcept {
    const size_t written = processBlockImpl(ctx, outputEvents, true, consumedSamples);
    samplesSinceSync_ += consumedSamples;
    countStrikes(outputEvents.first(written));
    return written;
}

void ArpeggiatorCore::seekLanesToStep(int64_t step) noexcept {
    // Speeds are quarters, so after 8 x length steps a lane and its swing stand where they began: a step before 0 has
    // the phase of the one that many periods later.
    const auto seek = [this, step](auto& lane, size_t laneIdx) noexcept {
        const auto period = static_cast<int64_t>(8 * lane.length());
        const auto steps = static_cast<uint64_t>(step < 0 ? (step % period + period) % period : step);
        const LanePhase phase = lanePhaseAfter(steps, laneSpeedMultipliers_[laneIdx], laneSwingAmounts_[laneIdx]);
        lane.setPosition(static_cast<size_t>(phase.advances % lane.length()));
        laneAccumulators_[laneIdx] = phase.accumulator;
        laneSwingCounters_[laneIdx] = static_cast<uint8_t>(phase.advances & 1u);
    };
    seek(velocityLane_, 0);
    seek(gateLane_, 1);
    seek(pitchLane_, 2);
    seek(modifierLane_, 3);
    seek(ratchetLane_, 4);
    seek(conditionLane_, 5);
    seek(chordLane_, 6);
    seek(inversionLane_, 7);
    seek(midiDelayLane_, 8);
    seek(seqNoteLane_, 9);

    // fireStep() counts a condition cycle at every arp step in which the lane wraps; at speed 1 that is
    // step / length. Step 0 is in cycle 0, so the cycles before it are negative.
    const size_t length = conditionLane_.length();
    const auto countUpTo = [this, length](int64_t last) noexcept {
        int64_t count = 0;
        uint64_t wraps = 0;
        for (int64_t k = 1; k <= last; ++k) {
            const LanePhase phase =
                lanePhaseAfter(static_cast<uint64_t>(k), laneSpeedMultipliers_[5], laneSwingAmounts_[5]);
            if (phase.advances / length != std::exchange(wraps, phase.advances / length)) ++count;
        }
        return count;
    };
    const auto period = static_cast<int64_t>(8 * length);
    const int64_t wholePeriods = step / period - (step % period < 0 ? 1 : 0);  // rounded down
    loopCount_ = wholePeriods * countUpTo(period) + countUpTo(step - wholePeriods * period);
}

bool ArpeggiatorCore::seekToSongPosition() noexcept {
    appliedSwing_ = swing_;
    stepClock_.prepare(sampleRate_);  // without a step length the sync takes the host's grid as it is
    stepEdgeFired_ = false;
    applyHostSync();
    const size_t length = stepClock_.currentStepSamples();
    if (length == 0) return false;  // no valid tempo, so no grid

    const size_t toNext = stepClock_.samplesToNextStep();
    const size_t sinceLatest = toNext == 0 ? 0 : length - toNext;
    // The index from ppq 0 of the latest step on the grid, from its position in steps; a short half starts at 1 + swing
    const double scale = static_cast<double>(rateScale_);
    const double quartersPerStep = static_cast<double>(getBeatsForNote(noteValue_, noteModifier_)) / scale;
    const double latestPpq =
        pendingSyncScaledPpq_ / scale - static_cast<double>(sinceLatest) * syncTempoBPM_ / (60.0 * sampleRate_);
    const double position = latestPpq / quartersPerStep;
    int64_t step = 0;
    if (appliedSwing_ > 0.0f) {
        // The sync set swingStepCounter_ to the half that starts next (now when the position is on a grid line).
        const bool shortHalf = (swingStepCounter_ % 2 == 0) != (toNext == 0);
        const double onset = shortHalf ? 1.0 + static_cast<double>(appliedSwing_) : 0.0;
        step = 2 * static_cast<int64_t>(std::llround((position - onset) / 2.0)) + (shortHalf ? 1 : 0);
    } else {
        step = static_cast<int64_t>(std::llround(position));
    }
    const bool justBegan = sinceLatest > 0 && static_cast<double>(sinceLatest) <= MusicalStepClock::kMaxDriftSamples;
    if (sinceLatest > 0 && !justBegan) ++step;

    // Before ppq 0 the pattern counts backwards (GRA-U06). The swing counter wraps there: it keeps its halves and
    // reaches 0 at ppq 0.
    swingStepCounter_ = static_cast<size_t>(step);
    seekLanesToStep(step);
    return !justBegan;
}

size_t ArpeggiatorCore::processBlockImpl(const BlockContext& ctx, std::span<ArpEvent> outputEvents,
                                         bool stopAtHeadroom, size_t& consumedSamples) noexcept {
        // Every early return walked the whole call; only the headroom stop below says otherwise.
        consumedSamples = ctx.blockSize;

        // Whether syncToMusicalPosition drove the step clock for this call: it
        // holds for one processBlock, the call it was made for (R-071).
        const bool hostSynced = hostSyncedThisBlock_;
        hostSyncedThisBlock_ = false;
        // A step or bar line this close before the loop end is the loop start's downbeat: the restart plays it.
        const size_t loopEnd = std::exchange(loopEndAhead_, SIZE_MAX);
        const auto heldForLoopStart = [loopEnd](size_t position) noexcept {
            return position < loopEnd && loopEnd - position <= kLoopEndHoldSamples;
        };

        // (a) Zero blockSize guard (FR-032) -- no state change
        if (ctx.blockSize == 0) {
            return 0;
        }
        syncTempoBPM_ = ctx.tempoBPM;
        syncSampleRate_ = ctx.sampleRate;
        // The host sync runs here, with THIS call's tempo (BR-140); a locked clock does not move.
        const bool located = hostSynced && hostPositionJumped();
        if (hostSynced) {
            applyHostSync();
        }

        // Cap event emission to output span size
        const size_t maxEvents = (outputEvents.size() < kMaxEvents)
                                     ? outputEvents.size()
                                     : kMaxEvents;

        size_t eventCount = 0;

        // (b) Explicit panic discharge. An explicitly requested panic must
        // always fire, whatever the enabled state, transport, source mode, or
        // whether keys are still held -- the needsDisableNoteOff_ paths below
        // only run when the arp is disabled or the held buffer just emptied, so
        // a panic raised mid-chord (source toggle, host deactivation) would
        // otherwise sit unconsumed and strand the sounding notes.
        if (panicRequested_) {
            emitPanicNoteOffs(outputEvents, eventCount, maxEvents);
        }

        // (c) Disabled check (FR-008)
        if (!enabled_) {
            if (needsDisableNoteOff_) {
                emitPanicNoteOffs(outputEvents, eventCount, maxEvents);
            }
            sampleCounter_ += ctx.blockSize;  // the last step is no longer "just fired" for the next host sync
            return eventCount;
        }

        // (d) Transport not playing check (FR-031)
        if (!ctx.isPlaying) {
            if (wasPlaying_) {
                // Transport just stopped -- every sounding arp note ends at
                // sampleOffset 0, one that still waits never starts (GRA-076);
                // the ratchet stops too (FR-027).
                emitPanicNoteOffs(outputEvents, eventCount, maxEvents);
            }
            wasPlaying_ = false;
            return eventCount;
        }

        // The Sequencer on the host's grid plays what the song position says, wherever playback starts, loops or is
        // moved to (GRA-021); Retrigger Note and Beat have restarts of their own.
        const bool followsSong =
            hostSynced && sourceMode_ == SourceMode::Sequencer && retriggerMode_ == ArpRetriggerMode::Off;

        // Handle transport loop (DAW cycle): emit NoteOffs for sounding
        // notes, reset lanes/selector, and prepare for immediate step 0.
        if (transportLoopPending_ || (followsSong && located)) {
            transportLoopPending_ = false;
            emitPanicNoteOffs(outputEvents, eventCount, maxEvents);
            tieActive_ = false;
            // Reset pattern state for clean restart
            firstStepPending_ = true;
            sampleCounter_ = 0;
            selector_.reset();
            swingStepCounter_ = 0;
            resetLanes();
        }

        // Handle transport restart (FR-023, FR-025): reset step counters
        // and lane positions so the arp restarts cleanly from step 1.
        if (!wasPlaying_) {
            wasPlaying_ = true;
            firstStepPending_ = true;
            sampleCounter_ = 0;
            selector_.reset();
            swingStepCounter_ = 0;
            resetLanes();
        }

        // (g) firstStepPending_: restart the step clock so its first edge is the
        // current sample and the main loop fires a step at offset 0 (FR-023,
        // FR-025). With a host sync this call, the clock follows the host's grid
        // right after that step, in this same call (RULE-1203-ARP-PLAY-EDGE):
        // left to the next call's sync, the steps after the play edge depended
        // on the host's block size.
        // A pattern that follows the song waits for its step's own grid line instead.
        bool syncAfterFirstStep = false;
        if (std::exchange(firstStepPending_, false) && !(followsSong && seekToSongPosition())) {
            restartStepClock();
            currentStepDuration_ = stepClock_.currentStepSamples();
            syncAfterFirstStep = hostSynced;
        }

        // A new step length without a host sync reaches the running step now, not at its end, which may be seconds
        // away (GRA-057). swingStepCounter_ names the next step, so the running one is the other half of the pair.
        // A step that has run for the new length already is over: the next one starts here. Waiting for its next
        // multiple would lose a step whenever a rising rate passes the running step's end.
        if (std::exchange(stepLengthDirty_, false) && !hostSynced && !stepDueNow()) {
            const auto running = stepClock_.stepIndex();
            stepClock_.setStepSamples(exactStepSamplesFor(syncTempoBPM_, syncSampleRate_, swingStepCounter_ % 2 != 0));
            if (stepClock_.stepIndex() != running) restartStepClock();
        }

        // Empty buffer with latch Off: emit NoteOff for current arp notes,
        // flush all pending NoteOffs, then return (FR-007, FR-024).
        // Spec 142: in Sequencer mode the pattern (lane 9) is the source,
        // so an empty held buffer must NOT short-circuit playback. Held
        // notes only supply transposition root + base velocity in Seq mode.
        if (heldNotes_.empty() && sourceMode_ != SourceMode::Sequencer) {
            // If buffer just became empty (latch Off, all keys released),
            // emit NoteOff for currently sounding arp note(s) and flush
            // ALL pending NoteOffs at sampleOffset 0 to prevent stuck notes.
            if (needsDisableNoteOff_) {
                emitPanicNoteOffs(outputEvents, eventCount, maxEvents);
            }
            // Retrigger Beat: a bar line that passes now still restarts the pattern; the step clock runs on (GRA-048).
            if (retriggerMode_ == ArpRetriggerMode::Beat && detectBarBoundary(ctx) != SIZE_MAX) {
                selector_.reset();
                swingStepCounter_ = 0;
                resetLanes();
            }
            idle_ = true;
            appliedSwing_ = swing_;  // no step plays: a changed Swing has no pair to wait for
            // Time passes for the clock while idle, so a host sync finds it on the grid.
            stepClock_.advance(ctx.blockSize);
            sampleCounter_ += ctx.blockSize;
            stepEdgeFired_ = false;
            return eventCount;
        }

        // R-071: the first held key after an idle gap restarts the step clock
        // with an immediate step; otherwise the first step waited out the rest
        // of the step that ran at the last release. When the host's musical
        // position drives the clock (tempo sync + PPQ), the clock is already on
        // the grid and the step waits for its grid point.
        if (idle_) {
            idle_ = false;
            if (!hostSynced) {
                restartStepClock();
            }
        }

        // Retrigger Beat: detect bar boundary within this block (FR-023)
        // Compute once before the loop; store as samples-from-block-start.
        size_t barBoundaryOffset = SIZE_MAX;  // SIZE_MAX = no boundary
        if (retriggerMode_ == ArpRetriggerMode::Beat) {
            barBoundaryOffset = detectBarBoundary(ctx);
            if (heldForLoopStart(barBoundaryOffset)) {
                barBoundaryOffset = SIZE_MAX;
            }
        }

        // Jump-ahead main loop
        size_t samplesProcessed = 0;
        const size_t blockSize = ctx.blockSize;

        // The walk always covers the whole call (BR-030): time is never discarded at the event cap.
        while (samplesProcessed < blockSize) {
            // How many samples until next step boundary? The step clock decides.
            size_t samplesUntilStep = samplesUntilNextStep();
            if (samplesUntilStep < blockSize && heldForLoopStart(samplesProcessed + samplesUntilStep)) {
                samplesUntilStep = SIZE_MAX;
            }

            // A full span cannot take a due NoteOff or deferred event: those wait
            // (saturated at 0) and go out at offset 0 of the next call.
            const bool outputFull = eventCount >= maxEvents;

            // Find minimum pending NoteOff samplesRemaining (relative to
            // samplesProcessed position)
            size_t samplesUntilNoteOff = SIZE_MAX;
            for (size_t i = 0; i < pendingNoteOffCount_ && !outputFull; ++i) {
                samplesUntilNoteOff =
                    std::min(samplesUntilNoteOff, pendingNoteOffs_[i].samplesRemaining);
            }
            const size_t samplesUntilDeferredEvent = outputFull ? SIZE_MAX : samplesUntilDeferred();

            // Retrigger Beat: how many samples until bar boundary?
            size_t samplesUntilBar = SIZE_MAX;
            if (barBoundaryOffset != SIZE_MAX &&
                barBoundaryOffset >= samplesProcessed) {
                samplesUntilBar = barBoundaryOffset - samplesProcessed;
            }

            // Jump to the minimum of (step boundary, pending NoteOff,
            // bar boundary, block end)
            size_t samplesUntilBlockEnd = blockSize - samplesProcessed;
            size_t jump = samplesUntilBlockEnd;  // default: consume to block end

            // 074-ratcheting: sub-step boundary timing (FR-014)
            // 078-ratchet-swing: use per-sub-step duration from array
            size_t samplesUntilSubStep = SIZE_MAX;
            if (ratchetSubStepsRemaining_ > 0) {
                samplesUntilSubStep = ratchetSubStepDurations_[ratchetSubStepIndex_] - ratchetSubStepCounter_;
            }

            // Determine which event fires first
            // Priority: BarBoundary > NoteOff > Step > SubStep (FR-014)
            enum class NextEvent : uint8_t { BlockEnd, NoteOff, Deferred, Step, SubStep, BarBoundary };
            NextEvent next = NextEvent::BlockEnd;

            if (samplesUntilStep <= jump) {
                jump = samplesUntilStep;
                next = NextEvent::Step;
            }
            // SubStep: lower priority than Step (FR-014). The equal-distance
            // case is only taken when nothing else claimed this position, so a
            // Step at the same offset still wins.
            if (samplesUntilSubStep < jump ||
                (samplesUntilSubStep == jump && next == NextEvent::BlockEnd)) {
                jump = samplesUntilSubStep;
                next = NextEvent::SubStep;
            }
            if (samplesUntilNoteOff < jump ||
                (samplesUntilNoteOff == jump && next != NextEvent::Step)) {
                // NoteOff fires before or at same time as step (NoteOff before
                // NoteOn at same offset per FR-021)
                jump = samplesUntilNoteOff;
                next = NextEvent::NoteOff;
            }
            // If NoteOff and Step fire at the same sample, process NoteOff first
            // (FR-021 event ordering)
            if (samplesUntilNoteOff == samplesUntilStep &&
                samplesUntilStep <= samplesUntilBlockEnd) {
                next = NextEvent::NoteOff;
            }
            // If NoteOff and SubStep fire at the same sample, process NoteOff first
            if (samplesUntilNoteOff == samplesUntilSubStep &&
                samplesUntilSubStep <= samplesUntilBlockEnd) {
                next = NextEvent::NoteOff;
            }
            // Deferred events (BR-071): their own branch only when strictly
            // first; at a shared sample every branch emits them right after the
            // due NoteOffs and before its step, sub-step or bar work.
            if (samplesUntilDeferredEvent < jump ||
                (samplesUntilDeferredEvent == jump && next == NextEvent::BlockEnd)) {
                jump = samplesUntilDeferredEvent;
                next = NextEvent::Deferred;
            }
            // Bar boundary: must fire before or at same time as step
            if (samplesUntilBar < jump) {
                jump = samplesUntilBar;
                next = NextEvent::BarBoundary;
            } else if (samplesUntilBar == jump) {
                // Bar boundary coincident with anything else: the bar wins, per
                // the documented BarBoundary > NoteOff > Step > SubStep order.
                //
                // This used to exclude next == NoteOff, which the overrides
                // above force whenever a due NoteOff lands on the step boundary
                // -- exactly what a ~100% gate produces. Control then entered
                // the NoteOff handler, found the step due
                // and fired the step WITHOUT selector_.reset()/resetLanes(),
                // while barBoundaryOffset is only invalidated inside the
                // BarBoundary branch. The reset was deferred to the next
                // iteration, so with Retrigger=Beat the first step of every bar
                // played the previous bar's continuation instead of step 0.
                //
                // Taking the BarBoundary branch is safe for FR-021 ordering: it
                // emits due NoteOffs (below) before calling fireStep.
                next = NextEvent::BarBoundary;
            }

            // Advance time by jump amount
            stepClock_.advance(jump);
            if (jump > 0) {
                stepEdgeFired_ = false;
            }
            sampleCounter_ += jump;
            samplesProcessed += jump;
            decrementPendingNoteOffs(jump);
            // 074-ratcheting: advance sub-step counter (FR-016)
            if (ratchetSubStepsRemaining_ > 0) {
                ratchetSubStepCounter_ += jump;
            }

            if (next == NextEvent::BlockEnd) {
                // No events fire -- we consumed the rest of the block
                break;
            }

            int32_t sampleOffset = static_cast<int32_t>(samplesProcessed);

            // Guard: if event fires exactly at blockSize, defer to next block
            if (samplesProcessed >= blockSize) {
                break;
            }

            // Three-argument overload: too little room left for what one position
            // can emit. Stop BEFORE this position (the counters already stand on
            // it); the caller calls again from here with a fresh span (BR-030).
            if (stopAtHeadroom && eventCount > 0 && maxEvents - eventCount < kEventHeadroom) {
                consumedSamples = samplesProcessed;
                return eventCount;
            }

            if (next == NextEvent::BarBoundary) {
                // Bar boundary: reset selector and swing counter (FR-023)
                selector_.reset();
                swingStepCounter_ = 0;
                resetLanes();
                // Invalidate bar boundary so it doesn't fire again this block
                barBoundaryOffset = SIZE_MAX;

                // Emit any pending NoteOffs that are due at this sample
                emitDuePendingNoteOffs(sampleOffset, outputEvents, eventCount,
                                       maxEvents);
                emitDueDeferredEvents(sampleOffset, outputEvents, eventCount, maxEvents);

                // If step boundary also fires at this exact sample, process it
                if (stepDueNow()) {
                    // The step starts after the swing reset: the long half
                    beginStepAtEdge(hostSynced);
                    fireStep(ctx, sampleOffset, outputEvents, eventCount,
                             maxEvents, samplesProcessed, blockSize);
                } else if (appliedSwing_ > 0.0f &&
                           static_cast<double>(samplesUntilNextStep()) <= MusicalStepClock::kMaxDriftSamples) {
                    // The bar's own step, rounded to the sample after the bar line (triplet note values are floats a
                    // little above 1/3): it starts the bar, so the running step is not stretched over it (RUI-004).
                } else {
                    // The bar line falls inside the running step: that step
                    // becomes the LONG half (step 0) of the bar's first swing
                    // pair and the next step is the short half (counter 1), so
                    // the long/short alternation continues across the bar line
                    // (R-199: step k lasts dur(k)).
                    // The clock re-lengthens the running step from its exact
                    // start. That is safe because the LONG half is >= the length
                    // the step was running with, so its end is still ahead.
                    stepClock_.setStepSamples(exactStepSamplesFor(syncTempoBPM_, syncSampleRate_, true));
                    currentStepDuration_ = stepClock_.currentStepSamples();
                    swingStepCounter_ = 1;
                }
            } else if (next == NextEvent::NoteOff) {
                // Emit all pending NoteOffs that are due at this sample
                emitDuePendingNoteOffs(sampleOffset, outputEvents, eventCount, maxEvents);
                emitDueDeferredEvents(sampleOffset, outputEvents, eventCount, maxEvents);

                // After emitting NoteOffs, check if step boundary also fires
                // at this exact sample
                if (stepDueNow() && !heldForLoopStart(samplesProcessed)) {
                    // Step fires at same offset -- process it
                    // 074-ratcheting: size the step before fireStep (FR-025)
                    beginStepAtEdge(hostSynced);
                    fireStep(ctx, sampleOffset, outputEvents, eventCount, maxEvents,
                             samplesProcessed, blockSize);
                }
                // 074-ratcheting: NoteOff-coincident SubStep check (FR-015)
                // 078-ratchet-swing: use per-sub-step duration from array
                else if (ratchetSubStepsRemaining_ > 0 &&
                         ratchetSubStepCounter_ >= ratchetSubStepDurations_[ratchetSubStepIndex_]) {
                    fireSubStep(ctx, sampleOffset, outputEvents, eventCount, maxEvents);
                }
            } else if (next == NextEvent::Step) {
                // Step boundary reached
                // 074-ratcheting: size the step before fireStep. The previous
                // step's fireStep() already advanced swingStepCounter_ to this
                // step, so this step lasts its own swung length and fireStep()
                // sizes its gate and sub-steps from it. (FR-025, R-199)
                beginStepAtEdge(hostSynced);

                // First emit any pending NoteOffs that are also due at this sample
                emitDuePendingNoteOffs(sampleOffset, outputEvents, eventCount, maxEvents);
                emitDueDeferredEvents(sampleOffset, outputEvents, eventCount, maxEvents);

                fireStep(ctx, sampleOffset, outputEvents, eventCount, maxEvents,
                         samplesProcessed, blockSize);
            } else if (next == NextEvent::SubStep) {
                // 074-ratcheting: Sub-step boundary reached (FR-015)
                fireSubStep(ctx, sampleOffset, outputEvents, eventCount, maxEvents);
            } else if (next == NextEvent::Deferred) {
                // A strummed or humanized event's own sample (BR-071)
                emitDueDeferredEvents(sampleOffset, outputEvents, eventCount, maxEvents);
            }

            // The restart's step has fired at its sample: from here the clock runs on the host's grid.
            if (syncAfterFirstStep && stepEdgeFired_) {
                syncAfterFirstStep = false;
                applyHostSync();
            }
        }

        return eventCount;
    }

void ArpeggiatorCore::fireSubStep([[maybe_unused]] const BlockContext& ctx,
                             int32_t sampleOffset,
                             std::span<ArpEvent> outputEvents,
                             size_t& eventCount,
                             size_t maxEvents) noexcept {
        // (1) Emit pending NoteOffs due at this sample offset FIRST (FR-021 ordering),
        // then the deferred events due here (BR-071)
        emitDuePendingNoteOffs(sampleOffset, outputEvents, eventCount, maxEvents);
        emitDueDeferredEvents(sampleOffset, outputEvents, eventCount, maxEvents);
        const auto position = static_cast<size_t>(sampleOffset);

        // 078-ratchet-swing: advance sub-step index to the sub-step being fired
        ++ratchetSubStepIndex_;
        const size_t subGate = ratchetGateDurations_[ratchetSubStepIndex_];

        // v1.5: Ratchet Velocity Decay — each sub-step applies decay^n to velocity.
        // ratchetDecay_ is 0.0-1.0 (UI 0-100%). factor = (1.0 - decay)^subStepIndex.
        // subStepIndex 1 = second sub-step (first subdivision is emitted by the normal
        // step emission path, not fireSubStep).
        const float decayFactor = (ratchetDecay_ > 0.0f)
            ? std::pow(1.0f - ratchetDecay_, static_cast<float>(ratchetSubStepIndex_))
            : 1.0f;

        // Floor at 1, matching the main step path (which clamps to [1,127]).
        // A NoteOn with velocity 0 is a note-off to many hosts, so a fully
        // decayed sub-step would silence the note early at data.outputEvents
        // while the audition voice read it as active-but-silent -- host and
        // local monitor disagreeing about what is sounding.
        auto applyDecay = [decayFactor](uint8_t v) -> uint8_t {
            float scaled = static_cast<float>(v) * decayFactor;
            return static_cast<uint8_t>(std::clamp(scaled, 1.0f, 127.0f));
        };

        // For the last sub-step, check look-ahead: if next step is Tie/Slide,
        // suppress the gate noteOff so the note sustains into the next step (FR-022).
        // Sub-steps 0 through N-2 always schedule their noteOffs normally.
        bool suppressGateNoteOff = false;
        if (ratchetIsLastSubStep_) {
            uint8_t nextModFlags = modifierLane_.getStep(modifierLane_.currentStep());
            bool nextStepIsTie = (nextModFlags & kStepActive) != 0 &&
                                 (nextModFlags & kStepTie) != 0;
            bool nextStepIsSlide = (nextModFlags & kStepActive) != 0 &&
                                   (nextModFlags & kStepSlide) != 0;
            suppressGateNoteOff = nextStepIsTie || nextStepIsSlide;
        }
        const int32_t gateSamples = gateSamplesOf(
            suppressGateNoteOff ? heldLength(ratchetSubStepDurations_[ratchetSubStepIndex_]) : subGate);

        // (2) Emit noteOn for ratcheted note(s)
        if (ratchetNoteCount_ > 1) {
            // Chord mode: emit noteOn for all chord notes
            // v1.5: Reuse strum offsets from main fireStep path for direction consistency
            // A strummed note past this sample waits in the deferred queue (BR-071, BR-078)
            for (size_t i = 0; i < ratchetNoteCount_; ++i) {
                const ArpEvent noteOn{
                    .type = ArpEvent::Type::NoteOn,
                    .note = ratchetNotes_[i],
                    .velocity = applyDecay(ratchetVelocities_[i]),
                    .sampleOffset = sampleOffset + strumOffsetFor(i),
                    .legato = false,  // Sub-steps after first are never legato
                    .delayStep = stepDelayStep_,
                    .step = stepNumber_,
                    .gateSamples = gateSamples,
                    .onsetRest = stepOnsetRest_};
                if (!emitOrDefer(noteOn, position, outputEvents, eventCount, maxEvents)) break;
            }
            // Update currentArpNotes_ tracking
            for (size_t i = 0; i < ratchetNoteCount_ && i < 32; ++i) {
                currentArpNotes_[i] = ratchetNotes_[i];
            }
            currentArpNoteCount_ = ratchetNoteCount_ < 32 ? ratchetNoteCount_ : 32;
        } else {
            // Single note mode
            if (eventCount < maxEvents) {
                outputEvents[eventCount++] = ArpEvent{
                    .type = ArpEvent::Type::NoteOn,
                    .note = ratchetNote_,
                    .velocity = applyDecay(ratchetVelocity_),
                    .sampleOffset = sampleOffset,
                    .legato = false,  // Sub-steps after first are never legato
                    .delayStep = stepDelayStep_,
                    .step = stepNumber_,
                    .gateSamples = gateSamples,
                    .onsetRest = stepOnsetRest_};
            }
            currentArpNotes_[0] = ratchetNote_;
            currentArpNoteCount_ = 1;
        }

        // (3) Schedule pending noteOff using per-sub-step gate duration
        // 078-ratchet-swing: use ratchetGateDurations_[ratchetSubStepIndex_]
        if (!suppressGateNoteOff) {
            if (ratchetNoteCount_ > 1) {
                // v1.5: Apply strum offset to each chord note's gate duration
                for (size_t i = 0; i < ratchetNoteCount_; ++i) {
                    const size_t strumOff = static_cast<size_t>(strumOffsetFor(i));
                    addPendingNoteOff(ratchetNotes_[i], subGate + strumOff,
                                       outputEvents, eventCount, maxEvents);
                }
            } else {
                addPendingNoteOff(ratchetNote_, subGate,
                                   outputEvents, eventCount, maxEvents);
            }
        }

        // (4) Decrement remaining count and reset counter
        --ratchetSubStepsRemaining_;
        ratchetSubStepCounter_ = 0;

        // Update last-sub-step flag for next sub-step
        ratchetIsLastSubStep_ = (ratchetSubStepsRemaining_ == 1);
    }

void ArpeggiatorCore::fireStep([[maybe_unused]] const BlockContext& ctx,
                          int32_t sampleOffset,
                          std::span<ArpEvent> outputEvents,
                          size_t& eventCount,
                          size_t maxEvents,
                          [[maybe_unused]] size_t samplesProcessed,
                          [[maybe_unused]] size_t blockSize) noexcept {
        // Ratchet hits the last step still had (a rate or tempo change shortened it) end with it; the ratchet branch
        // arms this step's own (GRA-063).
        ratchetSubStepsRemaining_ = 0;

        // Spec 142 T030b/T030c: in Sequencer mode the source pitch comes from
        // lane 9 (seqNoteLane_), bypassing ArpMode/Octave/Markov/etc. The
        // selector_ is NOT consulted at all — it would mutate internal state
        // that is irrelevant to Seq mode. Transposition root + base velocity
        // are read from heldNotes_ (single source of truth across both modes).
        const bool seqMode = (sourceMode_ == SourceMode::Sequencer);
        bool seqRestStep = false;
        ArpNoteResult result;
        if (seqMode) {
            const size_t seqStep = seqNoteLane_.currentStep();
            const uint8_t programmedPitch = seqNoteLane_.currentValue();
            seqRestStep = (seqStep < 32) && (seqRestFlags_[seqStep].load(
                std::memory_order_relaxed) != 0);

            auto held = heldNotes_.byInsertOrder();
            int heldRoot = 60;     // FR-018: default = no transposition
            uint8_t baseVel = 100; // FR-025a: default base velocity
            if (!held.empty()) {
                heldRoot = static_cast<int>(held.back().note);
                baseVel = held.back().velocity;
            }
            // T030c: transposition formula uses heldRoot-60. Output scale
            // quantize and pitch lane / kArpTranspose are stacked downstream.
            //
            // Note (spec 142 Phase 3 compliance): this clamp runs BEFORE the
            // pitch lane and global kArpTranspose stages, each of which
            // applies its own [0,127] clamp on the final emitted pitch. The
            // per-stage clamping mirrors Live mode's behavior (the pitch lane
            // and global transpose clamp independently in Live too) and is
            // acceptable per FR-024 ("clamped per existing Gradus output-clamp
            // behavior — consistent with how the pitch lane behaves in Live
            // mode today"). FR-024 only mandates that the final emitted pitch
            // be in range, which the downstream stages guarantee.
            int transposed = std::clamp(
                static_cast<int>(programmedPitch) + (heldRoot - 60), 0, 127);
            result.notes[0] = static_cast<uint8_t>(transposed);
            result.velocities[0] = baseVel;
            result.count = 1;  // always emit one — rest is handled below via
                               // the modifier-rest path so all lanes advance.
        } else {
            // Live mode: original behavior — advance the selector against held notes.
            result = selector_.advance(heldNotes_);
        }

        if (result.count > 0) {
            // v1.5 Part 3: Step Pinning — if the current pitch-lane step is
            // pinned, override the arp-pattern note(s) with the global pin note.
            // Indexed by the pitch lane's current step (pitch lane is the natural
            // "pattern position" for pitch overrides).
            // FR-022: pin note is inert in Sequencer mode — pattern owns ordering.
            const size_t pitchStepIdx = pitchLane_.currentStep();
            const bool isPinnedStep = (pitchStepIdx < 32 && pinFlags_[pitchStepIdx])
                                       && !seqMode;
            if (isPinnedStep) {
                // Collapse to a single pinned note (chord expansion disabled for pinned steps)
                result.notes[0] = pinNote_;
                result.count = 1;
            }

            // The MIDI Delay lane step this step's notes (and their ratchet sub-steps) are echoed with, read before the
            // lane advances below; the echo stage reads it from each NoteOn (ArpEvent::delayStep)
            stepDelayStep_ = static_cast<uint8_t>(midiDelayLane_.currentStep());
            ++stepNumber_;
            stepOnsetRest_ = stepClock_.edgeRest();

            // 077-spice-dice-humanize: capture overlay indices BEFORE lane advances (FR-010)
            const size_t velStep = velocityLane_.currentStep();
            const size_t gateStep = gateLane_.currentStep();
            const size_t ratchetStep = ratchetLane_.currentStep();
            const size_t condStep = conditionLane_.currentStep();

            // Every lane's own step, for a skip highlight (R-069); setLaneSpeed() lane order
            const std::array<uint8_t, 8> firedLaneSteps{
                static_cast<uint8_t>(velStep), static_cast<uint8_t>(gateStep),
                static_cast<uint8_t>(pitchStepIdx),
                static_cast<uint8_t>(modifierLane_.currentStep()),
                static_cast<uint8_t>(ratchetStep), static_cast<uint8_t>(condStep),
                static_cast<uint8_t>(chordLane_.currentStep()),
                static_cast<uint8_t>(inversionLane_.currentStep())};
            // The same for the playheads, with the MIDI Delay lane and the lane that only Sequencer mode plays (GRA-053)
            std::copy(firedLaneSteps.begin(), firedLaneSteps.end(), firedLaneSteps_.begin());
            firedLaneSteps_[8] = stepDelayStep_;
            if (seqMode) firedLaneSteps_[9] = static_cast<uint8_t>(seqNoteLane_.currentStep());

            // Read current lane values BEFORE speed-based advancement
            float velScale = velocityLane_.currentValue();
            float gateScale = gateLane_.currentValue();
            int8_t pitchOffset = pitchLane_.currentValue();
            uint8_t modifierFlags = modifierLane_.currentValue();
            uint8_t ratchetCount = std::max(uint8_t{1}, ratchetLane_.currentValue());
            uint8_t condValue = conditionLane_.currentValue();
            uint8_t chordTypeVal = chordLane_.currentValue();
            uint8_t inversionVal = inversionLane_.currentValue();

            // Advance lanes using per-lane speed accumulators with per-lane swing
            // v1.5: Per-lane swing skews the advance threshold — even advances
            // take (1+swing) ticks, odd advances take (1-swing) ticks, in whole
            // arp steps (laneAdvanceThreshold).
            // v1.5 Part 2: Length Jitter re-rolls pattern length on wrap.
            // Returns whether the lane wrapped.
            auto advanceLaneBySpeed = [this](auto& lane, size_t laneIdx) {
                bool wrapped = false;
                float& accum = laneAccumulators_[laneIdx];

                // Apply speed curve modulation: curve offsets the center speed.
                // Depth is written from the message thread, so load it once and
                // use that snapshot for both the gate and the offset -- two
                // separate loads could straddle a write and disagree.
                const float curveDepth =
                    laneSpeedCurveDepths_[laneIdx].load(std::memory_order_relaxed);
                const bool curved =
                    laneSpeedCurveEnabled_[laneIdx].load(std::memory_order_relaxed) && curveDepth > 0.0f;
                // Times the mean, so that one loop takes length / speed arp steps (GRA-031)
                const float centerSpeed =
                    laneSpeedMultipliers_[laneIdx] * (curved ? laneCurveMean(laneIdx, lane.length(), curveDepth) : 1.0f);
                const auto speedHere = [&]() noexcept {
                    if (!curved) return centerSpeed;
                    // No limits here: they would move the mean at the slowest and fastest lane speeds (GRA-U07). The
                    // factor is never below 0.1, so the speed stays above 0.
                    return centerSpeed * laneCurveFactor(laneIdx, lane.currentStep(), lane.length(), curveDepth);
                };
                float speed = speedHere();

                const float swing = laneSwingAmounts_[laneIdx];
                uint8_t& counter = laneSwingCounters_[laneIdx];

                accum += speed;
                // Swing lengthens even-numbered sub-steps and shortens odd ones.
                float threshold = laneAdvanceThreshold(speed, swing, counter);

                while (accum + kLaneAdvanceTolerance >= threshold) {
                    accum = std::max(0.0f, accum - threshold);

                    // v1.5: Per-lane length jitter — skip this advance if pending skips
                    int8_t& pendingSkips = lanePendingSkips_[laneIdx];
                    if (pendingSkips > 0) {
                        --pendingSkips;
                    } else {
                        const size_t prevStep = lane.currentStep();
                        // A shortened cycle goes back to step 0 that many steps before its end, so every cycle plays
                        // its downbeat (GRA-064); it keeps at least one step.
                        const bool endsEarly =
                            pendingSkips < 0 && prevStep + 1 + static_cast<size_t>(-pendingSkips) >= lane.length();
                        if (endsEarly) {
                            // Count the dropped steps too, so the per-lane swing
                            // phase stays aligned with the step position.
                            counter = static_cast<uint8_t>(counter + (lane.length() - 1 - prevStep));
                            lane.reset();
                            pendingSkips = 0;
                        } else {
                            lane.advance();
                        }
                        wrapped = wrapped || endsEarly || lane.currentStep() <= prevStep;

                        // On a wrap the jitter draws the length of the cycle that starts now
                        const int laneJitter = laneLengthJitters_[laneIdx];
                        if (laneJitter > 0 && (endsEarly || lane.currentStep() < prevStep)) {
                            uint32_t& s = lengthJitterRng_;
                            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
                            const int range = 2 * laneJitter + 1;
                            const int jitter =
                                static_cast<int>(s % static_cast<uint32_t>(range))
                                - laneJitter;
                            // Negative: hold step 0 that much longer. Positive: end early.
                            pendingSkips = static_cast<int8_t>(-jitter);
                        }
                    }

                    ++counter;
                    if (curved) {
                        // The rest of this arp step runs at the speed of the lane step it has reached
                        const float reached = speedHere();
                        accum *= reached / speed;
                        speed = reached;
                    }
                    threshold = laneAdvanceThreshold(speed, swing, counter);
                }
                return wrapped;
            };
            advanceLaneBySpeed(velocityLane_,  0);
            advanceLaneBySpeed(gateLane_,      1);
            advanceLaneBySpeed(pitchLane_,     2);
            advanceLaneBySpeed(modifierLane_,  3);
            advanceLaneBySpeed(ratchetLane_,   4);
            const bool conditionLaneWrapped = advanceLaneBySpeed(conditionLane_, 5);
            advanceLaneBySpeed(chordLane_,     6);
            advanceLaneBySpeed(inversionLane_, 7);
            advanceLaneBySpeed(midiDelayLane_, 8);
            // Spec 142 T030a: lane 9 (Sequencer Note) advances ONLY in Seq mode.
            // In Live mode the lane is fully inert — neither advances nor emits,
            // preserving byte-identical Live MIDI (SC-004, SC-004b).
            if (sourceMode_ == SourceMode::Sequencer) {
                advanceLaneBySpeed(seqNoteLane_, 9);
            }

            // 077-spice-dice-humanize: apply Spice blend (FR-008, FR-009)
            if (spice_ > 0.0f) {
                // Velocity: linear interpolation (FR-009)
                velScale = velScale + (velocityOverlay_[velStep] - velScale) * spice_;
                // Gate: linear interpolation
                gateScale = gateScale + (gateOverlay_[gateStep] - gateScale) * spice_;
                // Ratchet: lerp + round to integer (FR-008)
                float ratchetBlend = static_cast<float>(ratchetCount)
                    + (static_cast<float>(ratchetOverlay_[ratchetStep])
                       - static_cast<float>(ratchetCount)) * spice_;
                ratchetCount = static_cast<uint8_t>(
                    std::clamp(static_cast<int>(std::round(ratchetBlend)), 1, 4));
                // Condition: threshold blend (FR-008)
                if (spice_ >= 0.5f) {
                    condValue = conditionOverlay_[condStep];
                }
            }

            // 076-conditional-trigs: detect loop count wrap (FR-011)
            // conditionLaneWrapped: the advance above completed a cycle of the lane (RUI-030: below speed 1 the
            // lane stands on step 0 for several steps, above it a wrap can jump over step 0).
            // For length 1, this fires on every step at speed 1 (correct per FR-018).
            // The actual loopCount_ increment is deferred to AFTER condition evaluation
            // so that the current step evaluates against the pre-increment loopCount_.
            // This ensures First (loopCount_ == 0) fires on the very first step.

            // --- 075-euclidean-timing: Euclidean gating check (FR-011, FR-012) ---
            // Evaluated AFTER all lane advances but BEFORE modifier evaluation.
            // All lanes above advance unconditionally on every step tick,
            // including Euclidean rest steps (FR-004, FR-011).
            // Spec 142 FR-022: Euclidean is inert in Sequencer mode (the
            // pattern owns hit timing; Euclidean gating would silence steps).
            if (euclideanEnabled_ && !seqMode) {
                bool isHitStep = EuclideanPattern::isHit(
                    euclideanPattern_,
                    static_cast<int>(euclideanPosition_),
                    euclideanSteps_);

                // Advance position unconditionally (FR-012)
                euclideanPosition_ = (euclideanPosition_ + 1)
                    % static_cast<size_t>(euclideanSteps_);

                if (!isHitStep) {
                    // Euclidean rest path (FR-004, FR-006, FR-007):
                    // Cancel pending noteOffs to prevent double emission
                    cancelPendingNoteOffsForCurrentNotes();

                    // Emit noteOff for all currently sounding notes
                    for (size_t i = 0; i < currentArpNoteCount_ && eventCount < maxEvents; ++i) {
                        (void)releaseArpNote(currentArpNotes_[i], sampleOffset, samplesProcessed, outputEvents, eventCount, maxEvents);
                    }
                    currentArpNoteCount_ = 0;

                    // Break any active tie chain (FR-007)
                    tieActive_ = false;

                    // Advance the swing counter to the next step; the running step keeps its own
                    // duration (R-199)
                    ++swingStepCounter_;

                    // 076-conditional-trigs: deferred loopCount_ increment (FR-011)
                    // Must happen even on Euclidean rest (condition not evaluated but
                    // loop counter still tracks lane cycles).
                    if (conditionLaneWrapped) {
                        ++loopCount_;
                    }
                    // 077-spice-dice-humanize: consume humanize PRNG on skipped step (FR-023)
                    (void)humanizeRng_.nextFloat();  // timing (discarded)
                    (void)humanizeRng_.nextFloat();  // velocity (discarded)
                    (void)humanizeRng_.nextFloat();  // gate (discarded)

                    // 081-interaction-polish: emit kSkip event (FR-007, FR-008)
                    if (eventCount < maxEvents) {
                        outputEvents[eventCount++] = ArpEvent{
                            .type = ArpEvent::Type::kSkip,
                            .note = static_cast<uint8_t>(velStep), .velocity = 0, .sampleOffset = sampleOffset};
                        lastSkipLaneSteps_ = firedLaneSteps;
                    }
                    return;
                }
            }

            // --- 076-conditional-trigs: Condition evaluation (FR-012, FR-014) ---
            // Evaluated AFTER Euclidean gating but BEFORE modifier evaluation.
            // If condition fails, treat as rest (identical to Euclidean rest path).
            if (!evaluateCondition(condValue)) {
                // Condition-fail rest path: identical to Euclidean rest path
                cancelPendingNoteOffsForCurrentNotes();

                // Emit noteOff for all currently sounding notes
                for (size_t i = 0; i < currentArpNoteCount_ && eventCount < maxEvents; ++i) {
                    (void)releaseArpNote(currentArpNotes_[i], sampleOffset, samplesProcessed, outputEvents, eventCount, maxEvents);
                }
                currentArpNoteCount_ = 0;

                // Break any active tie chain (FR-029)
                tieActive_ = false;

                // Advance the swing counter to the next step; the running step keeps its own
                // duration (R-199)
                ++swingStepCounter_;

                // 076-conditional-trigs: deferred loopCount_ increment (FR-011)
                if (conditionLaneWrapped) {
                    ++loopCount_;
                }
                // 077-spice-dice-humanize: consume humanize PRNG on skipped step (FR-023)
                (void)humanizeRng_.nextFloat();  // timing (discarded)
                (void)humanizeRng_.nextFloat();  // velocity (discarded)
                (void)humanizeRng_.nextFloat();  // gate (discarded)

                // 081-interaction-polish: emit kSkip event (FR-007, FR-008)
                if (eventCount < maxEvents) {
                    outputEvents[eventCount++] = ArpEvent{
                        .type = ArpEvent::Type::kSkip,
                        .note = static_cast<uint8_t>(velStep), .velocity = 0, .sampleOffset = sampleOffset};
                    lastSkipLaneSteps_ = firedLaneSteps;
                }
                return;
            }

            // 076-conditional-trigs: deferred loopCount_ increment (FR-011)
            // Condition passed -- increment loop count if the lane wrapped this step.
            if (conditionLaneWrapped) {
                ++loopCount_;
            }

            // --- Modifier evaluation (073-per-step-mods) ---
            // Priority: Rest > Tie > Slide > Accent
            // Spec 142 (T030b): a Sequencer-mode rest step is treated as a
            // modifier rest — the noteOn is suppressed, any sounding note
            // emits its noteOff, and the playhead continues to advance for
            // all lanes (FR-019, SC-008).

            // Rest: kStepActive not set -> suppress noteOn, emit noteOff for previous
            if (seqRestStep || !(modifierFlags & kStepActive)) {
                // Cancel pending noteOffs first to prevent double NoteOff emission
                // (emitDuePendingNoteOffs would otherwise re-emit for these notes)
                cancelPendingNoteOffsForCurrentNotes();

                // Emit noteOff for all currently sounding notes
                for (size_t i = 0; i < currentArpNoteCount_ && eventCount < maxEvents; ++i) {
                    (void)releaseArpNote(currentArpNotes_[i], sampleOffset, samplesProcessed, outputEvents, eventCount, maxEvents);
                }
                currentArpNoteCount_ = 0;
                tieActive_ = false;

                // Advance the swing counter to the next step; the running step keeps its own
                // duration (R-199)
                ++swingStepCounter_;
                // 077-spice-dice-humanize: consume humanize PRNG on skipped step (FR-023)
                (void)humanizeRng_.nextFloat();  // timing (discarded)
                (void)humanizeRng_.nextFloat();  // velocity (discarded)
                (void)humanizeRng_.nextFloat();  // gate (discarded)

                // 081-interaction-polish: emit kSkip event (FR-007, FR-008)
                if (eventCount < maxEvents) {
                    outputEvents[eventCount++] = ArpEvent{
                        .type = ArpEvent::Type::kSkip,
                        .note = static_cast<uint8_t>(velStep), .velocity = 0, .sampleOffset = sampleOffset};
                    lastSkipLaneSteps_ = firedLaneSteps;
                }
                return;
            }

            // Tie: kStepTie set -> sustain previous notes, no new noteOn (FR-011)
            if (modifierFlags & kStepTie) {
                if (currentArpNoteCount_ > 0) {
                    // Cancel pending noteOffs: tie overrides gate (FR-012)
                    cancelPendingNoteOffsForCurrentNotes();
                    tieActive_ = true;

                    // Advance the swing counter to the next step; the running step keeps its own
                    // duration (R-199)
                    ++swingStepCounter_;
                    // 077-spice-dice-humanize: consume humanize PRNG on skipped step (FR-023, FR-024)
                    (void)humanizeRng_.nextFloat();  // timing (discarded)
                    (void)humanizeRng_.nextFloat();  // velocity (discarded)
                    (void)humanizeRng_.nextFloat();  // gate (discarded)
                    return;
                }
                // No preceding note -> behaves as rest (FR-013)
                tieActive_ = false;
                ++swingStepCounter_;
                // 077-spice-dice-humanize: consume humanize PRNG on skipped step (FR-023, FR-024)
                (void)humanizeRng_.nextFloat();  // timing (discarded)
                (void)humanizeRng_.nextFloat();  // velocity (discarded)
                (void)humanizeRng_.nextFloat();  // gate (discarded)
                return;
            }

            // Active step (not Rest, not Tie): end any tie chain (FR-014)
            // If ending a tie chain, emit noteOffs for tie-sustained notes
            // before normal note emission (their pending noteOffs were cancelled).
            if (tieActive_) {
                for (size_t i = 0; i < currentArpNoteCount_ && eventCount < maxEvents; ++i) {
                    (void)releaseArpNote(currentArpNotes_[i], sampleOffset, samplesProcessed, outputEvents, eventCount, maxEvents);
                }
                currentArpNoteCount_ = 0;
            }
            tieActive_ = false;
            // A retrigger came before the Tie or Slide step that notes are held for: they end here, as a tie chain
            // does. A Slide step slides from them (RUI-028).
            if (std::exchange(releaseHeldNotes_, false) && (modifierFlags & kStepSlide) == 0) {
                releaseNotesWithoutGate(sampleOffset, samplesProcessed, outputEvents, eventCount, maxEvents);
            }

            // Slide evaluation (FR-015, FR-016, FR-017)
            // Determine if this is a slide step with a preceding sounding note
            bool isSlide = (modifierFlags & kStepSlide) != 0 && currentArpNoteCount_ > 0;

            // Apply velocity scaling to all notes in this step (FR-011)
            for (size_t i = 0; i < result.count; ++i) {
                int scaledVel = static_cast<int>(
                    std::round(result.velocities[i] * velScale));
                result.velocities[i] = static_cast<uint8_t>(
                    std::clamp(scaledVel, 1, 127));
            }

            // v1.5: Apply velocity curve (after lane scaling, before accent)
            if (velocityCurveAmount_ > 0.0f && velocityCurveType_ != 0) {
                for (size_t i = 0; i < result.count; ++i) {
                    float normalized = static_cast<float>(result.velocities[i]) / 127.0f;
                    float curved = applyVelocityCurve(normalized);
                    // Blend linear and curved by amount
                    float blended = normalized + (curved - normalized) * velocityCurveAmount_;
                    result.velocities[i] = static_cast<uint8_t>(
                        std::clamp(static_cast<int>(std::round(blended * 127.0f)), 1, 127));
                }
            }

            // 074-ratcheting (FR-020): Capture pre-accent velocities for
            // subsequent sub-steps. Accent applies to first sub-step only;
            // remaining sub-steps use these un-accented velocities.
            std::array<uint8_t, 32> preAccentVelocities{};
            for (size_t i = 0; i < result.count && i < 32; ++i) {
                preAccentVelocities[i] = result.velocities[i];
            }

            // Accent: boost velocity after lane scaling (FR-019, FR-020)
            // Accent applies to any step that emits a noteOn (Active and Slide).
            // Rest and Tie return early above, so this code only runs for note-emitting steps.
            if ((modifierFlags & kStepAccent) && accentVelocity_ > 0) {
                for (size_t i = 0; i < result.count; ++i) {
                    int boosted = static_cast<int>(result.velocities[i]) + accentVelocity_;
                    result.velocities[i] = static_cast<uint8_t>(
                        std::clamp(boosted, 1, 127));
                }
            }

            // =================================================================
            // arp-chord-lane: Chord expansion
            // =================================================================
            // Expand single-note result to chord BEFORE pitch offset.
            // Skipped when ArpMode is Chord (already playing all held notes), which Sequencer mode ignores (GRA-037).
            // Skipped when chord type is None (default single-note behavior).
            // Skipped on a pinned step, which plays the pin note alone (GRA-029).
            auto chordType = static_cast<ChordType>(
                std::clamp(static_cast<int>(chordTypeVal), 0,
                           static_cast<int>(ChordType::kCount) - 1));
            auto invType = static_cast<InversionType>(
                std::clamp(static_cast<int>(inversionVal), 0,
                           static_cast<int>(InversionType::kCount) - 1));

            if (chordType != ChordType::None &&
                (seqMode || arpMode_ != ArpMode::Chord) &&
                !isPinnedStep &&
                result.count == 1) {
                // Generate chord from the single base note
                ChordResult chord = generateChordNotes(
                    result.notes[0], chordType, scaleHarmonizer_);
                applyInversion(chord, invType);
                applyVoicing(chord, voicingMode_,
                    static_cast<uint32_t>(sampleCounter_ ^ swingStepCounter_));
                // The strum runs by index, so from low to high: a voicing moves notes past each other (GRA-035)
                std::sort(chord.notes.begin(),
                          chord.notes.begin() + static_cast<std::ptrdiff_t>(std::min(chord.count, chord.notes.size())));

                // Expand result to contain all chord notes
                // Use same velocity for all chord tones
                uint8_t baseVelocity = result.velocities[0];
                for (size_t ci = 0; ci < chord.count && ci < 32; ++ci) {
                    result.notes[ci] = chord.notes[ci];
                    result.velocities[ci] = baseVelocity;
                    preAccentVelocities[ci] = preAccentVelocities[0];  // the ratchet hits' velocity (GRA-006)
                }
                result.count = chord.count < 32 ? chord.count : 32;
            }

            // Apply pitch offset to all notes in this step (FR-005, FR-006, FR-008, 084-arp-scale-mode)
            // v1.5: Skipped for pinned steps (pinned note bypasses pitch processing)
            if (!isPinnedStep) {
                for (size_t i = 0; i < result.count; ++i) {
                    if (scaleHarmonizer_.getScale() != ScaleType::Chromatic && pitchOffset != 0) {
                        // Scale mode: interpret pitchOffset as scale degrees
                        auto interval = scaleHarmonizer_.calculate(
                            static_cast<int>(result.notes[i]),
                            static_cast<int>(pitchOffset));
                        result.notes[i] = static_cast<uint8_t>(
                            std::clamp(interval.targetNote, 0, 127));
                    } else {
                        // Chromatic mode or zero offset: direct semitone addition
                        int offsetNote = static_cast<int>(result.notes[i]) +
                                         static_cast<int>(pitchOffset);
                        result.notes[i] = static_cast<uint8_t>(
                            std::clamp(offsetNote, 0, 127));
                    }
                }
            }

            // v1.5: Apply global Transpose. Semantics match the existing pitch
            // lane (spec 084-arp-scale-mode): in Chromatic mode the value is
            // treated as semitones; in scale mode it's treated as scale degrees
            // ("steps") so the result always stays diatonic. The spec example
            // "+2 in C major = C→D→E" confirms scale-degree semantics when a
            // scale is active (C + 2 degrees = E).
            // v1.5: Transpose skipped for pinned steps
            if (transpose_ != 0 && !isPinnedStep) {
                for (size_t i = 0; i < result.count; ++i) {
                    if (scaleHarmonizer_.getScale() != ScaleType::Chromatic) {
                        auto interval = scaleHarmonizer_.calculate(
                            static_cast<int>(result.notes[i]),
                            transpose_);
                        result.notes[i] = static_cast<uint8_t>(
                            std::clamp(interval.targetNote, 0, 127));
                    } else {
                        // Chromatic mode: direct semitone addition
                        int tn = static_cast<int>(result.notes[i]) + transpose_;
                        result.notes[i] = static_cast<uint8_t>(std::clamp(tn, 0, 127));
                    }
                }
            }

            // v1.5 Part 3: Apply Note Range Mapping (after all pitch processing)
            // Mode 0=Wrap, 1=Clamp, 2=Skip (drop notes that fall outside).
            // Pinned steps bypass range mapping — the pin note is the user's
            // explicit target and should not be folded/clamped.
            // Spec 142 FR-022: Range Mapping is inert in Sequencer mode — the
            // pattern is the source, not held-input mapping.
            bool folded = false;
            if (!isPinnedStep && !seqMode && (rangeLow_ > 0 || rangeHigh_ < 127)) {
                const int lo = std::min(rangeLow_, rangeHigh_);
                const int hi = std::max(rangeLow_, rangeHigh_);
                // The range limit next to an out-of-range note, moved into the range to the first scale note (GRA-030);
                // without a scale, or with none of its notes in the range, the limit itself.
                const auto clampToRange = [&](int note) noexcept {
                    const int limit = std::clamp(note, lo, hi);
                    if (scaleHarmonizer_.getScale() == ScaleType::Chromatic) return limit;
                    const int inward = (note > hi) ? -1 : 1;
                    for (int n = limit; n >= lo && n <= hi; n += inward) {
                        if (scaleHarmonizer_.getScaleDegree(n) >= 0) return n;
                    }
                    return limit;
                };
                size_t writeIdx = 0;
                for (size_t i = 0; i < result.count; ++i) {
                    int note = static_cast<int>(result.notes[i]);
                    bool keep = true;
                    if (note < lo || note > hi) {
                        switch (rangeMode_) {
                            case 0: { // Wrap: by octaves, which keeps the pitch class (GRA-011)
                                folded = true;
                                const int original = note;
                                while (note > hi) note -= 12;
                                while (note < lo) note += 12;
                                // A range narrower than an octave that does not contain the pitch class
                                if (note > hi) note = clampToRange(original);
                                break;
                            }
                            case 1: // Clamp
                                note = clampToRange(note);
                                break;
                            case 2: // Skip
                                keep = false;
                                break;
                            default:
                                // Unknown mode: leave the note as-is rather than
                                // silently dropping or relocating it.
                                break;
                        }
                    }
                    if (keep) {
                        result.notes[writeIdx] = static_cast<uint8_t>(note);
                        if (writeIdx != i) {
                            result.velocities[writeIdx] = result.velocities[i];
                            preAccentVelocities[writeIdx] = preAccentVelocities[i];
                        }
                        ++writeIdx;
                    }
                }
                result.count = writeIdx;

                // Skip dropped every note: the step is a rest, on the modifier rest's path (GRA-007)
                if (result.count == 0) {
                    cancelPendingNoteOffsForCurrentNotes();
                    for (size_t i = 0; i < currentArpNoteCount_ && eventCount < maxEvents; ++i) {
                        (void)releaseArpNote(currentArpNotes_[i], sampleOffset, samplesProcessed, outputEvents, eventCount, maxEvents);
                    }
                    currentArpNoteCount_ = 0;
                    tieActive_ = false;
                    ratchetSubStepsRemaining_ = 0;
                    ++swingStepCounter_;
                    (void)humanizeRng_.nextFloat();  // timing (discarded)
                    (void)humanizeRng_.nextFloat();  // velocity (discarded)
                    (void)humanizeRng_.nextFloat();  // gate (discarded)
                    if (eventCount < maxEvents) {
                        outputEvents[eventCount++] = ArpEvent{
                            .type = ArpEvent::Type::kSkip,
                            .note = static_cast<uint8_t>(velStep), .velocity = 0, .sampleOffset = sampleOffset};
                        lastSkipLaneSteps_ = firedLaneSteps;
                    }
                    return;
                }
            }

            // The range and the 0..127 clamps can put several notes on one pitch: strike it once, as loud as the
            // loudest of them (GRA-041)
            if (result.count > 1) {
                size_t kept = 0;
                for (size_t i = 0; i < result.count; ++i) {
                    size_t same = 0;
                    while (same < kept && result.notes[same] != result.notes[i]) ++same;
                    if (same == kept) {
                        result.notes[kept] = result.notes[i];
                        result.velocities[kept] = result.velocities[i];
                        preAccentVelocities[kept] = preAccentVelocities[i];
                        ++kept;
                    } else {
                        result.velocities[same] = std::max(result.velocities[same], result.velocities[i]);
                        preAccentVelocities[same] = std::max(preAccentVelocities[same], preAccentVelocities[i]);
                    }
                }
                result.count = kept;
            }

            // The strum runs by index, so from low to high: Wrap moves notes past each other (GRA-U04)
            if (folded) {
                for (size_t i = 1; i < result.count; ++i) {
                    for (size_t j = i; j > 0 && result.notes[j - 1] > result.notes[j]; --j) {
                        std::swap(result.notes[j - 1], result.notes[j]);
                        std::swap(result.velocities[j - 1], result.velocities[j]);
                        std::swap(preAccentVelocities[j - 1], preAccentVelocities[j]);
                    }
                }
            }

            // 077-spice-dice-humanize: Humanize offsets (FR-014, FR-022 steps 11-14)
            // Always consume 3 PRNG values for deterministic advancement (FR-018)
            const float timingRand = nextHumanizeTiming(humanizeRng_.nextFloat());  // [-1, 1]
            const float velocityRand = humanizeRng_.nextFloat();  // [-1, 1]
            const float gateRand = humanizeRng_.nextFloat();      // [-1, 1]

            // Compute humanized gate offset ratio (FR-017, FR-021)
            float gateOffsetRatio = gateRand * 0.10f * humanize_;

            // The time a strike of this step has to itself: the step, or the shortest sub-step of a ratchet
            size_t strikeDuration = currentStepDuration_;
            if (ratchetCount > 1) {
                // 078-ratchet-swing: compute per-sub-step durations with swing
                computeSwungSubStepDurations(currentStepDuration_, ratchetCount,
                                             gateScale, gateOffsetRatio);
                for (size_t i = 0; i < ratchetCount && i < ratchetSubStepDurations_.size(); ++i) {
                    strikeDuration = std::min(strikeDuration, ratchetSubStepDurations_[i]);
                }
            }

            // Compute humanized timing offset (FR-015)
            const int32_t maxTimingOffsetSamples =
                static_cast<int32_t>(sampleRate_ * 0.020f);  // 20ms
            int32_t timingOffsetSamples =
                static_cast<int32_t>(timingRand * static_cast<float>(maxTimingOffsetSamples) * humanize_);
            // R11 (a): an early offset is clamped at the step (no look-ahead, no latency); a late one is exact and
            // may fall past the call end, where the deferred queue carries it (BR-071). At most half of the strike's own
            // time, so a note never sounds after the next one (GRA-039, GRA-077)
            const int32_t humanizeDelay =
                std::clamp(timingOffsetSamples, int32_t{0}, static_cast<int32_t>(strikeDuration / 2));
            const int32_t humanizedSampleOffset = sampleOffset + humanizeDelay;

            // Compute humanized velocity offset (FR-016)
            int velocityOffset = static_cast<int>(velocityRand * 15.0f * humanize_);
            // Apply to all notes in result (after accent)
            for (size_t i = 0; i < result.count; ++i) {
                int humanizedVel = static_cast<int>(result.velocities[i]) + velocityOffset;
                result.velocities[i] = static_cast<uint8_t>(std::clamp(humanizedVel, 1, 127));
            }

            // Calculate gate duration with lane multiplier (FR-014)
            size_t gateDuration = calculateGateDuration(gateScale);
            // Apply humanize gate offset (FR-017)
            {
                int32_t humanizedGateDuration = static_cast<int32_t>(gateDuration)
                    + static_cast<int32_t>(static_cast<float>(gateDuration) * gateOffsetRatio);
                gateDuration = static_cast<size_t>(std::max(int32_t{1}, humanizedGateDuration));
            }

            // GMF-009: gate length is measured from the note's ACTUAL onset.
            // addPendingNoteOff counts down from samplesProcessed -- the
            // un-humanized step position -- so without this delta every
            // positively-humanized note was cut short by exactly the humanize
            // offset, and once that offset exceeded the gate the release
            // scheduled BEFORE its own NoteOn: an orphan NoteOff, followed by a
            // note left with no scheduled release at all. Combined in int64 so a
            // negative delta cannot underflow the size_t, with a 1-sample floor.
            const auto scheduleGate = [&](uint8_t note, size_t base, size_t strumOff) {
                const int64_t total = static_cast<int64_t>(base)
                                    + static_cast<int64_t>(strumOff)
                                    + static_cast<int64_t>(humanizedSampleOffset)
                                    - static_cast<int64_t>(sampleOffset);
                addPendingNoteOff(note,
                                  total < 1 ? size_t{1} : static_cast<size_t>(total),
                                  outputEvents, eventCount, maxEvents);
            };

            // Peek at next modifier step: if the next step is a Tie or Slide step,
            // skip scheduling gate-based noteOffs so the notes sustain into
            // the next step (FR-012: Tie overrides gate; FR-015: Slide suppresses
            // previous noteOff to keep currentArpNoteCount_ > 0 for legato).
            uint8_t nextModFlags = modifierLane_.getStep(modifierLane_.currentStep());
            bool nextStepIsTie = (nextModFlags & kStepActive) != 0 &&
                                 (nextModFlags & kStepTie) != 0;
            bool nextStepIsSlide = (nextModFlags & kStepActive) != 0 &&
                                   (nextModFlags & kStepSlide) != 0;
            bool suppressGateNoteOff = nextStepIsTie || nextStepIsSlide;
            const int32_t gateSamples = gateSamplesOf(suppressGateNoteOff
                ? heldLength(currentStepDuration_ - static_cast<size_t>(humanizeDelay)) : gateDuration);

            // setSlideReleasesPrevious: the notes a Slide step slides from. A pitch this step strikes again is released
            // before the new NoteOns (after them its NoteOff would end the new note), every other one after them, so a
            // mono synth sees an overlapping legato change (GRA-001). With strum that is at the last new NoteOn, but
            // inside this step: the next one may strike the old pitch again.
            const std::array<uint8_t, 32> slidFromNotes = currentArpNotes_;
            const size_t slidFromCount = (isSlide && slideReleasesPrevious_) ? currentArpNoteCount_ : 0;
            const auto releaseSlidFromNotes = [&](bool struckAgain) noexcept {
                const uint8_t* const newNotes = result.notes.data();
                const uint8_t* const newEnd = newNotes + result.count;
                int32_t releaseOffset = humanizedSampleOffset;
                if (!struckAgain && result.count > 1) {  // the strum offsets are this chord's only then
                    for (size_t i = 0; i < result.count; ++i) {
                        releaseOffset = std::max(releaseOffset, humanizedSampleOffset + strumOffsetFor(i));
                    }
                    const int32_t stepEnd = sampleOffset + static_cast<int32_t>(currentStepDuration_) - 1;
                    releaseOffset = std::max(std::min(releaseOffset, stepEnd), humanizedSampleOffset);
                }
                for (size_t i = 0; i < slidFromCount; ++i) {
                    const uint8_t old = slidFromNotes[i];
                    if ((std::find(newNotes, newEnd, old) != newEnd) != struckAgain) continue;
                    // An old note whose own strum has not reached it yet does not start in this step.
                    dropUnsoundedNoteOns(old, humanizedSampleOffset, samplesProcessed);
                    if (!needsNoteOff(old, outputEvents.first(eventCount))) continue;
                    if (!emitOrDefer(ArpEvent{.type = ArpEvent::Type::NoteOff, .note = old, .velocity = 0,
                                              .sampleOffset = releaseOffset},
                                     samplesProcessed, outputEvents, eventCount, maxEvents) &&
                        currentArpNoteCount_ < 32) {
                        // The span cap stopped the release: keep the note tracked.
                        currentArpNotes_[currentArpNoteCount_++] = old;
                    }
                }
            };

            if (isSlide && !slideReleasesPrevious_) holdSlideReplacedNotes(humanizedSampleOffset, samplesProcessed);

            // =================================================================
            // 074-ratcheting: Ratchet subdivision (FR-007 through FR-013)
            // =================================================================
            if (ratchetCount > 1) {
                // The sub-steps after the first are timed from the step: a longer first one moves the whole burst by
                // the humanize delay (GRA-039)
                ratchetSubStepDurations_[0] += static_cast<size_t>(humanizeDelay);
                ratchetSubStepIndex_ = 0;
                ratchetTotalSubSteps_ = ratchetCount;

                // Emit first sub-step (sub-step 0) in fireStep.
                // Remaining sub-steps emitted by processBlock SubStep handler.

                // Slide handling for first sub-step (FR-019)
                if (isSlide) {
                    cancelPendingNoteOffsForCurrentNotes();
                    if (slideReleasesPrevious_) {
                        currentArpNoteCount_ = 0;
                        releaseSlidFromNotes(true);
                    }
                }

                // Emit noteOffs for currently sounding notes (replace previous)
                if (!isSlide) {
                    // Drop their scheduled gate NoteOffs first. With gate > 100%
                    // a pending off outlives the step that scheduled it, and
                    // addPendingNoteOff does not dedup, so a leftover would fire
                    // mid-step and cut the note this step re-strikes. Matches the
                    // rest/tie/slide paths, which all cancel before releasing.
                    cancelPendingNoteOffsForCurrentNotes();
                    size_t releasedCount = 0;
                    for (; releasedCount < currentArpNoteCount_ &&
                           releaseArpNote(currentArpNotes_[releasedCount], humanizedSampleOffset, samplesProcessed,
                                          outputEvents, eventCount, maxEvents);
                         ++releasedCount) {
                    }
                    // Keep whatever the span cap stopped us from releasing.
                    retainUnreleasedArpNotes(releasedCount);
                }

                // 077-spice-dice-humanize: Emit first sub-step noteOns at humanized offset (FR-019)
                // v1.5: Precompute strum offsets once per chord for consistent direction
                // A NoteOn past this sample waits in the deferred queue (BR-071, BR-078)
                prepareStrumOffsets(result.count, strikeDuration, humanizeDelay);
                size_t emittedNoteOns = 0;
                for (; emittedNoteOns < result.count; ++emittedNoteOns) {
                    const ArpEvent noteOn{
                        .type = ArpEvent::Type::NoteOn,
                        .note = result.notes[emittedNoteOns],
                        .velocity = result.velocities[emittedNoteOns],
                        .sampleOffset = humanizedSampleOffset + strumOffsetFor(emittedNoteOns),
                        .legato = isSlide,  // legato on first sub-step if Slide
                        .delayStep = stepDelayStep_,
                        .step = stepNumber_,
                        .gateSamples = gateSamplesOf(ratchetGateDurations_[0]),
                        .onsetRest = stepOnsetRest_};
                    if (!emitOrDefer(noteOn, samplesProcessed, outputEvents, eventCount, maxEvents)) break;
                }

                // Track only the notes that actually sounded -- see the chord
                // path: tracking a dropped NoteOn produces a phantom release.
                // Appends, since the release loop above may have left notes.
                for (size_t i = 0; i < emittedNoteOns && currentArpNoteCount_ < 32; ++i) {
                    currentArpNotes_[currentArpNoteCount_++] = result.notes[i];
                }
                releaseSlidFromNotes(false);

                // Store ratchet state for remaining sub-steps (FR-011)
                ratchetSubStepCounter_ = 0;
                ratchetSubStepsRemaining_ = static_cast<uint8_t>(ratchetCount - 1);
                ratchetNoteCount_ = result.count < 32 ? result.count : 32;

                // Store note/velocity for sub-steps (FR-020: pre-accent velocity)
                // result.velocities has accent applied; subsequent sub-steps
                // use preAccentVelocities (velocity lane scaling only, no boost).
                if (result.count == 1) {
                    ratchetNote_ = result.notes[0];
                    ratchetVelocity_ = preAccentVelocities[0];
                }
                for (size_t i = 0; i < ratchetNoteCount_; ++i) {
                    ratchetNotes_[i] = result.notes[i];
                    ratchetVelocities_[i] = preAccentVelocities[i];
                }

                // Determine if next sub-step is the last (for look-ahead)
                ratchetIsLastSubStep_ = (ratchetSubStepsRemaining_ == 1);

                // Schedule gate noteOff for first sub-step (sub-step index 0)
                // First sub-step always schedules gate (look-ahead only on last sub-step)
                // v1.5: Use precomputed strum offsets so each note gets the same gate length
                for (size_t i = 0; i < emittedNoteOns; ++i) {
                    const size_t strumOff = static_cast<size_t>(strumOffsetFor(i));
                    scheduleGate(result.notes[i], ratchetGateDurations_[0], strumOff);
                }
            } else {
                // ratchetCount == 1: normal (Phase 5) note emission path
                ratchetSubStepsRemaining_ = 0;  // Ensure no stale sub-step state (FR-013)
                ratchetSubStepIndex_ = 0;

            if (isSlide) {
                // Slide: suppress previous noteOffs, emit legato noteOns (FR-015)
                cancelPendingNoteOffsForCurrentNotes();
                // Do NOT emit noteOffs for currently sounding notes (releaseSlidFromNotes does, when the plugin asks)
                releaseSlidFromNotes(true);

                if (result.count > 1) {
                    // Chord slide: emit legato noteOns for all new chord notes
                    // v1.5: Precompute strum offsets once per chord
                    prepareStrumOffsets(result.count, strikeDuration, humanizeDelay);
                    for (size_t i = 0; i < result.count; ++i) {
                        const ArpEvent noteOn{
                            .type = ArpEvent::Type::NoteOn,
                            .note = result.notes[i],
                            .velocity = result.velocities[i],
                            .sampleOffset = humanizedSampleOffset + strumOffsetFor(i),
                            .legato = true,  // legato=true
                            .delayStep = stepDelayStep_,
                            .step = stepNumber_,
                            .gateSamples = gateSamples,
                            .onsetRest = stepOnsetRest_};
                        if (!emitOrDefer(noteOn, samplesProcessed, outputEvents, eventCount, maxEvents)) break;
                    }
                    // Track all new chord notes as currently sounding
                    for (size_t i = 0; i < result.count && i < 32; ++i) {
                        currentArpNotes_[i] = result.notes[i];
                    }
                    currentArpNoteCount_ = result.count < 32 ? result.count : 32;
                } else {
                    // Single note slide
                    (void)emitOrDefer(ArpEvent{.type = ArpEvent::Type::NoteOn,
                                               .note = result.notes[0],
                                               .velocity = result.velocities[0],
                                               .sampleOffset = humanizedSampleOffset,
                                               .legato = true,  // legato=true
                                               .delayStep = stepDelayStep_,
                                               .step = stepNumber_,
                                               .gateSamples = gateSamples,
                                               .onsetRest = stepOnsetRest_},
                                      samplesProcessed, outputEvents, eventCount, maxEvents);
                    // Replace the previous note tracking with the new note
                    currentArpNotes_[0] = result.notes[0];
                    currentArpNoteCount_ = 1;
                }
                releaseSlidFromNotes(false);

                // Schedule gate-based noteOffs for the new slide notes
                // (unless next step is Tie or Slide)
                // v1.5: Use precomputed strum offsets so strummed notes get equal gate
                if (!suppressGateNoteOff) {
                    for (size_t i = 0; i < result.count; ++i) {
                        const size_t strumOff = (result.count > 1)
                            ? static_cast<size_t>(strumOffsetFor(i)) : 0;
                        scheduleGate(result.notes[i], gateDuration, strumOff);
                    }
                }
            } else if (result.count > 1) {
                // FR-022: Chord mode -- first emit NoteOff for the sounding
                // notes this chord strikes again, and for those without a
                // scheduled NoteOff (held for a Tie or Slide). Drop a scheduled
                // one with it: with gate > 100% it outlives the step that
                // scheduled it, and addPendingNoteOff does not dedup, so a
                // leftover would fire mid-step and cut the note this step
                // re-strikes. Every other note keeps its overlapping gate, as
                // in the single-note path (GRA-040, ruling T2.3 (a)).
                // Release at the HUMANIZED offset, not the raw step offset.
                // Negative humanize puts humanizedSampleOffset before
                // sampleOffset, and MidiNoteDelay sorts strictly by offset, so a
                // raw-offset release would sort AFTER the new NoteOn -- for a
                // pitch held across steps (ordinary Chord mode) the host would
                // see NoteOn(p) then NoteOff(p) and kill the note it just
                // struck. Strum only pushes NoteOns forward and the release
                // carries no strum, so this offset is <= every NoteOn here, and
                // the equal case is resolved by the stable sort (the release is
                // emitted first in code order).
                const auto struckAgain = [&result](uint8_t note) noexcept {
                    return std::any_of(result.notes.data(), result.notes.data() + result.count,
                                       [note](uint8_t struck) { return struck == note; });
                };
                const auto endsByItself = [this](uint8_t note) noexcept {
                    return std::any_of(pendingNoteOffs_.data(), pendingNoteOffs_.data() + pendingNoteOffCount_,
                                       [note](const PendingNoteOff& off) { return off.note == note; });
                };
                size_t keptCount = 0;
                for (size_t n = 0; n < currentArpNoteCount_; ++n) {
                    const uint8_t old = currentArpNotes_[n];
                    // The new chord needs its room in the tracking array too
                    const bool overlaps = !struckAgain(old) && endsByItself(old) &&
                                          keptCount + result.count < currentArpNotes_.size();
                    if (!overlaps) {
                        cancelPendingNoteOffsFor(old);
                        if (releaseArpNote(old, humanizedSampleOffset, samplesProcessed, outputEvents, eventCount,
                                           maxEvents)) {
                            continue;
                        }
                        // The span cap stopped the release: keep the note tracked.
                    }
                    currentArpNotes_[keptCount++] = old;
                }
                currentArpNoteCount_ = keptCount;

                // Emit NoteOn for ALL chord notes at the same humanized offset
                // v1.5: Precompute strum offsets once per chord
                // A NoteOn past this sample waits in the deferred queue (BR-071, BR-078)
                prepareStrumOffsets(result.count, strikeDuration, humanizeDelay);
                size_t emittedNoteOns = 0;
                for (; emittedNoteOns < result.count; ++emittedNoteOns) {
                    const ArpEvent noteOn{
                        .type = ArpEvent::Type::NoteOn,
                        .note = result.notes[emittedNoteOns],
                        .velocity = result.velocities[emittedNoteOns],
                        .sampleOffset = humanizedSampleOffset + strumOffsetFor(emittedNoteOns),
                        .delayStep = stepDelayStep_,
                        .step = stepNumber_,
                        .gateSamples = gateSamples,
                        .onsetRest = stepOnsetRest_};
                    if (!emitOrDefer(noteOn, samplesProcessed, outputEvents, eventCount, maxEvents)) break;
                }

                // Track the chord notes that actually sounded (FR-025). Notes
                // whose NoteOn the span cap dropped must NOT be tracked or
                // scheduled: a pending NoteOff for a note that never sounded is
                // emitted later as a phantom release to the host and the mono
                // audition voice. Appends, because the release loop above may
                // have left overlapping or un-released notes in the array.
                for (size_t i = 0; i < emittedNoteOns && currentArpNoteCount_ < 32; ++i) {
                    currentArpNotes_[currentArpNoteCount_++] = result.notes[i];
                }

                // Schedule PendingNoteOff for each chord note (FR-026)
                // Skip if next step is Tie or Slide (FR-012, FR-015)
                // v1.5: Use precomputed strum offsets so strummed notes get equal gate
                if (!suppressGateNoteOff) {
                    for (size_t i = 0; i < emittedNoteOns; ++i) {
                        const size_t strumOff = static_cast<size_t>(strumOffsetFor(i));
                        scheduleGate(result.notes[i], gateDuration, strumOff);
                    }
                }
            } else {
                // Single note path (result.count == 1). Tracking and gate
                // scheduling sit INSIDE the span-cap guard: a note whose NoteOn
                // the cap dropped never sounded, so scheduling its release would
                // emit a phantom NoteOff to the host and the audition voice.
                if (eventCount < maxEvents) {
                    // Re-striking a pitch that is still sounding (gate > 100%):
                    // release it here, as the chord path does. Its pending off
                    // outlives this step and addPendingNoteOff does not dedup,
                    // so left alone it would fire mid-step and cut the note
                    // this step strikes (R-067). Other pitches keep their
                    // overlapping gate.
                    const uint8_t note = result.notes[0];
                    bool sounding = cancelPendingNoteOffsFor(note);
                    for (size_t i = 0; i < currentArpNoteCount_ && !sounding; ++i) {
                        sounding = currentArpNotes_[i] == note;
                    }
                    if (sounding) {
                        (void)releaseArpNote(note, humanizedSampleOffset, samplesProcessed, outputEvents,
                                             eventCount, maxEvents);
                        removeFromCurrentArpNotes(note);
                    }
                }
                if (emitOrDefer(ArpEvent{.type = ArpEvent::Type::NoteOn,
                                         .note = result.notes[0],
                                         .velocity = result.velocities[0],
                                         .sampleOffset = humanizedSampleOffset,
                                         .delayStep = stepDelayStep_,
                                         .step = stepNumber_,
                                         .gateSamples = gateSamples,
                                         .onsetRest = stepOnsetRest_},
                                samplesProcessed, outputEvents, eventCount, maxEvents)) {

                    // Track currently sounding note (FR-025). The store must sit
                    // INSIDE the bound check -- the chord path above can leave the
                    // count at 32, and a long gate keeps those notes sounding into
                    // this step, so writing first put one element past the end of
                    // currentArpNotes_ (std::array<uint8_t, 32>).
                    if (currentArpNoteCount_ < 32) {
                        currentArpNotes_[currentArpNoteCount_++] = result.notes[0];
                    }

                    // Schedule NoteOff for this note.
                    // Skip if next step is Tie or Slide (FR-012, FR-015)
                    if (!suppressGateNoteOff) {
                        scheduleGate(result.notes[0], gateDuration, 0);
                    }
                }
            }
            } // end ratchetCount == 1 else branch
        } else {
            // result.count == 0: buffer became empty between steps (defensive).
            // Advance lanes using speed accumulators to stay synchronized
            // v1.5: Apply per-lane swing here too for consistency
            auto advanceLaneDefensive = [this](auto& lane, size_t laneIdx) {
                float& accum = laneAccumulators_[laneIdx];
                const float speed = laneSpeedMultipliers_[laneIdx];
                const float swing = laneSwingAmounts_[laneIdx];
                uint8_t& counter = laneSwingCounters_[laneIdx];
                bool wrapped = false;

                accum += speed;
                // Swing lengthens even-numbered sub-steps and shortens odd ones.
                float threshold = laneAdvanceThreshold(speed, swing, counter);

                while (accum + kLaneAdvanceTolerance >= threshold) {
                    accum = std::max(0.0f, accum - threshold);
                    const size_t prevStep = lane.currentStep();
                    lane.advance();
                    wrapped = wrapped || lane.currentStep() <= prevStep;
                    ++counter;
                    threshold = laneAdvanceThreshold(speed, swing, counter);
                }
                return wrapped;
            };
            advanceLaneDefensive(modifierLane_,  3);
            advanceLaneDefensive(ratchetLane_,   4);
            // 076-conditional-trigs: check condition lane wrap for loopCount_ increment (FR-037)
            if (advanceLaneDefensive(conditionLane_, 5)) {
                ++loopCount_;
            }
            ratchetSubStepsRemaining_ = 0;   // 074-ratcheting: clear any pending sub-steps
            ratchetSubStepIndex_ = 0;

            // 075-euclidean-timing (FR-035): advance Euclidean position in
            // defensive branch to prevent desync with other lanes
            if (euclideanEnabled_) {
                euclideanPosition_ = (euclideanPosition_ + 1)
                    % static_cast<size_t>(euclideanSteps_);
            }

            // Treat as rest -- no NoteOn emitted. Emit NoteOff for any
            // currently sounding arp note to prevent stuck notes (FR-024).
            for (size_t i = 0; i < currentArpNoteCount_ && eventCount < maxEvents; ++i) {
                (void)releaseArpNote(currentArpNotes_[i], sampleOffset, samplesProcessed, outputEvents, eventCount, maxEvents);
            }
            currentArpNoteCount_ = 0;

            // 077-spice-dice-humanize: consume humanize PRNG in defensive branch (FR-041)
            (void)humanizeRng_.nextFloat();  // timing (discarded)
            (void)humanizeRng_.nextFloat();  // velocity (discarded)
            (void)humanizeRng_.nextFloat();  // gate (discarded)
        }

        // Advance the swing counter to the NEXT step. currentStepDuration_ is not
        // recomputed here: the running step lasts its own swung duration, the
        // one the processBlock() Step handler computed before calling fireStep()
        // and that sized this step's gate and ratchet sub-steps (FR-025). Re-sizing
        // it from the advanced counter made step k last dur(k+1), so free-run swing
        // played short-first while its gates were long (R-199).
        ++swingStepCounter_;
    }

}  // namespace Krate::DSP
