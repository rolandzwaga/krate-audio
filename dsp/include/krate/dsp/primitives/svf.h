// ==============================================================================
// Layer 1: DSP Primitives
// svf.h - TPT State Variable Filter
// ==============================================================================
// API Contract for specs/071-svf
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, zero allocations in process)
// - Principle III: Modern C++ (RAII, value semantics)
// - Principle IX: Layer 1 (depends only on Layer 0)
// - Principle X: DSP Constraints (flush denormals, handle edge cases)
//
// Reference: Cytomic SvfLinearTrapOptimised2.pdf
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/math_constants.h>

#include <cmath>
#include <cstddef>
#include <cstdint>


namespace Krate::DSP {

// =============================================================================
// SVFMode Enumeration (FR-001)
// =============================================================================

/// @brief Filter mode selection for SVF::process() output.
///
/// Determines which linear combination of LP/HP/BP outputs is returned.
/// For simultaneous access to all outputs, use SVF::processMulti() instead.
///
/// @note Peak and shelf modes use the gainDb parameter set via setGain().
enum class SVFMode : uint8_t {
    Lowpass,   ///< 12 dB/oct lowpass, -3dB at cutoff
    Highpass,  ///< 12 dB/oct highpass, -3dB at cutoff
    Bandpass,  ///< Constant 0 dB peak gain
    Notch,     ///< Band-reject filter
    Allpass,   ///< Flat magnitude, phase shift
    Peak,      ///< Parametric EQ bell curve (uses gainDb)
    LowShelf,  ///< Boost/cut below cutoff (uses gainDb)
    HighShelf  ///< Boost/cut above cutoff (uses gainDb)
};

// =============================================================================
// SVFOutputs Structure (FR-002)
// =============================================================================

/// @brief Simultaneous outputs from SVF::processMulti().
///
/// All four outputs are computed in a single processing cycle with minimal
/// additional overhead compared to single-output processing.
///
/// @note Peak, allpass, and shelf outputs are not included in this struct.
///       Use SVF::process() with the appropriate SVFMode for those responses.
struct SVFOutputs {
    float low;   ///< Lowpass output (12 dB/oct)
    float high;  ///< Highpass output (12 dB/oct)
    float band;  ///< Bandpass output (constant 0 dB peak)
    float notch; ///< Notch (band-reject) output
};

// =============================================================================
// SVF Class (FR-003 through FR-027)
// =============================================================================

/// @brief TPT State Variable Filter with excellent modulation stability.
///
/// Implements the Cytomic TPT (Topology-Preserving Transform) SVF topology
/// using trapezoidal integration for stable audio-rate parameter modulation.
///
/// Key advantages over Biquad:
/// - **Modulation-stable**: No clicks when cutoff/Q change at audio rate
/// - **Multi-output**: Get LP/HP/BP/Notch in one computation via processMulti()
/// - **Orthogonal**: Cutoff and Q are truly independent parameters
/// - **Efficient**: ~10 multiplies + 8 adds per sample
///
/// @par Usage
/// @code
/// SVF filter;
/// filter.prepare(44100.0);
/// filter.setMode(SVFMode::Lowpass);
/// filter.setCutoff(1000.0f);
/// filter.setResonance(0.7071f);  // Butterworth Q
///
/// // Single output processing
/// for (auto& sample : buffer) {
///     sample = filter.process(sample);
/// }
///
/// // Or multi-output processing
/// SVFOutputs outputs = filter.processMulti(input);
/// float lpOut = outputs.low;
/// float hpOut = outputs.high;
/// @endcode
///
/// @par Real-Time Safety
/// All processing methods are noexcept and perform no allocations.
/// Denormals are flushed after every sample to prevent CPU spikes.
///
/// @par Thread Safety
/// Not thread-safe. Create separate instances for each audio thread.
///
/// @see SVFMode for available filter modes
/// @see SVFOutputs for multi-output processing
class SVF {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    /// @brief Butterworth Q value (maximally flat passband)
    static constexpr float kButterworthQ = 0.7071067811865476f;

