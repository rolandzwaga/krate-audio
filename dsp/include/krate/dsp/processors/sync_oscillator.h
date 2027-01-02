// ==============================================================================
// Layer 2: DSP Processor - Sync Oscillator
// ==============================================================================
// Band-limited synchronized oscillator with hard sync, reverse sync, and
// phase advance sync modes. Composes a master PhaseAccumulator with a slave
// PhaseAccumulator and MinBlepTable::Residual for anti-aliased sync output.
//
// Architecture note: The slave uses a PhaseAccumulator (not PolyBlepOscillator).
// The naive waveform is evaluated directly at each sample, and ALL
// discontinuity corrections (both sync-induced and slave's natural wraps)
// go through the MinBLEP residual. This avoids the PolyBLEP/minBLEP
// double-correction problem that occurs when a sync reset places the slave
// near its phase wrap boundary. That covers the wrap and the pulse edge of Square
// and Pulse, each with the sign of its direction of travel. The corner that a
// reversal leaves (no step, only a new slope) gets a 2-point polyBLAMP, which needs
// the sample before the corner: the output is one sample late, in every mode.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (process/processBlock: noexcept, no alloc)
// - Principle III: Modern C++ (C++20, [[nodiscard]], constexpr, RAII)
// - Principle IX: Layer 2 (depends on Layer 0 + Layer 1 only)
// - Principle XII: Test-First Development
//
// Reference: specs/018-oscillator-sync/spec.md
// ==============================================================================

#pragma once

#include <algorithm>
#include <krate/dsp/core/phase_utils.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/primitives/polyblep_oscillator.h> // OscWaveform enum
#include <krate/dsp/primitives/minblep_table.h>

#include <bit>
#include <cmath>
#include <cstdint>


namespace Krate::DSP {

// =============================================================================
// SyncMode Enumeration (FR-001)
// =============================================================================

/// @brief Synchronization mode for the SyncOscillator.
///
/// File-scope enum in Krate::DSP namespace, shared by downstream components.
enum class SyncMode : uint8_t {
    Hard = 0,        ///< Reset slave phase on master wrap (classic hard sync)
    Reverse = 1,     ///< Reverse slave direction on master wrap (soft sync)
    PhaseAdvance = 2 ///< Advance slave phase by fractional amount on master wrap
};

// =============================================================================
// SyncOscillator Class (FR-002)
// =============================================================================

/// @brief Band-limited synchronized oscillator (Layer 2 processor).
///
/// Composes a lightweight master PhaseAccumulator with a slave phase tracker
/// and a MinBlepTable::Residual for anti-aliased oscillator synchronization.
/// Uses MinBLEP for all discontinuity correction (sync resets and natural wraps).
///
/// Supports three sync modes:
/// - **Hard**: Classic hard sync. Slave phase is reset to master's fractional
///   position at each master wrap. MinBLEP correction at the discontinuity.
/// - **Reverse**: Slave direction is reversed at each master wrap. The
///   effective increment is lerped between forward and reversed based on
///   syncAmount (FR-021). PolyBLAMP correction at the derivative discontinuity.
/// - **PhaseAdvance**: Slave phase is nudged toward alignment at each master
///   wrap, controlled by syncAmount. MinBLEP correction proportional to the
///   phase advance.
///
/// @par Ownership Model
/// Constructor takes a `const MinBlepTable*` (caller owns lifetime).
/// Multiple SyncOscillator instances can share one MinBlepTable (read-only
/// after prepare). Each instance maintains its own Residual buffer.
///
/// @par Thread Safety
/// Single-threaded model. All methods must be called from the same thread.
///
/// @par Real-Time Safety
/// process() and processBlock() are fully real-time safe.
///
/// @par Usage
/// @code
/// MinBlepTable table;
/// table.prepare();
///
/// SyncOscillator osc(&table);
/// osc.prepare(44100.0);
/// osc.setMasterFrequency(220.0f);
/// osc.setSlaveFrequency(660.0f);
/// osc.setSlaveWaveform(OscWaveform::Sawtooth);
/// osc.setSyncMode(SyncMode::Hard);
///
/// for (int i = 0; i < numSamples; ++i) {
///     output[i] = osc.process();
/// }
/// @endcode
class SyncOscillator {
public:
    // =========================================================================
    // Constructor (FR-002)
    // =========================================================================

