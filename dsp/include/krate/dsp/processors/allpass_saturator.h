// ==============================================================================
// Layer 2: DSP Processor - Allpass-Saturator Network
// ==============================================================================
// Resonant distortion processor using allpass filters with saturation in
// feedback loops. Creates pitched, self-oscillating resonances that can be
// excited by input audio.
//
// Feature: 109-allpass-saturator-network
// Layer: 2 (DSP Processors)
// Dependencies:
//   - Layer 1: Biquad, DelayLine, Waveshaper, DCBlocker, OnePoleSmoother, OnePoleLP
//   - Layer 0: math_constants.h, db_utils.h, sigmoid.h
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (RAII, value semantics, C++20)
// - Principle IX: Layer 2 (depends only on Layer 0/1)
// - Principle X: DSP Constraints (saturation, DC blocking, feedback limiting)
// - Principle XII: Test-First Development
//
// Reference: specs/109-allpass-saturator-network/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/sigmoid.h>
#include <krate/dsp/primitives/biquad.h>
#include <krate/dsp/primitives/biquad_section_d.h>
#include <krate/dsp/primitives/dc_blocker.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/one_pole.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/waveshaper.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>


namespace Krate::DSP {

// =============================================================================
// NetworkTopology Enumeration (FR-004 to FR-008)
// =============================================================================

/// @brief Available network topology configurations.
///
/// Each topology creates different resonant characteristics:
/// - SingleAllpass: Pitched resonance at specified frequency
/// - AllpassChain: Inharmonic, bell-like tones from cascaded stages
/// - KarplusStrong: Plucked string synthesis
/// - FeedbackMatrix: Dense, evolving textures with cross-channel interaction
enum class NetworkTopology : uint8_t {
    SingleAllpass = 0,   ///< Single allpass + saturator feedback loop
    AllpassChain = 1,    ///< 4 cascaded allpasses at prime frequency ratios
    KarplusStrong = 2,   ///< Delay + lowpass + saturator (string synthesis)
    FeedbackMatrix = 3   ///< 4x4 Householder matrix of cross-fed saturators
};

// =============================================================================
// AllpassSaturator Class (FR-001 to FR-030)
// =============================================================================

/// @brief Resonant distortion processor using allpass filters with saturation.
///
/// Creates pitched, self-oscillating resonances that can be excited by input.
/// Supports four topologies for different timbral characteristics.
///
/// @par Signal Flow (varies by topology)
/// @code
/// SingleAllpass:
///   input -> [+] -> [allpass] -> [saturator] -> [soft clip] -> output
///             ^                                      |
///             |_______ feedback * gain _____________|
///
/// KarplusStrong:
///   input -> [delay] -> [saturator] -> [1-pole LP] -> [soft clip] -> output
///              ^                                          |
///              |__________ feedback _____________________|
/// @endcode
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety (noexcept, zero allocations in process)
/// - Principle IX: Layer 2 (depends only on Layer 0/1)
/// - Principle X: DSP Constraints (saturation, DC blocking, feedback < 100%)
///
/// @see specs/109-allpass-saturator-network/spec.md
class AllpassSaturator {
public:
    // =========================================================================
    // Lifecycle (FR-001, FR-002, FR-003)
    // =========================================================================

    /// @brief Default constructor.
    AllpassSaturator() noexcept = default;

    /// @brief Destructor.
    ~AllpassSaturator() = default;

    // Non-copyable (contains delay buffers)
    AllpassSaturator(const AllpassSaturator&) = delete;
    AllpassSaturator& operator=(const AllpassSaturator&) = delete;

    // Movable
    AllpassSaturator(AllpassSaturator&&) noexcept = default;
    AllpassSaturator& operator=(AllpassSaturator&&) noexcept = default;

    /// @brief Prepare the processor for processing.
    ///
    /// Allocates internal buffers and initializes components.
    /// Must be called before process().
    ///
    /// @param sampleRate Sample rate in Hz (44100-192000)
    /// @param maxBlockSize Maximum samples per process() call (unused, for API consistency)
    ///
    /// @post prepared_ = true, ready for process() calls
    /// @note FR-001, FR-003: Supports 44100Hz to 192000Hz
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;

    /// @brief Clear all internal state without reallocation.
    ///
    /// Use when starting new audio to prevent artifacts from previous processing.
    /// Does not change parameter values.
    ///
    /// @note FR-002: Resets all delay buffers, filter states, and feedback values
    void reset() noexcept;

    /// @brief Return every setting and state to a default-constructed instance's, prepared at the
    /// current sample rate: a re-used instance then runs as a fresh one does (its smoothers glide
    /// from the defaults, not from the last use). reset() keeps the settings and smoothers. The
    /// reference rates return to none: an owner that sets them sets them again and re-prepares.
    ///
    /// @note Real-time safe once prepared: the Karplus-Strong delay prepare() sized is kept
    void restoreConstructionState() noexcept;

    /// @brief Take over @p other's loop and DC-blocker state (warm start), keeping this
    /// instance's sample rate and parameters.
    ///
    /// For an owner that starts a cleared copy of a running saturator at another sample rate (an
    /// oversampling switch): from a cleared state a loop can settle on a different state than the
    /// running one, and the 10 Hz DC blocker passes the loop's DC as a step that decays over
    /// ~150 ms. The DC blocker starts on the mean @p other's removes (the loop output's DC); the
    /// SingleAllpass, AllpassChain and FeedbackMatrix loops take the damping lowpasses' state and
    /// the last outputs, and their allpass filters, configured for this rate, start settled on the
    /// DC their input then carries. KarplusStrong (its delay line is not carried) starts cleared.
    /// Does nothing unless both are prepared and run the same topology; never called, nothing changes.
    void warmStartFrom(const AllpassSaturator& other) noexcept;

    // =========================================================================
    // Topology Selection (FR-004 to FR-009)
    // =========================================================================

    /// @brief Set the network topology configuration.
    ///
    /// Changes take effect immediately. State is reset to prevent artifacts.
    ///
    /// @param topology Network configuration to use
    ///
    /// @note FR-004: Immediate topology change
    /// @note FR-009: Resets state on topology change
    void setTopology(NetworkTopology topology) noexcept;

    /// @brief Get the current topology.
    /// @return Current network topology
    [[nodiscard]] NetworkTopology getTopology() const noexcept;

    // =========================================================================
    // Frequency Control (FR-010 to FR-012)
    // =========================================================================

    /// @brief Set the resonant frequency.
    ///
    /// For most topologies, this sets the pitch of the resonance.
    /// For AllpassChain, sets the base frequency (stages at f, 1.5f, 2.33f, 3.67f).
    ///
    /// @param hz Frequency in Hz (clamped to [20, sampleRate * 0.45])
    ///
    /// @note FR-010, FR-011: Clamped to valid range
    /// @note FR-012: 10ms smoothing for click-free changes
    void setFrequency(float hz) noexcept;

