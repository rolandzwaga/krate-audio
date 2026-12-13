// ==============================================================================
// Layer 2: DSP Processor - Harmonic Oscillator Bank
// ==============================================================================
// Synthesizes audio from HarmonicFrames using 96 Gordon-Smith Modified Coupled
// Form (MCF) oscillators in Structure-of-Arrays (SoA) layout.
//
// Features:
// - 96 MCF oscillators with per-partial frequency/amplitude control
// - SoA layout with 32-byte alignment for cache efficiency (FR-036)
// - Anti-aliasing via soft rolloff near Nyquist (FR-038)
// - Phase continuity on frequency changes (FR-039)
// - Crossfade on large pitch jumps > 1 semitone (FR-040)
// - Per-partial one-pole amplitude smoothing (FR-041)
// - Inharmonicity control from 0% (perfect harmonics) to 100% (FR-042)
//
// MCF Variant: sinNew = sin + eps*cos; cosNew = cos - eps*sinNew
// (uses updated sinNew, determinant = 1, amplitude-stable)
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (process: noexcept, no alloc, fixed arrays)
// - Principle III: Modern C++ (C++20, [[nodiscard]], constexpr)
// - Principle IV: SIMD & DSP Optimization (alignas(32), contiguous arrays)
// - Principle IX: Layer 2 (depends on Layer 0 core + harmonic_types.h)
// - Principle XII: Test-First Development
//
// Spec: specs/115-innexus-m1-core-instrument/spec.md (FR-035 to FR-042)
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>  // detail::isFinite (fast-math-immune)
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/harmonic_oscillator_bank_simd.h>
#include <krate/dsp/primitives/biquad.h>
#include <krate/dsp/core/filter_design.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/pitch_utils.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <utility>

// Suppress MSVC C4324: structure was padded due to alignment specifier
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4324)
#endif

namespace Krate::DSP {

/// @brief Harmonic oscillator bank for additive resynthesis from HarmonicFrames.
///
/// Uses 96 Gordon-Smith Modified Coupled Form (MCF) oscillators to resynthesize
/// audio from the analysis pipeline's HarmonicFrame output. Each oscillator
/// computes a sine wave via the MCF recurrence:
///   sinNew = sin + epsilon * cos
///   cosNew = cos - epsilon * sinNew
///
/// @par Layer: 2 (processors/)
/// @par Dependencies: Layer 0 (math_constants.h, pitch_utils.h), harmonic_types.h
///
/// @par Memory Model
/// SoA (Structure-of-Arrays) layout with 32-byte alignment for SIMD-friendly
/// access. All arrays are fixed-size (kMaxPartials = 96).
///
/// @par Thread Safety
/// Single-threaded. All methods must be called from the same thread.
///
/// @par Real-Time Safety
/// - prepare(): NOT real-time safe (computes coefficients)
/// - All other methods: Real-time safe (noexcept, no allocations)
class HarmonicOscillatorBank {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    /// Crossfade duration in seconds for large pitch jumps (FR-040, default 3ms)
    static constexpr float kDefaultCrossfadeTimeSec = 0.003f;

    /// Amplitude smoothing time in seconds (FR-041, ~2ms)
    static constexpr float kAmpSmoothTimeSec = 0.002f;

    /// Anti-aliasing fade start as fraction of Nyquist (FR-038)
    static constexpr float kAntiAliasFadeStart = 0.8f;

    /// Output safety clamp
    static constexpr float kOutputClamp = 2.0f;

    /// Target oscillator RMS for adaptive normalization (before harmonic level / master gain).
    /// This is the "unity" output level when globalAmplitude = 1.0.
    static constexpr float kTargetOscRms = 0.5f;

    /// Maximum normalization gain to prevent extreme amplification of near-silent frames.
    static constexpr float kMaxNormGain = 20.0f;

    /// Maximum detune per partial in cents at spread=1.0 (FR-030)
    static constexpr float kDetuneMaxCents = 15.0f;

    /// Fundamental partial spread reduction factor (FR-009)
    static constexpr float kFundamentalSpreadScale = 0.25f;

    /// Centre pan gain written by reset() and restoreCenterPan() (sqrt(2)/2)
    static constexpr float kCenterPanGain = 0.7071067811865476f;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    /// @brief Default constructor.
    HarmonicOscillatorBank() noexcept = default;

    /// @brief Destructor.
    ~HarmonicOscillatorBank() noexcept = default;

    // Non-copyable (copyStateFrom is the one explicit state copy), movable
    HarmonicOscillatorBank(const HarmonicOscillatorBank&) = delete;
    HarmonicOscillatorBank(HarmonicOscillatorBank&&) noexcept = default;
    HarmonicOscillatorBank& operator=(HarmonicOscillatorBank&&) noexcept = default;

    /// @brief Make this bank an exact copy of `other`'s state (phases,
    /// amplitudes, targets, smoothing, pan, frame): from here both render the
    /// same samples until either is changed.
    /// @note Real-time safe: copies fixed arrays, allocates nothing.
    void copyStateFrom(const HarmonicOscillatorBank& other) noexcept {
        if (this != &other)
            *this = other;
    }

    /// @brief Initialize for processing.
    ///
    /// Pre-computes smoothing coefficients and crossfade duration.
    /// Must be called before any processing.
    ///
    /// @param sampleRate Sample rate in Hz
    /// @note NOT real-time safe
    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        nyquist_ = static_cast<float>(sampleRate / 2.0);
        inverseSampleRate_ = 1.0f / static_cast<float>(sampleRate);

        // Amplitude smoothing coefficient: one-pole for ~2ms (FR-041)
        // coeff = 1 - exp(-1 / (tau * sampleRate))
        // tau = kAmpSmoothTimeSec
        ampSmoothCoeff_ = 1.0f - std::exp(-1.0f /
            (kAmpSmoothTimeSec * static_cast<float>(sampleRate)));
        normGainSmoothed_ = 1.0f;

        designNoiseLowpass();

        // Crossfade length in samples (FR-040, default 3ms)
        crossfadeLengthSamples_ = static_cast<int>(
            kDefaultCrossfadeTimeSec * static_cast<float>(sampleRate));
        crossfadeLengthSamples_ = std::max(crossfadeLengthSamples_, 1);

        // Semitone ratio threshold for crossfade detection (> 1 semitone)
        crossfadeThresholdRatio_ = semitonesToRatio(1.0f);

        detuneRateMatch_ = detuneReferenceRate_ > 0.0 && sampleRate != detuneReferenceRate_;
        retuneRateMatch_ = retuneReferenceRate_ > 0.0 && sampleRate != retuneReferenceRate_;

        // A prepared bank renders like a fresh one (BR-192); reset() keeps the noise
        // sequence running, since consumers call it per note or strike.
        noiseState_ = kNoiseSeed;

        reset();
        prepared_ = true;
    }

    /// @brief Reset all oscillator states to silence.
    ///
    /// Clears all SoA arrays and sets active partials to 0.
    /// Does not change configuration or sample rate.
    ///
    /// @note Real-time safe
    void reset() noexcept {
        sinState_.fill(0.0f);
        cosState_.fill(1.0f); // cos(0) = 1
        epsilon_.fill(0.0f);
        continuityEps_.fill(kContinuityUnset);
        continuityDirty_ = true;
        currentAmplitude_.fill(0.0f);
        targetAmplitude_.fill(0.0f);
        antiAliasGain_.fill(0.0f);
        relativeFrequency_.fill(0.0f);
        inharmonicDeviation_.fill(0.0f);
        harmonicIndex_.fill(0);
        activePartials_ = 0;
        targetPitch_ = 0.0f;
        frameLoaded_ = false;

        // Reset crossfade state
        crossfadeRemaining_ = 0;
        crossfadeOldLevel_ = 0.0f;
        // (renormCounter_ removed — MCF determinant=1 needs no renormalization)

        // Reset stereo/detune arrays to center (mono)
        panPosition_.fill(0.0f);
        // At center pan (angle = pi/4): cos(pi/4) = sin(pi/4) = sqrt(2)/2
        panLeft_.fill(kCenterPanGain);
        panRight_.fill(kCenterPanGain);
        detuneMultiplier_.fill(1.0f);
        detuneRateCorrection_.fill(1.0f);
        tailScanEnd_ = 0;
        // Cached pan/detune bases no longer describe this state (WI-20).
        panBaseValid_ = false;
        detuneBaseValid_ = false;
        bandwidth_.fill(0.0f);
        // Reset per-partial noise filter state
        for (auto& arr : noiseLpZ1_) arr.fill(0.0f);
        for (auto& arr : noiseLpZ2_) arr.fill(0.0f);
        noiseRefPrev_.fill(0.0f);
        noiseRefNext_.fill(0.0f);
        noiseRefClock_ = 0.0;
        noiseNextTick_ = 0;
        sourcePitch_.fill(0.0f);
        sourceId_.fill(0);
        polyMode_ = false;
    }

    // =========================================================================
    // Frame and Pitch Control
    // =========================================================================