    /// @brief Minimum allowed Q value
    static constexpr float kMinQ = 0.1f;

    /// @brief Maximum allowed Q value
    static constexpr float kMaxQ = 30.0f;

    /// @brief Minimum allowed cutoff frequency in Hz
    static constexpr float kMinCutoff = 1.0f;

    /// @brief Maximum cutoff as ratio of sample rate
    static constexpr float kMaxCutoffRatio = 0.495f;

    /// @brief Minimum allowed gain in dB (for shelf/peak modes)
    static constexpr float kMinGainDb = -24.0f;

    /// @brief Maximum allowed gain in dB (for shelf/peak modes)
    static constexpr float kMaxGainDb = 24.0f;

    // =========================================================================
    // Lifecycle (FR-004)
    // =========================================================================

    /// @brief Default constructor.
    ///
    /// Creates an unprepared filter. Call prepare() before processing.
    /// Calling process() before prepare() returns input unchanged.
    SVF() noexcept = default;

    /// @brief Default smoothing time constant in seconds (5ms).
    ///
    /// This is the time for the smoothed g coefficient to reach ~63% of
    /// its target. Full convergence (99%) takes about 5x this value (~25ms).
    /// Short enough to not audibly affect envelope modulation, long enough
    /// to eliminate clicks from abrupt parameter jumps even at high Q.
    static constexpr float kDefaultSmoothingTimeSec = 0.005f;

    /// @brief Prepare the filter for processing at the given sample rate.
    ///
    /// Must be called before processing. Can be called again if sample rate changes.
    /// Recalculates all coefficients for the new sample rate.
    ///
    /// @param sampleRate Sample rate in Hz (clamped to minimum 1000.0)
    void prepare(double sampleRate) noexcept {
        // Clamp sample rate to valid minimum
        sampleRate_ = (sampleRate >= 1000.0) ? sampleRate : 1000.0;
        prepared_ = true;

        // Recalculate smoothing coefficient for new sample rate
        recalcSmoothCoeff();

        // Recalculate all coefficients and snap targets
        updateCoefficients();
        gTarget_ = g_;
        kTarget_ = k_;
        m0Target_ = m0_;
        m1Target_ = m1_;
        m2Target_ = m2_;
    }

    // =========================================================================
    // Configuration (FR-005 through FR-009)
    // =========================================================================

    /// @brief Set the filter mode for process() output.
    ///
    /// Does not affect processMulti() which always returns all four basic outputs
    /// (but in the gain modes, Peak and the shelves, the gain moves its cutoff or Q).
    ///
    /// @param mode Filter response type
    /// @see SVFMode for available modes
    void setMode(SVFMode mode) noexcept {
        const bool gainMode = isGainMode(mode_) || isGainMode(mode);
        mode_ = mode;
        if (gainMode) {
            refreshGainMode();
        } else if (smoothingEnabled_) {
            computeMixTargets();
        } else {
            updateMixCoefficients();
        }
    }

    /// @brief Set the cutoff/center frequency.
    ///
    /// When smoothing is disabled (default), coefficients update immediately.
    /// When smoothing is enabled, sets the target and coefficients ramp
    /// smoothly in process() to avoid clicks on abrupt changes.
    ///
    /// @param hz Cutoff frequency in Hz
    void setCutoff(float hz) noexcept {
        cutoffHz_ = clampCutoff(hz);
        if (smoothingEnabled_) {
            gTarget_ = modeG();
        } else {
            updateCoefficients();
            gTarget_ = g_;
        }
    }

