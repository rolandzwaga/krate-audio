// ==============================================================================
// Layer 3: System Component - Modulation Engine
// ==============================================================================
// Orchestrates all modulation sources and applies routing with curve shaping
// to destination parameters. Central DSP component for modulation.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 3 (depends only on Layer 0-2)
// - Principle XI: Performance Budget (<1% CPU for 32 routings)
//
// Reference: specs/008-modulation-system/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/modulation_curves.h>
#include <krate/dsp/core/modulation_types.h>
#include <krate/dsp/core/musical_step_clock.h>
#include <krate/dsp/primitives/lfo.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/processors/chaos_mod_source.h>
#include <krate/dsp/processors/envelope_follower.h>
#include <krate/dsp/processors/pitch_follower_source.h>
#include <krate/dsp/processors/random_source.h>
#include <krate/dsp/processors/sample_hold_source.h>
#include <krate/dsp/processors/rungler.h>
#include <krate/dsp/processors/transient_detector.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>


namespace Krate::DSP {

/// @brief Maximum number of modulatable destination parameters.
inline constexpr size_t kMaxModDestinations = 128;

/// @brief Layer 3 System Component - Modulation Engine
///
/// Owns all 13 modulation sources and processes up to 32 routings per block.
/// Each routing specifies source, destination, bipolar amount, and curve shape.
///
/// @par Features
/// - 13 modulation sources: 2 LFOs, EnvFollower, Random, 4 Macros,
///   Chaos, Rungler, S&H, PitchFollower, Transient
/// - Up to 32 simultaneous routings (FR-004)
/// - 4 curve shapes per routing: Linear, Exponential, S-Curve, Stepped (FR-058)
/// - Bipolar amount [-1, +1] with correct curve application order (FR-059)
/// - Multi-source summation with clamping (FR-060, FR-061, FR-062)
/// - Real-time safe: noexcept, no allocations in process (FR-005)
///
/// @par Usage
/// @code
/// ModulationEngine engine;
/// engine.prepare(44100.0, 512);
///
/// // Configure sources
/// engine.setLFO1Rate(2.0f);
/// engine.setLFO1Waveform(Waveform::Sine);
///
/// // Set up routing
/// ModRouting routing;
/// routing.source = ModSource::LFO1;
/// routing.destParamId = kSweepFrequencyId;
/// routing.amount = 0.5f;
/// routing.curve = ModCurve::Linear;
/// routing.active = true;
/// engine.setRouting(0, routing);
///
/// // In process callback
/// engine.process(blockCtx, inputL, inputR, numSamples);
/// float val = engine.getModulatedValue(kSweepFrequencyId, baseSweepFreq);
/// @endcode
class ModulationEngine {
public:
    // =========================================================================
    // Lifecycle
    // =========================================================================

    ModulationEngine() noexcept = default;

    // Non-copyable (contains LFOs which are non-copyable)
    ModulationEngine(const ModulationEngine&) = delete;
    ModulationEngine& operator=(const ModulationEngine&) = delete;
    ModulationEngine(ModulationEngine&&) noexcept = default;
    ModulationEngine& operator=(ModulationEngine&&) noexcept = default;

    /// @brief Prepare all sources for processing.
    /// @param sampleRate Audio sample rate in Hz
    /// @param maxBlockSize Maximum samples per process() call
    void prepare(double sampleRate, size_t maxBlockSize) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;

        lfo1_.prepare(sampleRate);
        // Its own random sequence (D-165): with one shared seed, two Random /
        // S&H LFOs at the same rate moved in lockstep.
        lfo2_.setSeed(kLFO2Seed);
        lfo2_.prepare(sampleRate);
        envFollower_.prepare(sampleRate, maxBlockSize);
        random_.prepare(sampleRate);
        chaos_.prepare(sampleRate);
        sampleHold_.prepare(sampleRate);
        sampleHold_.setLFOPointers(&lfo1_, &lfo2_);
        pitchFollower_.prepare(sampleRate);
        transient_.prepare(sampleRate);
        rungler_.prepare(sampleRate);

        // Configure amount smoothers (SC-003: 120ms gives max per-block step
        // of ~0.00094 for 512-sample blocks at 44.1kHz, meeting -60 dBFS)
        for (auto& smoother : amountSmoothers_) {
            smoother.configure(120.0f, static_cast<float>(sampleRate));
        }

        // Per-route signal smoothers start disabled (0ms = passthrough)
        for (auto& smoother : signalSmoothers_) {
            smoother.configure(kDefaultSmoothingTimeMs, static_cast<float>(sampleRate));
            smoother.snapTo(0.0f);
        }

        resetSources();
    }

    /// @brief Reset all sources and routing state (routings and macros cleared).
    void reset() noexcept {
        resetSources();

        // Reset routings
        for (auto& r : routings_) {
            r = ModRouting{};
        }

        // Reset macros
        for (auto& m : macros_) {
            m = MacroConfig{};
        }
    }

    /// @brief Reset signal state only: sources, offsets, smoothers, transport.
    /// Routings and macros (user parameters) are kept, so activation and
    /// prepare() do not drop the mod matrix.
    void resetSources() noexcept {
        lfo1_.reset();
        lfo2_.reset();
        envFollower_.reset();
        random_.reset();
        chaos_.reset();
        sampleHold_.reset();
        pitchFollower_.reset();
        transient_.reset();
        rungler_.reset();
        wasPlaying_ = false;

        // Cell driver: rewind to a cell start with an empty analysis ring; the
        // cell length set by prepareCells() stays.
        cellClock_.reset();
        std::fill(analysisRingL_.begin(), analysisRingL_.end(), 0.0f);
        std::fill(analysisRingR_.begin(), analysisRingR_.end(), 0.0f);

        externalValues_.fill(0.0f);
        modOffsets_.fill(0.0f);
        modOffsetsStart_.fill(0.0f);
        modOffsetsEnd_.fill(0.0f);
        destActive_.fill(false);

        for (auto& smoother : amountSmoothers_) {
            smoother.reset();
        }
        for (auto& smoother : signalSmoothers_) {
            smoother.reset();
        }
    }