    /// @brief Load a harmonic frame (updates target amplitudes and frequencies).
    ///
    /// Updates target amplitudes and frequency parameters from the analysis frame.
    /// Phase accumulators (sinState/cosState) are NOT reset for phase continuity
    /// (FR-039). Epsilon and target amplitude are updated per partial.
    ///
    /// @param frame The harmonic analysis frame
    /// @param targetPitch The target playback pitch in Hz (from MIDI note)
    /// @note Real-time safe
    void loadFrame(const HarmonicFrame& frame, float targetPitch,
                   bool skipNormalization = false) noexcept {
        if (!prepared_) return;
        const bool seedReference = !frameLoaded_ && retuneRateMatch_ && !continuousFrequencyUpdates_;   // T9.65
        catchUpReferenceNoise(pendingLoadOffset_);   // T9.66: before the frame replaces the bandwidths
        takeReferenceLoadOffset();

        // Detect large pitch jumps for crossfade (FR-040)
        if (frameLoaded_ && targetPitch_ > 0.0f && targetPitch > 0.0f) {
            float ratio = targetPitch / targetPitch_;
            if (ratio < 1.0f) ratio = 1.0f / ratio;
            if (ratio > crossfadeThresholdRatio_) {
                // Snapshot current output level for crossfade
                crossfadeOldLevel_ = lastOutputSample_;
                crossfadeRemaining_ = crossfadeLengthSamples_;
            }
        }

        targetPitch_ = targetPitch;
        int numPartials = std::min(frame.numPartials, static_cast<int>(kMaxPartials));
        activePartials_ = numPartials;
        continuityDirty_ = true;

        for (int i = 0; i < numPartials; ++i) {
            const auto& partial = frame.partials[i];
            harmonicIndex_[i] = partial.harmonicIndex;
            relativeFrequency_[i] = partial.relativeFrequency;
            inharmonicDeviation_[i] = partial.inharmonicDeviation;
            targetAmplitude_[i] = partial.amplitude;
            // QS-8: guard sqrt(1-bw). NaN-safe by construction -- the `> 0.0f`
            // test is false for NaN, so a non-finite bandwidth falls to 0
            // rather than through (std::clamp would pass NaN straight out,
            // since both of its comparisons are false for NaN).
            bandwidth_[i] = sanitizeBandwidth(partial.bandwidth);

            // Initialize oscillator state if this is the first frame
            if (!frameLoaded_) {
                float freq = computePartialFrequency(i);
                float phase = partial.phase; // use analysis phase
                sinState_[i] = std::sin(phase);
                cosState_[i] = std::cos(phase);
                epsilon_[i] = mcfCoefficient(freq);
                continuityEps_[i] = kContinuityUnset;   // adopted at the first render
                continuityDirty_ = true;
                currentAmplitude_[i] = 0.0f; // will ramp up via smoothing
            }
        }

        // Zero out unused partials
        for (size_t i = static_cast<size_t>(numPartials); i < kMaxPartials; ++i) {
            targetAmplitude_[i] = 0.0f;
            harmonicIndex_[i] = 0;
        }

        // Raise the tail-scan high-water mark so a shrinking partial count still
        // fades its old partials out (WI-22).
        tailScanEnd_ = std::max(tailScanEnd_, static_cast<size_t>(numPartials));

        // The cached pan/detune tables are functions of the harmonic indices as
        // well as the spread values, so a new frame invalidates them even when
        // the spreads have not moved (WI-20).
        panBaseValid_ = false;
        detuneBaseValid_ = false;

        // Adaptive output normalization: scale partial amplitudes so the
        // expected oscillator RMS hits a consistent target regardless of how
        // many partials are active or how the DFT distributed the energy.
        //
        // For N sinusoids with peak amplitudes a_i:
        //   expected RMS = sqrt(sum(a_i^2) / 2)
        //
        // We scale so that expected RMS ≈ kTargetOscRms.  This ensures the
        // oscillator bank produces synth-level output (~-6 dBFS) that the
        // user then shapes with Harmonic Level, velocity, and Master Gain.
        // Relative dynamics between frames are preserved because frames with
        // more partial energy naturally produce a higher expectedRms.
        //
        // The normalization gain is smoothed with the same one-pole coefficient
        // as partial amplitudes.  Without smoothing, every frame applies a
        // potentially different scale to ALL partials simultaneously, creating
        // a correlated step that manifests as broadband inter-harmonic noise.
        // (DDSP, Engel et al. 2020 — amplitude smoothing prevents artifacts.)
        // Skip normalization during spectral decay — the decay envelope is
        // intentionally reducing amplitudes toward zero, and renormalization
        // would fight the decay (boosting gain to compensate for the drop).
        // On ARM/NEON with FMA, the normalization gain diverges from x86 due
        // to different intermediate rounding in the sumSq accumulation,
        // causing catastrophic amplitude collapse instead of gradual fade.
        if (!skipNormalization)
        {
            float sumSq = 0.0f;
            for (int i = 0; i < numPartials; ++i)
                sumSq += targetAmplitude_[i] * targetAmplitude_[i];

            float expectedRms = std::sqrt(sumSq * 0.5f);
            float targetNormGain = 1.0f;
            if (expectedRms > 1e-10f)
            {
                targetNormGain = std::min(kTargetOscRms / expectedRms, kMaxNormGain);
            }

            // Smooth the normalization gain to avoid correlated amplitude steps.
            // Use a fast but non-instant coefficient (~0.3) so the gain tracks
            // within 3-4 frames while eliminating abrupt jumps.  The per-partial
            // one-pole smoother handles the remaining sub-frame smoothing.
            constexpr float kNormSmoothCoeff = 0.3f;
            normGainSmoothed_ += kNormSmoothCoeff * (targetNormGain - normGainSmoothed_);

            for (int i = 0; i < numPartials; ++i)
                targetAmplitude_[i] *= normGainSmoothed_;
        }

        // Recalculate frequencies and anti-aliasing for all active partials
        recalculateFrequencies();
        recalculateAntiAliasing();
        if (seedReference)
            applyReferenceRateSeed();

        // Check if any partial has bandwidth (for SIMD fast path selection)
        hasBandwidth_ = false;
        for (int i = 0; i < numPartials; ++i) {
            if (bandwidth_[i] > 1e-4f) {
                hasBandwidth_ = true;
                break;
            }
        }

        frameLoaded_ = true;
        polyMode_ = false;
    }

    /// @brief Set the target pitch (MIDI-driven).
    ///
    /// Recalculates epsilon for all active partials immediately.
    /// Anti-aliasing gain is recalculated on the new frequencies.
    /// Triggers crossfade if jump > 1 semitone (FR-040).
    ///
    /// @param frequencyHz Target fundamental frequency in Hz
    /// @note Real-time safe
    void setTargetPitch(float frequencyHz) noexcept {
        if (!prepared_ || frequencyHz <= 0.0f) return;

        // Detect large pitch jumps for crossfade (FR-040)
        if (frameLoaded_ && targetPitch_ > 0.0f) {
            float ratio = frequencyHz / targetPitch_;
            if (ratio < 1.0f) ratio = 1.0f / ratio;
            if (ratio > crossfadeThresholdRatio_) {
                crossfadeOldLevel_ = lastOutputSample_;
                crossfadeRemaining_ = crossfadeLengthSamples_;
            }
        }

        targetPitch_ = frequencyHz;
        recalculateFrequencies();
        recalculateAntiAliasing();
    }

    /// @brief Set inharmonicity amount (FR-042).
    ///
    /// @param amount 0.0 = perfect harmonic ratios, 1.0 = source's captured deviations
    /// @note Real-time safe
    void setInharmonicityAmount(float amount) noexcept {
        inharmonicityAmount_ = std::clamp(amount, 0.0f, 1.0f);
        if (prepared_ && frameLoaded_) {
            recalculateFrequencies();
            recalculateAntiAliasing();
        }
    }

    // =========================================================================
    // Polyphonic / Source-Aware Resynthesis (Tier 3b)
    // =========================================================================

    /// @brief Load a polyphonic frame with per-source pitch control.
    ///
    /// Merges partials from all sources in a PolyphonicFrame into the oscillator
    /// bank. Each source's partials are resynthesized at their respective
    /// target pitches, enabling independent pitch shifting per source.
    ///
    /// @param polyFrame The polyphonic analysis frame
    /// @param sourcePitches Per-source target pitches in Hz (array of kMaxPolyphonicVoices).
    ///                      Set to 0 for a source to use its analyzed F0.
    /// @param defaultPitch Fallback pitch for sources with sourcePitches[s]==0
    /// @note Real-time safe
    void loadPolyphonicFrame(const PolyphonicFrame& polyFrame,
                              const float* sourcePitches,
                              float defaultPitch) noexcept {
        if (!prepared_) return;
        const bool seedReference = !frameLoaded_ && retuneRateMatch_ && !continuousFrequencyUpdates_;   // T9.65
        catchUpReferenceNoise(pendingLoadOffset_);   // T9.66: before the frame replaces the bandwidths
        takeReferenceLoadOffset();

        // Detect large pitch jumps for crossfade (FR-040) using default pitch
        if (frameLoaded_ && targetPitch_ > 0.0f && defaultPitch > 0.0f) {
            float ratio = defaultPitch / targetPitch_;
            if (ratio < 1.0f) ratio = 1.0f / ratio;
            if (ratio > crossfadeThresholdRatio_) {
                crossfadeOldLevel_ = lastOutputSample_;
                crossfadeRemaining_ = crossfadeLengthSamples_;
            }
        }

        targetPitch_ = defaultPitch;
        int totalPartials = 0;

        // Load partials from each source
        for (int s = 0; s < polyFrame.numSources && std::cmp_less(totalPartials, kMaxPartials); ++s) {
            const auto& src = polyFrame.sources[s];
            const float fallbackPitch = src.f0 > 0.0f ? defaultPitch : 0.0f;
            float srcPitch = (sourcePitches != nullptr && sourcePitches[s] > 0.0f)
                                 ? sourcePitches[s]
                                 : fallbackPitch;

            for (int i = 0; i < src.numPartials && std::cmp_less(totalPartials, kMaxPartials); ++i) {
                const auto& partial = src.partials[i];
                harmonicIndex_[totalPartials] = partial.harmonicIndex;
                relativeFrequency_[totalPartials] = partial.relativeFrequency;
                inharmonicDeviation_[totalPartials] = partial.inharmonicDeviation;
                targetAmplitude_[totalPartials] = partial.amplitude;
                bandwidth_[totalPartials] = sanitizeBandwidth(partial.bandwidth); // QS-8
                sourceId_[totalPartials] = partial.sourceId;
                sourcePitch_[totalPartials] = srcPitch;

                if (!frameLoaded_) {
                    float freq = computeSourcePartialFrequency(totalPartials);
                    float phase = partial.phase;
                    sinState_[totalPartials] = std::sin(phase);
                    cosState_[totalPartials] = std::cos(phase);
                    epsilon_[totalPartials] = mcfCoefficient(freq);
                    continuityEps_[totalPartials] = kContinuityUnset;   // adopted at the first render
                    continuityDirty_ = true;
                    currentAmplitude_[totalPartials] = 0.0f;
                }

                ++totalPartials;
            }
        }

        activePartials_ = totalPartials;
        continuityDirty_ = true;

        // Zero out unused partials
        for (size_t i = static_cast<size_t>(totalPartials); i < kMaxPartials; ++i) {
            targetAmplitude_[i] = 0.0f;
            harmonicIndex_[i] = 0;
            sourceId_[i] = 0;
            sourcePitch_[i] = 0.0f;
        }

        // Recalculate frequencies using per-source pitches
        recalculateSourceFrequencies();
        recalculateAntiAliasing();
        if (seedReference)
            applyReferenceRateSeed();

        // Check bandwidth for SIMD fast path selection
        hasBandwidth_ = false;
        for (int i = 0; i < totalPartials; ++i) {
            if (bandwidth_[i] > 1e-4f) {
                hasBandwidth_ = true;
                break;
            }
        }

        frameLoaded_ = true;
        polyMode_ = true;
    }

    /// @brief Set the target pitch for a specific source in polyphonic mode.
    ///
    /// @param sourceId 1-based source ID
    /// @param frequencyHz Target frequency for this source
    /// @note Real-time safe
    void setSourcePitch(int sourceId, float frequencyHz) noexcept {
        if (!prepared_ || !polyMode_ || sourceId <= 0 || frequencyHz <= 0.0f) return;

        for (int i = 0; i < activePartials_; ++i) {
            if (sourceId_[i] == sourceId) {
                sourcePitch_[i] = frequencyHz;
            }
        }
        recalculateSourceFrequencies();
        recalculateAntiAliasing();
    }

    // =========================================================================
    // Stereo Spread and Detune (M6: FR-006 to FR-013, FR-030 to FR-032)
    // =========================================================================

