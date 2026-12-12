// ==============================================================================
// LiveAnalysisPipeline - Real-Time Analysis Pipeline for Sidechain Audio
// ==============================================================================
// Plugin-local DSP (not in shared library)
// Spec: specs/117-live-sidechain-mode/spec.md
// Covers: FR-003 (continuous analysis), FR-005/FR-006 (latency modes),
//         FR-008/FR-009 (real-time safety, audio thread execution)
//
// Orchestrates the full analysis chain for real-time sidechain audio:
// PreProcessingPipeline -> YinPitchDetector -> STFT -> PartialTracker ->
// MultiPitchDetector (when poly) -> MultiSourceSieve -> HarmonicModelBuilder
// -> SpectralCoringEstimator
//
// Polyphonic Analysis Upgrade:
// - Adaptive mono/poly mode switching based on YIN confidence
// - Multi-pitch detection via harmonic salience + iterative cancellation
// - Multi-source harmonic sieve for peak-to-F0 assignment
// - PolyphonicFrame output for multi-voice resynthesis
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (all buffers pre-allocated in prepare())
// - Principle III: Modern C++ (C++20)
// - Principle IX: Plugin-local (depends on shared DSP library components)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include "analysis_decimator.h"
#include "pre_processing_pipeline.h"
#include "dual_stft_config.h"
#include "plugin_ids.h"

#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/residual_types.h>
#include <krate/dsp/processors/yin_pitch_detector.h>
#include <krate/dsp/processors/partial_tracker.h>
#include <krate/dsp/processors/multi_pitch_detector.h>
#include <krate/dsp/processors/multi_source_sieve.h>
#include <krate/dsp/processors/spectral_coring_estimator.h>
#include <krate/dsp/processors/subharmonic_validator.h>
#include <krate/dsp/systems/harmonic_model_builder.h>
#include <krate/dsp/primitives/stft.h>
#include <krate/dsp/primitives/spectral_buffer.h>

#include <array>
#include <cstddef>
#include <vector>

namespace Innexus {

/// @brief Real-time analysis pipeline for sidechain audio with polyphonic support.
///
/// Composes existing DSP components (PreProcessingPipeline, YinPitchDetector,
/// STFT, PartialTracker, HarmonicModelBuilder, SpectralCoringEstimator) plus
/// new polyphonic components (MultiPitchDetector, MultiSourceSieve) into a
/// single pipeline that processes live audio into HarmonicFrame or
/// PolyphonicFrame data.
///
/// Supports three analysis modes:
/// - Mono: Always use YIN monophonic detection (current behavior)
/// - Poly: Always use multi-pitch detection
/// - Auto: Switch based on YIN confidence (default)
class LiveAnalysisPipeline {
public:
    /// YIN confidence threshold for auto mode switching
    static constexpr float kPolyConfidenceThreshold = 0.6f;

    /// Number of frames to crossfade when switching modes
    static constexpr int kModeSwitchCrossfadeFrames = 4;

    /// @brief Crossfade one frame toward another, matching partials by identity.
    ///
    /// Blends @p target toward itself from @p previous, with @p fadeNew giving
    /// the weight of the target frame (0 = entirely previous, 1 = entirely
    /// target).
    ///
    /// Partials are paired by harmonic identity, NOT by slot order (QS-1). Mono
    /// and polyphonic analysis order their partial arrays differently, so slot i
    /// of one frame is generally a different harmonic to slot i of the other;
    /// blending by index crossfades unrelated partials. Worse, slots between the
    /// two frames' partial counts used to receive a fading amplitude while
    /// keeping whatever frequency was stale in that slot, briefly resurrecting
    /// partials at meaningless frequencies.
    ///
    /// Partials present only in @p previous are appended so they fade out at
    /// their own frequency; partials only in @p target fade in from silence.
    ///
    /// Static and free of pipeline state so it can be tested directly.
    static void crossfadeFrames(Krate::DSP::HarmonicFrame& target,
                                const Krate::DSP::HarmonicFrame& previous,
                                float fadeNew) noexcept;

    LiveAnalysisPipeline() = default;
    ~LiveAnalysisPipeline() = default;

    // Non-copyable, non-movable (owns non-movable YinPitchDetector with pffft resources)
    LiveAnalysisPipeline(const LiveAnalysisPipeline&) = delete;
    LiveAnalysisPipeline& operator=(const LiveAnalysisPipeline&) = delete;
    LiveAnalysisPipeline(LiveAnalysisPipeline&&) = delete;
    LiveAnalysisPipeline& operator=(LiveAnalysisPipeline&&) = delete;

    /// Allocate all buffers and configure pipeline components.
    /// @param hostRate The host sample rate; the analysis runs at hostRate / decimationFactor()
    /// @param mode Latency mode determining window configuration
    void prepare(double hostRate, LatencyMode mode);