    /// @brief Get the current frequency setting.
    /// @return Target frequency in Hz
    [[nodiscard]] float getFrequency() const noexcept;

    // =========================================================================
    // Feedback Control (FR-013 to FR-016)
    // =========================================================================

    /// @brief Set the feedback amount.
    ///
    /// Controls resonance intensity and sustain:
    /// - 0.0 = no feedback (single pass through)
    /// - 0.5 = moderate resonance
    /// - 0.9+ = self-oscillation with input excitation
    ///
    /// @param feedback Feedback amount (clamped to [0.0, 0.999])
    ///
    /// @note FR-013: Valid range 0.0 to 1.0
    /// @note FR-014: Values > 0.9 enable self-oscillation
    /// @note FR-015: Soft clipping at +/-2.0 prevents unbounded growth
    /// @note FR-016: 10ms smoothing for click-free changes
    void setFeedback(float feedback) noexcept;

    /// @brief Get the current feedback setting.
    /// @return Target feedback amount
    [[nodiscard]] float getFeedback() const noexcept;

    // =========================================================================
    // Saturation Control (FR-017 to FR-020)
    // =========================================================================

    /// @brief Set the saturation transfer function.
    ///
    /// @param type Waveshape algorithm to use (from Waveshaper primitive)
    ///
    /// @note FR-017, FR-018: Supports all WaveshapeType values
    void setSaturationCurve(WaveshapeType type) noexcept;

    /// @brief Get the current saturation curve.
    /// @return Current waveshape type
    [[nodiscard]] WaveshapeType getSaturationCurve() const noexcept;

    /// @brief Set the saturation drive amount.
    ///
    /// Controls saturation intensity:
    /// - 0.1 = subtle warmth
    /// - 1.0 = moderate saturation
    /// - 10.0 = aggressive distortion
    ///
    /// @param drive Drive amount (clamped to [0.1, 10.0])
    ///
    /// @note FR-019: Valid range 0.1 to 10.0
    /// @note FR-020: 10ms smoothing for click-free changes
    void setDrive(float drive) noexcept;

    /// @brief Get the current drive setting.
    /// @return Target drive amount
    [[nodiscard]] float getDrive() const noexcept;

    // =========================================================================
    // Karplus-Strong Specific (FR-021 to FR-023)
    // =========================================================================

    /// @brief Set the decay time for KarplusStrong topology.
    ///
    /// Controls how long the string resonates after excitation.
    /// Only affects KarplusStrong topology; ignored for others.
    ///
    /// @param seconds Decay time in seconds (RT60)
    ///
    /// @note FR-021, FR-022: Only affects KarplusStrong
    /// @note FR-023: Converted to lowpass cutoff for string-like decay
    void setDecay(float seconds) noexcept;

    /// @brief Get the current decay setting.
    /// @return Target decay time in seconds
    [[nodiscard]] float getDecay() const noexcept;

    /// @brief The KarplusStrong delay that tunes the loop to @p frequency.
    ///
    /// The loop is readAllpass(d) - read BEFORE the write, so the sample written
    /// d + 1 steps earlier - then the memoryless waveshaper, the loop lowpass and
    /// the memoryless soft clip. Its phase comes round at the frequency where
    /// d + 1 + the lowpass's phase delay equals one period, so d is fs / f minus
    /// both (follow-up 92: without them the node was -2 to -273 cents flat).
    /// OnePoleLP is y = (1 - a) x + a y[n-1], a = exp(-2 pi fc / fs)
    /// (one_pole.h), so its phase delay at w is atan2(a sin w, 1 - a cos w) / w.
    ///
    /// A LOSSY loop rings below that phase crossing: its pole sits at
    /// dw = -A A' / (T^2 + A'^2) from it, with A = ln of the loop's small-signal
    /// gain per period (feedback x drive x |lowpass|), A' = dA/dw and T = 2 pi / w
    /// (first-order expansion of the loop equation about the crossing). MEASURED:
    /// A6 at damping 0.3 rang -12.7 cents at 44.1 kHz with the crossing exactly
    /// on A6. The crossing is therefore aimed dw above the note. A >= 0 (the
    /// waveshaper sustains the loop into saturation) has no shift, so A is
    /// clamped to <= 0.
    ///
    /// Clamped to kMinKarplusDelaySamples, the allpass interpolator's minimum.
    /// Out of line so every caller - the cached shipping path and the
    /// per-sample t416 reference - computes the identical value.
    [[nodiscard]] ITERUM_NOINLINE static float karplusLoopDelaySamples(
        double sampleRate, float frequency, float lowpassCutoffHz, float loopGain) noexcept {
        const auto fs = static_cast<float>(sampleRate);
        const float w = kTwoPi * frequency / fs;
        const float a = std::exp(-kTwoPi * lowpassCutoffHz / fs);
        const float den = 1.0f - (2.0f * a * std::cos(w)) + (a * a);
        const float lowpassGain = (1.0f - a) / std::sqrt(den);
        const float lossPerPeriod =
            std::min(std::log(std::max(loopGain * lowpassGain, kMinKarplusLoopGain)), 0.0f);
        const float lossSlope = -a * std::sin(w) / den;
        const float period = kTwoPi / w;
        const float poleShift =
            -lossPerPeriod * lossSlope / ((period * period) + (lossSlope * lossSlope));
        const float wc = w - poleShift;
        const float lowpassPhaseDelay =
            std::atan2(a * std::sin(wc), 1.0f - (a * std::cos(wc))) / wc;
        constexpr float kReadBeforeWriteDelay = 1.0f;
        return std::max((kTwoPi / wc) - kReadBeforeWriteDelay - lowpassPhaseDelay,
                        kMinKarplusDelaySamples);
    }

    /// Floor for karplusLoopDelaySamples' log: below it the tone dies within a
    /// period and its pitch is moot.
    static constexpr float kMinKarplusLoopGain = 1.0e-4f;

    /// DelayLine::readAllpass's minimum fractional delay (delay_line.h).
    static constexpr float kMinKarplusDelaySamples = 0.5f;

    // =========================================================================
    // Damping Control
    // =========================================================================

    /// @brief Set the feedback damping amount.
    ///
    /// Controls high-frequency attenuation in the feedback path:
    /// - 0.0 = no damping (transparent)
    /// - 1.0 = heavy damping (dark, muffled resonance)
    ///
    /// Applied per-topology:
    /// - SingleAllpass/FeedbackMatrix: One-pole LP on stage feedback
    /// - AllpassChain: One-pole LP on chain feedback
    /// - KarplusStrong: Scales the existing lowpass cutoff
    ///
    /// @param damping Damping amount (clamped to [0.0, 1.0])
    void setDamping(float damping) noexcept;