    /// @brief Set stereo spread amount (FR-006, FR-008, FR-009).
    ///
    /// Recalculates per-partial pan positions and pan coefficients.
    /// Odd partials pan left, even partials pan right.
    /// Fundamental (partial 1) uses reduced spread (25%) for bass mono compat (FR-009).
    ///
    /// Pan law: constant-power
    ///   angle = pi/4 + panPosition * pi/4
    ///   panLeft[n] = cos(angle)
    ///   panRight[n] = sin(angle)
    ///
    /// @param spread Spread amount [0.0, 1.0]. 0.0 = mono center, 1.0 = max spread.
    /// @note Real-time safe (called once per frame, not per sample)
    void setStereoSpread(float spread) noexcept {
        const float clamped = std::clamp(spread, 0.0f, 1.0f);

        // WI-20: callers drive this from a per-sample smoother, so it runs at
        // audio rate even though the doxygen above says "once per frame". The
        // trig only depends on the spread value and the harmonic indices, so
        // once the smoother settles every recompute reproduces the same table.
        // Cache that table and restore it instead.
        //
        // The restore cannot be skipped as well: harmonic modulators overwrite
        // panLeft_/panRight_ via applyPanOffsets(), so leaving them alone would
        // strand the last modulated values once modulation stops.
        if (panBaseValid_ && clamped == stereoSpread_) {
            panPosition_ = basePanPosition_;
            panLeft_ = basePanLeft_;
            panRight_ = basePanRight_;
            return;
        }

        stereoSpread_ = clamped;
        recalculatePanPositions();
        basePanPosition_ = panPosition_;
        basePanLeft_ = panLeft_;
        basePanRight_ = panRight_;
        panBaseValid_ = true;
        ++panRecomputeCount_;
    }

    /// @brief Set detune spread amount (FR-030, FR-031, FR-032).
    ///
    /// Computes per-partial frequency multipliers for chorus-like detuning.
    /// Offset scales with harmonic number, alternating +/- by odd/even.
    /// Fundamental is excluded from detune (SC-005: < 1 cent deviation).
    ///
    /// @param spread Detune amount [0.0, 1.0]. 0.0 = no detune, 1.0 = max.
    /// @note Real-time safe (called once per frame, not per sample)
    void setDetuneSpread(float spread) noexcept {
        const float clamped = std::clamp(spread, 0.0f, 1.0f);

        // WI-20: as with setStereoSpread, this is driven per sample, and the
        // std::pow per partial plus the anti-aliasing recompute are the most
        // expensive things in that loop.
        //
        // The restore is mandatory, not an optimization detail:
        // applyExternalFrequencyMultipliers() multiplies into detuneMultiplier_
        // in place, so this recompute doubles as the per-sample base reset.
        // Skipping it outright would let the modulator's multiplier compound
        // every sample into a runaway detune.
        //
        // Anti-aliasing is computed from the BASE detune (it already ran before
        // any modulator multiply), so an unchanged spread leaves it unchanged.
        if (detuneBaseValid_ && clamped == detuneSpread_) {
            detuneMultiplier_ = baseDetuneMultiplier_;
            return;
        }

        detuneSpread_ = clamped;
        recalculateDetuneMultipliers();
        baseDetuneMultiplier_ = detuneMultiplier_;
        detuneBaseValid_ = true;
        // Refresh anti-alias gains for the new detuned frequencies (WI-5): a
        // partial detuned toward Nyquist must fade rather than sustain.
        recalculateAntiAliasing();
        ++detuneRecomputeCount_;
    }

    /// @brief Number of times the pan table was actually recomputed (test hook).
    [[nodiscard]] int panRecomputeCount() const noexcept { return panRecomputeCount_; }

    /// @brief Number of times applyPanOffsets evaluated cos / sin rather than reusing its last tables (test hook).
    [[nodiscard]] int panOffsetRecomputeCount() const noexcept { return panOffsetRecomputeCount_; }

    /// @brief The per-partial pan positions and the constant-power gains in force (test hooks).
    [[nodiscard]] const std::array<float, kMaxPartials>& panPositions() const noexcept { return panPosition_; }
    [[nodiscard]] const std::array<float, kMaxPartials>& panLeftGains() const noexcept { return panLeft_; }
    [[nodiscard]] const std::array<float, kMaxPartials>& panRightGains() const noexcept { return panRight_; }

    /// @brief Number of times the detune table was actually recomputed (test hook).
    [[nodiscard]] int detuneRecomputeCount() const noexcept {
        return detuneRecomputeCount_;
    }

    /// @brief Get the current stereo spread value.
    [[nodiscard]] float getStereoSpread() const noexcept { return stereoSpread_; }

    /// @brief Get the current detune spread value.
    [[nodiscard]] float getDetuneSpread() const noexcept { return detuneSpread_; }

    /// @brief True if every active partial's oscillator state is finite.
    /// Diagnoses MCF divergence (which the output clamp would otherwise hide by
    /// railing at +/-kOutputClamp). Uses a bit test so it holds under -ffast-math.
    [[nodiscard]] bool stateFinite() const noexcept {
        // detail::isFinite is the barrier-hardened core check: a plain local
        // memcpy/bit-mask is foldable under newer fast-math compilers.
        auto finite = [](float x) noexcept { return detail::isFinite(x); };
        for (int i = 0; i < activePartials_; ++i) {
            const auto idx = static_cast<size_t>(i);
            if (!finite(sinState_[idx]) || !finite(cosState_[idx])) return false;
        }
        return true;
    }

    /// @brief Apply external pan offsets to current pan positions (M6 FR-027).
    ///
    /// Adds the given offset to each partial's pan position and recomputes
    /// the constant-power pan coefficients. Used by harmonic modulators for
    /// per-partial pan animation.
    ///
    /// @param offsets Array of kMaxPartials bipolar offsets to add to pan positions
    /// @note Real-time safe. Innexus calls it per sample, per voice and per enabled modulator, with all-zero
    ///       offsets whenever the modulator does not target Pan. The tables are a function of the positions and
    ///       the offsets alone, so when both are bit for bit the ones the last evaluation took, that evaluation's
    ///       tables are the answer (cos / sin of 2 x 96 positions was 73 % of the Innexus M6 benchmark, SC-008).
    void applyPanOffsets(
        const std::array<float, kMaxPartials>& offsets) noexcept
    {
        constexpr float kQuarterPi = kPi / 4.0f;

        // The key compares object representations on purpose: equal bits give equal tables,
        // whereas == would match -0 with +0 and never match a NaN.
        // NOLINTBEGIN(bugprone-suspicious-memory-comparison)
        if (panOffsetCacheValid_
            && std::memcmp(panPosition_.data(), panOffsetPosition_.data(), sizeof(panPosition_)) == 0
            && std::memcmp(offsets.data(), panOffsetInput_.data(), sizeof(panOffsetInput_)) == 0)
        // NOLINTEND(bugprone-suspicious-memory-comparison)
        {
            panLeft_ = panOffsetLeft_;
            panRight_ = panOffsetRight_;
            return;
        }

        for (size_t i = 0; i < kMaxPartials; ++i)
        {
            float newPos = std::clamp(panPosition_[i] + offsets[i], -1.0f, 1.0f);
            float angle = kQuarterPi + newPos * kQuarterPi;
            panLeft_[i] = std::cos(angle);
            panRight_[i] = std::sin(angle);
        }
        panOffsetPosition_ = panPosition_;
        panOffsetInput_ = offsets;
        panOffsetLeft_ = panLeft_;
        panOffsetRight_ = panRight_;
        panOffsetCacheValid_ = true;
        ++panOffsetRecomputeCount_;
    }

    /// Profundum Phase 9 T032 (append-only): install per-partial pan coefficients computed by the
    /// caller (left[i] = cos(angle_i), right[i] = sin(angle_i) of its own constant-power law). The
    /// alternative to applyPanOffsets for a caller that evaluates the pair itself; the base tables
    /// (setStereoSpread) and restoreCenterPan are unaffected.
    void setPanCoefficients(const std::array<float, kMaxPartials>& left,
                            const std::array<float, kMaxPartials>& right) noexcept {
        panLeft_ = left;
        panRight_ = right;
    }

    /// @brief Apply external frequency multipliers on top of detune (M6 FR-026).
    ///
    /// Multiplies the given multipliers with the existing detuneMultiplier_
    /// for each partial. Used by harmonic modulators for frequency animation.
    ///
    /// @param multipliers Array of kMaxPartials frequency multipliers
    /// @note Real-time safe (called once per frame)
    void applyExternalFrequencyMultipliers(
        const std::array<float, kMaxPartials>& multipliers) noexcept
    {
        for (size_t i = 0; i < kMaxPartials; ++i)
        {
            detuneMultiplier_[i] *= multipliers[i];
        }
        continuityDirty_ = true;
        // With continuousFrequencyUpdates_ the state rewrite happens at the next render
        // (reconcileContinuity), where the effective coefficient is final: a caller may
        // change epsilon_ or the detune base after this call and before rendering.
    }

    /// @brief Opt in to amplitude- and phase-continuous frequency changes (Profundum
    /// Phase 4, user ruling 2026-10-13). Off by default; reset() keeps the setting.
    ///
    /// The MCF solution with coefficient eps = 2 sin(w/2) is
    ///   s[n] = A sin(psi_n),  c[n] = A cos(psi_n + w/2),  psi_{n+1} = psi_n + w,
    /// so (s, c) describes an ellipse whose shape depends on eps. Changing eps while
    /// keeping (s, c) changes the amplitude A (by up to 1/sqrt(1 - eps^2/4), about 3x
    /// near the cap) and the phase psi, which re-rolls every partial's level after a
    /// large pitch motion (measured +-11 dB per partial after a 48-semitone Drop).
    /// With the opt-in, every stereo render first compares each active partial's
    /// effective coefficient with the one its state last ran at and, when they differ,
    /// rewrites the state so psi is exact and the state amplitude keeps the bank's
    /// convention A = A0 / cos(w/2) (the seed is the unit circle and antiAliasGain_
    /// carries cos(w/2)), so the rendered amplitude is unchanged once the smoothed gain
    /// settles:
    ///   r = cos(w1/2) / cos(w2/2),  s' = r s,  c' = c + s eps1/2 - r s eps2/2.
    /// Measured on ProfundumCore: a 48-semitone Drop leaves every partial within 0.25 dB
    /// (harmonic energy within 0.001 dB) and Phase 1's +-12 semitone bend residual
    /// improves from -60 to -68 dB against the phase-exact reference. Cost: one compare
    /// per active partial per processStereo / processStereoBlock call. Enable before
    /// loadFrame. The mono process() path ignores detune and the opt-in.
    void setContinuousFrequencyUpdates(bool enabled) noexcept {
        continuousFrequencyUpdates_ = enabled;
        continuityDirty_ = true;
    }
    [[nodiscard]] bool continuousFrequencyUpdates() const noexcept { return continuousFrequencyUpdates_; }