    // =========================================================================
    // Note Events
    // =========================================================================

    /// @brief Notify the modulation engine of a note-on event.
    /// Retriggers LFOs (if retrigger is enabled) so their phase resets on each note.
    void noteOn() noexcept {
        lfo1_.retrigger();
        lfo2_.retrigger();
    }

    // =========================================================================
    // Processing (FR-001, FR-005)
    // =========================================================================

    /// @brief Process one audio block through the modulation engine.
    ///
    /// Updates all sources, evaluates routings, and computes modulation offsets.
    ///
    /// @param ctx Block context with tempo/transport info
    /// @param inputL Left channel audio input (for envelope follower, pitch, transient)
    /// @param inputR Right channel audio input
    /// @param numSamples Number of samples in this block
    void process(const BlockContext& ctx,
                 const float* inputL, const float* inputR,
                 size_t numSamples) noexcept {
        // Pieces of at most monoBuffer_.size(): process(8192) is exactly two
        // process(4096) calls, never 4096 samples of source time (BR-015).
        for (size_t offset = 0; offset < numSamples;) {
            const size_t len = std::min(numSamples - offset, monoBuffer_.size());
            processPiece(contextAt(ctx, offset),
                         (inputL != nullptr) ? inputL + offset : nullptr,
                         (inputR != nullptr) ? inputR + offset : nullptr,
                         len);
            offset += len;
        }
    }

    // =========================================================================
    // Cell driver (block-rate audit design 2.14)
    // =========================================================================

    /// @brief Set the cell length and size the analysis ring. Prepare-time only
    /// (it allocates); prepare() and resetSources() keep the length.
    /// @param cellSamples Cell length in samples (Ruinae: 64; Disrumpo:
    /// ControlClock::referenceTime(512, fs)); 0 is taken as 1.
    void prepareCells(size_t cellSamples) noexcept {
        cellClock_.prepare(cellSamples);
        analysisRingL_.assign(cellClock_.interval(), 0.0f);
        analysisRingR_.assign(cellClock_.interval(), 0.0f);
    }

    /// @brief The cell clock. An owner's slicer takes it with slicerAdvances =
    /// false: processCells() advances it.
    [[nodiscard]] ControlClock& cellClock() noexcept { return cellClock_; }

    /// @brief Samples until the next cell starts (0 at a cell start).
    [[nodiscard]] size_t samplesToNextCell() const noexcept {
        return cellClock_.samplesToNextTick();
    }

    /// @brief Run n samples on the absolute cell grid.
    ///
    /// Where a cell starts inside the call, the engine runs process() over the
    /// whole cell with the PREVIOUS cell's analysis samples (a one-cell delay),
    /// evaluates the routings once and calls onCell(offsetInCall); the offsets
    /// then hold for the cell. Every piece's analysis samples go into the ring
    /// for the next cell (a null pointer writes zeros). Nothing depends on n.
    /// Requires prepareCells().
    template <class OnCell>
    void processCells(const BlockContext& ctxAtStart, const float* analysisL, const float* analysisR,
                      size_t n, OnCell&& onCell) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): onCell runs once per cell
        assert(analysisRingL_.size() == cellClock_.interval() && "prepareCells() before processCells()");
        cellClock_.forEachPiece(n, [&](size_t offset, size_t len, bool startsOnTick) {
            if (startsOnTick) {
                BlockContext cellCtx = contextAt(ctxAtStart, offset);
                cellCtx.blockSize = cellClock_.interval();
                process(cellCtx, analysisRingL_.data(), analysisRingR_.data(), cellClock_.interval());
                onCell(offset);
            }
            const auto at = static_cast<std::ptrdiff_t>(cellClock_.phase());
            copyOrZero(analysisL, offset, len, analysisRingL_.begin() + at);
            copyOrZero(analysisR, offset, len, analysisRingR_.begin() + at);
        });
    }

