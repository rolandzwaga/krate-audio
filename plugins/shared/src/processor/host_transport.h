#pragma once

// ==============================================================================
// Krate::Plugins::HostTransport - one validity rule for the host's tempo, time
// signature and position (block-rate design 2.5, specs/block-rate-audit/shared-design.md)
// ==============================================================================
// Turns the host block's ProcessContext into a Krate::DSP::BlockContext with one
// rule for every plugin:
//
// - Tempo: counts only when kTempoValid is set and the value is finite and above
//   0. Otherwise the last valid tempo; 120 before any (and after reset()). No
//   clamp here (BlockContext::tempoToSamples clamps). The kept tempo is for
//   timing. tempoValidThisCall() says whether THIS call's context carried a
//   valid tempo by the same test (false without a context and after reset()),
//   for a plugin with a specified fallback when the host gives no tempo
//   (Seraphis FR-056's free-running morph travel, block-rate T3.41).
// - Time signature: counts only when kTimeSigValid is set and both parts are in
//   [1, 255] (BlockContext stores them as uint8_t); otherwise 4/4.
// - Playing: kPlaying; false without a ProcessContext.
// - Position: projectTimeMusic and transportPositionSamples are valid only when
//   kProjectTimeMusicValid is set, the ppq is finite AND the transport plays. The
//   sample position is ppqToSamples(ppq, tempo, sampleRate) (std::llround).
//   Otherwise projectTimeMusicValid = false and transportPositionSamples = -1: a
//   stopped transport gives no bar line (BR-139: Ruinae's frozen PPQ restarted a
//   free-rate arp at every block).
// - Bar start: barPositionMusic is valid only with a valid position, when
//   kBarPositionValid is set and the value is finite. at() leaves it alone: it is
//   the bar at the start of the call.
// - at(offset, length): blockSize = length; a valid position advances by offset
//   samples and the ppq by offset / fs x bpm / 60, Ruinae's segment rule
//   (plugins/ruinae/src/processor/processor_midi.cpp, renderEngineSegments).
// - looped(): this call and the previous one both had a valid, playing position
//   and this call's ppq is below the previous call's end ppq by more than half a
//   sample's worth of ppq (never an exact double comparison: a ppq an ulp below
//   the predicted end is not a loop). The end is predicted with the slower of the
//   two calls' tempos: a host need not cut its block where the tempo falls, and
//   the position then lies below the end at the previous call's tempo although
//   the transport ran on (Ruinae audit RUI-008).
// - wrapOffset(), only after setFoldsAtCycleEnd(true) (default off: nothing below
//   happens and every rule above holds unchanged): the sample of this call at
//   which an active host cycle wraps (kCycleValid and kCycleActive). A host need
//   not cut its block there. The plugin cuts its render at it and restarts what a
//   loop restarts; at() gives the position inside the cycle from it on, and
//   looped() does not report that wrap again in the next call (Gradus, GRA-013).
//   A call that starts less than half a sample before the cycle end starts at
//   the cycle start instead. A call that ends less than one sample after the
//   cycle end does not wrap: a host that splits at the loop end has to round the
//   split to a whole sample, and its next call starts at the cycle start. That
//   call wraps, in looped(). samplesToCycleEnd() looks past the call's end.
// - One tempo per host block: the block's tempo applies from its first sample and
//   is not interpolated (ruling R15 (a), BR-110). VST3 carries one tempo per
//   block; a host ramp is a staircase the host itself cuts at block boundaries.
//
// It replaces seven hand-written copies, each with its own rule (BR-142); each
// plugin's adoption task deletes its own copy:
//   iterum    processor.cpp:216-242 (kTempoValid only; projectTimeSamples; ppq valid while stopped)
//   disrumpo  processor.cpp:387-397 (no kTempoValid, no finite check) and :500-508
//   ruinae    processor.cpp:311-348 and processor_midi.cpp:180-188, 245-253 (position while stopped)
//   innexus   processor.cpp:382-386 (kTempoValid only, keeps the last)
//   gradus    processor.cpp:224-307 (tempo > 0 without kTempoValid)
//   seraphis  processor.cpp:1320-1336, 3479-3527 (kTempoValid and > 0, else 120)
//   profundum processor.cpp:392-396 (kTempoValid only; the engine guards the value)
// (line numbers of commit e020ff96.)
//
// Known differences an adopter handles on top of this rule:
// - Iterum passes projectTimeSamples even while stopped, and its Freeze mode
//   reads the song position (plugins/iterum/src/processor/processor.cpp:232-238,
//   specs/iterum-freeze/design.md 4.1).
// - Gradus's Live mode sets isPlaying = true itself (processor.cpp:285-286); that
//   stays the plugin's decision on top of the transport.
//
// Header-only; no allocation, lock, throw or I/O.
// ==============================================================================