    /// @brief Opt in to rate-invariant detune (block-rate audit T5.56, ruling B3). Off by
    /// default (0): every other consumer unchanged.
    ///
    /// The MCF runs a detuned partial at eps * d with eps = 2 sin(w/2), which is the
    /// frequency 2 asin(d sin(w/2)), not w d: the error grows with w, so the same detune
    /// sounds at another frequency at every rate (partial 24 of 262 Hz, 72 cents, differs
    /// by ~2 Hz between 44.1 and 48 kHz), and the partials' phase relations, hence the
    /// waveform's peak, drift with the rate while the RMS stays. With a reference rate,
    /// each partial's base detune runs at the frequency it runs at at that rate:
    ///   fRef = (ref / pi) asin(d sin(pi f / ref)),  eps * d * corr = 2 sin(pi fRef / fs).
    /// corr is computed when the pitch, the frame or the detune spread changes (not per
    /// sample); external frequency multipliers ride on top uncorrected. At the reference
    /// rate the bank renders bit for bit as with the opt-in off (a branch).
    /// @param referenceRateHz the rate whose detuned frequencies every rate reproduces; 0 = off
    /// @note Real-time safe; reset() and prepare() keep the setting.
    void setDetuneReferenceRate(double referenceRateHz) noexcept {
        detuneReferenceRate_ = referenceRateHz > 0.0 ? referenceRateHz : 0.0;
        detuneRateMatch_ = detuneReferenceRate_ > 0.0 && sampleRate_ != detuneReferenceRate_;
        detuneRateCorrection_.fill(1.0f);
        updateDetuneRateCorrection();
    }
    [[nodiscard]] double detuneReferenceRate() const noexcept { return detuneReferenceRate_; }

    /// @brief Opt in to the reference-rate retune (block-rate audit T9.65, ruling B3). Off by
    /// default (0): every other consumer unchanged.
    ///
    /// With setContinuousFrequencyUpdates off, a frequency change keeps the MCF state (s, c)
    /// under the new coefficient, which re-rolls the partial's rendered amplitude by
    ///   sqrt(Q2 / Q1),  Q = s^2 + c^2 + eps s c,
    /// a factor that depends on the phase and on eps: large at 44.1 kHz for high partials, small
    /// at higher rates, so a sequence of frames that moves frequencies a lot (a chaotic analysis)
    /// plays louder at 44.1 kHz than above it. With a reference rate, each change of a partial's
    /// effective coefficient through the frame / pitch / inharmonicity path (recalculateFrequencies,
    /// recalculateSourceFrequencies) applies the re-roll the reference rate's MCF applies at the
    /// partial's phase for the same two frequencies: its amplitude factor and its new phase, so the
    /// partial continues where it continues at the reference rate. The state carries the reference
    /// rate's MCF amplitude (the first frame's seed is mapped too) and the elliptical correction
    /// is the reference rate's cos(pi f / ref), so the level after a change, and its transient while
    /// the amplitude smoother settles, are the reference rate's (a host-rate correction left the
    /// 88.2 / 176.4 kHz bank 0.4 / 0.8 dB below 44.1 kHz). Detune spread
    /// and external multiplier moves are not retuned. Ignored while setContinuousFrequencyUpdates
    /// is on. At the reference rate the bank renders bit for bit as with the opt-in off (a branch).
    /// @param referenceRateHz the rate whose frequency-change level the bank reproduces; 0 = off
    /// @note Real-time safe; reset() and prepare() keep the setting.
    void setReferenceRateRetune(double referenceRateHz) noexcept {
        retuneReferenceRate_ = referenceRateHz > 0.0 ? referenceRateHz : 0.0;
        retuneRateMatch_ = retuneReferenceRate_ > 0.0 && sampleRate_ != retuneReferenceRate_;
    }
    [[nodiscard]] double referenceRateRetune() const noexcept { return retuneReferenceRate_; }

    /// @brief Opt in to the reference-rate bandwidth noise (block-rate audit T9.66, ruling B3). Off
    /// by default (0): every other consumer unchanged.
    ///
    /// The bandwidth noise (an LCG through a 500 Hz lowpass, per partial) runs at the host rate, so
    /// every rate plays another noise realisation in time, and the level of a noisy frame at a given
    /// instant differs from the reference rate's by up to 2 dB. With a reference rate the noise is
    /// generated on the reference rate's sample grid: at each reference tick the LCG draws for each
    /// partial with bandwidth, in the order and with the lowpass coefficients the reference rate
    /// uses, and the host rate reads it linearly interpolated (one reference tick late, so that a
    /// frame's bandwidths take effect at the tick of its reference instant; setReferenceLoadOffset
    /// gives that instant). At the reference rate the bank renders bit for bit as with the opt-in off
    /// (a branch).
    /// @param referenceRateHz the rate whose noise realisation the bank reproduces; 0 = off
    /// @note NOT real-time safe (it re-derives the noise lowpass); call it around prepare().
    ///       reset() and prepare() keep the setting.
    void setNoiseReferenceRate(double referenceRateHz) noexcept {
        noiseReferenceRate_ = referenceRateHz > 0.0 ? referenceRateHz : 0.0;
        designNoiseLowpass();
    }
    [[nodiscard]] double noiseReferenceRate() const noexcept { return noiseReferenceRate_; }

    /// @brief The next loadFrame / loadPolyphonicFrame's load instant minus the reference rate's instant of the same
    /// frame, in this rate's samples (block-rate audit T9.65): a frame due between two samples loads at one of them,
    /// and its re-roll then happens at a phase w d away from the reference rate's, which decorrelates the re-roll
    /// walk (+1 dB at 48 kHz). With it the reference-rate retune re-rolls each partial at the phase it has at the
    /// reference instant: it turns the phase back by w1 d, re-rolls, and forward by w2 d. Taken against the first
    /// load's offset (a constant offset changes nothing). Consumed by the next load (0 when not set); used only
    /// while setReferenceRateRetune is in effect.
    /// @note Real-time safe
    void setReferenceLoadOffset(double samples) noexcept { pendingLoadOffset_ = samples; }

    /// @brief Restore the exact centre pan tables that reset() writes (Profundum FR-064).
    /// Refills panLeft_/panRight_ with kCenterPanGain; touches no phase, amplitude, detune,
    /// panPosition_ or cache state. For callers that never use setStereoSpread().
    /// @note Real-time safe
    void restoreCenterPan() noexcept {
        panLeft_.fill(kCenterPanGain);
        panRight_.fill(kCenterPanGain);
    }

    /// @brief Generate a single stereo output sample (FR-007, FR-050).
    ///
    /// Each partial contributes to left and right channels based on its pan
    /// position. Pan positions are set by setStereoSpread() and updated per frame.
    ///
    /// When stereoSpread == 0.0, left == right (mono center, SC-010).
    ///
    /// @param[out] left Left channel output sample
    /// @param[out] right Right channel output sample
    /// @note Real-time safe
    void processStereo(float& left, float& right) noexcept {
        if (!prepared_ || !frameLoaded_) {
            left = right = 0.0f;
            return;
        }
        if (continuousFrequencyUpdates_)
            reconcileContinuity();

        float sumL = 0.0f;
        float sumR = 0.0f;
        const int n = activePartials_;

        // Rate-invariant detune (opt-in, setDetuneReferenceRate): the effective multiplier is
        // the live one (base detune x external multipliers) times the per-partial correction.
        const float* detune = detuneMultiplier_.data();
        if (detuneRateMatch_) {
            const size_t count = std::max(static_cast<size_t>(n), std::min(tailScanEnd_, kMaxPartials));
            for (size_t i = 0; i < count; ++i)
                effectiveDetune_[i] = detuneMultiplier_[i] * detuneRateCorrection_[i];
            detune = effectiveDetune_.data();
        }

        // Use SIMD path when no bandwidth modulation is needed.
        // The SIMD path handles amplitude smoothing + MCF advance + stereo pan
        // for all active partials in batches of 4/8.
        // Bandwidth modulation remains scalar (rare: only when partials have bw > 0).
        //
        // Note: No periodic renormalization. The MCF (Gordon-Smith modified coupled
        // form) has determinant = 1, so amplitude is bounded in finite precision.
        // Hard renormalization every N samples introduces step discontinuities
        // that degrade SNR by ~10 dB. See Dattorro (AES 2002), Smith (CCRMA).
        if (!hasBandwidth_) {
            processMcfBatchSIMD(
                sinState_.data(), cosState_.data(),
                epsilon_.data(), detune,
                currentAmplitude_.data(), targetAmplitude_.data(),
                antiAliasGain_.data(), panLeft_.data(), panRight_.data(),
                ampSmoothCoeff_, n, sumL, sumR);
        } else {
            // Scalar path: handles bandwidth modulation
            // T9.66: the reference-grid noise (setNoiseReferenceRate), interpolated at this sample.
            const float noiseFrac = noiseRateMatch_ ? referenceNoiseFraction() : 0.0f;
            for (int i = 0; i < n; ++i) {
                // Amplitude smoothing (FR-041)
                float target = targetAmplitude_[i] * antiAliasGain_[i];
                currentAmplitude_[i] += ampSmoothCoeff_ * (target - currentAmplitude_[i]);

                // MCF oscillator
                float s = sinState_[i];
                float c = cosState_[i];
                // Clamp the EFFECTIVE coefficient: detune/modulator multipliers
                // can push epsilon*detune past the |eps|<2 MCF stability bound
                // even though the base epsilon is clamped, causing divergence. (WI-5)
                float eps = std::clamp(epsilon_[i] * detune[i], -1.99f, 1.99f);

                // Bandwidth-enhanced synthesis (Loris model)
                float bw = bandwidth_[i];
                float ampMod = 1.0f;
                if (bw > 1e-4f) {
                    float noise = noiseRateMatch_
                        ? noiseRefPrev_[i] + noiseFrac * (noiseRefNext_[i] - noiseRefPrev_[i])
                        : nextFilteredNoise(i);
                    ampMod = std::sqrt(1.0f - bw) + noise * std::sqrt(2.0f * bw);
                }

                // Output: amplitude * sine * bandwidth modulation * pan coefficients
                float ampSample = s * currentAmplitude_[i] * ampMod;
                sumL += ampSample * panLeft_[i];
                sumR += ampSample * panRight_[i];

                // Advance phasor: Gordon-Smith MCF (determinant = 1)
                float sNew = s + eps * c;
                float cNew = c - eps * sNew;

                sinState_[i] = sNew;
                cosState_[i] = cNew;
            }
        }

        // Fade out residual partials beyond activePartials_.
        //
        // Only up to the high-water mark of previously-active partials (WI-22).
        // Everything above it has been silent since the last reset, so scanning
        // all the way to kMaxPartials just tests 96 zeroes every sample. The
        // mark is lowered only once the entire tail has decayed, so a partial
        // that is still fading can never be dropped.
        const size_t tailEnd = std::min(tailScanEnd_, kMaxPartials);
        bool tailActive = false;
        for (size_t i = static_cast<size_t>(n); i < tailEnd; ++i) {
            if (currentAmplitude_[i] > 1e-8f) {
                tailActive = true;
                currentAmplitude_[i] += ampSmoothCoeff_ * (0.0f - currentAmplitude_[i]);

                float s = sinState_[i];
                float c = cosState_[i];
                // Clamp the EFFECTIVE coefficient: detune/modulator multipliers
                // can push epsilon*detune past the |eps|<2 MCF stability bound
                // even though the base epsilon is clamped, causing divergence. (WI-5)
                float eps = std::clamp(epsilon_[i] * detune[i], -1.99f, 1.99f);
                float ampSample = s * currentAmplitude_[i];
                sumL += ampSample * panLeft_[i];
                sumR += ampSample * panRight_[i];

                float sNew = s + eps * c;
                float cNew = c - eps * sNew;

                sinState_[i] = sNew;
                cosState_[i] = cNew;
            }
        }
        // Nothing above n is fading any more: shrink the scan window. loadFrame
        // raises it again whenever a larger partial count becomes active.
        if (!tailActive) tailScanEnd_ = static_cast<size_t>(n);
        if (noiseRateMatch_)
            advanceReferenceNoiseClock();

        // Apply crossfade if active (FR-040)
        if (crossfadeRemaining_ > 0) {
            float fadeProgress = static_cast<float>(crossfadeRemaining_) /
                                 static_cast<float>(crossfadeLengthSamples_);
            sumL = crossfadeOldLevel_ * fadeProgress + sumL * (1.0f - fadeProgress);
            sumR = crossfadeOldLevel_ * fadeProgress + sumR * (1.0f - fadeProgress);
            --crossfadeRemaining_;
        }

        // Safety clamp
        left = std::clamp(sumL, -kOutputClamp, kOutputClamp);
        right = std::clamp(sumR, -kOutputClamp, kOutputClamp);

        lastOutputSample_ = (left + right) * 0.5f;
    }