    /// @brief Get the current damping setting.
    /// @return Target damping amount
    [[nodiscard]] float getDamping() const noexcept;

    /// @brief Map Damping to its loop lowpass cutoff against @p refFs instead of the prepared rate
    /// (BR-024): the cutoff in Hz is the one @p refFs gives, clamped to 0.45 x the rate. 0 (the
    /// default): against the prepared rate. Re-applies the damping; allocates nothing.
    void setDampingReferenceRate(double refFs) noexcept;

    /// @brief Map KarplusStrong's decay cutoff against @p refFs instead of the prepared rate
    /// (BR-024): 0.4 x @p refFs is its top, clamped to 0.4 x the rate. 0 (the default): against
    /// the prepared rate. Taken by the next sample; allocates nothing.
    void setKarplusReferenceRate(double refFs) noexcept;

    /// @brief Keep the AllpassChain loop gain below 1 at every drive (block-rate audit T9.71, opt-in):
    /// the chain's feedback is held to at most kChainLoopGainCeiling / (drive x the curve's largest
    /// |f(x) / x|), so a resonance decays once the input stops. Without it a loop gain above 1 (feedback
    /// 0.5 at drive 4.06) latches, by chance, on a lasting tone or on DC. Off (the default) leaves the
    /// chain as it was; restoreConstructionState() turns it off. The other topologies are unaffected.
    void setChainLoopGainLimit(bool enabled) noexcept;

    /// The small-signal loop gain setChainLoopGainLimit() keeps the AllpassChain loop at or below
    static constexpr float kChainLoopGainCeiling = 0.98f;

    /// FeedbackMatrix's cross-feedback lowpass (Butterworth at this cutoff, at most 0.45 fs): its zero at fs / 2
    /// keeps the loop from oscillating there. The Householder matrix's -1 eigenvalue, the one-sample loop and an
    /// allpass of gain 1 at fs / 2 gave a loop gain of feedback x the shaper's slope at fs / 2, above 1 at high
    /// drive: rounding noise grew into an fs / 2 oscillation whose phase followed the platform's libm.
    static constexpr double kMatrixCrossLowpassHz = 20000.0;

    /// @brief The loop lowpass cutoff in Hz the damping maps to (SingleAllpass, AllpassChain,
    /// FeedbackMatrix).
    [[nodiscard]] float getDampingCutoffHz() const noexcept;

    /// @brief KarplusStrong's loop lowpass cutoff in Hz from decay and frequency, before damping.
    [[nodiscard]] float getKarplusCutoffHz() const noexcept;

    // =========================================================================
    // Processing (FR-024 to FR-030)
    // =========================================================================

    /// @brief Process a single sample.
    ///
    /// @param input Input sample
    /// @return Processed output sample
    ///
    /// @note FR-024: In-place block processing available
    /// @note FR-025: Real-time safe (no allocations)
    /// @note FR-026: Handles NaN/Inf by resetting and returning 0
    /// @note FR-027: Flushes denormals
    /// @note FR-028: DC blocking after saturation
    /// @note FR-029, FR-030: Bounded output via soft clipping
    [[nodiscard]] float process(float input) noexcept;

    /// @brief Process a block of samples in-place.
    ///
    /// @param buffer Audio buffer (modified in place)
    /// @param numSamples Number of samples to process
    ///
    /// @note Equivalent to calling process() for each sample
    void processBlock(float* buffer, size_t numSamples) noexcept;

    // =========================================================================
    // Query Methods
    // =========================================================================

    /// @brief Check if processor has been prepared.
    /// @return true if prepare() has been called
    [[nodiscard]] bool isPrepared() const noexcept;

    /// @brief Get the current sample rate.
    /// @return Sample rate in Hz, or 0 if not prepared
    [[nodiscard]] double getSampleRate() const noexcept;

    // =========================================================================
    // Public Internal Types (exposed for testing)
    // =========================================================================

    /// @brief 4x4 unitary Householder feedback matrix for FeedbackMatrix topology.
    struct HouseholderMatrix {
        /// Apply Householder reflection to 4-element vector.
        /// H = I - 2vv^T where v = [0.5, 0.5, 0.5, 0.5]
        /// Matrix form:
        /// | -0.5  0.5  0.5  0.5 |
        /// |  0.5 -0.5  0.5  0.5 |
        /// |  0.5  0.5 -0.5  0.5 |
        /// |  0.5  0.5  0.5 -0.5 |
        static void multiply(const float in[4], float out[4]) noexcept {
            const float sum = in[0] + in[1] + in[2] + in[3];
            out[0] = 0.5f * (sum - 2.0f * in[0]);
            out[1] = 0.5f * (sum - 2.0f * in[1]);
            out[2] = 0.5f * (sum - 2.0f * in[2]);
            out[3] = 0.5f * (sum - 2.0f * in[3]);
        }
    };

private:
    // =========================================================================
    // Internal Types
    // =========================================================================

    /// @brief Single allpass filter with saturation in the feedback loop.
    class SaturatedAllpassStage {
    public:
        void prepare(double sampleRate) noexcept;
        void reset() noexcept;
        /// Take over @p other's damping and last-output state at @p sampleRate; the allpass (configured
        /// for this rate) starts settled on the constant input @p allpassInput.
        void warmStartFrom(const SaturatedAllpassStage& other, double sampleRate, float allpassInput) noexcept;
        void setFrequency(float hz, float sampleRate) noexcept;
        void setDrive(float drive) noexcept;
        void setSaturationCurve(WaveshapeType type) noexcept;
        void setDampingCutoff(float cutoff) noexcept;
        [[nodiscard]] float process(float input, float feedbackGain) noexcept;

    private:
        /// Double coefficients and state (design 2.13): a float32 RBJ allpass at Q 10 and a tiny fc/fs
        /// (400 Hz at a 1.5 MHz clock) kept a rate-dependent limit cycle after the input stopped (BR-236).
        BiquadSectionD allpass_;
        Waveshaper waveshaper_;
        OnePoleLP dampingLP_;
        float lastOutput_ = 0.0f;
    };

    // =========================================================================
    // Internal Helpers
    // =========================================================================

    /// @brief Soft clip feedback signal to +/-2.0 range.
    /// Uses tanh(x * 0.5) * 2.0 for gradual compression.
    [[nodiscard]] static float softClipFeedback(float x) noexcept {
        return Sigmoid::tanh(x * 0.5f) * 2.0f;
    }