    /// @brief Construct with a pointer to a shared MinBlepTable.
    /// @param table Pointer to prepared MinBlepTable (caller owns lifetime).
    ///        May be nullptr; prepare() will validate before use.
    explicit SyncOscillator(const MinBlepTable* table = nullptr) noexcept
        : table_(table) {
    }

    ~SyncOscillator() = default;

    SyncOscillator(const SyncOscillator&) = default;
    SyncOscillator& operator=(const SyncOscillator&) = default;
    SyncOscillator(SyncOscillator&&) noexcept = default;
    SyncOscillator& operator=(SyncOscillator&&) noexcept = default;

    // =========================================================================
    // Lifecycle (FR-003, FR-004)
    // =========================================================================

    /// @brief Initialize for the given sample rate. NOT real-time safe.
    void prepare(double sampleRate) noexcept {
        // FR-025: Validate table pointer
        if (table_ == nullptr || !table_->isPrepared()) {
            prepared_ = false;
            return;
        }

        sampleRate_ = static_cast<float>(sampleRate);

        // Initialize master phase accumulator
        masterPhase_.reset();
        masterPhase_.increment = 0.0;

        // Initialize slave phase accumulator
        slavePhase_.reset();
        slavePhase_.increment = 0.0;

        // Initialize residual buffer
        residual_ = MinBlepTable::Residual(*table_);
        heldSample_ = 0.0f;

        // Reset state
        masterFrequency_ = 0.0f;
        masterIncrement_ = 0.0f;
        slaveFrequency_ = 440.0f;
        slaveWaveform_ = OscWaveform::Sine;
        slavePulseWidth_ = 0.5f;
        syncMode_ = SyncMode::Hard;
        syncAmount_ = 1.0f;
        reversed_ = false;
        prepared_ = true;
    }

    /// @brief Reset phase and state without changing configuration.
    void reset() noexcept {
        masterPhase_.reset();
        slavePhase_.reset();
        residual_.reset();
        heldSample_ = 0.0f;
        reversed_ = false;
    }

    /// @brief Force the phases of the master and the slave, in cycles (wrapped to [0, 1)).
    /// Nothing else changes: call reset() first to start a note.
    void resetPhase(double masterPhase, double slavePhase) noexcept {
        masterPhase_.phase = wrapPhase(masterPhase);
        slavePhase_.phase = wrapPhase(slavePhase);
    }

    // =========================================================================
    // Parameter Setters (FR-005 through FR-010)
    // =========================================================================

    /// @brief Set the master oscillator frequency in Hz.
    /// Clamped to [0, sampleRate/2). NaN/Inf treated as 0.0.
    void setMasterFrequency(float hz) noexcept {
        if (detail::isNaN(hz) || detail::isInf(hz)) {
            hz = 0.0f;
        }
        hz = std::max(hz, 0.0f);
        const float nyquist = sampleRate_ * 0.5f;
        if (hz >= nyquist) {
            hz = nyquist - 0.001f;
        }
        masterFrequency_ = hz;
        masterIncrement_ = (sampleRate_ > 0.0f) ? (hz / sampleRate_) : 0.0f;
        masterPhase_.increment = static_cast<double>(masterIncrement_);
    }

    /// @brief Set the slave oscillator frequency in Hz.
    /// Clamped to [0, sampleRate/2). NaN/Inf treated as 0.0.
    void setSlaveFrequency(float hz) noexcept {
        if (detail::isNaN(hz) || detail::isInf(hz)) {
            hz = 0.0f;
        }
        hz = std::max(hz, 0.0f);
        const float nyquist = sampleRate_ * 0.5f;
        if (hz >= nyquist) {
            hz = nyquist - 0.001f;
        }
        slaveFrequency_ = hz;
        slavePhase_.increment = calculatePhaseIncrement(slaveFrequency_, sampleRate_);
    }

    /// @brief Set the slave oscillator waveform.
    void setSlaveWaveform(OscWaveform waveform) noexcept {
        slaveWaveform_ = waveform;
    }

    /// @brief Set the active sync mode.
    void setSyncMode(SyncMode mode) noexcept {
        syncMode_ = mode;
    }

    /// @brief Set sync intensity [0.0, 1.0].
    /// 0.0 = no sync (slave runs freely). 1.0 = full sync.
    void setSyncAmount(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) {
            return;
        }
        syncAmount_ = std::clamp(amount, 0.0f, 1.0f);
    }