    /// @brief Generate a block of stereo output samples (FR-007).
    ///
    /// @param[out] leftOutput Left channel buffer (must hold numSamples)
    /// @param[out] rightOutput Right channel buffer (must hold numSamples)
    /// @param numSamples Number of samples to generate
    /// @note Real-time safe
    void processStereoBlock(float* leftOutput, float* rightOutput,
                            size_t numSamples) noexcept {
        if (leftOutput == nullptr || rightOutput == nullptr || numSamples == 0) {
            return;
        }
        if (continuousFrequencyUpdates_)
            reconcileContinuity();

        if (!prepared_) {
            for (size_t i = 0; i < numSamples; ++i) {
                leftOutput[i] = 0.0f;
                rightOutput[i] = 0.0f;
            }
            return;
        }

        for (size_t i = 0; i < numSamples; ++i) {
            processStereo(leftOutput[i], rightOutput[i]);
        }
    }

    // =========================================================================
    // Processing (FR-035)
    // =========================================================================

    /// @brief Generate a single output sample.
    ///
    /// @return Mono output sample
    /// @note Real-time safe
    [[nodiscard]] float process() noexcept {
        if (!prepared_ || !frameLoaded_) {
            return 0.0f;
        }

        float sum = 0.0f;
        const int n = activePartials_;
        // T9.66: the reference-grid noise (setNoiseReferenceRate), interpolated at this sample.
        const float noiseFrac = (noiseRateMatch_ && hasBandwidth_) ? referenceNoiseFraction() : 0.0f;

        for (int i = 0; i < n; ++i) {
            // Amplitude smoothing (FR-041)
            float target = targetAmplitude_[i] * antiAliasGain_[i];
            currentAmplitude_[i] += ampSmoothCoeff_ * (target - currentAmplitude_[i]);

            // MCF oscillator (FR-035)
            float s = sinState_[i];
            float c = cosState_[i];
            float eps = epsilon_[i];

            // Bandwidth-enhanced synthesis (Loris model)
            float bw = bandwidth_[i];
            float ampMod = 1.0f;
            if (bw > 1e-4f) {
                float noise = noiseRateMatch_
                    ? noiseRefPrev_[i] + noiseFrac * (noiseRefNext_[i] - noiseRefPrev_[i])
                    : nextFilteredNoise(i);
                ampMod = std::sqrt(1.0f - bw) + noise * std::sqrt(2.0f * bw);
            }

            // Output: amplitude * sine * bandwidth modulation
            sum += s * currentAmplitude_[i] * ampMod;

            // Advance phasor: Gordon-Smith MCF (determinant = 1, no renorm needed)
            float sNew = s + eps * c;
            float cNew = c - eps * sNew;

            sinState_[i] = sNew;
            cosState_[i] = cNew;
        }

        // Also smoothly fade out any partials beyond activePartials_ that
        // still have residual amplitude (bounded per WI-22, see processStereo).
        const size_t tailEnd = std::min(tailScanEnd_, kMaxPartials);
        bool tailActive = false;
        for (size_t i = static_cast<size_t>(n); i < tailEnd; ++i) {
            if (currentAmplitude_[i] > 1e-8f) {
                tailActive = true;
                currentAmplitude_[i] += ampSmoothCoeff_ * (0.0f - currentAmplitude_[i]);

                float s = sinState_[i];
                float c = cosState_[i];
                float eps = epsilon_[i];
                sum += s * currentAmplitude_[i];
                float sNew = s + eps * c;
                float cNew = c - eps * sNew;

                sinState_[i] = sNew;
                cosState_[i] = cNew;
            }
        }
        // Nothing above n is fading any more: shrink the scan window. loadFrame
        // raises it again whenever a larger partial count becomes active.
        if (!tailActive) tailScanEnd_ = static_cast<size_t>(n);
        if (noiseRateMatch_)
            advanceReferenceNoiseClock();

        // Apply crossfade if active (FR-040)
        if (crossfadeRemaining_ > 0) {
            float fadeProgress = static_cast<float>(crossfadeRemaining_) /
                                 static_cast<float>(crossfadeLengthSamples_);
            // Linear crossfade: old * fadeProgress + new * (1 - fadeProgress)
            sum = crossfadeOldLevel_ * fadeProgress + sum * (1.0f - fadeProgress);
            --crossfadeRemaining_;
        }

        // Safety clamp
        sum = std::clamp(sum, -kOutputClamp, kOutputClamp);

        lastOutputSample_ = sum;
        return sum;
    }

    /// @brief Generate a block of output samples.
    ///
    /// @param output Destination buffer (must hold numSamples floats)
    /// @param numSamples Number of samples to generate
    /// @note Real-time safe
    void processBlock(float* output, size_t numSamples) noexcept {
        if (output == nullptr || numSamples == 0) {
            return;
        }

        if (!prepared_) {
            for (size_t i = 0; i < numSamples; ++i) {
                output[i] = 0.0f;
            }
            return;
        }

        for (size_t i = 0; i < numSamples; ++i) {
            output[i] = process();
        }
    }

    // =========================================================================
    // Query
    // =========================================================================

    /// @brief Check if the bank has been prepared.
    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }

    /// @brief Get the current target pitch.
    [[nodiscard]] float getTargetPitch() const noexcept { return targetPitch_; }

    /// @brief Get the number of active partials.
    [[nodiscard]] int getActivePartials() const noexcept { return activePartials_; }

    /// @brief Get the current inharmonicity amount.
    [[nodiscard]] float getInharmonicityAmount() const noexcept { return inharmonicityAmount_; }

    /// @brief Check if a frame has been loaded.
    [[nodiscard]] bool isFrameLoaded() const noexcept { return frameLoaded_; }

    /// @brief Verify that SoA arrays are 32-byte aligned (for testing).
    [[nodiscard]] bool areArraysAligned() const noexcept {
        return (reinterpret_cast<std::uintptr_t>(sinState_.data()) % 32 == 0) &&
               (reinterpret_cast<std::uintptr_t>(cosState_.data()) % 32 == 0) &&
               (reinterpret_cast<std::uintptr_t>(epsilon_.data()) % 32 == 0) &&
               (reinterpret_cast<std::uintptr_t>(currentAmplitude_.data()) % 32 == 0);
    }