private:
    /// @brief The context `offset` samples into the call that starts at `ctx`: its song position moved on.
    [[nodiscard]] BlockContext contextAt(const BlockContext& ctx, size_t offset) const noexcept {
        BlockContext at = ctx;
        at.projectTimeMusic += static_cast<double>(offset) / sampleRate_ * (ctx.tempoBPM / 60.0);
        return at;
    }

    /// @brief Keep a source that is synced to a note of `beats` quarters on the song position, so that it steps on
    /// the multiples of the note (RUI-068). Runs before each piece the source processes.
    ///
    /// The position only corrects the phase, as it does for the Trance Gate (MusicalStepClock::syncToPpq): a phase
    /// within kMaxDriftSamples of it does not move, so a steady transport and a loop of whole periods change
    /// nothing. A start, a jump or another loop puts the phase on the position. Without a position the period
    /// starts with the transport.
    template <class Source>
    void followSongPosition(Source& source, double beats, const BlockContext& ctx, bool started,
                            size_t numSamples) const noexcept {
        if (beats <= 0.0 || ctx.tempoBPM <= 0.0 || !ctx.isPlaying) return;
        if (!ctx.projectTimeMusicValid) {
            if (started) source.setPhase(0.0);
            return;
        }
        const double periodSamples = beats * (60.0 / ctx.tempoBPM) * sampleRate_;
        const double periods = ctx.projectTimeMusic / beats;
        // To the sample: a position computed from another call start differs in its last bits
        const double target = std::round((periods - std::floor(periods)) * periodSamples) / periodSamples;
        const double ahead = source.getPhase() - target;
        const double drift = ahead - std::round(ahead);  // the shorter way round the period
        const double driftSamples = std::abs(drift) * periodSamples;
        if (driftSamples <= MusicalStepClock::kMaxDriftSamples) return;
        const auto pieceSamples = static_cast<double>(numSamples);
        if (driftSamples < pieceSamples) {
            // A correction (a tempo ramp, a loop rounded to whole samples) across whatever step lies between: one
            // just made is not repeated, one now due is not lost.
            source.setPhase(source.getPhase() - drift);
            return;
        }
        // A start or a jump onto a step, or less than a piece past it, makes that step now.
        source.setPhase(target * periodSamples < pieceSamples ? target + 1.0 : target);
    }

    /// @brief One piece of process(), at most monoBuffer_.size() samples.
    void processPiece(const BlockContext& ctx,
                      const float* inputL, const float* inputR,
                      size_t numSamples) noexcept {
        // Update LFO tempo
        lfo1_.setTempo(static_cast<float>(ctx.tempoBPM));
        lfo2_.setTempo(static_cast<float>(ctx.tempoBPM));

        // Handle retrigger on transport start
        const bool started = ctx.isPlaying && !wasPlaying_;
        if (started) {
            lfo1_.retrigger();
            lfo2_.retrigger();
        }
        wasPlaying_ = ctx.isPlaying;

        // =====================================================================
        // Determine which sources are active (skip expensive unused sources)
        // =====================================================================
        updateActiveSourceFlags();

        // =====================================================================
        // Per-sample sources: LFOs, EnvFollower, Transient
        // These need sample-accurate processing for waveform/detection accuracy.
        // LFOs and EnvFollower are always processed (cheap, commonly routed).
        // Transient detector is only processed when routed.
        // =====================================================================
        const bool needsMono = sourceActive_[static_cast<size_t>(ModSource::PitchFollower)]
                            || sourceActive_[static_cast<size_t>(ModSource::Transient)];

        for (size_t i = 0; i < numSamples; ++i) {
            float sampleL = (inputL != nullptr) ? inputL[i] : 0.0f;
            float sampleR = (inputR != nullptr) ? inputR[i] : 0.0f;

            // Process LFOs (cheap wavetable lookup, always active)
            lfo1LastValue_ = lfo1_.process();
            lfo2LastValue_ = lfo2_.process();

            // Process envelope follower (cheap, always active for chaos coupling)
            processEnvFollowerSample(sampleL, sampleR);

            if (needsMono) {
                float monoInput = (sampleL + sampleR) * 0.5f;
                monoBuffer_[i] = monoInput;

                // Process transient detector only if routed
                if (sourceActive_[static_cast<size_t>(ModSource::Transient)]) {
                    transient_.process(transientAudioDetection_ ? monoInput : 0.0f);
                }
            }
        }

        // =====================================================================
        // Per-block sources: Pitch, Random, Chaos, S&H
        // Only process sources that have active routings.
        // =====================================================================
        if (sourceActive_[static_cast<size_t>(ModSource::PitchFollower)]) {
            pitchFollower_.processBlock(monoBuffer_.data(), numSamples);
        }
        if (sourceActive_[static_cast<size_t>(ModSource::Random)]) {
            followSongPosition(random_, randomSyncBeats_, ctx, started, numSamples);
            random_.processBlock(numSamples);
        }
        if (sourceActive_[static_cast<size_t>(ModSource::Chaos)]) {
            chaos_.setTempo(static_cast<float>(ctx.tempoBPM));
            chaos_.processBlock(numSamples);
        }
        if (sourceActive_[static_cast<size_t>(ModSource::SampleHold)]) {
            followSongPosition(sampleHold_, sampleHoldSyncBeats_, ctx, started, numSamples);
            sampleHold_.processBlock(numSamples);
        }
        if (sourceActive_[static_cast<size_t>(ModSource::Rungler)]) {
            for (size_t i = 0; i < numSamples; ++i) {
                (void)rungler_.process();
            }
        }

        // Update chaos coupling from audio envelope
        chaos_.setInputLevel(envFollower_.getCurrentValue());

        // Apply unipolar conversion for LFOs if enabled
        float lfo1Output = lfo1LastValue_;
        if (lfo1Unipolar_) {
            lfo1Output = (lfo1Output + 1.0f) * 0.5f;
        }
        lfo1CurrentOutput_ = lfo1Output * lfo1Depth_;

        float lfo2Output = lfo2LastValue_;
        if (lfo2Unipolar_) {
            lfo2Output = (lfo2Output + 1.0f) * 0.5f;
        }
        lfo2CurrentOutput_ = lfo2Output * lfo2Depth_;

        // Evaluate all routings
        evaluateRoutings(numSamples);
    }

    /// @brief Copy len analysis samples from src + offset to dst; zeros for a null src.
    static void copyOrZero(const float* src, size_t offset, size_t len,
                           std::vector<float>::iterator dst) noexcept {
        if (src != nullptr) {
            std::copy(src + offset, src + offset + len, dst);
        } else {
            std::fill(dst, dst + static_cast<std::ptrdiff_t>(len), 0.0f);
        }
    }