    /// @brief Set the Q factor (resonance).
    ///
    /// When smoothing is disabled (default), coefficients update immediately.
    /// When smoothing is enabled, sets the target and coefficients ramp
    /// smoothly in process() to avoid clicks on abrupt changes.
    ///
    /// @param q Q factor (0.7071 = Butterworth, higher = more resonant)
    void setResonance(float q) noexcept {
        q_ = clampQ(q);
        if (smoothingEnabled_) {
            kTarget_ = modeK();
            computeMixTargets();  // the mix follows the target resonance
        } else {
            updateCoefficients();
            kTarget_ = k_;
        }
    }

    /// @brief Enable or disable per-sample coefficient smoothing.
    ///
    /// When enabled, setCutoff() and setResonance() set targets that
    /// process() smoothly ramps toward. This eliminates clicks from
    /// abrupt parameter changes (host automation, block boundaries).
    ///
    /// @param enabled true to enable smoothing
    /// @param timeSec Smoothing time constant in seconds (default 0.3ms)
    void enableSmoothing(bool enabled,
                         float timeSec = kDefaultSmoothingTimeSec) noexcept {
        smoothingEnabled_ = enabled;
        smoothingTimeSec_ = timeSec;
        recalcSmoothCoeff();
        if (!enabled) {
            // Snap to current targets immediately
            g_ = gTarget_;
            k_ = kTarget_;
            m0_ = m0Target_;
            m1_ = m1Target_;
            m2_ = m2Target_;
            updateDerivedCoefficients();
        }
    }

    /// @brief Set the gain for peak and shelf modes.
    ///
    /// Ignored for Lowpass, Highpass, Bandpass, Notch, and Allpass modes.
    /// The gain is clamped to [-24 dB, +24 dB].
    ///
    /// @param dB Gain in decibels
    void setGain(float dB) noexcept {
        gainDb_ = clampGainDb(dB);
        // FR-008: Calculate A immediately
        A_ = detail::constexprPow10(gainDb_ / 40.0f);
        if (isGainMode(mode_)) {
            refreshGainMode();  // Smooth transition when smoothing is enabled
        } else if (smoothingEnabled_) {
            computeMixTargets();
        } else {
            updateMixCoefficients();
        }
    }

    /// @brief Reset filter state without changing parameters.
    ///
    /// Clears the internal integrator states (ic1eq, ic2eq) to zero
    /// and snaps the smoother to the current target (no ramp on restart).
    /// Use when starting a new audio region to prevent click artifacts.
    void reset() noexcept {
        ic1eq_ = 0.0f;
        ic2eq_ = 0.0f;
        // Snap smoother to target so first sample uses correct coefficients
        g_ = gTarget_;
        k_ = kTarget_;
        m0_ = m0Target_;
        m1_ = m1Target_;
        m2_ = m2Target_;
        updateDerivedCoefficients();
    }

    /// @brief Clear ONLY the integrator states. Does not touch coefficients
    /// or the smoother target. Use on note retrigger when the voice is
    /// re-used for a new note: the previous note's resonant tail gets
    /// wiped (so it can't bleed into the new note as a residual tone) but
    /// the smoother is left alone so envelope-driven cutoff modulation
    /// still ramps from its current g_/k_ toward the next target.
    void resetIntegrators() noexcept {
        ic1eq_ = 0.0f;
        ic2eq_ = 0.0f;
    }

    /// @brief Snap coefficients to target without clearing state.
    ///
    /// Instantly moves all smoothed coefficients (g, k, mix) to their
    /// target values and recalculates derived coefficients. Does NOT
    /// zero the integrator states, preserving output continuity.
    ///
    /// Use on note retrigger: the TPT topology is unconditionally stable,
    /// so sudden coefficient changes are handled gracefully. Stale resonant
    /// energy decays naturally at the new frequency.
    void snapToTarget() noexcept {
        g_ = gTarget_;
        k_ = kTarget_;
        m0_ = m0Target_;
        m1_ = m1Target_;
        m2_ = m2Target_;
        a1_ = 1.0f / (1.0f + g_ * (g_ + k_));
        a2_ = g_ * a1_;
        a3_ = g_ * a2_;
    }