private:
    // Private so the class stays non-copyable to its users: copyStateFrom()
    // is the explicit way to copy, and a defaulted copy forgets no member.
    HarmonicOscillatorBank& operator=(const HarmonicOscillatorBank&) = default;

    // =========================================================================
    // Private Methods
    // =========================================================================

    /// @brief Clamp an incoming bandwidth into [0, 1], mapping non-finite to 0.
    ///
    /// The bank hardens its own input rather than trusting the analysis stage:
    /// bandwidth feeds sqrt(1 - bw), so a value outside [0, 1] yields NaN and a
    /// NaN would propagate into the output sum (never into the MCF state, which
    /// is why stateFinite() does not catch it).
    ///
    /// Deliberately not std::clamp: clamp is `v < lo ? lo : (hi < v ? hi : v)`,
    /// and BOTH comparisons are false for NaN, so clamp returns NaN unchanged.
    /// The `> 0.0f` test below is likewise false for NaN, but here that steers
    /// NaN to the safe 0 branch. Infinity and negatives are handled by the same
    /// expression (+inf takes min -> 1, negatives take the else -> 0).
    ///
    /// @note At present a NaN would also be neutralised downstream by the
    ///       `bw > 1e-4f` bandwidth gate in the synthesis loops. That is a
    ///       coincidence of that gate's comparison direction, not a guarantee;
    ///       normalising at ingestion keeps the invariant local so a later edit
    ///       to the gate cannot silently re-open the hole.
    /// @param bandwidth Raw bandwidth from the analysis frame
    /// @return A finite value in [0, 1]
    [[nodiscard]] static float sanitizeBandwidth(float bandwidth) noexcept {
        return (bandwidth > 0.0f) ? std::min(bandwidth, 1.0f) : 0.0f;
    }

    /// @brief Design the bandwidth-noise lowpass and its gain, at the host rate or, with
    /// setNoiseReferenceRate in effect, at the reference rate (T9.66).
    /// @note NOT real-time safe
    void designNoiseLowpass() noexcept {
        noiseRateMatch_ = noiseReferenceRate_ > 0.0 && sampleRate_ != noiseReferenceRate_;
        noiseRefStep_ = noiseRateMatch_ ? noiseReferenceRate_ / sampleRate_ : 1.0;
        const double noiseRate = noiseRateMatch_ ? noiseReferenceRate_ : sampleRate_;

        // Per-partial noise LP filter for bandwidth modulation.
        // 4th-order Chebyshev Type I at 500 Hz with 1 dB ripple (~24 dB/oct).
        // Loris uses 3rd-order Chebyshev; 4th-order is even steeper and maps
        // cleanly to 2 biquad stages without needing a 1st-order section.
        constexpr float kNoiseLpCutoffHz = 500.0f;
        constexpr float kNoiseLpRippleDb = 1.0f;
        constexpr size_t kNoiseLpStages = 2;
        for (size_t s = 0; s < kNoiseLpStages; ++s) {
            float q = FilterDesign::chebyshevQ(s, kNoiseLpStages, kNoiseLpRippleDb);
            noiseLpCoeffs_[s] = BiquadCoefficients::calculate(
                FilterType::Lowpass, kNoiseLpCutoffHz, q, 0.0f,
                static_cast<float>(noiseRate));
        }

        // WI-8: measure the LCG->cascade output power for unit input and derive a
        // gain so the filtered noise has E[noise^2] = 0.5, which makes the Loris
        // bandwidth term ampMod = sqrt(1-bw) + noise*sqrt(2*bw) energy-preserving.
        {
            uint32_t seed = 0x9E3779B9u;
            std::array<float, kNoiseLpNumStages> z1{};
            std::array<float, kNoiseLpNumStages> z2{};
            constexpr int kWarmup = 1024;
            constexpr int kMeasure = 32768;
            double sumSq = 0.0;
            for (int n = 0; n < kWarmup + kMeasure; ++n) {
                seed = seed * 1664525u + 1013904223u;
                float x = static_cast<float>(static_cast<int32_t>(seed))
                    * (1.0f / 2147483648.0f);
                for (size_t s = 0; s < kNoiseLpNumStages; ++s) {
                    const auto& c = noiseLpCoeffs_[s];
                    float y = c.b0 * x + z1[s];
                    z1[s] = c.b1 * x - c.a1 * y + z2[s];
                    z2[s] = c.b2 * x - c.a2 * y;
                    x = y;
                }
                if (n >= kWarmup)
                    sumSq += static_cast<double>(x) * x;
            }
            const float rms =
                std::sqrt(static_cast<float>(sumSq / static_cast<double>(kMeasure)));
            constexpr float kTargetRms = 0.70710678f; // sqrt(0.5)
            noiseNormGain_ = kTargetRms / std::max(rms, 1e-9f);
        }
    }

    /// @brief One reference-grid noise tick (T9.66): each partial with bandwidth draws, in the
    /// order the host-rate loop draws them; the previous tick's value is kept for interpolation.
    void drawReferenceNoiseTick() noexcept {
        for (int i = 0; i < activePartials_; ++i) {
            if (bandwidth_[i] > 1e-4f) {
                noiseRefPrev_[i] = noiseRefNext_[i];
                noiseRefNext_[i] = nextFilteredNoise(i);
            }
        }
        ++noiseNextTick_;
    }

    /// @brief Draw the reference ticks due at this sample (up to floor of its reference instant)
    /// and return the sample's interpolation fraction between the last two ticks (T9.66).
    [[nodiscard]] float referenceNoiseFraction() noexcept {
        const double tick = std::floor(noiseRefClock_);
        while (static_cast<double>(noiseNextTick_) <= tick)
            drawReferenceNoiseTick();
        return static_cast<float>(noiseRefClock_ - tick);
    }

    /// @brief Advance the reference clock by one host sample (T9.66). Ticks of a frame without
    /// bandwidth draw nothing, so they are skipped rather than drawn.
    void advanceReferenceNoiseClock() noexcept {
        if (!hasBandwidth_)
            noiseNextTick_ = std::max(noiseNextTick_, static_cast<int64_t>(std::floor(noiseRefClock_)) + 1);
        noiseRefClock_ += noiseRefStep_;
    }

    /// @brief At a load (before the frame replaces the bandwidths), draw with the outgoing frame
    /// every reference tick before the load's reference instant (T9.66). The first load after a
    /// reset is tick 0. loadOffset: the load's instant minus its reference instant, host samples.
    void catchUpReferenceNoise(double loadOffset) noexcept {
        if (!noiseRateMatch_)
            return;
        if (!frameLoaded_) {
            noiseRefClock_ = loadOffset * noiseRefStep_;
            noiseNextTick_ = 0;
            return;
        }
        const double instant = std::round(noiseRefClock_ - loadOffset * noiseRefStep_);
        while (static_cast<double>(noiseNextTick_) < instant)
            drawReferenceNoiseTick();
    }

    /// @brief Generate a LP-filtered noise sample for bandwidth modulation.
    /// Uses a per-partial 4th-order Chebyshev Type I LP at 500 Hz (1 dB ripple)
    /// for steep rolloff, matching Loris's filtered noise approach.
    /// Each partial gets independent noise and filter state.
    /// @param partialIdx Index of the partial [0, kMaxPartials)
    /// @return Filtered noise sample
    [[nodiscard]] float nextFilteredNoise(int partialIdx) noexcept {
        // Linear congruential generator (fast, sufficient for noise modulation)
        noiseState_ = noiseState_ * 1664525u + 1013904223u;
        float x = static_cast<float>(static_cast<int32_t>(noiseState_))
            * (1.0f / 2147483648.0f);

        // Apply 2-stage biquad cascade (4th-order Chebyshev Type I LP)
        // using per-partial state and shared coefficients.
        const auto pi = static_cast<size_t>(partialIdx);
        for (size_t s = 0; s < kNoiseLpNumStages; ++s) {
            const auto& c = noiseLpCoeffs_[s];
            float& z1 = noiseLpZ1_[s][pi];
            float& z2 = noiseLpZ2_[s][pi];
            float y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;
            x = y;
        }
        return x * noiseNormGain_; // WI-8: normalize to E[noise^2] = 0.5
    }

    /// @brief MCF coefficient 2 sin(pi f / fs) of a partial at @p freq Hz.
    ///
    /// The argument and the sine are evaluated in double and rounded to float once. The MCF
    /// integrates this coefficient every sample, so its last bit is a frequency: one float ulp at a
    /// partial near 3.5 kHz is a 1e-7 pitch offset (0.0002 cent, inaudible) that has turned into a
    /// 2e-3 rad phase difference a second later. In float the coefficient's last bit belonged to the
    /// toolchain: sinf rounds differently in glibc, the UCRT and Apple's libm, and /fp:fast
    /// reassociates kPi * freq / fs, so one render differed by up to 1.6e-3 between toolchains
    /// (VoiceEngine_DeterminismFingerprint). A double-precision sine rounded to float is the same
    /// float on all of them unless the exact value lies within a double ulp of a float rounding
    /// boundary (about 1 in 2^28 coefficients).
    [[nodiscard]] float mcfCoefficient(float freq) const noexcept {
        return static_cast<float>(2.0 * std::sin(std::numbers::pi * static_cast<double>(freq) / sampleRate_));
    }

    /// @brief Compute per-partial frequency (FR-037).
    ///
    /// freq_n = (harmonicIndex + inharmonicDeviation * inharmonicityAmount) * targetPitch
    [[nodiscard]] float computePartialFrequency(int partialIndex) const noexcept {
        int n = harmonicIndex_[partialIndex];
        float deviation = inharmonicDeviation_[partialIndex];
        return (static_cast<float>(n) + deviation * inharmonicityAmount_) * targetPitch_;
    }

    /// @brief Compute per-partial frequency using per-source pitch (Tier 3b).
    ///
    /// Uses sourcePitch_[i] instead of targetPitch_ when in polyphonic mode.
    [[nodiscard]] float computeSourcePartialFrequency(int partialIndex) const noexcept {
        int n = harmonicIndex_[partialIndex];
        float deviation = inharmonicDeviation_[partialIndex];
        float pitch = sourcePitch_[partialIndex] > 0.0f
                          ? sourcePitch_[partialIndex]
                          : targetPitch_;
        return (static_cast<float>(n) + deviation * inharmonicityAmount_) * pitch;
    }

    /// @brief Recalculate epsilon for all active partials using per-source pitches.
    void recalculateSourceFrequencies() noexcept {
        constexpr float kMaxEpsilon = 1.99f;
        const bool retune = referenceRetuneDue();
        std::array<float, kMaxPartials> before{};   // T9.65: the coefficients the states ran at
        if (retune)
            for (size_t i = 0; std::cmp_less(i, activePartials_); ++i)
                before[i] = effectiveCoefficient(i);
        for (int i = 0; i < activePartials_; ++i) {
            float freq = computeSourcePartialFrequency(i);
            float eps = mcfCoefficient(freq);
            epsilon_[i] = std::clamp(eps, -kMaxEpsilon, kMaxEpsilon);
        }
        continuityDirty_ = true;
        updateDetuneRateCorrection();
        if (retune)
            applyReferenceRateRetune(before);
    }

    /// @brief Recalculate epsilon for all active partials.
    ///
    /// Epsilon is clamped to a safe range to prevent MCF instability
    /// at frequencies very close to Nyquist.
    void recalculateFrequencies() noexcept {
        // Maximum safe epsilon to prevent MCF divergence near Nyquist
        // |epsilon| must be < 2.0; use 1.99 as safety margin
        constexpr float kMaxEpsilon = 1.99f;
        const bool retune = referenceRetuneDue();
        std::array<float, kMaxPartials> before{};   // T9.65: the coefficients the states ran at
        if (retune)
            for (size_t i = 0; std::cmp_less(i, activePartials_); ++i)
                before[i] = effectiveCoefficient(i);

        for (int i = 0; i < activePartials_; ++i) {
            float freq = computePartialFrequency(i);
            float eps = mcfCoefficient(freq);
            epsilon_[i] = std::clamp(eps, -kMaxEpsilon, kMaxEpsilon);
        }
        continuityDirty_ = true;
        updateDetuneRateCorrection();
        if (retune)
            applyReferenceRateRetune(before);
    }

    /// @brief Recalculate anti-aliasing gains (FR-038).
    ///
    /// Full gain below 80% Nyquist, linear fade to zero at Nyquist.
    void recalculateAntiAliasing() noexcept {
        const float fadeStart = kAntiAliasFadeStart * nyquist_;
        const float fadeRange = nyquist_ - fadeStart; // 0.2 * nyquist

        for (int i = 0; i < activePartials_; ++i) {
            // WI-5: use the DETUNED frequency actually synthesized (base * detune).
            // This fades a partial that detune pushes toward/past Nyquist and makes
            // the MCF elliptical correction match the detuned orbit's eccentricity,
            // so an over-detuned high partial is amplitude-suppressed instead of
            // sustaining at a large clamped-epsilon level. When detune is 1.0 this
            // is identical to the base frequency (no behavior change).
            float freq = computePartialFrequency(i) * detuneMultiplier_[static_cast<size_t>(i)];

            // MCF elliptical orbit correction (Smith, CCRMA):
            // The MCF sin output has amplitude 1/cos(pi*f/fs), so we
            // pre-compensate by multiplying by cos(pi*f/fs).
            float mcfCorrection = std::cos(kPi * freq * inverseSampleRate_);
            mcfCorrection = std::max(mcfCorrection, 0.0f); // past Nyquist -> silence
            // T9.65: under the reference-rate retune the state carries the reference rate's MCF
            // amplitude, so the correction is the reference rate's (silent past its Nyquist).
            if (retuneRateMatch_ && !continuousFrequencyUpdates_) {
                const float refHalf = static_cast<float>(0.5 * retuneReferenceRate_);
                mcfCorrection = freq < refHalf ? std::cos(0.5f * kPi * freq / refHalf) : 0.0f;
            }

            float aaGain;
            if (freq <= fadeStart) {
                aaGain = 1.0f;
            } else if (freq >= nyquist_) {
                aaGain = 0.0f;
            } else {
                aaGain = (nyquist_ - freq) / fadeRange;
            }
            antiAliasGain_[i] = aaGain * mcfCorrection;
        }

        // Zero gain for unused partials
        for (size_t i = static_cast<size_t>(activePartials_); i < kMaxPartials; ++i) {
            antiAliasGain_[i] = 0.0f;
        }
    }

    /// @brief Recalculate per-partial pan positions and coefficients.
    ///
    /// Odd partials pan left (negative), even partials pan right (positive).
    /// Fundamental (partial 1) uses reduced spread (kFundamentalSpreadScale).
    void recalculatePanPositions() noexcept {
        constexpr float kQuarterPi = kPi / 4.0f;

        for (size_t i = 0; i < kMaxPartials; ++i) {
            int harmIdx = harmonicIndex_[i];
            if (harmIdx <= 0) {
                // Unused partial: center
                panPosition_[i] = 0.0f;
            } else {
                // Odd harmonics (1,3,5,...) pan left (-), even (2,4,6,...) pan right (+)
                float direction = (harmIdx % 2 == 1) ? -1.0f : 1.0f;
                float effectiveSpread = stereoSpread_;

                // FR-009: Fundamental (partial 1) uses reduced spread
                if (harmIdx == 1) {
                    effectiveSpread *= kFundamentalSpreadScale;
                }

                panPosition_[i] = direction * effectiveSpread;
            }

            // Constant-power pan law: angle = pi/4 + panPosition * pi/4
            float angle = kQuarterPi + panPosition_[i] * kQuarterPi;
            panLeft_[i] = std::cos(angle);
            panRight_[i] = std::sin(angle);
        }
    }

    /// @brief The base detune multiplier of partial @p i (recalculateDetuneMultipliers' formula).
    [[nodiscard]] float baseDetuneFor(size_t i) const noexcept {
        int harmIdx = harmonicIndex_[i];
        if (harmIdx <= 1 || detuneSpread_ <= 0.0f) {
            // Fundamental or unused: no detune
            return 1.0f;
        }
        // direction: +1 for odd, -1 for even
        float direction = (harmIdx % 2 == 1) ? 1.0f : -1.0f;
        float offsetCents = detuneSpread_ * static_cast<float>(harmIdx)
                            * kDetuneMaxCents * direction;
        return std::pow(2.0f, offsetCents / 1200.0f);
    }

    /// @brief Rate-invariant detune (setDetuneReferenceRate): per partial, the factor that
    /// makes eps * d run at the frequency the reference rate's eps * d runs at. Called by the
    /// writers of epsilon_ and of the base detune; does nothing with the opt-in off or at the
    /// reference rate (the factors then stay 1 and processStereo does not read them).
    void updateDetuneRateCorrection() noexcept {
        if (!detuneRateMatch_)
            return;
        constexpr double kPiD = std::numbers::pi;
        const double rate = sampleRate_;
        const double refRate = detuneReferenceRate_;
        for (size_t i = 0; i < kMaxPartials; ++i) {
            const double d = static_cast<double>(baseDetuneFor(i));
            const double eps = static_cast<double>(epsilon_[i]);
            double correction = 1.0;
            // The undetuned frequency this rate plays: eps = 2 sin(pi f / fs).
            const double f = eps > 0.0 && eps < 1.99
                                 ? std::asin(0.5 * eps) * rate / kPiD
                                 : 0.0;
            if (d != 1.0 && f > 0.0 && f < 0.5 * refRate) {
                // sin of half the reference rate's effective angle; below its own clamp
                // (eps * d < 1.99) only, else the partial keeps this rate's own detune.
                const double x = d * std::sin(kPiD * f / refRate);
                if (x > 0.0 && x < 0.995) {
                    const double fRef = std::asin(x) * refRate / kPiD;
                    const double target = 2.0 * std::sin(std::min(kPiD * fRef / rate, 0.5 * kPiD));
                    correction = target / (eps * d);
                }
            }
            detuneRateCorrection_[i] = static_cast<float>(correction);
        }
    }

    /// @brief Recalculate per-partial detune frequency multipliers.
    ///
    /// Formula: detuneOffset_n = detuneSpread * n * kDetuneMaxCents * direction
    ///          multiplier_n = pow(2.0, detuneOffset_n / 1200.0)
    /// Fundamental (harmonic 1) is excluded (set to 1.0) to satisfy SC-005.
    void recalculateDetuneMultipliers() noexcept {
        for (size_t i = 0; i < kMaxPartials; ++i)
            detuneMultiplier_[i] = baseDetuneFor(i);
        continuityDirty_ = true;
        updateDetuneRateCorrection();
    }

    // =========================================================================
    // Members -- SoA layout, 32-byte aligned (FR-036)
    // =========================================================================

    alignas(32) std::array<float, kMaxPartials> sinState_{};
    alignas(32) std::array<float, kMaxPartials> cosState_{};
    alignas(32) std::array<float, kMaxPartials> epsilon_{};
    alignas(32) std::array<float, kMaxPartials> currentAmplitude_{};
    alignas(32) std::array<float, kMaxPartials> targetAmplitude_{};
    alignas(32) std::array<float, kMaxPartials> antiAliasGain_{};
    alignas(32) std::array<float, kMaxPartials> relativeFrequency_{};
    alignas(32) std::array<float, kMaxPartials> inharmonicDeviation_{};
    alignas(32) std::array<float, kMaxPartials> bandwidth_{}; ///< Per-partial noisiness [0,1]

    // --- Stereo pan and detune arrays (M6 FR-006 to FR-013, FR-030 to FR-032) ---
    alignas(32) std::array<float, kMaxPartials> panPosition_{};      ///< [-1, +1]
    alignas(32) std::array<float, kMaxPartials> panLeft_{};           ///< cos(angle)
    alignas(32) std::array<float, kMaxPartials> panRight_{};          ///< sin(angle)
    alignas(32) std::array<float, kMaxPartials> detuneMultiplier_{};  ///< freq multiplier

    // WI-20: cached pan/detune tables, recomputed only when the spread value or
    // the harmonic indices change. detuneMultiplier_ and panLeft_/panRight_ are
    // mutated in place by the harmonic modulators, so these hold the unmutated
    // base that each sample is restored from.
    alignas(32) std::array<float, kMaxPartials> basePanPosition_{};
    alignas(32) std::array<float, kMaxPartials> basePanLeft_{};
    alignas(32) std::array<float, kMaxPartials> basePanRight_{};
    alignas(32) std::array<float, kMaxPartials> baseDetuneMultiplier_{};
    /// Highest partial index that may still hold a fading tail (WI-22).
    size_t tailScanEnd_ = kMaxPartials;

    bool panBaseValid_ = false;
    bool detuneBaseValid_ = false;
    int panRecomputeCount_ = 0;
    int detuneRecomputeCount_ = 0;

    // applyPanOffsets' last evaluation: the positions and offsets it took and the gains they gave. A pure function
    // of those inputs, so it stays valid across reset() and prepare().
    alignas(32) std::array<float, kMaxPartials> panOffsetPosition_{};
    alignas(32) std::array<float, kMaxPartials> panOffsetInput_{};
    alignas(32) std::array<float, kMaxPartials> panOffsetLeft_{};
    alignas(32) std::array<float, kMaxPartials> panOffsetRight_{};
    bool panOffsetCacheValid_ = false;
    int panOffsetRecomputeCount_ = 0;

    // --- Source-aware resynthesis arrays (Tier 3b) ---
    alignas(32) std::array<float, kMaxPartials> sourcePitch_{};     ///< Per-partial source pitch (Hz)
    std::array<int, kMaxPartials> sourceId_{};                       ///< Per-partial source ID (0=mono)

    /// Harmonic index per partial (not float -- integer)
    std::array<int, kMaxPartials> harmonicIndex_{};

    // --- Configuration ---
    float targetPitch_ = 0.0f;            ///< Target fundamental frequency (Hz)
    float inharmonicityAmount_ = 1.0f;    ///< 0 = pure harmonics, 1 = source deviation
    double sampleRate_ = 44100.0;          ///< Current sample rate
    float nyquist_ = 22050.0f;            ///< Nyquist frequency
    float inverseSampleRate_ = 1.0f / 44100.0f; ///< Precomputed 1/sampleRate

    // --- Stereo/Detune state ---
    float stereoSpread_ = 0.0f;           ///< Current stereo spread [0, 1]
    float detuneSpread_ = 0.0f;           ///< Current detune spread [0, 1]

    // --- Smoothing ---
    float ampSmoothCoeff_ = 0.0f;         ///< One-pole amplitude smoothing coefficient
    float normGainSmoothed_ = 1.0f;       ///< Smoothed normalization gain (prevents correlated steps)

    // --- Crossfade (FR-040) ---
    int crossfadeLengthSamples_ = 0;      ///< Crossfade duration in samples
    int crossfadeRemaining_ = 0;          ///< Remaining crossfade samples
    float crossfadeOldLevel_ = 0.0f;      ///< Captured output level before jump
    float crossfadeThresholdRatio_ = 1.0f; ///< Ratio threshold (> 1 semitone)

    // --- State ---
    int activePartials_ = 0;              ///< Number of active partials
    float lastOutputSample_ = 0.0f;       ///< For crossfade capture
    // renormCounter_ removed — MCF determinant=1 guarantees bounded amplitude
    bool prepared_ = false;               ///< Whether prepare() has been called
    bool frameLoaded_ = false;            ///< Whether loadFrame() has been called
    bool polyMode_ = false;               ///< Whether using polyphonic source-aware mode
    bool hasBandwidth_ = false;           ///< Whether any partial has non-zero bandwidth (SIMD path selection)
    bool continuousFrequencyUpdates_ = false;   ///< Opt-in (Profundum Phase 4): see setContinuousFrequencyUpdates
    /// Opt-in (block-rate audit T5.56): see setDetuneReferenceRate. 0 = off.
    double detuneReferenceRate_ = 0.0;
    bool detuneRateMatch_ = false;   ///< opt-in on and the rate is not the reference rate
    alignas(32) std::array<float, kMaxPartials> detuneRateCorrection_{};   ///< per-partial factor on the detune
    alignas(32) std::array<float, kMaxPartials> effectiveDetune_{};        ///< detune x correction, per render
    /// Opt-in (block-rate audit T9.65): see setReferenceRateRetune. 0 = off.
    double retuneReferenceRate_ = 0.0;
    bool retuneRateMatch_ = false;   ///< opt-in on and the rate is not the reference rate
    double pendingLoadOffset_ = 0.0;   ///< setReferenceLoadOffset, for the next load (samples)
    double loadOrigin_ = 0.0;          ///< the first load's offset (samples)
    double loadDelta_ = 0.0;           ///< the last load's offset against the first's (samples)
    /// Opt-in (block-rate audit T9.66): see setNoiseReferenceRate. 0 = off.
    double noiseReferenceRate_ = 0.0;
    bool noiseRateMatch_ = false;   ///< opt-in on and the rate is not the reference rate
    double noiseRefStep_ = 1.0;     ///< reference ticks per host sample
    double noiseRefClock_ = 0.0;    ///< reference instant of the next rendered sample (ticks since the first load)
    int64_t noiseNextTick_ = 0;     ///< the next reference tick to draw
    alignas(32) std::array<float, kMaxPartials> noiseRefPrev_{};   ///< per-partial noise at the tick before the last
    alignas(32) std::array<float, kMaxPartials> noiseRefNext_{};   ///< per-partial noise at the last drawn tick

    /// A load takes the offset setReferenceLoadOffset gave it (T9.65); the first load sets the origin.
    void takeReferenceLoadOffset() noexcept {
        if (!frameLoaded_)
            loadOrigin_ = pendingLoadOffset_;
        loadDelta_ = pendingLoadOffset_ - loadOrigin_;
        pendingLoadOffset_ = 0.0;
    }

    /// The reference-rate retune applies to this frequency update (setReferenceRateRetune).
    [[nodiscard]] bool referenceRetuneDue() const noexcept {
        return retuneRateMatch_ && frameLoaded_ && !continuousFrequencyUpdates_;
    }

    /// The coefficient partial @p i renders with (processStereo's clamp of eps x detune).
    [[nodiscard]] float effectiveCoefficient(size_t i) const noexcept {
        const float detune = detuneRateMatch_ ? detuneMultiplier_[i] * detuneRateCorrection_[i]
                                              : detuneMultiplier_[i];
        return std::clamp(epsilon_[i] * detune, -1.99f, 1.99f);
    }

    /// The reference rate's coefficient for the frequency coefficient @p eps plays at this rate.
    [[nodiscard]] double referenceCoefficient(double eps) const noexcept {
        constexpr double kPiD = std::numbers::pi;
        const double hz = std::asin(std::clamp(0.5 * eps, -1.0, 1.0)) * sampleRate_ / kPiD;
        const double angle = std::clamp(kPiD * hz / retuneReferenceRate_, -0.5 * kPiD, 0.5 * kPiD);
        return std::clamp(2.0 * std::sin(angle), -1.99, 1.99);
    }

    /// Reference-rate retune: @p before holds the effective coefficient each active partial's state
    /// ran at before the update. Per partial whose coefficient moved, at its phase psi the reference
    /// rate's state is (sR, cR) = (sin psi, cos(psi + hR1)), sin hR = epsR / 2; read under epsR2 it
    /// has the phase psi2 and the amplitude AR2 (AR1 = 1). This rate's state is rewritten to the
    /// phase psi2 and its amplitude A scaled by AR2: the state keeps the reference rate's MCF
    /// amplitude, and recalculateAntiAliasing's correction is the reference rate's cos(hR), so the
    /// rendered level, and its transient while the amplitude smoother moves to the new correction,
    /// are the reference rate's.
    void applyReferenceRateRetune(const std::array<float, kMaxPartials>& before) noexcept {
        const auto n = static_cast<size_t>(activePartials_);
        for (size_t i = 0; i < n; ++i) {
            const double e1 = before[i];
            const double e2 = effectiveCoefficient(i);
            if (e1 == e2)
                continue;
            const double s = sinState_[i];
            const double c = cosState_[i];
            const double q1 = s * s + c * c + e1 * s * c;
            if (!(q1 > 1e-30))
                continue;
            // This rate: s = A sin psi, c = A cos(psi + h1), A cos h1 = sqrt(q1).
            const double h1s = 0.5 * e1;
            const double h1c = std::sqrt(std::max(1.0 - h1s * h1s, 1e-12));
            const double amp = std::sqrt(q1) / h1c;
            const double sinHere = s / amp;
            const double cosHere = (c / amp + sinHere * h1s) / h1c;
            // The phase at the reference instant: loadDelta_ samples before (setReferenceLoadOffset).
            const double back = 2.0 * std::asin(std::clamp(h1s, -1.0, 1.0)) * loadDelta_;
            const double sinPsi = sinHere * std::cos(back) - cosHere * std::sin(back);
            const double cosPsi = cosHere * std::cos(back) + sinHere * std::sin(back);
            // The reference rate's state at the same phase, and its re-roll factor.
            const double r1 = referenceCoefficient(e1);
            const double r2 = referenceCoefficient(e2);
            const double hRs = 0.5 * r1;
            const double hRc = std::sqrt(std::max(1.0 - hRs * hRs, 0.0));
            const double sR = sinPsi;
            const double cR = cosPsi * hRc - sinPsi * hRs;
            const double qR1 = sR * sR + cR * cR + r1 * sR * cR;
            const double qR2 = sR * sR + cR * cR + r2 * sR * cR;
            if (!(qR1 > 1e-30) || !(qR2 > 1e-30))
                continue;
            // The reference state read under the new coefficient: amplitude AR2, phase psi2.
            const double hR2s = 0.5 * r2;
            const double hR2c = std::sqrt(std::max(1.0 - hR2s * hR2s, 1e-12));
            const double ampR2 = std::sqrt(qR2) / hR2c;
            const double sinRef2 = sR / ampR2;
            const double cosRef2 = (cR / ampR2 + sinRef2 * hR2s) / hR2c;
            // ... carried forward to this load's instant at the new frequency.
            const double h2s = 0.5 * e2;
            const double forward = 2.0 * std::asin(std::clamp(h2s, -1.0, 1.0)) * loadDelta_;
            const double sinPsi2 = sinRef2 * std::cos(forward) + cosRef2 * std::sin(forward);
            const double cosPsi2 = cosRef2 * std::cos(forward) - sinRef2 * std::sin(forward);
            // This rate's state at phase psi2, its amplitude A scaled by the reference rate's AR2.
            const double h2c = std::sqrt(std::max(1.0 - h2s * h2s, 1e-12));
            const double amp2 = amp * ampR2;
            sinState_[i] = static_cast<float>(amp2 * sinPsi2);
            cosState_[i] = static_cast<float>(amp2 * (cosPsi2 * h2c - sinPsi2 * h2s));
        }
    }

    /// Reference-rate seed (first frame, with the retune): the seed (sin phi, cos phi) is read as
    /// the reference rate's state under epsR, amplitude AR and phase psiR; this rate's state is
    /// rewritten to the phase psiR with the amplitude AR (the convention applyReferenceRateRetune
    /// keeps), so the partial starts at the reference rate's level.
    void applyReferenceRateSeed() noexcept {
        const auto n = static_cast<size_t>(activePartials_);
        for (size_t i = 0; i < n; ++i) {
            const double e = effectiveCoefficient(i);
            const double r = referenceCoefficient(e);
            const double sR = sinState_[i];
            const double cR = cosState_[i];
            const double qR = sR * sR + cR * cR + r * sR * cR;
            if (!(qR > 1e-30))
                continue;
            const double hRs = 0.5 * r;
            const double hRc = std::sqrt(std::max(1.0 - hRs * hRs, 1e-12));
            const double ampR = std::sqrt(qR) / hRc;
            const double sinPsi = sR / ampR;
            const double cosPsi = (cR / ampR + sinPsi * hRs) / hRc;
            const double hs = 0.5 * e;
            const double hc = std::sqrt(std::max(1.0 - hs * hs, 1e-12));
            sinState_[i] = static_cast<float>(ampR * sinPsi);
            cosState_[i] = static_cast<float>(ampR * (cosPsi * hc - sinPsi * hs));
        }
    }
    /// Profundum Phase 9 T029 (bit-identical): set by every writer of epsilon_, detuneMultiplier_,
    /// activePartials_ or continuityEps_; reconcileContinuity() returns at once while it is clear. A
    /// pass with no writer since the previous one finds every entry already at its target, so
    /// skipping it changes nothing.
    bool continuityDirty_ = true;
    /// Effective coefficient each state last ran at (opt-in). kContinuityUnset after reset() or a
    /// phase seed: the first render adopts the then-effective coefficient without a rewrite, so a
    /// note that never moves renders bit-identically to the default path.
    static constexpr float kContinuityUnset = -4.0f;
    std::array<float, kMaxPartials> continuityEps_{};

    /// Opt-in state rewrite (setContinuousFrequencyUpdates): called at the top of every
    /// stereo render so the rewrite sees the final effective coefficient.
    void reconcileContinuity() noexcept {
        if (!continuityDirty_)
            return;
        continuityDirty_ = false;
        const auto n = static_cast<size_t>(activePartials_);
        for (size_t i = 0; i < n; ++i) {
            const float detune = detuneRateMatch_ ? detuneMultiplier_[i] * detuneRateCorrection_[i]
                                                  : detuneMultiplier_[i];
            const float eps2 = std::clamp(epsilon_[i] * detune, -1.99f, 1.99f);
            const float eps1 = continuityEps_[i];
            if (eps1 == eps2)
                continue;
            if (eps1 == kContinuityUnset) {
                continuityEps_[i] = eps2;
                continue;
            }
            // Phase psi is kept exactly; the state amplitude follows the bank's convention
            // A = A0 / cos(w/2) (the seed is the unit circle and antiAliasGain_ carries cos(w/2)),
            // so the rendered amplitude is unchanged once the smoothed gain settles:
            //   r = cos(w1/2) / cos(w2/2),  s' = r s,  c' = c + s eps1/2 - r s eps2/2.
            const float s = sinState_[i];
            const float r = std::sqrt(1.0f - 0.25f * eps1 * eps1) / std::sqrt(1.0f - 0.25f * eps2 * eps2);
            cosState_[i] = cosState_[i] + s * (0.5f * eps1) - r * s * (0.5f * eps2);
            sinState_[i] = r * s;
            continuityEps_[i] = eps2;
        }
    }

    // --- Noise generator for bandwidth enhancement ---
    static constexpr uint32_t kNoiseSeed = 12345u; ///< noiseState_ of a fresh bank, restored by prepare()
    uint32_t noiseState_ = kNoiseSeed;    ///< LCG state for noise generation

    // Per-partial 4th-order Chebyshev Type I LP filter at 500 Hz (1 dB ripple).
    // 2 biquad stages with shared coefficients and per-partial state.
    static constexpr size_t kNoiseLpNumStages = 2;
    std::array<BiquadCoefficients, kNoiseLpNumStages> noiseLpCoeffs_{};
    std::array<std::array<float, kMaxPartials>, kNoiseLpNumStages> noiseLpZ1_{};
    std::array<std::array<float, kMaxPartials>, kNoiseLpNumStages> noiseLpZ2_{};
    /// Power-normalization gain applied to the filtered noise so E[noise^2]=0.5
    /// (energy-preserving Loris bandwidth term). Measured in prepare(). (WI-8)
    float noiseNormGain_ = 1.0f;
};

} // namespace Krate::DSP

#ifdef _MSC_VER
#pragma warning(pop)
#endif