    /// @brief Set pulse width for the Pulse slave waveform.
    /// Clamped to [0.01, 0.99].
    void setSlavePulseWidth(float width) noexcept {
        slavePulseWidth_ = std::clamp(width, 0.01f, 0.99f);
    }

    // =========================================================================
    // Processing (FR-011, FR-012)
    // =========================================================================

    /// @brief Generate and return one sample of sync oscillator output.
    /// Real-time safe: no allocation, no exceptions, no blocking, no I/O.
    ///
    /// Pipeline:
    /// 1. Advance master phase, detect wrap
    /// 2. Advance slave phase, stamping a minBLEP for every step it crosses. When
    ///    the master wrapped, the advance is split at the wrap: up to it, the sync
    ///    event, and on from there.
    /// 3. Evaluate naive waveform at current slave phase, add the residual
    /// 4. Output the sample before this one (the polyBLAMP of a reversal corrects
    ///    the samples on both sides of the corner) and sanitize
    ///
    /// The slave reaches the master wrap BEFORE the sync event, so that at integer
    /// ratios (e.g., 1:1) it is already at the synced phase and the sync is a no-op.
    [[nodiscard]] float process() noexcept {
        if (!prepared_) {
            return 0.0f;
        }

        // Step 1: Advance master phase and detect wrap (FR-013, FR-014)
        const bool masterWrapped = masterPhase_.advance();

        // Step 2: Advance the slave through this sample.
        // Reverse mode always processes sync events (direction toggle is
        // unconditional per FR-019; syncAmount only controls increment
        // blending per FR-021). Hard and PhaseAdvance gate on syncAmount.
        float cornerCorrection = 0.0f;
        if (masterWrapped && (syncMode_ == SyncMode::Reverse || syncAmount_ > 0.0f)) {
            // Fraction of a sample since the master wrapped
            const double sinceWrap = std::clamp(
                subsamplePhaseWrapOffset(masterPhase_.phase, masterPhase_.increment),
                0.0, kMaxOffset);

            advanceSlave(1.0 - sinceWrap, sinceWrap);
            switch (syncMode_) {
                case SyncMode::Hard:
                    processHardSync(sinceWrap);
                    break;
                case SyncMode::Reverse:
                    cornerCorrection = processReverseSync(sinceWrap);
                    break;
                case SyncMode::PhaseAdvance:
                    processPhaseAdvanceSync(sinceWrap);
                    break;
            }
            advanceSlave(sinceWrap, 0.0);
        } else {
            advanceSlave(1.0, 0.0);
        }

        // Step 3: Evaluate naive waveform at current slave phase and correct it
        const float phase = static_cast<float>(slavePhase_.phase);
        const float current = evaluateWaveform(slaveWaveform_, phase, slavePulseWidth_)
            + residual_.consume() + cornerCorrection;

        // Step 4: Output the previous sample, sanitized (FR-036)
        const float output = heldSample_;
        heldSample_ = current;
        return sanitize(output);
    }

    /// @brief Generate numSamples into the provided buffer.
    /// Result is identical to calling process() that many times.
    void processBlock(float* output, size_t numSamples) noexcept {
        for (size_t i = 0; i < numSamples; ++i) {
            output[i] = process();
        }
    }

private:
    // =========================================================================
    // Internal Helpers
    // =========================================================================

    /// @brief Evaluate the naive (uncorrected) slave waveform at arbitrary phase.
    [[nodiscard]] static float evaluateWaveform(
        OscWaveform wf, float phase, float pulseWidth) noexcept {
        switch (wf) {
            case OscWaveform::Sine:
                return std::sin(kTwoPi * phase);
            case OscWaveform::Sawtooth:
                return 2.0f * phase - 1.0f;
            case OscWaveform::Square:
                return (phase < 0.5f) ? 1.0f : -1.0f;
            case OscWaveform::Pulse:
                return (phase < pulseWidth) ? 1.0f : -1.0f;
            case OscWaveform::Triangle:
                return (phase < 0.5f)
                    ? (4.0f * phase - 1.0f)
                    : (3.0f - 4.0f * phase);
            default:
                return 0.0f;
        }
    }

    /// @brief Evaluate the waveform derivative at arbitrary phase.
    [[nodiscard]] static float evaluateWaveformDerivative(
        OscWaveform wf, float phase, float /*pulseWidth*/) noexcept {
        switch (wf) {
            case OscWaveform::Sine:
                return kTwoPi * std::cos(kTwoPi * phase);
            case OscWaveform::Sawtooth:
                return 2.0f;
            case OscWaveform::Triangle:
                return (phase < 0.5f) ? 4.0f : -4.0f;
            case OscWaveform::Square:
            case OscWaveform::Pulse:
            default:
                return 0.0f;
        }
    }