    // =========================================================================
    // Getters
    // =========================================================================

    /// @brief Get the current filter mode.
    [[nodiscard]] SVFMode getMode() const noexcept { return mode_; }

    /// @brief Get the current cutoff frequency in Hz.
    [[nodiscard]] float getCutoff() const noexcept { return cutoffHz_; }

    /// @brief Get the current Q factor.
    [[nodiscard]] float getResonance() const noexcept { return q_; }

    /// @brief Get the current gain in dB.
    [[nodiscard]] float getGain() const noexcept { return gainDb_; }

    /// @brief Check if the filter has been prepared.
    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }

    // =========================================================================
    // Processing (FR-010 through FR-012)
    // =========================================================================

    /// @brief Process a single sample.
    ///
    /// Returns the output for the currently selected mode (setMode).
    ///
    /// @param input Input sample
    /// @return Filtered output sample
    ///
    /// @note Returns input unchanged if prepare() not called
    /// @note Returns 0 and resets state on NaN/Inf input
    /// @note Denormals are flushed after processing
    [[nodiscard]] float process(float input) noexcept {
        // FR-021: Return input unchanged if not prepared
        if (!prepared_) {
            return input;
        }

        // FR-022: Handle NaN/Inf input
        if (detail::isNaN(input) || detail::isInf(input)) {
            reset();
            return 0.0f;
        }

        // Per-sample coefficient smoothing (when enabled)
        if (smoothingEnabled_) {
            advanceSmoother();
        }

        // FR-016: Per-sample computation
        const float v3 = input - ic2eq_;
        const float v1 = a1_ * ic1eq_ + a2_ * v3;
        const float v2 = ic2eq_ + a2_ * ic1eq_ + a3_ * v3;

        // Update integrator states (trapezoidal rule)
        ic1eq_ = 2.0f * v1 - ic1eq_;
        ic2eq_ = 2.0f * v2 - ic2eq_;

        // FR-019: Flush denormals after every process() call
        ic1eq_ = detail::flushDenormal(ic1eq_);
        ic2eq_ = detail::flushDenormal(ic2eq_);

        // FR-016: Compute outputs
        // Note: HP = v0 - k*v1 - v2 (using input v0, not v3)
        const float low = v2;
        const float band = v1;
        const float high = input - k_ * v1 - v2;

        // FR-017: Mode mixing
        return m0_ * high + m1_ * band + m2_ * low;
    }

    /// @brief Process a block of samples in-place.
    ///
    /// Equivalent to calling process() on each sample sequentially.
    /// Produces bit-identical output to the equivalent process() calls.
    ///
    /// @param buffer Pointer to sample buffer (modified in-place)
    /// @param numSamples Number of samples to process
    ///
    /// @note No memory allocation occurs during processing
    void processBlock(float* buffer, size_t numSamples) noexcept {
        // Simple loop - produces bit-identical output to process() calls (SC-012)
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] = process(buffer[i]);
        }
    }

    /// @brief Process a single sample and return all four basic outputs.
    ///
    /// Computes lowpass, highpass, bandpass, and notch outputs in a single
    /// processing cycle. More efficient than calling process() four times
    /// with different modes.
    ///
    /// @param input Input sample
    /// @return SVFOutputs struct containing all four outputs
    ///
    /// @note Returns all zeros if prepare() not called
    /// @note Returns all zeros and resets state on NaN/Inf input
    /// @note Peak, allpass, and shelf outputs are not included
    [[nodiscard]] SVFOutputs processMulti(float input) noexcept {
        // FR-021: Return zeros if not prepared
        if (!prepared_) {
            return SVFOutputs{.low = 0.0f, .high = 0.0f, .band = 0.0f, .notch = 0.0f};
        }

        // FR-022: Handle NaN/Inf input
        if (detail::isNaN(input) || detail::isInf(input)) {
            reset();
            return SVFOutputs{.low = 0.0f, .high = 0.0f, .band = 0.0f, .notch = 0.0f};
        }

        // Per-sample coefficient smoothing (when enabled)
        if (smoothingEnabled_) {
            advanceSmoother();
        }

        // FR-016: Per-sample computation
        const float v3 = input - ic2eq_;
        const float v1 = a1_ * ic1eq_ + a2_ * v3;
        const float v2 = ic2eq_ + a2_ * ic1eq_ + a3_ * v3;

        // Update integrator states (trapezoidal rule)
        ic1eq_ = 2.0f * v1 - ic1eq_;
        ic2eq_ = 2.0f * v2 - ic2eq_;

        // FR-019: Flush denormals after every process() call
        ic1eq_ = detail::flushDenormal(ic1eq_);
        ic2eq_ = detail::flushDenormal(ic2eq_);

        // Compute all outputs
        // Note: HP = v0 - k*v1 - v2 (using input v0, not v3)
        // Note: Band is normalized by k for constant 0dB peak gain (BPK)
        SVFOutputs out{};
        out.low = v2;
        out.band = k_ * v1;  // Normalized for constant 0dB peak
        out.high = input - k_ * v1 - v2;
        out.notch = out.low + out.high;

        return out;
    }

