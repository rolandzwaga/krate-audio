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
// - at(offset, length): blockSize = length; a valid position advances by offset
//   samples and the ppq by offset / fs x bpm / 60, Ruinae's segment rule
//   (plugins/ruinae/src/processor/processor_midi.cpp, renderEngineSegments).
// - looped(): this call and the previous one both had a valid, playing position
//   and this call's ppq is below the previous call's end ppq by more than half a
//   sample's worth of ppq (never an exact double comparison: a ppq an ulp below
//   the predicted end is not a loop).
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

        numSamples_ = numSamples;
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
            }
        }
        ctx_.tempoBPM = lastValidTempo_;
        if (ctx_.projectTimeMusicValid) {
            ctx_.transportPositionSamples =
                Krate::DSP::ppqToSamples(ctx_.projectTimeMusic, ctx_.tempoBPM, ctx_.sampleRate);
        }
    }

    /// The context of the samples [offset, offset + length) of this call. at(0, n) is the call's own context.
    [[nodiscard]] Krate::DSP::BlockContext at(std::size_t offset, std::size_t length) const noexcept
    {
        Krate::DSP::BlockContext c = ctx_;
        c.blockSize = length;
        if (offset > 0 && c.projectTimeMusicValid) {
            c.transportPositionSamples += static_cast<int64_t>(offset);
            c.projectTimeMusic += static_cast<double>(offset) / c.sampleRate * (c.tempoBPM / 60.0);
        }
        return c;
    }

    /// True when the host jumped back (a loop): this call's ppq is below the previous call's end.
    [[nodiscard]] bool looped() const noexcept
    {
        if (!ctx_.projectTimeMusicValid || !prevPositionValid_) return false;
        const double prevEnd =
            prevPpq_ + static_cast<double>(prevSamples_) / prevSampleRate_ * (prevTempo_ / 60.0);
        const double halfSample = 0.5 / ctx_.sampleRate * (ctx_.tempoBPM / 60.0);
        return ctx_.projectTimeMusic < prevEnd - halfSample;
    }

    /// True only when this call's ProcessContext exists, has kTempoValid set and carries a finite tempo above 0
    /// (the test begin() applies before it keeps the tempo). The kept tempo (at().tempoBPM) is unaffected.
    [[nodiscard]] bool tempoValidThisCall() const noexcept { return tempoValidThisCall_; }

    /// The last valid tempo back to 120, no previous call.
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
    }

private:
    [[nodiscard]] static constexpr bool inSigRange(Steinberg::int32 v) noexcept { return v >= 1 && v <= 255; }

    Krate::DSP::BlockContext ctx_{.transportPositionSamples = -1};
    std::size_t numSamples_ = 0;
    double lastValidTempo_ = kFallbackTempoBPM;
    bool tempoValidThisCall_ = false;

    bool prevPositionValid_ = false;
    double prevPpq_ = 0.0;
    double prevTempo_ = kFallbackTempoBPM;
    double prevSampleRate_ = 44100.0;
    std::size_t prevSamples_ = 0;
};

} // namespace Krate::Plugins