#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/transport_sync.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace Krate::Plugins {

class HostTransport {
public:
    static constexpr double kFallbackTempoBPM = 120.0;

    /// Reads the host block's context. Call once per process() call, before at().
    void begin(const Steinberg::Vst::ProcessContext* pc, double sampleRate, std::size_t numSamples) noexcept
    {
        using Steinberg::Vst::ProcessContext;

        prevPositionValid_ = ctx_.projectTimeMusicValid;
        prevPpq_ = ctx_.projectTimeMusic;
        prevTempo_ = ctx_.tempoBPM;
        prevSampleRate_ = ctx_.sampleRate;
        prevSamples_ = numSamples_;
        prevFoldPpq_ = wrapOffset() > 0 ? cycleLength_ : 0.0;

        numSamples_ = numSamples;
        samplesToCycleEnd_ = 0;
        ctx_ = Krate::DSP::BlockContext{};
        ctx_.sampleRate = sampleRate;
        ctx_.blockSize = numSamples;
        ctx_.transportPositionSamples = -1;
        tempoValidThisCall_ = false;

        if (pc != nullptr) {
            const Steinberg::uint32 state = pc->state;
            if ((state & ProcessContext::kTempoValid) != 0 && Krate::DSP::detail::isFinite(pc->tempo)
                && pc->tempo > 0.0) {
                lastValidTempo_ = pc->tempo;
                tempoValidThisCall_ = true;
            }
            if ((state & ProcessContext::kTimeSigValid) != 0 && inSigRange(pc->timeSigNumerator)
                && inSigRange(pc->timeSigDenominator)) {
                ctx_.timeSignatureNumerator = static_cast<uint8_t>(pc->timeSigNumerator);
                ctx_.timeSignatureDenominator = static_cast<uint8_t>(pc->timeSigDenominator);
            }
            ctx_.isPlaying = (state & ProcessContext::kPlaying) != 0;
            if (ctx_.isPlaying && (state & ProcessContext::kProjectTimeMusicValid) != 0
                && Krate::DSP::detail::isFinite(pc->projectTimeMusic)) {
                ctx_.projectTimeMusic = pc->projectTimeMusic;
                ctx_.projectTimeMusicValid = true;
                if ((state & ProcessContext::kBarPositionValid) != 0
                    && Krate::DSP::detail::isFinite(pc->barPositionMusic)) {
                    ctx_.barPositionMusic = pc->barPositionMusic;
                    ctx_.barPositionMusicValid = true;
                }
            }
        }
        ctx_.tempoBPM = lastValidTempo_;
        if (ctx_.projectTimeMusicValid) {
            constexpr Steinberg::uint32 kCycle = ProcessContext::kCycleValid | ProcessContext::kCycleActive;
            if (foldsAtCycleEnd_ && (pc->state & kCycle) == kCycle && Krate::DSP::detail::isFinite(pc->cycleStartMusic)
                && Krate::DSP::detail::isFinite(pc->cycleEndMusic) && pc->cycleEndMusic > pc->cycleStartMusic
                && ctx_.projectTimeMusic < pc->cycleEndMusic) {
                const int64_t toEnd = Krate::DSP::ppqToSamples(pc->cycleEndMusic - ctx_.projectTimeMusic,
                                                               ctx_.tempoBPM, ctx_.sampleRate);
                cycleStart_ = pc->cycleStartMusic;
                cycleLength_ = pc->cycleEndMusic - pc->cycleStartMusic;
                // The exact distance: a split at the loop end rounded up to a whole sample ends the call past the cycle
                // end by less than one. Exactly one (a loop of whole samples) is no rounding: that call wraps.
                const double pastEnd = static_cast<double>(numSamples)
                                       - (pc->cycleEndMusic - ctx_.projectTimeMusic) * 60.0 / ctx_.tempoBPM
                                             * ctx_.sampleRate;
                if (pastEnd > 0.0 && pastEnd < 1.0 - kSplitSlackSamples) {
                    samplesToCycleEnd_ = numSamples;
                } else {
                    samplesToCycleEnd_ = static_cast<std::size_t>(toEnd);
                    if (toEnd == 0) ctx_.projectTimeMusic = foldPpq(ctx_.projectTimeMusic);
                }
            }
            ctx_.transportPositionSamples =
                Krate::DSP::ppqToSamples(ctx_.projectTimeMusic, ctx_.tempoBPM, ctx_.sampleRate);
        }
    }

    /// Opt in to wrapOffset() and samplesToCycleEnd(). Configuration, not state: reset() leaves it alone.
    void setFoldsAtCycleEnd(bool on) noexcept { foldsAtCycleEnd_ = on; }