public:
    // =========================================================================
    // Modulation Value Retrieval (FR-060, FR-061, FR-062)
    // =========================================================================

    /// @brief Get the modulation offset for a destination parameter.
    /// @param destParamId Destination parameter ID
    /// @return Modulation offset clamped to [-1.0, +1.0]
    [[nodiscard]] float getModulationOffset(uint32_t destParamId) const noexcept {
        if (destParamId >= kMaxModDestinations) {
            return 0.0f;
        }
        return modOffsets_[destParamId];
    }

    /// @brief Get direct pointer to modulation offset array for UI visualization.
    /// Audio thread writes, UI thread reads at display rate (~30Hz).
    /// Aligned float reads are naturally atomic on x86/ARM.
    [[nodiscard]] const float* getModOffsetsArray() const noexcept {
        return modOffsets_.data();
    }

    /// @brief Get the modulated parameter value.
    /// @param destParamId Destination parameter ID
    /// @param baseNormalized Base parameter value (normalized 0-1)
    /// @return Modulated value clamped to [0.0, 1.0]
    [[nodiscard]] float getModulatedValue(uint32_t destParamId,
                                           float baseNormalized) const noexcept {
        float offset = getModulationOffset(destParamId);
        return std::clamp(baseNormalized + offset, 0.0f, 1.0f);
    }

    /// @brief Get start/end modulation offsets for per-sample interpolation.
    ///
    /// Returns the modulation offset at the start and end of the current block.
    /// Consumers linearly interpolate: step = (end - start) / numSamples.
    /// This eliminates block-boundary discontinuities (SC-003).
    ///
    /// @param destParamId Destination parameter ID
    /// @param outStart [out] Offset at start of block
    /// @param outEnd [out] Offset at end of block
    void getModulationOffsetInterp(uint32_t destParamId,
                                    float& outStart, float& outEnd) const noexcept {
        if (destParamId >= kMaxModDestinations) {
            outStart = 0.0f;
            outEnd = 0.0f;
            return;
        }
        outStart = modOffsetsStart_[destParamId];
        outEnd = modOffsetsEnd_[destParamId];
    }

    // =========================================================================
    // Routing Management (FR-003, FR-004)
    // =========================================================================

    /// @brief Set a routing slot.
    ///
    /// For NEW routes (slot was inactive, or its source, destination or curve
    /// changed), snaps the amount smoother to the new amount and restarts the
    /// signal smoother from 0, so the new destination never receives the old
    /// route's amount or signal (R-046). For an amount change on the SAME
    /// route, uses setTarget so the smoother provides a zipper-free transition
    /// (SC-003: step sizes below -60 dBFS).
    ///
    /// @param index Routing index (0 to kMaxModRoutings-1)
    /// @param routing Routing configuration
    void setRouting(size_t index, const ModRouting& routing) noexcept {
        if (index >= kMaxModRoutings) {
            return;
        }
        // A source outside the enum (a damaged preset) is stored as an inactive
        // None route: it indexed sourceActive_ out of bounds (R-003).
        ModRouting accepted = routing;
        if (static_cast<size_t>(accepted.source) >= kModSourceCount) {
            accepted.source = ModSource::None;
            accepted.active = false;
        }
        const ModRouting& old = routings_[index];
        const bool sameRoute = old.active && accepted.active
                               && old.source == accepted.source
                               && old.destParamId == accepted.destParamId
                               && old.curve == accepted.curve;
        routings_[index] = accepted;
        if (sameRoute) {
            // Amount change on existing route: smooth transition
            amountSmoothers_[index].setTarget(routing.amount);
        } else {
            // New route (activation, or a changed source/destination/curve): snap
            amountSmoothers_[index].snapTo(routing.amount);
            signalSmoothers_[index].snapTo(0.0f);
        }

        // Configure signal smoother if smoothMs changed
        if (routing.smoothMs > 0.0f) {
            signalSmoothers_[index].configure(routing.smoothMs,
                                               static_cast<float>(sampleRate_));
        }
    }

    /// @brief Clear a routing slot.
    ///
    /// Sets the smoother target to 0 for a smooth ramp-down, then marks
    /// the route inactive. The route contributes a diminishing offset over
    /// subsequent blocks until the smoother settles.
    ///
    /// @param index Routing index (0 to kMaxModRoutings-1)
    void clearRouting(size_t index) noexcept {
        if (index >= kMaxModRoutings) {
            return;
        }
        routings_[index] = ModRouting{};
        amountSmoothers_[index].snapTo(0.0f);
    }

    /// @brief Get a routing configuration.
    /// @param index Routing index
    /// @return Current routing at that index
    [[nodiscard]] const ModRouting& getRouting(size_t index) const noexcept {
        static const ModRouting kEmpty{};
        if (index >= kMaxModRoutings) {
            return kEmpty;
        }
        return routings_[index];
    }

    /// @brief Get number of active routings.
    [[nodiscard]] size_t getActiveRoutingCount() const noexcept {
        size_t count = 0;
        for (const auto& r : routings_) {
            if (r.active) {
                ++count;
            }
        }
        return count;
    }

    /// @brief Upper rate clamp of LFO 1 and LFO 2 (LFO default: kMaxFrequency, 20 Hz).
    void setLFOMaxFrequency(float hz) noexcept {
        lfo1_.setMaxFrequency(hz);
        lfo2_.setMaxFrequency(hz);
    }

    // =========================================================================
    // LFO 1 Parameters (FR-007 to FR-014a)
    // =========================================================================

    void setLFO1Rate(float hz) noexcept { lfo1_.setFrequency(hz); }
    void setLFO1Waveform(Waveform waveform) noexcept { lfo1_.setWaveform(waveform); }
    void setLFO1PhaseOffset(float degrees) noexcept { lfo1_.setPhaseOffset(degrees); }
    void setLFO1TempoSync(bool enabled) noexcept { lfo1_.setTempoSync(enabled); }
    void setLFO1NoteValue(NoteValue value, NoteModifier modifier = NoteModifier::None) noexcept {
        lfo1_.setNoteValue(value, modifier);
    }
    void setLFO1Unipolar(bool enabled) noexcept { lfo1Unipolar_ = enabled; }
    /// @brief Scale of LFO 1's output, after the unipolar mapping. [0, 1], default 1.
    void setLFO1Depth(float depth) noexcept { setDepth(lfo1Depth_, depth); }
    void setLFO1Retrigger(bool enabled) noexcept { lfo1_.setRetriggerEnabled(enabled); }

    void setLFO1FadeIn(float ms) noexcept { lfo1_.setFadeInTime(ms); }
    void setLFO1Symmetry(float value) noexcept { lfo1_.setSymmetry(value); }
    void setLFO1Quantize(int steps) noexcept { lfo1_.setQuantizeSteps(steps); }

    // =========================================================================
    // LFO 2 Parameters (same API as LFO 1)
    // =========================================================================

    void setLFO2Rate(float hz) noexcept { lfo2_.setFrequency(hz); }
    void setLFO2Waveform(Waveform waveform) noexcept { lfo2_.setWaveform(waveform); }
    void setLFO2PhaseOffset(float degrees) noexcept { lfo2_.setPhaseOffset(degrees); }
    void setLFO2TempoSync(bool enabled) noexcept { lfo2_.setTempoSync(enabled); }
    void setLFO2NoteValue(NoteValue value, NoteModifier modifier = NoteModifier::None) noexcept {
        lfo2_.setNoteValue(value, modifier);
    }
    void setLFO2Unipolar(bool enabled) noexcept { lfo2Unipolar_ = enabled; }
    /// @brief Scale of LFO 2's output, after the unipolar mapping. [0, 1], default 1.
    void setLFO2Depth(float depth) noexcept { setDepth(lfo2Depth_, depth); }
    void setLFO2Retrigger(bool enabled) noexcept { lfo2_.setRetriggerEnabled(enabled); }

    void setLFO2FadeIn(float ms) noexcept { lfo2_.setFadeInTime(ms); }
    void setLFO2Symmetry(float value) noexcept { lfo2_.setSymmetry(value); }
    void setLFO2Quantize(int steps) noexcept { lfo2_.setQuantizeSteps(steps); }

    // =========================================================================
    // Envelope Follower Parameters (FR-015 to FR-020a)
    // =========================================================================

    void setEnvFollowerAttack(float ms) noexcept { envFollower_.setAttackTime(ms); }
    void setEnvFollowerRelease(float ms) noexcept { envFollower_.setReleaseTime(ms); }
    void setEnvFollowerSensitivity(float normalized) noexcept {
        envFollowerSensitivity_ = std::clamp(normalized, 0.0f, 1.0f);
    }
    void setEnvFollowerSource(EnvFollowerSourceType source) noexcept {
        envFollowerSourceType_ = source;
    }

    // =========================================================================
    // Macro Parameters (FR-026 to FR-029a)
    // =========================================================================

    void setMacroValue(size_t index, float value) noexcept {
        if (index < kMaxMacros && detail::isFinite(value)) {
            macros_[index].value = std::clamp(value, 0.0f, 1.0f);
        }
    }

    void setMacroMin(size_t index, float min) noexcept {
        if (index < kMaxMacros) {
            macros_[index].minOutput = std::clamp(min, 0.0f, 1.0f);
        }
    }

    void setMacroMax(size_t index, float max) noexcept {
        if (index < kMaxMacros) {
            macros_[index].maxOutput = std::clamp(max, 0.0f, 1.0f);
        }
    }

    void setMacroCurve(size_t index, ModCurve curve) noexcept {
        if (index < kMaxMacros) {
            macros_[index].curve = curve;
        }
    }

    // =========================================================================
    // Random Source Parameters (FR-021 to FR-025)
    // =========================================================================

    void setRandomRate(float hz) noexcept { random_.setRate(hz); }
    void setRandomSmoothness(float normalized) noexcept { random_.setSmoothness(normalized); }
    void setRandomTempoSync(bool enabled) noexcept { random_.setTempoSync(enabled); }
    void setRandomTempo(float bpm) noexcept { random_.setTempo(bpm); }
    /// @brief Length in quarters of the note Random is synced to: while the transport plays it steps on the song
    /// position's multiples of it. setRandomRate() takes the matching rate. 0 (default): free.
    void setRandomSyncBeats(double beats) noexcept { randomSyncBeats_ = beats; }

    // =========================================================================
    // Chaos Source Parameters (FR-030 to FR-035)
    // =========================================================================

    void setChaosModel(ChaosModel model) noexcept { chaos_.setModel(model); }
    void setChaosSpeed(float speed) noexcept { chaos_.setSpeed(speed); }
    void setChaosCoupling(float coupling) noexcept { chaos_.setCoupling(coupling); }
    void setChaosTempoSync(bool enabled) noexcept { chaos_.setTempoSync(enabled); }
    void setChaosNoteValue(NoteValue value, NoteModifier modifier = NoteModifier::None) noexcept {
        chaos_.setNoteValue(value, modifier);
    }
    /// @brief Scale of the Chaos source's output. [0, 1], default 1.
    void setChaosDepth(float depth) noexcept { setDepth(chaosDepth_, depth); }

    // =========================================================================
    // Sample & Hold Parameters (FR-036 to FR-040)
    // =========================================================================

    void setSampleHoldSource(SampleHoldInputType type) noexcept { sampleHold_.setInputType(type); }
    void setSampleHoldRate(float hz) noexcept { sampleHold_.setRate(hz); }
    /// @brief The same for Sample & Hold as setRandomSyncBeats() for Random.
    void setSampleHoldSyncBeats(double beats) noexcept { sampleHoldSyncBeats_ = beats; }
    void setSampleHoldSlew(float ms) noexcept { sampleHold_.setSlewTime(ms); }
    void setSampleHoldExternalLevel(float level) noexcept { sampleHold_.setExternalLevel(level); }

    // =========================================================================
    // Pitch Follower Parameters (FR-041 to FR-047)
    // =========================================================================

    void setPitchFollowerMinHz(float hz) noexcept { pitchFollower_.setMinHz(hz); }
    void setPitchFollowerMaxHz(float hz) noexcept { pitchFollower_.setMaxHz(hz); }
    void setPitchFollowerConfidence(float threshold) noexcept { pitchFollower_.setConfidenceThreshold(threshold); }
    void setPitchFollowerTrackingSpeed(float ms) noexcept { pitchFollower_.setTrackingSpeed(ms); }

    // =========================================================================
    // Transient Detector Parameters (FR-048 to FR-054)
    // =========================================================================

    void setTransientSensitivity(float sensitivity) noexcept { transient_.setSensitivity(sensitivity); }
    void setTransientAttack(float ms) noexcept { transient_.setAttackTime(ms); }
    void setTransientDecay(float ms) noexcept { transient_.setDecayTime(ms); }

    /// @brief Whether the transient detector listens to the audio input (default) or only to
    /// triggerTransient() (an instrument without a sidechain fires it from its note-ons).
    void setTransientAudioDetection(bool enabled) noexcept { transientAudioDetection_ = enabled; }

    /// @brief Fire the transient envelope from outside the audio, peaking at `level` [0, 1].
    void triggerTransient(float level) noexcept { transient_.trigger(level); }

    // =========================================================================
    // Rungler Parameters (Spec 057, FR-008)
    // =========================================================================

    void setRunglerOsc1Freq(float hz) noexcept { rungler_.setOsc1Frequency(hz); }
    void setRunglerOsc2Freq(float hz) noexcept { rungler_.setOsc2Frequency(hz); }
    void setRunglerDepth(float depth) noexcept { rungler_.setRunglerDepth(depth); }
    void setRunglerFilter(float amount) noexcept { rungler_.setFilterAmount(amount); }
    void setRunglerBits(size_t bits) noexcept { rungler_.setRunglerBits(bits); }
    void setRunglerLoopMode(bool loop) noexcept { rungler_.setLoopMode(loop); }

    [[nodiscard]] float getRunglerOsc1Freq() const noexcept { return rungler_.getOsc1Frequency(); }
    [[nodiscard]] float getRunglerOsc2Freq() const noexcept { return rungler_.getOsc2Frequency(); }
    [[nodiscard]] float getRunglerDepth() const noexcept { return rungler_.getRunglerDepth(); }
    [[nodiscard]] float getRunglerFilter() const noexcept { return rungler_.getFilterAmount(); }
    [[nodiscard]] size_t getRunglerBits() const noexcept { return rungler_.getRunglerBits(); }
    [[nodiscard]] bool getRunglerLoopMode() const noexcept { return rungler_.getLoopMode(); }

    // =========================================================================
    // External Source Slots
    // =========================================================================

    /// @brief Set an external source value (e.g. arp pitch, plugin-specific).
    /// @param slot External source slot index (0 to kMaxExternalSources-1)
    /// @param value Source value (typically 0-1 unipolar)
    void setExternalSourceValue(uint8_t slot, float value) noexcept {
        if (slot < kMaxExternalSources) {
            externalValues_[slot] = value;
        }
    }

    // =========================================================================
    // Query
    // =========================================================================

    /// @brief Get current source output value for visualization.
    /// @param source Which source to query
    /// @return Current source value
    [[nodiscard]] float getSourceValue(ModSource source) const noexcept {
        return getRawSourceValue(source);
    }

    // =========================================================================
    // State Getters (for serialization)
    // =========================================================================

    // LFO 1
    [[nodiscard]] float getLFO1Rate() const noexcept { return lfo1_.freeRunningFrequency(); }
    [[nodiscard]] Waveform getLFO1Waveform() const noexcept { return lfo1_.waveform(); }
    [[nodiscard]] float getLFO1PhaseOffset() const noexcept { return lfo1_.phaseOffset(); }
    [[nodiscard]] bool getLFO1TempoSync() const noexcept { return lfo1_.tempoSyncEnabled(); }
    [[nodiscard]] NoteValue getLFO1NoteValue() const noexcept { return lfo1_.noteValue(); }
    [[nodiscard]] NoteModifier getLFO1NoteModifier() const noexcept { return lfo1_.noteModifier(); }
    [[nodiscard]] bool getLFO1Unipolar() const noexcept { return lfo1Unipolar_; }
    [[nodiscard]] bool getLFO1Retrigger() const noexcept { return lfo1_.retriggerEnabled(); }

    [[nodiscard]] float getLFO1FadeIn() const noexcept { return lfo1_.fadeInTime(); }
    [[nodiscard]] float getLFO1Symmetry() const noexcept { return lfo1_.symmetry(); }
    [[nodiscard]] int getLFO1Quantize() const noexcept { return lfo1_.quantizeSteps(); }

    // LFO 2
    [[nodiscard]] float getLFO2Rate() const noexcept { return lfo2_.freeRunningFrequency(); }
    [[nodiscard]] Waveform getLFO2Waveform() const noexcept { return lfo2_.waveform(); }
    [[nodiscard]] float getLFO2PhaseOffset() const noexcept { return lfo2_.phaseOffset(); }
    [[nodiscard]] bool getLFO2TempoSync() const noexcept { return lfo2_.tempoSyncEnabled(); }
    [[nodiscard]] NoteValue getLFO2NoteValue() const noexcept { return lfo2_.noteValue(); }
    [[nodiscard]] NoteModifier getLFO2NoteModifier() const noexcept { return lfo2_.noteModifier(); }
    [[nodiscard]] bool getLFO2Unipolar() const noexcept { return lfo2Unipolar_; }
    [[nodiscard]] bool getLFO2Retrigger() const noexcept { return lfo2_.retriggerEnabled(); }

    [[nodiscard]] float getLFO2FadeIn() const noexcept { return lfo2_.fadeInTime(); }
    [[nodiscard]] float getLFO2Symmetry() const noexcept { return lfo2_.symmetry(); }
    [[nodiscard]] int getLFO2Quantize() const noexcept { return lfo2_.quantizeSteps(); }

    // Envelope Follower
    [[nodiscard]] float getEnvFollowerAttack() const noexcept { return envFollower_.getAttackTime(); }
    [[nodiscard]] float getEnvFollowerRelease() const noexcept { return envFollower_.getReleaseTime(); }
    [[nodiscard]] float getEnvFollowerSensitivity() const noexcept { return envFollowerSensitivity_; }
    [[nodiscard]] EnvFollowerSourceType getEnvFollowerSource() const noexcept { return envFollowerSourceType_; }

    // Random
    [[nodiscard]] float getRandomRate() const noexcept { return random_.getRate(); }
    [[nodiscard]] float getRandomSmoothness() const noexcept { return random_.getSmoothness(); }
    [[nodiscard]] bool getRandomTempoSync() const noexcept { return random_.isTempoSynced(); }

    // Chaos
    [[nodiscard]] ChaosModel getChaosModel() const noexcept { return chaos_.getModel(); }
    [[nodiscard]] float getChaosSpeed() const noexcept { return chaos_.getSpeed(); }
    [[nodiscard]] float getChaosCoupling() const noexcept { return chaos_.getCoupling(); }
    [[nodiscard]] bool getChaosTempoSync() const noexcept { return chaos_.isTempoSynced(); }
    [[nodiscard]] NoteValue getChaosNoteValue() const noexcept { return chaos_.getNoteValue(); }
    [[nodiscard]] NoteModifier getChaosNoteModifier() const noexcept { return chaos_.getNoteModifier(); }

    // Sample & Hold
    [[nodiscard]] SampleHoldInputType getSampleHoldSource() const noexcept { return sampleHold_.getInputType(); }
    [[nodiscard]] float getSampleHoldRate() const noexcept { return sampleHold_.getRate(); }
    [[nodiscard]] float getSampleHoldSlew() const noexcept { return sampleHold_.getSlewTime(); }

    // Pitch Follower
    [[nodiscard]] float getPitchFollowerMinHz() const noexcept { return pitchFollower_.getMinHz(); }
    [[nodiscard]] float getPitchFollowerMaxHz() const noexcept { return pitchFollower_.getMaxHz(); }
    [[nodiscard]] float getPitchFollowerConfidence() const noexcept { return pitchFollower_.getConfidenceThreshold(); }
    [[nodiscard]] float getPitchFollowerTrackingSpeed() const noexcept { return pitchFollower_.getTrackingSpeed(); }

    // Transient
    [[nodiscard]] float getTransientSensitivity() const noexcept { return transient_.getSensitivity(); }
    [[nodiscard]] float getTransientAttack() const noexcept { return transient_.getAttackTime(); }
    [[nodiscard]] float getTransientDecay() const noexcept { return transient_.getDecayTime(); }

    // Macros
    [[nodiscard]] const MacroConfig& getMacro(size_t index) const noexcept {
        static const MacroConfig kEmpty{};
        if (index >= kMaxMacros) return kEmpty;
        return macros_[index];
    }