    /// @brief Waveform step at the phase wrap point, in the direction of travel:
    /// a reversed slave crosses it from 0 to 1, so the step has the other sign.
    [[nodiscard]] static float computeWrapDiscontinuity(
        OscWaveform wf, float pulseWidth, bool backwards) noexcept {
        const float valueAtEnd = evaluateWaveform(wf, 1.0f - 1e-6f, pulseWidth);
        const float valueAtStart = evaluateWaveform(wf, 0.0f, pulseWidth);
        return backwards ? valueAtEnd - valueAtStart : valueAtStart - valueAtEnd;
    }

    /// @brief Slave phase advance per sample in the current direction (FR-021).
    /// Reversed: lerp(+inc, -inc, syncAmount) = inc * (1 - 2 * syncAmount), i.e.
    /// forward at syncAmount 0, stopped at 0.5, fully reversed at 1.
    [[nodiscard]] double effectiveIncrement() const noexcept {
        if (syncMode_ == SyncMode::Reverse && reversed_) {
            return slavePhase_.increment * (1.0 - 2.0 * static_cast<double>(syncAmount_));
        }
        return slavePhase_.increment;
    }

    /// @brief Stamp a minBLEP for a step that lies @p sinceStep of a sample back.
    void stampStep(double sinceStep, float step) noexcept {
        if (std::abs(step) > 1e-7f) {
            residual_.addBlep(static_cast<float>(std::clamp(sinceStep, 0.0, kMaxOffset)), step);
        }
    }

    /// @brief Advance the slave by a fraction of a sample and stamp every step it
    /// crosses on the way: the phase wrap and the pulse edge of Square and Pulse.
    /// @param fraction Part of the sample to advance [0, 1]
    /// @param remaining Part of the sample that follows this advance [0, 1)
    void advanceSlave(double fraction, double remaining) noexcept {
        const double inc = effectiveIncrement();
        if (inc == 0.0) {
            return;  // stopped (Reverse at syncAmount 0.5, or 0 Hz): crosses nothing
        }
        const double from = slavePhase_.phase;
        double to = from + inc * fraction;

        if (to >= 1.0 || to < 0.0) {
            const bool backwards = to < 0.0;
            const double end = backwards ? 0.0 : 1.0;    // where this period is left
            const double start = backwards ? 1.0 : 0.0;  // where the next one begins
            const double sinceWrap = remaining + (to - end) / inc;
            to += start - end;
            stampPulseEdge(from, end, inc, sinceWrap);
            stampStep(sinceWrap, computeWrapDiscontinuity(
                slaveWaveform_, slavePulseWidth_, backwards));
            stampPulseEdge(start, to, inc, remaining);
        } else {
            stampPulseEdge(from, to, inc, remaining);
        }
        slavePhase_.phase = to;
    }

    /// @brief Stamp the edge of Square (0.5) or Pulse (pulse width) if the way
    /// from @p from to @p to, within one period, crosses it.
    /// @param sinceTo Part of the sample that has passed since the slave was at @p to
    void stampPulseEdge(double from, double to, double inc, double sinceTo) noexcept {
        if (slaveWaveform_ != OscWaveform::Square && slaveWaveform_ != OscWaveform::Pulse) {
            return;
        }
        // The naive waveform decides, so that stamp and step fall on the same sample.
        const float step =
            evaluateWaveform(slaveWaveform_, static_cast<float>(to), slavePulseWidth_)
            - evaluateWaveform(slaveWaveform_, static_cast<float>(from), slavePulseWidth_);
        if (step != 0.0f) {
            const double edge = (slaveWaveform_ == OscWaveform::Square)
                ? 0.5 : static_cast<double>(slavePulseWidth_);
            stampStep(sinceTo + (to - edge) / inc, step);
        }
    }

    /// @brief Jump to @p newPhase at the master wrap and stamp the step it makes
    /// (FR-017, FR-018).
    void jumpSlaveTo(double newPhase, double sinceWrap) noexcept {
        const float valueBefore = evaluateWaveform(
            slaveWaveform_, static_cast<float>(slavePhase_.phase), slavePulseWidth_);
        const float valueAfter = evaluateWaveform(
            slaveWaveform_, static_cast<float>(newPhase), slavePulseWidth_);
        stampStep(sinceWrap, valueAfter - valueBefore);
        slavePhase_.phase = newPhase;
    }