    /// @brief Clamp frequency to valid range [20Hz, sampleRate * 0.45].
    [[nodiscard]] float clampFrequency(float hz) const noexcept {
        const float maxFreq = static_cast<float>(sampleRate_) * 0.45f;
        return std::clamp(hz, 20.0f, maxFreq);
    }

    /// @brief Calculate lowpass cutoff and feedback for KarplusStrong decay.
    void decayToFeedbackAndCutoff(float decaySeconds, float frequency,
                                   float& outFeedback, float& outCutoff) const noexcept;

    /// @brief Set @p filter's state to the one a constant input @p input settles it to, at its own
    /// coefficients (warmStartFrom).
    static void primeAtDc(Biquad& filter, float input) noexcept;
    static void primeAtDc(BiquadSectionD& filter, double input) noexcept;

    /// @brief Process SingleAllpass topology.
    [[nodiscard]] float processSingleAllpass(float input) noexcept;

    /// @brief Process AllpassChain topology.
    [[nodiscard]] float processAllpassChain(float input) noexcept;

    /// @brief Process KarplusStrong topology.
    [[nodiscard]] float processKarplusStrong(float input) noexcept;

    /// @brief Process FeedbackMatrix topology.
    [[nodiscard]] float processFeedbackMatrix(float input) noexcept;

    /// @brief Push the smoothed frequency and/or drive into the active topology only.
    void configureActiveTopology(float frequency, float drive,
                                 bool frequencyChanged, bool driveChanged) noexcept;

    /// @brief Update allpass chain frequencies based on base frequency.
    void updateChainFrequencies() noexcept;

    /// @brief Update matrix stage frequencies with slight detuning.
    void updateMatrixFrequencies() noexcept;

    // =========================================================================
    // Configuration
    // =========================================================================

    NetworkTopology topology_ = NetworkTopology::SingleAllpass;
    double sampleRate_ = 44100.0;
    float frequency_ = 440.0f;
    float feedback_ = 0.5f;
    float drive_ = 1.0f;
    float decay_ = 1.0f;
    float damping_ = 0.0f;
    double dampingReferenceRate_ = 0.0;  ///< setDampingReferenceRate; 0 = the prepared rate
    double karplusReferenceRate_ = 0.0;  ///< setKarplusReferenceRate; 0 = the prepared rate
    WaveshapeType saturationCurve_ = WaveshapeType::Tanh;
    bool prepared_ = false;

    // =========================================================================
    // Parameter Smoothers (10ms time constant)
    // =========================================================================

    OnePoleSmoother frequencySmoother_;
    OnePoleSmoother feedbackSmoother_;
    OnePoleSmoother driveSmoother_;

    // Smoothed frequency / drive last pushed into the active topology (D-084).
    // kNotApplied (below every legal value) forces the next process() to
    // configure; prepare() and a topology change set it.
    static constexpr float kNotApplied = -1.0f;
    float appliedFrequency_ = kNotApplied;
    float appliedDrive_ = kNotApplied;

    // =========================================================================
    // Shared Components
    // =========================================================================

    DCBlocker dcBlocker_;

    // =========================================================================
    // SingleAllpass Components
    // =========================================================================

    SaturatedAllpassStage singleStage_;

    // =========================================================================
    // AllpassChain Components (4 stages at prime frequency ratios)
    // =========================================================================

    static constexpr std::array<float, 4> kChainFrequencyRatios = {1.0f, 1.5f, 2.33f, 3.67f};
    std::array<Biquad, 4> chainAllpasses_;
    Waveshaper chainWaveshaper_;
    OnePoleLP chainDampingLP_;
    float chainLastOutput_ = 0.0f;
    bool chainLoopGainLimit_ = false;  ///< setChainLoopGainLimit
    float chainSectorGain_ = 1.0f;     ///< largest |f(x) / x| of the saturation curve at drive 1

    /// The largest |f(x) / x| of @p type at drive 1, over |x| from 1e-4 to 100 (the curve's sector gain:
    /// its small-signal gain bound, the damping lowpass, allpasses and soft clip adding at most 1)
    [[nodiscard]] static float curveSectorGain(WaveshapeType type) noexcept {
        Waveshaper shaper;
        shaper.setType(type);
        shaper.setDrive(1.0f);
        float gain = 0.0f;
        float x = 1e-4f;
        for (int k = 0; k <= 60; ++k) {
            gain = std::max({gain, std::abs(shaper.process(x) / x), std::abs(shaper.process(-x) / x)});
            x *= 1.2589254f;  // 10^0.1
        }
        return gain;
    }

    /// The AllpassChain feedback this sample: the smoothed feedback, limited by setChainLoopGainLimit
    [[nodiscard]] float chainFeedback() const noexcept {
        const float feedback = feedbackSmoother_.getCurrentValue();
        if (!chainLoopGainLimit_) {
            return feedback;
        }
        const float gainPerFeedback = chainWaveshaper_.getDrive() * chainSectorGain_;
        return feedback * gainPerFeedback > kChainLoopGainCeiling ? kChainLoopGainCeiling / gainPerFeedback : feedback;
    }

    // =========================================================================
    // KarplusStrong Components
    // =========================================================================

    DelayLine ksDelay_;
    OnePoleLP ksLowpass_;
    Waveshaper ksWaveshaper_;
    float ksLastOutput_ = 0.0f;
    /// karplusLoopDelaySamples() for the (frequency, cutoff, loop gain) it was
    /// computed at; recomputed only when one moves. 0 Hz invalidates (prepare()).
    float ksDelayFrequency_ = 0.0f;
    float ksDelayCutoff_ = 0.0f;
    float ksDelayLoopGain_ = 0.0f;
    float ksDelaySamples_ = 0.0f;

    // =========================================================================
    // FeedbackMatrix Components (4x4 Householder)
    // =========================================================================