private:
    // =========================================================================
    // Internal Methods
    // =========================================================================

    /// @brief Store a source depth clamped to [0, 1]; a non-finite value keeps the previous one.
    static void setDepth(float& target, float depth) noexcept {
        if (detail::isFinite(depth)) {
            target = std::clamp(depth, 0.0f, 1.0f);
        }
    }

    /// @brief Update flags indicating which sources have active routings.
    void updateActiveSourceFlags() noexcept {
        sourceActive_.fill(false);
        for (const auto& r : routings_) {
            const auto src = static_cast<size_t>(r.source);
            if (r.active && r.source != ModSource::None && src < kModSourceCount) {
                sourceActive_[src] = true;
            }
        }
    }

    /// @brief Get raw output from a modulation source.
    [[nodiscard]] float getRawSourceValue(ModSource source) const noexcept {
        switch (source) {
            case ModSource::None:
                return 0.0f;
            case ModSource::LFO1:
                return lfo1CurrentOutput_;
            case ModSource::LFO2:
                return lfo2CurrentOutput_;
            case ModSource::EnvFollower:
                return std::clamp(envFollower_.getCurrentValue() * envFollowerSensitivity_,
                                  0.0f, 1.0f);
            case ModSource::Random:
                return random_.getCurrentValue();
            case ModSource::Macro1:
                return getMacroOutput(0);
            case ModSource::Macro2:
                return getMacroOutput(1);
            case ModSource::Macro3:
                return getMacroOutput(2);
            case ModSource::Macro4:
                return getMacroOutput(3);
            case ModSource::Chaos:
                return chaos_.getCurrentValue() * chaosDepth_;
            case ModSource::Rungler:
                return rungler_.getCurrentValue();
            case ModSource::SampleHold:
                return sampleHold_.getCurrentValue();
            case ModSource::PitchFollower:
                return pitchFollower_.getCurrentValue();
            case ModSource::Transient:
                return transient_.getCurrentValue();
            case ModSource::External0:
                return externalValues_[0];
            case ModSource::External1:
                return externalValues_[1];
            case ModSource::External2:
                return externalValues_[2];
            case ModSource::External3:
                return externalValues_[3];
        }
        return 0.0f;
    }

    /// @brief Get processed macro output (with Min/Max mapping and curve).
    [[nodiscard]] float getMacroOutput(size_t index) const noexcept {
        if (index >= kMaxMacros) {
            return 0.0f;
        }
        const auto& macro = macros_[index];
        // FR-028: Min/Max mapping FIRST
        float mapped = macro.minOutput + macro.value * (macro.maxOutput - macro.minOutput);
        // FR-029: Curve applied AFTER mapping
        float output = applyModCurve(macro.curve, mapped);
        // FR-029a: clamp to [0, +1]
        return std::clamp(output, 0.0f, 1.0f);
    }

    /// @brief Process envelope follower with selected audio source.
    void processEnvFollowerSample(float inputL, float inputR) noexcept {
        float envInput = 0.0f;
        switch (envFollowerSourceType_) {
            case EnvFollowerSourceType::InputL:
                envInput = inputL;
                break;
            case EnvFollowerSourceType::InputR:
                envInput = inputR;
                break;
            case EnvFollowerSourceType::InputSum:
                envInput = inputL + inputR;
                break;
            case EnvFollowerSourceType::Mid:
                envInput = (inputL + inputR) * 0.5f;
                break;
            case EnvFollowerSourceType::Side:
                envInput = (inputL - inputR) * 0.5f;
                break;
        }
        static_cast<void>(envFollower_.processSample(envInput));
    }

    /// @brief Evaluate all routings and accumulate modulation offsets.
    ///
    /// Computes start-of-block and end-of-block offsets for each destination.
    /// Consumers use getModulationOffsetInterp() to linearly interpolate
    /// between these values for per-sample smoothness (SC-003).
    void evaluateRoutings(size_t numSamples) noexcept {
        // Clear offsets
        modOffsetsStart_.fill(0.0f);
        modOffsetsEnd_.fill(0.0f);
        destActive_.fill(false);

        // Process each routing
        for (size_t i = 0; i < kMaxModRoutings; ++i) {
            const auto& routing = routings_[i];
            if (!routing.active || routing.source == ModSource::None) {
                continue;
            }

            // Get raw source value (constant within this block). A non-finite
            // value contributes nothing: std::clamp passes NaN, and a NaN offset
            // latches downstream state such as the global SVF's integrators.
            float sourceValue = getRawSourceValue(routing.source);
            sourceValue = detail::isFinite(sourceValue) ? std::clamp(sourceValue, -1.0f, 1.0f) : 0.0f;

            // Capture smoother state BEFORE advance → start-of-block amount
            amountSmoothers_[i].setTarget(routing.amount);
            float amountStart = amountSmoothers_[i].getCurrentValue();

            // Advance smoother by full block → end-of-block amount
            if (numSamples > 0) {
                amountSmoothers_[i].advanceSamples(numSamples);
            }
            float amountEnd = amountSmoothers_[i].getCurrentValue();

            // Compute start and end contributions
            float contribStart = applyBipolarModulation(routing.curve, sourceValue, amountStart);
            float contribEnd = applyBipolarModulation(routing.curve, sourceValue, amountEnd);
            if (!detail::isFinite(contribStart)) contribStart = 0.0f;
            if (!detail::isFinite(contribEnd)) contribEnd = 0.0f;

            // Apply per-route signal smoothing if enabled
            if (routing.smoothMs > 0.0f) {
                // Use smoother on end-of-block value; start = previous smoothed state
                contribStart = signalSmoothers_[i].getCurrentValue();
                signalSmoothers_[i].setTarget(contribEnd);
                if (numSamples > 0) {
                    signalSmoothers_[i].advanceSamples(numSamples);
                }
                contribEnd = signalSmoothers_[i].getCurrentValue();
            }

            // Accumulate to destination
            if (routing.destParamId < kMaxModDestinations) {
                modOffsetsStart_[routing.destParamId] += contribStart;
                modOffsetsEnd_[routing.destParamId] += contribEnd;
                destActive_[routing.destParamId] = true;
            }
        }

        // Clamp each destination offset to [-1, +1] per FR-061; a non-finite sum is 0
        for (size_t i = 0; i < kMaxModDestinations; ++i) {
            if (destActive_[i]) {
                modOffsetsStart_[i] = detail::isFinite(modOffsetsStart_[i])
                                          ? std::clamp(modOffsetsStart_[i], -1.0f, 1.0f) : 0.0f;
                modOffsetsEnd_[i] = detail::isFinite(modOffsetsEnd_[i])
                                        ? std::clamp(modOffsetsEnd_[i], -1.0f, 1.0f) : 0.0f;
            }
        }

        // Backward compatibility: block-rate API returns end-of-block value
        modOffsets_ = modOffsetsEnd_;
    }

    // =========================================================================
    // Sources
    // =========================================================================

    /// LFO2's random seed; LFO1 keeps the LFO default (12345).
    static constexpr uint32_t kLFO2Seed = 54321u;

    LFO lfo1_;
    LFO lfo2_;
    EnvelopeFollower envFollower_;
    RandomSource random_;
    ChaosModSource chaos_;
    SampleHoldSource sampleHold_;
    PitchFollowerSource pitchFollower_;
    TransientDetector transient_;
    bool transientAudioDetection_ = true;
    Rungler rungler_;

    // Cached LFO output values (last sample in block)
    float lfo1LastValue_ = 0.0f;
    float lfo2LastValue_ = 0.0f;
    float lfo1CurrentOutput_ = 0.0f;
    float lfo2CurrentOutput_ = 0.0f;

    // LFO unipolar flags
    bool lfo1Unipolar_ = false;
    bool lfo2Unipolar_ = false;

    // Source depths (scale of each source's output, [0, 1])
    float lfo1Depth_ = 1.0f;
    float lfo2Depth_ = 1.0f;
    float chaosDepth_ = 1.0f;

    // Envelope follower configuration
    EnvFollowerSourceType envFollowerSourceType_ = EnvFollowerSourceType::InputSum;
    float envFollowerSensitivity_ = 0.5f;

    // Transport state tracking for retrigger
    bool wasPlaying_ = false;

    // Synced note lengths in quarters (0: free), kept by reset()
    double randomSyncBeats_ = 0.0;
    double sampleHoldSyncBeats_ = 0.0;

    // =========================================================================
    // External Sources
    // =========================================================================

    std::array<float, kMaxExternalSources> externalValues_ = {};

    // =========================================================================
    // Macros
    // =========================================================================

    std::array<MacroConfig, kMaxMacros> macros_ = {};

    // =========================================================================
    // Routing
    // =========================================================================

    std::array<ModRouting, kMaxModRoutings> routings_ = {};
    std::array<OnePoleSmoother, kMaxModRoutings> amountSmoothers_;
    std::array<OnePoleSmoother, kMaxModRoutings> signalSmoothers_;

    // Per-destination modulation offset accumulation
    std::array<float, kMaxModDestinations> modOffsets_ = {};
    std::array<float, kMaxModDestinations> modOffsetsStart_ = {};
    std::array<float, kMaxModDestinations> modOffsetsEnd_ = {};
    std::array<bool, kMaxModDestinations> destActive_ = {};

    // =========================================================================
    // Block Processing Buffer
    // =========================================================================

    /// @brief Mono mix buffer for block-rate pitch follower processing.
    std::array<float, 4096> monoBuffer_ = {};

    /// @brief Cell grid of processCells(); its length is set by prepareCells().
    ControlClock cellClock_;

    /// @brief The previous cell's analysis signal (one cell long, sized in prepareCells()).
    std::vector<float> analysisRingL_;
    std::vector<float> analysisRingR_;

    /// @brief Tracks which sources have at least one active routing.
    std::array<bool, kModSourceCount> sourceActive_ = {};

    // =========================================================================
    // Configuration
    // =========================================================================

    double sampleRate_ = 44100.0;
    size_t maxBlockSize_ = 512;
};

} // namespace Krate::DSP