private:
    // =========================================================================
    // Internal Methods
    // =========================================================================

    /// @brief Update all filter coefficients based on current parameters.
    void updateCoefficients() noexcept {
        // FR-013: g = tan(pi * cutoff / sampleRate), scaled in the shelf modes
        g_ = modeG();

        // FR-013: k = 1/Q, 1/(Q*A) in Peak mode
        k_ = modeK();

        // FR-014: Derived coefficients
        updateDerivedCoefficients();
    }

    /// @brief Recompute a1, a2, a3 and mix coefficients from current g_ and k_.
    void updateDerivedCoefficients() noexcept {
        a1_ = 1.0f / (1.0f + g_ * (g_ + k_));
        a2_ = g_ * a1_;
        a3_ = g_ * a2_;
        updateMixCoefficients();
    }

    /// @brief Compute the g coefficient from a cutoff frequency.
    [[nodiscard]] float computeG(float hz) const noexcept {
        return std::tan(kPi * hz / static_cast<float>(sampleRate_));
    }

    /// The modes whose g or k depends on the gain.
    [[nodiscard]] static constexpr bool isGainMode(SVFMode mode) noexcept {
        return mode == SVFMode::Peak || mode == SVFMode::LowShelf || mode == SVFMode::HighShelf;
    }

    /// @brief g of the current mode, cutoff and gain.
    ///
    /// A shelf's corner is scaled by the gain so that its half-gain point stays at the cutoff:
    /// Julius O. Smith III, "Digital State-Variable Filters", CCRMA, Stanford
    /// (https://ccrma.stanford.edu/~jos/svf/svf.pdf), Table 1: low shelf g / sqrt(A), high shelf g * sqrt(A).
    [[nodiscard]] float modeG() const noexcept {
        const float g = computeG(cutoffHz_);
        if (mode_ == SVFMode::LowShelf) return g / std::sqrt(A_);
        if (mode_ == SVFMode::HighShelf) return g * std::sqrt(A_);
        return g;
    }

    /// @brief k of the current mode, Q and gain: 1/Q, and 1/(Q*A) for the bell (same source and table), which
    /// makes a cut the mirror image of the boost.
    [[nodiscard]] float modeK() const noexcept {
        return (mode_ == SVFMode::Peak) ? 1.0f / (q_ * A_) : 1.0f / q_;
    }

    /// @brief Apply a change of the gain, or a change into or out of a gain mode: g, k and the mix all depend on it.
    void refreshGainMode() noexcept {
        if (smoothingEnabled_) {
            gTarget_ = modeG();
            kTarget_ = modeK();
            computeMixTargets();
        } else {
            updateCoefficients();
            gTarget_ = g_;
            kTarget_ = k_;
        }
    }

    /// @brief Advance the one-pole smoother for g, k, and mix coefficients.
    void advanceSmoother() noexcept {
        const float gDiff = gTarget_ - g_;
        const float kDiff = kTarget_ - k_;
        const float m0Diff = m0Target_ - m0_;
        const float m1Diff = m1Target_ - m1_;
        const float m2Diff = m2Target_ - m2_;

        constexpr float kEpsilon = 1e-7f;
        const bool gkSettled = std::abs(gDiff) < kEpsilon
                            && std::abs(kDiff) < kEpsilon;
        const bool mixSettled = std::abs(m0Diff) < kEpsilon
                             && std::abs(m1Diff) < kEpsilon
                             && std::abs(m2Diff) < kEpsilon;

        if (gkSettled && mixSettled) return;

        if (!gkSettled) {
            g_ += smoothCoeff_ * gDiff;
            k_ += smoothCoeff_ * kDiff;
            // Update derived a1/a2/a3 (NOT mix - those are smoothed separately)
            a1_ = 1.0f / (1.0f + g_ * (g_ + k_));
            a2_ = g_ * a1_;
            a3_ = g_ * a2_;
        }

        if (!mixSettled) {
            m0_ += smoothCoeff_ * m0Diff;
            m1_ += smoothCoeff_ * m1Diff;
            m2_ += smoothCoeff_ * m2Diff;
        }
    }

    /// @brief Recalculate smoothing coefficient from time constant and sample rate.
    void recalcSmoothCoeff() noexcept {
        if (smoothingTimeSec_ > 0.0f && sampleRate_ > 0.0) {
            smoothCoeff_ = 1.0f - std::exp(
                -1.0f / (smoothingTimeSec_ * static_cast<float>(sampleRate_)));
        } else {
            smoothCoeff_ = 1.0f; // Instant (no smoothing)
        }
    }

    /// @brief Update mode mixing coefficients based on current mode and parameters.
    ///
    /// The Cytomic SVF computes: output = m0*high + m1*band + m2*low
    /// where high = input - k*band - low (computed differently for efficiency)
    ///
    /// Mode mixing coefficients per Cytomic SvfLinearTrapOptimised2.pdf:
    /// - Lowpass:   m0=0, m1=0, m2=1
    /// - Highpass:  m0=1, m1=0, m2=0
    /// - Bandpass (constant peak gain): m0=0, m1=k, m2=0 (normalized by 1/Q)
    /// - Notch:     m0=1, m1=0, m2=1 (low + high)
    /// - Allpass:   m0=1, m1=-2*k, m2=1 (phase shift only)
    /// - Peak:      m0=1, m1=k*A^2, m2=1 (k = 1/(Q*A), see modeK())
    /// - LowShelf:  m0=1, m1=k*A, m2=A^2 (g scaled, see modeG())
    /// - HighShelf: m0=A^2, m1=k*A, m2=1 (g scaled, see modeG())
    void updateMixCoefficients() noexcept {
        // FR-017: Mode mixing coefficients
        switch (mode_) {
            case SVFMode::Lowpass:
                m0_ = 0.0f;
                m1_ = 0.0f;
                m2_ = 1.0f;
                break;
            case SVFMode::Highpass:
                m0_ = 1.0f;
                m1_ = 0.0f;
                m2_ = 0.0f;
                break;
            case SVFMode::Bandpass:
                // Constant 0dB peak gain bandpass (BPK in Cytomic)
                // The raw bandpass v1 has gain proportional to Q
                // Multiply by k = 1/Q to normalize to 0dB peak
                m0_ = 0.0f;
                m1_ = k_;
                m2_ = 0.0f;
                break;
            case SVFMode::Notch:
                // Notch = low + high
                m0_ = 1.0f;
                m1_ = 0.0f;
                m2_ = 1.0f;
                break;
            case SVFMode::Allpass:
                // Allpass = low + high - k*band = low + high - 2*k*band + k*band
                // Actually: allpass = input - 2*k*band (phase-only transformation)
                // Using mix: high + (-2*k)*band + low
                // Note: high already has -k*band subtracted, so:
                // high + low = notch, and allpass = notch - k*band
                // So: m0=1, m1=-k, m2=1 (wait, need to verify)
                // Actually from Cytomic: AP = v0 - 2*k*v1 where v0=input
                // But we're mixing: m0*high + m1*band + m2*low
                // high = v0 - k*v1 - low, so:
                // allpass = v0 - 2*k*v1 = (v0 - k*v1 - low) + low - k*v1
                //         = high + low - k*band
                // So m0=1, m1=-k, m2=1
                m0_ = 1.0f;
                m1_ = -k_;
                m2_ = 1.0f;
                break;
            case SVFMode::Peak:
                // Peak EQ (parametric bell) from Cytomic:
                // peak = input + k*(A^2-1)*band
                // Rewritten as mix: high + low + k*(A^2-1)*band
                //                 = (input - k*band - low) + low + k*(A^2-1)*band
                //                 = input - k*band + k*(A^2-1)*band
                //                 = input + k*band*(A^2-1-1)
                //                 = input + k*band*(A^2-2)
                // Hmm, let me re-check. The Cytomic peak formula is:
                // peak = v0 + k*(A*A - 1)*v1 where A = 10^(dB/40)
                // To express as mix: m0*high + m1*band + m2*low
                // high + low = v0 - k*v1 (that's the notch)
                // So: peak = (high + low) + k*v1 + k*(A*A-1)*v1
                //          = high + low + k*A*A*v1
                //          = 1*high + k*A*A*band + 1*low
                m0_ = 1.0f;
                m1_ = k_ * A_ * A_;
                m2_ = 1.0f;
                break;
            case SVFMode::LowShelf:
                // LowShelf from Cytomic: shelf = input + k*(A-1)*band + (A*A-1)*low
                // = (high + low) + k*band + k*(A-1)*band + (A*A-1)*low
                // = high + k*band*(1 + A - 1) + low + (A*A-1)*low
                // Wait, let me re-derive:
                // input = high + k*band + low (from high definition)
                // shelf = input + k*(A-1)*band + (A*A-1)*low
                //       = high + k*band + low + k*(A-1)*band + (A*A-1)*low
                //       = high + k*A*band + A*A*low
                m0_ = 1.0f;
                m1_ = k_ * A_;
                m2_ = A_ * A_;
                break;
            case SVFMode::HighShelf:
                // HighShelf (Table 1 of the source at modeG()): shelf = A*A*input + k*(1-A)*A*band + (1-A*A)*low
                // input = high + k*band + low
                // shelf = A*A*high + k*(A*A + A - A*A)*band + (A*A + 1 - A*A)*low
                //       = A*A*high + k*A*band + low
                m0_ = A_ * A_;
                m1_ = k_ * A_;
                m2_ = 1.0f;
                break;
        }

        // With smoothing off nothing ramps, so the targets are the live mix.
        // Otherwise they keep the mix of the mode current at prepare(), and
        // snapToTarget() or a later enableSmoothing(true) plays that mode
        // (MB-273: Membrum's Bandpass exciter filters ran as Lowpass).
        if (!smoothingEnabled_) {
            m0Target_ = m0_;
            m1Target_ = m1_;
            m2Target_ = m2_;
        }
    }

    /// @brief Compute mix coefficient targets for the current mode and the
    /// TARGET k value.
    ///
    /// Same logic as updateMixCoefficients() but writes to target variables
    /// instead of active values, for use with the per-sample smoother. Built
    /// from kTarget_, not k_, so the target mix always belongs to the target
    /// resonance: a snap (snapToTarget, reset) lands on a consistent mix, and
    /// the smoother needs no per-sample recompute (RULE-1203-SVF-MIX-TARGET).
    void computeMixTargets() noexcept {
        switch (mode_) {
            case SVFMode::Lowpass:
                m0Target_ = 0.0f; m1Target_ = 0.0f; m2Target_ = 1.0f;
                break;
            case SVFMode::Highpass:
                m0Target_ = 1.0f; m1Target_ = 0.0f; m2Target_ = 0.0f;
                break;
            case SVFMode::Bandpass:
                m0Target_ = 0.0f; m1Target_ = kTarget_; m2Target_ = 0.0f;
                break;
            case SVFMode::Notch:
                m0Target_ = 1.0f; m1Target_ = 0.0f; m2Target_ = 1.0f;
                break;
            case SVFMode::Allpass:
                m0Target_ = 1.0f; m1Target_ = -kTarget_; m2Target_ = 1.0f;
                break;
            case SVFMode::Peak:
                m0Target_ = 1.0f; m1Target_ = kTarget_ * A_ * A_; m2Target_ = 1.0f;
                break;
            case SVFMode::LowShelf:
                m0Target_ = 1.0f; m1Target_ = kTarget_ * A_; m2Target_ = A_ * A_;
                break;
            case SVFMode::HighShelf:
                m0Target_ = A_ * A_;
                m1Target_ = kTarget_ * A_;
                m2Target_ = 1.0f;
                break;
        }
    }

    /// @brief Clamp cutoff frequency to valid range.
    [[nodiscard]] float clampCutoff(float hz) const noexcept {
        const float maxFreq = static_cast<float>(sampleRate_) * kMaxCutoffRatio;
        if (hz < kMinCutoff) return kMinCutoff;
        if (hz > maxFreq) return maxFreq;
        return hz;
    }

    /// @brief Clamp Q factor to valid range.
    [[nodiscard]] static float clampQ(float q) noexcept {
        if (q < kMinQ) return kMinQ;
        if (q > kMaxQ) return kMaxQ;
        return q;
    }

    /// @brief Clamp gain to valid range.
    [[nodiscard]] static float clampGainDb(float dB) noexcept {
        if (dB < kMinGainDb) return kMinGainDb;
        if (dB > kMaxGainDb) return kMaxGainDb;
        return dB;
    }

    // =========================================================================
    // Member Variables
    // =========================================================================

    // Configuration
    double sampleRate_ = 44100.0;
    float cutoffHz_ = 1000.0f;
    float q_ = kButterworthQ;
    float gainDb_ = 0.0f;
    SVFMode mode_ = SVFMode::Lowpass;
    bool prepared_ = false;

    // Coefficients (see data-model.md for derivation)
    float g_ = 0.0f;   // tan(pi * fc / fs), see modeG()
    float k_ = 1.0f;   // 1/Q, see modeK()
    float a1_ = 0.0f;  // 1 / (1 + g*(g+k))
    float a2_ = 0.0f;  // g * a1
    float a3_ = 0.0f;  // g * a2
    float A_ = 1.0f;   // 10^(dB/40) for shelf/peak

    // Mode mixing coefficients (active)
    float m0_ = 0.0f;  // high coefficient
    float m1_ = 0.0f;  // band coefficient
    float m2_ = 1.0f;  // low coefficient

    // Mode mixing coefficient targets (for smoothing)
    float m0Target_ = 0.0f;
    float m1Target_ = 0.0f;
    float m2Target_ = 1.0f;

    // Integrator state
    float ic1eq_ = 0.0f;
    float ic2eq_ = 0.0f;

    // Coefficient smoothing
    float gTarget_ = 0.0f;
    float kTarget_ = 1.0f;
    float smoothCoeff_ = 1.0f;
    float smoothingTimeSec_ = kDefaultSmoothingTimeSec;
    bool smoothingEnabled_ = false;
};

} // namespace Krate::DSP