    /// The offset in this call at which the host's cycle wraps, strictly inside the call; 0: no wrap in this call.
    [[nodiscard]] std::size_t wrapOffset() const noexcept
    {
        return samplesToCycleEnd_ < numSamples_ ? samplesToCycleEnd_ : 0;
    }

    /// The samples from this call's start to the host's next wrap, in this call or after it; 0: no wrap ahead.
    [[nodiscard]] std::size_t samplesToCycleEnd() const noexcept { return samplesToCycleEnd_; }

    /// The context of the samples [offset, offset + length) of this call. at(0, n) is the call's own context.
    [[nodiscard]] Krate::DSP::BlockContext at(std::size_t offset, std::size_t length) const noexcept
    {
        Krate::DSP::BlockContext c = ctx_;
        c.blockSize = length;
        if (offset > 0 && c.projectTimeMusicValid) {
            c.transportPositionSamples += static_cast<int64_t>(offset);
            c.projectTimeMusic += static_cast<double>(offset) / c.sampleRate * (c.tempoBPM / 60.0);
            if (wrapOffset() > 0 && offset >= wrapOffset()) {
                c.projectTimeMusic = foldPpq(c.projectTimeMusic);
                c.transportPositionSamples = Krate::DSP::ppqToSamples(c.projectTimeMusic, c.tempoBPM, c.sampleRate);
            }
        }
        return c;
    }

    /// True when the host jumped back (a loop): this call's ppq is below the previous call's end.
    [[nodiscard]] bool looped() const noexcept
    {
        if (!ctx_.projectTimeMusicValid || !prevPositionValid_) return false;
        const double slowest = std::min(prevTempo_, ctx_.tempoBPM);
        const double prevEnd =
            prevPpq_ + static_cast<double>(prevSamples_) / prevSampleRate_ * (slowest / 60.0) - prevFoldPpq_;
        const double halfSample = 0.5 / ctx_.sampleRate * (ctx_.tempoBPM / 60.0);
        return ctx_.projectTimeMusic < prevEnd - halfSample;
    }

    /// True only when this call's ProcessContext exists, has kTempoValid set and carries a finite tempo above 0
    /// (the test begin() applies before it keeps the tempo). The kept tempo (at().tempoBPM) is unaffected.
    [[nodiscard]] bool tempoValidThisCall() const noexcept { return tempoValidThisCall_; }

    /// The last valid tempo back to 120, no previous call, no wrap.
    void reset() noexcept
    {
        lastValidTempo_ = kFallbackTempoBPM;
        tempoValidThisCall_ = false;
        ctx_ = Krate::DSP::BlockContext{};
        ctx_.transportPositionSamples = -1;
        numSamples_ = 0;
        prevPositionValid_ = false;
        prevPpq_ = 0.0;
        prevTempo_ = kFallbackTempoBPM;
        prevSampleRate_ = ctx_.sampleRate;
        prevSamples_ = 0;
        samplesToCycleEnd_ = 0;
        cycleStart_ = 0.0;
        cycleLength_ = 0.0;
        prevFoldPpq_ = 0.0;
    }

private:
    /// Room for the double arithmetic of a ppq: a call that ends exactly one sample after the cycle end wraps.
    static constexpr double kSplitSlackSamples = 1e-3;

    [[nodiscard]] static constexpr bool inSigRange(Steinberg::int32 v) noexcept { return v >= 1 && v <= 255; }

    /// A position at or after the cycle end, inside the cycle. The wrap sample is rounded, so it can lie up to half a
    /// sample before the cycle end: it is the cycle start, not a position before it (a step clock synced there would
    /// find the start's step still ahead).
    [[nodiscard]] double foldPpq(double ppq) const noexcept { return std::max(ppq - cycleLength_, cycleStart_); }

    Krate::DSP::BlockContext ctx_{.transportPositionSamples = -1};
    std::size_t numSamples_ = 0;
    double lastValidTempo_ = kFallbackTempoBPM;
    bool tempoValidThisCall_ = false;

    bool prevPositionValid_ = false;
    double prevPpq_ = 0.0;
    double prevTempo_ = kFallbackTempoBPM;
    double prevSampleRate_ = 44100.0;
    std::size_t prevSamples_ = 0;

    bool foldsAtCycleEnd_ = false;
    std::size_t samplesToCycleEnd_ = 0;  ///< 0: no wrap ahead
    double cycleStart_ = 0.0;            ///< of the cycle that ends there, in quarters
    double cycleLength_ = 0.0;
    double prevFoldPpq_ = 0.0;           ///< what the previous call's end moved back by at its wrap, in quarters
};

} // namespace Krate::Plugins