    /// @brief Branchless output sanitization (FR-036).
    [[nodiscard]] static float sanitize(float x) noexcept {
        const bool isNan = detail::isNaN(x);  // fast-math-immune read
        x = isNan ? 0.0f : x;
        x = (x < -2.0f) ? -2.0f : x;
        x = (x > 2.0f) ? 2.0f : x;
        return x;
    }

    /// @brief Process hard sync event (FR-015 through FR-018).
    ///
    /// Runs at the time of the master wrap, where the synced phase is 0 (FR-015:
    /// Eli Brandt's formula at a master phase of 0). At integer frequency ratios
    /// the slave is already there, making the sync a no-op. At non-integer ratios,
    /// the phase difference drives the sync correction.
    ///
    /// @param sinceWrap Fraction of sample elapsed since master wrap [0, 1)
    void processHardSync(double sinceWrap) noexcept {
        const double currentSlavePhase = slavePhase_.phase;

        // FR-016: Compute shortest-path phase difference (wrap-aware)
        double phaseDiff = -currentSlavePhase;
        if (phaseDiff < -0.5) phaseDiff += 1.0;

        // Apply syncAmount interpolation
        jumpSlaveTo(wrapPhase(currentSlavePhase + static_cast<double>(syncAmount_) * phaseDiff),
                    sinceWrap);
    }

    /// @brief Process reverse sync event (FR-019 through FR-021a).
    ///
    /// The value is continuous, the slope changes. A 2-point polyBLAMP corrects the
    /// samples on both sides of the corner: one that is d samples away from it gets
    /// slopeChange * (1 - d)^3 / 6 (F. Esqueda, V. Valimaki, S. Bilbao, "Rounding
    /// Corners with BLAMP", DAFx-16, 2016). The sample before the corner is still
    /// held back and is corrected here.
    ///
    /// @return Correction of the sample after the corner, the one being computed
    [[nodiscard]] float processReverseSync(double sinceWrap) noexcept {
        const double oldIncrement = effectiveIncrement();
        reversed_ = !reversed_;
        const float derivative = evaluateWaveformDerivative(
            slaveWaveform_, static_cast<float>(slavePhase_.phase), slavePulseWidth_);
        const float slopeChange =
            derivative * static_cast<float>(effectiveIncrement() - oldIncrement);

        const float after = static_cast<float>(sinceWrap);
        const float before = 1.0f - after;
        // float-state-ok: corrected once, then output by the next process(); nothing accumulates
        heldSample_ += slopeChange * after * after * after / 6.0f;
        return slopeChange * before * before * before / 6.0f;
    }

    /// @brief Process phase advance sync event (FR-022 through FR-024).
    void processPhaseAdvanceSync(double sinceWrap) noexcept {
        // The distance to the synced phase is read at the end of the sample, so
        // that a slave about to wrap is just behind it, not a whole period ahead.
        const double advance = slavePhase_.increment * sinceWrap;
        const double phaseDiff = advance - wrapPhase(slavePhase_.phase + advance);
        jumpSlaveTo(wrapPhase(slavePhase_.phase + static_cast<double>(syncAmount_) * phaseDiff),
                    sinceWrap);
    }

    // =========================================================================
    // Internal State
    // =========================================================================

    /// Largest sub-sample offset the minBLEP table takes [0, 1)
    static constexpr double kMaxOffset = 1.0 - 1e-7;

    const MinBlepTable* table_ = nullptr;
    MinBlepTable::Residual residual_;
    PhaseAccumulator masterPhase_;
    PhaseAccumulator slavePhase_;

    float sampleRate_ = 0.0f;
    float masterFrequency_ = 0.0f;
    float masterIncrement_ = 0.0f;
    float slaveFrequency_ = 440.0f;

    OscWaveform slaveWaveform_ = OscWaveform::Sine;
    float slavePulseWidth_ = 0.5f;
    SyncMode syncMode_ = SyncMode::Hard;
    float syncAmount_ = 1.0f;

    float heldSample_ = 0.0f;  ///< newest sample, output by the next process()

    bool reversed_ = false;
    bool prepared_ = false;
};

} // namespace Krate::DSP