    /// Clear all pipeline state. Call when switching sources or on reset.
    void reset();

    /// Reconfigure for a different latency mode. Real-time safe: prepare() built
    /// both YIN detectors and the long STFT, so this only selects between them
    /// and resets the one it switches to (the state prepare() leaves).
    /// @param mode New latency mode
    void setLatencyMode(LatencyMode mode) noexcept;

    /// The latency mode the pipeline runs in (the last setLatencyMode / prepare).
    [[nodiscard]] LatencyMode getLatencyMode() const noexcept { return latencyMode_; }

    /// Enable or disable spectral coring residual computation.
    /// When disabled, coringEstimator_.estimateResidual() is skipped.
    /// ~10% CPU reduction when disabled.
    void setResidualEnabled(bool enabled) noexcept { residualEnabled_ = enabled; }

    /// Set the responsiveness parameter on the internal HarmonicModelBuilder.
    /// @param value Blend factor [0.0, 1.0] (0 = slow/stable, 1 = fast/responsive)
    void setResponsiveness(float value) noexcept {
        modelBuilder_.setResponsiveness(value);
    }

    /// Set the analysis mode (Mono/Poly/Auto).
    /// @param mode Analysis mode
    void setAnalysisMode(Krate::DSP::AnalysisMode mode) noexcept {
        analysisMode_ = mode;
    }

    /// Get the current analysis mode.
    [[nodiscard]] Krate::DSP::AnalysisMode getAnalysisMode() const noexcept {
        return analysisMode_;
    }

    /// Check whether the pipeline is currently running in polyphonic mode.
    /// In Auto mode, this depends on the latest YIN confidence.
    [[nodiscard]] bool isPolyphonicActive() const noexcept {
        return lastFrameWasPolyphonic_;
    }

    /// Feed mono sidechain audio samples into the pipeline.
    /// Internally accumulates and triggers analysis when enough data available.
    /// @param data Pointer to mono audio samples
    /// @param count Number of samples
    void pushSamples(const float* data, size_t count);

    /// HOST samples still to push before the pipeline can emit its next frame (never 0): the next analysis-hop
    /// boundary, hopSize minus the analysis samples pushed since the last one (prepare() / reset() start the grid),
    /// times the decimation factor D, less the host samples the decimator holds in its partial group (block-rate
    /// T5.33). The short STFT emits at fftSize pushed analysis samples, then every hopSize; a gated hop emits its
    /// gated frame at its end, the first hop's included (block-rate T4.2). A function of the samples pushed, never of
    /// the length of a push (block-rate T3.33: the processor cuts its render there, so a frame is loaded at the sample
    /// it is emitted).
    [[nodiscard]] std::size_t samplesToNextFrame() const noexcept
    {
        constexpr std::size_t hop = kShortWindowConfig.hopSize;
        static_assert(kShortWindowConfig.fftSize % hop == 0, "the first frame falls on the hop grid");
        return decimator_.factor() * (hop - samplesPushed_ % hop) - decimator_.heldSamples();
    }

    /// The rate the analysis runs at: the host rate / D (44.1 or 48 kHz for the six supported host rates).
    [[nodiscard]] double analysisSampleRate() const noexcept { return decimator_.analysisRate(); }

    /// The decimation factor D in front of the analysis: 1 at 44.1 / 48, 2 at 88.2 / 96, 4 at 176.4 / 192 kHz.
    [[nodiscard]] std::size_t decimationFactor() const noexcept { return decimator_.factor(); }

    /// The live frame period in host samples: the short hop x D.
    [[nodiscard]] std::size_t hopSizeInHostSamples() const noexcept
    {
        return kShortWindowConfig.hopSize * decimator_.factor();
    }

    /// Check if a new analysis frame is available since last consume.
    [[nodiscard]] bool hasNewFrame() const noexcept { return newFrameAvailable_; }

    /// Get the latest harmonic frame and clear the new-frame flag.
    /// In mono mode, this is the full monophonic frame.
    /// In poly mode, this returns the first (strongest) source's frame.
    [[nodiscard]] const Krate::DSP::HarmonicFrame& consumeFrame() noexcept
    {
        newFrameAvailable_ = false;
        return latestFrame_;
    }

    /// Get the latest polyphonic frame.
    /// Only meaningful when isPolyphonicActive() returns true.
    [[nodiscard]] const Krate::DSP::PolyphonicFrame& consumePolyphonicFrame() noexcept
    {
        return latestPolyFrame_;
    }

    /// Get the latest residual frame.
    [[nodiscard]] const Krate::DSP::ResidualFrame& consumeResidualFrame() noexcept
    {
        return latestResidualFrame_;
    }