    static constexpr std::array<float, 4> kMatrixDetuneRatios = {1.0f, 1.003f, 0.997f, 1.005f};
    std::array<SaturatedAllpassStage, 4> matrixStages_;
    std::array<float, 4> matrixLastOutputs_ = {0.0f, 0.0f, 0.0f, 0.0f};
    std::array<BiquadSectionD, 4> matrixCrossLowpass_{};   // kMatrixCrossLowpassHz
};

// =============================================================================
// Inline Implementation
// =============================================================================

// -----------------------------------------------------------------------------
// SaturatedAllpassStage
// -----------------------------------------------------------------------------

inline void AllpassSaturator::SaturatedAllpassStage::prepare(double sampleRate) noexcept {
    // Configure allpass with default Q (the state is kept, as Biquad::configure kept it)
    allpass_.setCoefficients(allpassSectionD(440.0, 10.0, sampleRate));
    waveshaper_.setType(WaveshapeType::Tanh);
    waveshaper_.setDrive(1.0f);
    dampingLP_.prepare(sampleRate);
    dampingLP_.setCutoff(static_cast<float>(sampleRate) * 0.45f); // Transparent by default
    lastOutput_ = 0.0f;
}

inline void AllpassSaturator::SaturatedAllpassStage::reset() noexcept {
    allpass_.reset();
    dampingLP_.reset();
    lastOutput_ = 0.0f;
}

inline void AllpassSaturator::SaturatedAllpassStage::warmStartFrom(const SaturatedAllpassStage& other,
                                                                   double sampleRate, float allpassInput) noexcept {
    // The damping lowpass takes other's state at this rate and cutoff (prepare keeps the state)
    const float cutoff = dampingLP_.getCutoff();
    dampingLP_ = other.dampingLP_;
    dampingLP_.prepare(sampleRate);
    dampingLP_.setCutoff(cutoff);
    lastOutput_ = other.lastOutput_;
    // The allpass (configured for this rate) starts settled on its input's DC
    primeAtDc(allpass_, static_cast<double>(allpassInput));
}

inline void AllpassSaturator::SaturatedAllpassStage::setFrequency(float hz, float sampleRate) noexcept {
    // High Q for sharp resonance; hz clamped as Biquad::configure clamped it
    allpass_.setCoefficients(allpassSectionD(static_cast<double>(detail::clampFrequency(hz, sampleRate)), 10.0,
                                             static_cast<double>(sampleRate)));
}

inline void AllpassSaturator::SaturatedAllpassStage::setDrive(float drive) noexcept {
    waveshaper_.setDrive(drive);
}

inline void AllpassSaturator::SaturatedAllpassStage::setSaturationCurve(WaveshapeType type) noexcept {
    waveshaper_.setType(type);
}

inline void AllpassSaturator::SaturatedAllpassStage::setDampingCutoff(float cutoff) noexcept {
    dampingLP_.setCutoff(cutoff);
}

inline float AllpassSaturator::SaturatedAllpassStage::process(float input, float feedbackGain) noexcept {
    // Apply damping LP to feedback signal
    const float dampedFeedback = dampingLP_.process(lastOutput_);
    const float feedbackedInput = input + dampedFeedback * feedbackGain;

    // Process through allpass
    const auto allpassed = static_cast<float>(allpass_.process(static_cast<double>(feedbackedInput)));

    // Apply saturation
    const float saturated = waveshaper_.process(allpassed);

    // Soft clip to prevent runaway
    lastOutput_ = softClipFeedback(saturated);

    return lastOutput_;
}

// -----------------------------------------------------------------------------
// AllpassSaturator Lifecycle
// -----------------------------------------------------------------------------

inline void AllpassSaturator::prepare(double sampleRate, [[maybe_unused]] size_t maxBlockSize) noexcept {
    sampleRate_ = sampleRate;

    // Configure parameter smoothers (10ms time constant)
    frequencySmoother_.configure(10.0f, static_cast<float>(sampleRate));
    feedbackSmoother_.configure(10.0f, static_cast<float>(sampleRate));
    driveSmoother_.configure(10.0f, static_cast<float>(sampleRate));

    // Snap smoothers to initial values
    frequencySmoother_.snapTo(frequency_);
    feedbackSmoother_.snapTo(feedback_);
    driveSmoother_.snapTo(drive_);

    // Configure DC blocker (10Hz cutoff)
    dcBlocker_.prepare(sampleRate, 10.0f);

    // Prepare SingleAllpass stage
    singleStage_.prepare(sampleRate);
    singleStage_.setFrequency(frequency_, static_cast<float>(sampleRate));
    singleStage_.setDrive(drive_);
    singleStage_.setSaturationCurve(saturationCurve_);

    // Prepare AllpassChain stages
    for (size_t i = 0; i < 4; ++i) {
        chainAllpasses_[i].configure(FilterType::Allpass,
                                      frequency_ * kChainFrequencyRatios[i],
                                      10.0f, 0.0f, static_cast<float>(sampleRate));
    }
    chainWaveshaper_.setType(saturationCurve_);
    chainWaveshaper_.setDrive(drive_);
    chainDampingLP_.prepare(sampleRate);
    chainDampingLP_.setCutoff(static_cast<float>(sampleRate) * 0.45f); // Transparent by default

    // Prepare KarplusStrong delay (max delay for 20Hz minimum frequency)
    const float maxDelaySeconds = 1.0f / 20.0f;  // 50ms for 20Hz
    ksDelay_.prepare(sampleRate, maxDelaySeconds);
    ksLowpass_.prepare(sampleRate);
    ksLowpass_.setCutoff(5000.0f);  // Default cutoff
    ksDelayFrequency_ = 0.0f;       // the cached loop delay belongs to the old rate
    ksWaveshaper_.setType(saturationCurve_);
    ksWaveshaper_.setDrive(drive_);

    // Prepare FeedbackMatrix stages
    for (size_t i = 0; i < 4; ++i) {
        matrixStages_[i].prepare(sampleRate);
        matrixStages_[i].setFrequency(frequency_ * kMatrixDetuneRatios[i],
                                       static_cast<float>(sampleRate));
        matrixStages_[i].setDrive(drive_);
        matrixStages_[i].setSaturationCurve(saturationCurve_);
        matrixCrossLowpass_[i].setCoefficients(
            lowpassSectionD(std::min(kMatrixCrossLowpassHz, 0.45 * sampleRate), 0.7071067811865476, sampleRate));
    }

    appliedFrequency_ = kNotApplied;
    appliedDrive_ = kNotApplied;

    prepared_ = true;
}

inline void AllpassSaturator::reset() noexcept {
    // Snap smoothers to current target values (don't change targets)
    frequencySmoother_.snapToTarget();
    feedbackSmoother_.snapToTarget();
    driveSmoother_.snapToTarget();

    // Reset DC blocker
    dcBlocker_.reset();

    // Reset SingleAllpass
    singleStage_.reset();

    // Reset AllpassChain
    for (auto& ap : chainAllpasses_) {
        ap.reset();
    }
    chainDampingLP_.reset();
    chainLastOutput_ = 0.0f;

    // Reset KarplusStrong
    ksDelay_.reset();
    ksLowpass_.reset();
    ksLastOutput_ = 0.0f;

    // Reset FeedbackMatrix
    for (auto& stage : matrixStages_) {
        stage.reset();
    }
    for (auto& lp : matrixCrossLowpass_) {
        lp.reset();
    }
    matrixLastOutputs_.fill(0.0f);
}

inline void AllpassSaturator::restoreConstructionState() noexcept {
    const bool wasPrepared = prepared_;
    const double rate = sampleRate_;
    DelayLine buffer = std::move(ksDelay_);
    *this = AllpassSaturator{};
    ksDelay_ = std::move(buffer);
    if (wasPrepared) {
        prepare(rate, 0);  // rt-alloc-ok: the Karplus-Strong delay kept above was sized by the first prepare()
    }
}

inline void AllpassSaturator::primeAtDc(Biquad& filter, float input) noexcept {
    // Transposed direct form II at a constant input u: y = H(1) u, z1 = y - b0 u, z2 = b2 u - a2 y.
    // Biquad takes no state directly: a filter with b = (0, z1, z2) and a = 0 holds (z1, z2) after
    // one unit sample, then takes the real coefficients
    const BiquadCoefficients c = filter.coefficients();
    const float den = 1.0f + c.a1 + c.a2;
    const float y = den != 0.0f ? (c.b0 + c.b1 + c.b2) / den * input : 0.0f;
    Biquad seeded;
    seeded.setCoefficients(BiquadCoefficients{.b0 = 0.0f, .b1 = y - c.b0 * input, .b2 = c.b2 * input - c.a2 * y,
                                              .a1 = 0.0f, .a2 = 0.0f});
    (void)seeded.process(1.0f);
    seeded.setCoefficients(c);
    filter = seeded;
}

inline void AllpassSaturator::primeAtDc(BiquadSectionD& filter, double input) noexcept {
    // Transposed direct form II at a constant input u: y = H(1) u, z1 = y - b0 u, z2 = b2 u - a2 y
    const double den = 1.0 + filter.a1 + filter.a2;
    const double y = den != 0.0 ? (filter.b0 + filter.b1 + filter.b2) / den * input : 0.0;
    filter.z1 = y - filter.b0 * input;
    filter.z2 = filter.b2 * input - filter.a2 * y;
}

inline void AllpassSaturator::warmStartFrom(const AllpassSaturator& other) noexcept {
    // KarplusStrong's delay line is not carried: its loop starts cleared, with its blocker
    if (!prepared_ || !other.prepared_ || topology_ != other.topology_ ||
        topology_ == NetworkTopology::KarplusStrong) {
        return;
    }
    // The next output of a blocker is x - (x[n-1] - R y[n-1]): at x = 0, minus the mean it removes,
    // here the loop output's DC
    DCBlocker probe = other.dcBlocker_;
    const float loopDc = -probe.process(0.0f);
    dcBlocker_.setState(loopDc, 0.0f);
    // This rate's coefficients now, at the smoothed values the next sample reads
    appliedFrequency_ = frequencySmoother_.getCurrentValue();
    appliedDrive_ = driveSmoother_.getCurrentValue();
    configureActiveTopology(appliedFrequency_, appliedDrive_, true, true);
    // The loop takes other's damping state and last outputs; its allpass filters, whose state
    // belongs to other's coefficients, start settled on the DC their input carries (allpass DC gain
    // 1): a raw copy knocked a latched loop off its state (0.92 -> 0.44 in one sample, round 4)
    const float feedback = feedbackSmoother_.getCurrentValue();
    switch (topology_) {
        case NetworkTopology::SingleAllpass:
            singleStage_.warmStartFrom(other.singleStage_, sampleRate_, loopDc * feedback);
            break;
        case NetworkTopology::AllpassChain: {
            const float cutoff = chainDampingLP_.getCutoff();
            chainDampingLP_ = other.chainDampingLP_;
            chainDampingLP_.prepare(sampleRate_);  // keeps the state
            chainDampingLP_.setCutoff(cutoff);
            chainLastOutput_ = other.chainLastOutput_;
            for (auto& ap : chainAllpasses_) {
                primeAtDc(ap, loopDc * chainFeedback());
            }
            break;
        }
        case NetworkTopology::FeedbackMatrix: {
            matrixLastOutputs_ = other.matrixLastOutputs_;
            std::array<float, 4> crossFeedback{};
            HouseholderMatrix::multiply(matrixLastOutputs_.data(), crossFeedback.data());
            for (size_t i = 0; i < matrixStages_.size(); ++i) {
                primeAtDc(matrixCrossLowpass_[i], static_cast<double>(crossFeedback[i]));   // unity at DC
                const float allpassInput =
                    crossFeedback[i] * feedback + matrixLastOutputs_[i] * feedback * 0.7f;
                matrixStages_[i].warmStartFrom(other.matrixStages_[i], sampleRate_, allpassInput);
            }
            break;
        }
        case NetworkTopology::KarplusStrong:
            break;
    }
}

// -----------------------------------------------------------------------------
// Topology Selection
// -----------------------------------------------------------------------------

inline void AllpassSaturator::setTopology(NetworkTopology topology) noexcept {
    if (topology_ != topology) {
        topology_ = topology;
        // FR-009: Reset state on topology change
        reset();
        // process() configures only the active topology: bring the new one
        // up to the current smoothed values before its first sample.
        appliedFrequency_ = kNotApplied;
        appliedDrive_ = kNotApplied;
    }
}

inline NetworkTopology AllpassSaturator::getTopology() const noexcept {
    return topology_;
}

// -----------------------------------------------------------------------------
// Frequency Control
// -----------------------------------------------------------------------------

inline void AllpassSaturator::setFrequency(float hz) noexcept {
    frequency_ = clampFrequency(hz);
    frequencySmoother_.setTarget(frequency_);
}

inline float AllpassSaturator::getFrequency() const noexcept {
    return frequency_;
}

// -----------------------------------------------------------------------------
// Feedback Control
// -----------------------------------------------------------------------------

inline void AllpassSaturator::setFeedback(float feedback) noexcept {
    feedback_ = std::clamp(feedback, 0.0f, 0.999f);
    feedbackSmoother_.setTarget(feedback_);
}

inline float AllpassSaturator::getFeedback() const noexcept {
    return feedback_;
}

// -----------------------------------------------------------------------------
// Saturation Control
// -----------------------------------------------------------------------------

inline void AllpassSaturator::setChainLoopGainLimit(bool enabled) noexcept {
    chainLoopGainLimit_ = enabled;
    chainSectorGain_ = curveSectorGain(saturationCurve_);
}

inline void AllpassSaturator::setSaturationCurve(WaveshapeType type) noexcept {
    if (chainLoopGainLimit_ && type != saturationCurve_) {
        chainSectorGain_ = curveSectorGain(type);
    }
    saturationCurve_ = type;
    singleStage_.setSaturationCurve(type);
    chainWaveshaper_.setType(type);
    ksWaveshaper_.setType(type);
    for (auto& stage : matrixStages_) {
        stage.setSaturationCurve(type);
    }
}

inline WaveshapeType AllpassSaturator::getSaturationCurve() const noexcept {
    return saturationCurve_;
}

inline void AllpassSaturator::setDrive(float drive) noexcept {
    drive_ = std::clamp(drive, 0.1f, 10.0f);
    driveSmoother_.setTarget(drive_);
}

inline float AllpassSaturator::getDrive() const noexcept {
    return drive_;
}

// -----------------------------------------------------------------------------
// KarplusStrong Specific
// -----------------------------------------------------------------------------

inline void AllpassSaturator::setDecay(float seconds) noexcept {
    decay_ = std::clamp(seconds, 0.001f, 60.0f);
}

inline float AllpassSaturator::getDecay() const noexcept {
    return decay_;
}

// -----------------------------------------------------------------------------
// Damping Control
// -----------------------------------------------------------------------------

inline void AllpassSaturator::setDamping(float damping) noexcept {
    damping_ = std::clamp(damping, 0.0f, 1.0f);
    if (!prepared_) return;

    // Map damping to cutoff: 0 = transparent (near-nyquist), 1 = dark (~100Hz)
    const float cutoff = getDampingCutoffHz();

    // Apply to stage damping LPs (SingleAllpass + FeedbackMatrix)
    singleStage_.setDampingCutoff(cutoff);
    for (auto& stage : matrixStages_) {
        stage.setDampingCutoff(cutoff);
    }
    // AllpassChain uses its own damping LP
    chainDampingLP_.setCutoff(cutoff);
    // KarplusStrong damping is applied in processKarplusStrong() via cutoff scaling
}

inline float AllpassSaturator::getDamping() const noexcept {
    return damping_;
}

inline void AllpassSaturator::setDampingReferenceRate(double refFs) noexcept {
    dampingReferenceRate_ = refFs;
    setDamping(damping_);  // returns before any filter when unprepared
}

inline void AllpassSaturator::setKarplusReferenceRate(double refFs) noexcept {
    karplusReferenceRate_ = refFs;
}

inline float AllpassSaturator::getDampingCutoffHz() const noexcept {
    const float maxCutoff = static_cast<float>(sampleRate_) * 0.45f;
    constexpr float minCutoff = 100.0f;
    if (dampingReferenceRate_ <= 0.0) {
        return maxCutoff * std::pow(minCutoff / maxCutoff, damping_);
    }
    // Against the reference rate (BR-024): its cutoff in Hz, at most 0.45 x the prepared rate
    const float maxReference = static_cast<float>(dampingReferenceRate_) * 0.45f;
    return std::min(maxReference * std::pow(minCutoff / maxReference, damping_), maxCutoff);
}

inline float AllpassSaturator::getKarplusCutoffHz() const noexcept {
    float feedback = 0.0f;
    float cutoff = 0.0f;
    decayToFeedbackAndCutoff(decay_, frequency_, feedback, cutoff);
    return cutoff;
}

// -----------------------------------------------------------------------------
// Query Methods
// -----------------------------------------------------------------------------

inline bool AllpassSaturator::isPrepared() const noexcept {
    return prepared_;
}

inline double AllpassSaturator::getSampleRate() const noexcept {
    return prepared_ ? sampleRate_ : 0.0;
}

// -----------------------------------------------------------------------------
// Processing
// -----------------------------------------------------------------------------

inline float AllpassSaturator::process(float input) noexcept {
    // Return input unchanged if not prepared
    if (!prepared_) {
        return input;
    }

    // FR-026: Handle NaN/Inf input
    if (detail::isNaN(input) || detail::isInf(input)) {
        reset();
        return 0.0f;
    }

    // Smooth parameters
    const float smoothedFreq = frequencySmoother_.process();
    (void)feedbackSmoother_.process();  // Advance smoother (read via getCurrentValue() in topology processing)
    const float smoothedDrive = driveSmoother_.process();

    // Update the active topology's components, and only when the smoothed
    // values moved (D-084): each allpass design costs a sin/cos pair, and the
    // inactive topologies are brought up to date by the invalidation in
    // setTopology() / prepare() before their first sample.
    const bool frequencyChanged = smoothedFreq != appliedFrequency_;
    const bool driveChanged = smoothedDrive != appliedDrive_;
    if (frequencyChanged || driveChanged) {
        configureActiveTopology(smoothedFreq, smoothedDrive, frequencyChanged, driveChanged);
        appliedFrequency_ = smoothedFreq;
        appliedDrive_ = smoothedDrive;
    }

    // Process based on topology
    float output = 0.0f;
    switch (topology_) {
        case NetworkTopology::SingleAllpass:
            output = processSingleAllpass(input);
            break;
        case NetworkTopology::AllpassChain:
            output = processAllpassChain(input);
            break;
        case NetworkTopology::KarplusStrong:
            output = processKarplusStrong(input);
            break;
        case NetworkTopology::FeedbackMatrix:
            output = processFeedbackMatrix(input);
            break;
    }

    // FR-028: DC blocking after saturation
    output = dcBlocker_.process(output);

    // FR-027: Flush denormals
    output = detail::flushDenormal(output);

    return output;
}

inline void AllpassSaturator::configureActiveTopology(float frequency, float drive,
                                                      bool frequencyChanged,
                                                      bool driveChanged) noexcept {
    const float sampleRateF = static_cast<float>(sampleRate_);
    switch (topology_) {
        case NetworkTopology::SingleAllpass:
            if (frequencyChanged) {
                singleStage_.setFrequency(frequency, sampleRateF);
            }
            if (driveChanged) {
                singleStage_.setDrive(drive);
            }
            break;
        case NetworkTopology::AllpassChain:
            if (frequencyChanged) {
                for (size_t i = 0; i < 4; ++i) {
                    chainAllpasses_[i].configure(FilterType::Allpass,
                                                  frequency * kChainFrequencyRatios[i],
                                                  10.0f, 0.0f, sampleRateF);
                }
            }
            if (driveChanged) {
                chainWaveshaper_.setDrive(drive);
            }
            break;
        case NetworkTopology::KarplusStrong:
            // The delay length and loop filter follow the smoothed frequency in
            // processKarplusStrong(); only the drive is stored here.
            if (driveChanged) {
                ksWaveshaper_.setDrive(drive);
            }
            break;
        case NetworkTopology::FeedbackMatrix:
            for (size_t i = 0; i < 4; ++i) {
                if (frequencyChanged) {
                    matrixStages_[i].setFrequency(frequency * kMatrixDetuneRatios[i], sampleRateF);
                }
                if (driveChanged) {
                    matrixStages_[i].setDrive(drive);
                }
            }
            break;
    }
}

inline void AllpassSaturator::processBlock(float* buffer, size_t numSamples) noexcept {
    for (size_t i = 0; i < numSamples; ++i) {
        buffer[i] = process(buffer[i]);
    }
}

// -----------------------------------------------------------------------------
// Topology Processing Implementations
// -----------------------------------------------------------------------------

inline float AllpassSaturator::processSingleAllpass(float input) noexcept {
    const float feedback = feedbackSmoother_.getCurrentValue();
    return singleStage_.process(input, feedback);
}

inline float AllpassSaturator::processAllpassChain(float input) noexcept {
    const float feedback = chainFeedback();

    // Apply damping LP to feedback signal
    const float dampedFeedback = chainDampingLP_.process(chainLastOutput_);
    float signal = input + dampedFeedback * feedback;

    // Process through chain of allpass filters
    for (auto& ap : chainAllpasses_) {
        signal = ap.process(signal);
    }

    // Apply saturation
    signal = chainWaveshaper_.process(signal);

    // Soft clip
    chainLastOutput_ = softClipFeedback(signal);

    return chainLastOutput_;
}

inline float AllpassSaturator::processKarplusStrong(float input) noexcept {
    const float smoothedFreq = frequencySmoother_.getCurrentValue();

    // Calculate feedback and lowpass cutoff from decay time
    float ksFeedback;
    float ksCutoff;
    decayToFeedbackAndCutoff(decay_, smoothedFreq, ksFeedback, ksCutoff);

    // Apply damping: scale cutoff down exponentially
    if (damping_ > 0.0f) {
        constexpr float minCutoff = 100.0f;
        const float dampScale = std::pow(minCutoff / std::max(ksCutoff, minCutoff), damping_);
        ksCutoff = std::max(ksCutoff * dampScale, 20.0f);
    }
    ksLowpass_.setCutoff(ksCutoff);

    // Delay that tunes the whole loop, not just the line (follow-up 92).
    const float lowpassCutoff = ksLowpass_.getCutoff();
    const float loopGain = ksFeedback * ksWaveshaper_.getDrive();
    if (smoothedFreq != ksDelayFrequency_ || lowpassCutoff != ksDelayCutoff_ ||
        loopGain != ksDelayLoopGain_) {
        ksDelaySamples_ =
            karplusLoopDelaySamples(sampleRate_, smoothedFreq, lowpassCutoff, loopGain);
        ksDelayFrequency_ = smoothedFreq;
        ksDelayCutoff_ = lowpassCutoff;
        ksDelayLoopGain_ = loopGain;
    }

    // Read from delay with allpass interpolation
    const float delayed = ksDelay_.readAllpass(ksDelaySamples_);

    // Apply saturation
    const float saturated = ksWaveshaper_.process(delayed);

    // Apply lowpass for string timbre
    const float filtered = ksLowpass_.process(saturated);

    // Soft clip
    const float clipped = softClipFeedback(filtered);

    // Add input (excitation) to feedback
    const float feedbackSignal = input + clipped * ksFeedback;

    // Write to delay
    ksDelay_.write(feedbackSignal);

    ksLastOutput_ = clipped;
    return ksLastOutput_;
}

inline float AllpassSaturator::processFeedbackMatrix(float input) noexcept {
    const float feedback = feedbackSmoother_.getCurrentValue();

    // Apply Householder matrix to previous outputs for cross-coupling
    std::array<float, 4> feedbackSignals{};
    HouseholderMatrix::multiply(matrixLastOutputs_.data(), feedbackSignals.data());

    // Through the cross lowpass (no gain at fs / 2), scaled by the feedback amount
    for (size_t i = 0; i < feedbackSignals.size(); ++i) {
        feedbackSignals[i] =
            static_cast<float>(matrixCrossLowpass_[i].process(static_cast<double>(feedbackSignals[i]))) * feedback;
    }

    // Process each stage: input goes to first channel, cross-feedback to all
    // Each stage also has internal feedback for self-oscillation
    const float internalFeedback = feedback * 0.7f;  // Scaled internal feedback
    std::array<float, 4> outputs{};
    outputs[0] = matrixStages_[0].process(input + feedbackSignals[0], internalFeedback);
    outputs[1] = matrixStages_[1].process(feedbackSignals[1], internalFeedback);
    outputs[2] = matrixStages_[2].process(feedbackSignals[2], internalFeedback);
    outputs[3] = matrixStages_[3].process(feedbackSignals[3], internalFeedback);

    // Store outputs for next iteration
    matrixLastOutputs_ = outputs;

    // Sum all channels for mono output
    const float sum = outputs[0] + outputs[1] + outputs[2] + outputs[3];
    return sum * 0.25f;  // Normalize
}

// -----------------------------------------------------------------------------
// Internal Helpers
// -----------------------------------------------------------------------------

inline void AllpassSaturator::decayToFeedbackAndCutoff(
    float decaySeconds, float frequency,
    float& outFeedback, float& outCutoff) const noexcept {

    // RT60 decay: after decaySeconds, amplitude should be at -60dB
    // For a feedback loop, each period has gain = feedback
    // After N periods: gain^N = 10^(-60/20) = 0.001
    // N = decaySeconds * frequency
    // feedback^(decaySeconds * frequency) = 0.001
    // feedback = 0.001^(1 / (decaySeconds * frequency))

    const float periods = decaySeconds * frequency;
    if (periods > 0.0f) {
        // Use pow(0.001, 1/periods) but clamp to valid range
        outFeedback = std::pow(0.001f, 1.0f / periods);
        outFeedback = std::clamp(outFeedback, 0.0f, 0.999f);
    } else {
        outFeedback = 0.0f;
    }

    // Lowpass cutoff: lower cutoff = darker decay, higher cutoff = brighter
    // Use frequency-dependent cutoff for natural string behavior
    // Short decay = lower cutoff (muted), long decay = higher cutoff (bright)
    // Map decay 0.001-60s to cutoff range
    const float normalizedDecay = std::clamp(decaySeconds, 0.001f, 10.0f) / 10.0f;
    const float minCutoff = frequency * 2.0f;
    const float maxCutoff = static_cast<float>(sampleRate_) * 0.4f;
    if (karplusReferenceRate_ <= 0.0) {
        outCutoff = minCutoff + normalizedDecay * (maxCutoff - minCutoff);
    } else {
        // Against the reference rate (BR-024), then held to 0.4 x the prepared rate below
        const float maxReference = static_cast<float>(karplusReferenceRate_) * 0.4f;
        outCutoff = minCutoff + normalizedDecay * (maxReference - minCutoff);
    }
    outCutoff = std::clamp(outCutoff, 20.0f, maxCutoff);
}

} // namespace Krate::DSP