    /// Check if pipeline is prepared and ready to accept samples.
    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }

private:
    /// Run the analysis chain: YIN, PartialTracker, ModelBuilder, Coring
    void runAnalysis();

    /// Run the polyphonic analysis path
    void runPolyphonicAnalysis(const Krate::DSP::F0Estimate& yinF0, float inputRms);

    /// Run the monophonic analysis path (original behavior)
    void runMonophonicAnalysis(const Krate::DSP::F0Estimate& f0, float inputRms);

    // =========================================================================
    // Pipeline components
    // =========================================================================
    AnalysisDecimator decimator_; ///< host rate -> analysis rate, in front of everything below (T5.33)
    PreProcessingPipeline preProcessing_;
    // Both YIN windows are prepared up front, so a Latency Mode change on the
    // audio thread allocates nothing; activeYin() picks the mode's detector.
    Krate::DSP::YinPitchDetector yinShort_{kShortWindowConfig.fftSize};      // Low Latency: 1024 window
    Krate::DSP::YinPitchDetector yinLong_{kHighPrecisionYinWindowSize};      // High Precision: 4096 window
    [[nodiscard]] Krate::DSP::YinPitchDetector& activeYin() noexcept {
        return longStftActive_ ? yinLong_ : yinShort_;
    }
    Krate::DSP::STFT shortStft_;
    Krate::DSP::STFT longStft_;
    Krate::DSP::SpectralBuffer shortSpectrum_;
    Krate::DSP::SpectralBuffer longSpectrum_;
    Krate::DSP::SubharmonicValidator subharmonicValidator_;
    Krate::DSP::PartialTracker tracker_;
    Krate::DSP::HarmonicModelBuilder modelBuilder_;
    Krate::DSP::SpectralCoringEstimator coringEstimator_;

    // Polyphonic analysis components
    Krate::DSP::MultiPitchDetector multiPitchDetector_;
    Krate::DSP::MultiSourceSieve multiSourceSieve_;

    // =========================================================================
    // YIN circular buffer
    // =========================================================================
    // Sized for the larger (High Precision) window; yinWindowSize_ is the part in use.
    std::vector<float> yinBuffer_;
    std::vector<float> yinContiguousBuffer_; // Pre-allocated buffer for unwrapping circular YIN data (FR-008)
    size_t yinWriteIndex_ = 0;
    size_t yinWindowSize_ = 0;
    bool yinBufferFilled_ = false;

    // =========================================================================
    // Pre-processing buffer (for in-place processing)
    // =========================================================================
    static constexpr size_t kMaxPreProcBlockSize = 8192;
    std::array<float, kMaxPreProcBlockSize> preProcBuffer_{};

    /// The analysis hop being staged (block-rate T4.2): its fill is samplesPushed_ % hopSize, so it restarts with
    /// the hop grid (prepare(), reset()); a full hop is gated, then fed to the STFTs and the YIN buffer.
    std::array<float, kShortWindowConfig.hopSize> hopStaging_{};

    // =========================================================================
    // Output state
    // =========================================================================
    Krate::DSP::HarmonicFrame latestFrame_{};
    Krate::DSP::PolyphonicFrame latestPolyFrame_{};
    Krate::DSP::ResidualFrame latestResidualFrame_{};
    bool newFrameAvailable_ = false;

    /// Analysis samples pushed into the short STFT since prepare() / reset(), kept below fftSize + hopSize (the hop
    /// grid only).
    std::size_t samplesPushed_ = 0;

    // =========================================================================
    // Configuration
    // =========================================================================
    LatencyMode latencyMode_ = LatencyMode::LowLatency;
    Krate::DSP::AnalysisMode analysisMode_ = Krate::DSP::AnalysisMode::Auto;
    bool residualEnabled_ = true;
    float sampleRate_ = 44100.0f;
    bool prepared_ = false;
    bool longStftActive_ = false;
    bool longSpectrumReady_ = false; ///< True when long STFT was analyzed this hop

    // =========================================================================
    // Mode switching state
    // =========================================================================
    bool lastFrameWasPolyphonic_ = false;
    /// The mode crossfade in time (T5.33): the weight of the new mode's frame, 0 at the switch, advanced by
    /// modeSwitchFadeStep_ per frame; the fade runs while it is below 1. The step is k / kModeSwitchCrossfadeFrames
    /// with k = (hop / analysis rate) / (hop / 44100): at k = 1 the weights are 0, 1/4, 2/4, 3/4 (exact in float),
    /// the four frames of the frame-counted fade.
    float modeSwitchFadeNew_ = 1.0f;
    float modeSwitchFadeStep_ = 1.0f / static_cast<float>(kModeSwitchCrossfadeFrames);
    Krate::DSP::HarmonicFrame previousModeFrame_{}; ///< Frame from the old mode for crossfading
};

} // namespace Innexus
