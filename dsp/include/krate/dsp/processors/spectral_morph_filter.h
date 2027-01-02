// ==============================================================================
// Layer 2: DSP Processor - Spectral Morph Filter
// ==============================================================================
// Morphs between two audio signals by interpolating their magnitude spectra
// while preserving phase from a selectable source.
//
// Features:
// - Dual-input spectral morphing (FR-002)
// - Single-input snapshot mode (FR-003)
// - Phase source selection: A, B, or Blend (FR-005)
// - Spectral shift via bin rotation (FR-007)
// - Spectral tilt with 1 kHz pivot (FR-008)
// - COLA-compliant overlap-add synthesis (FR-012)
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept process, allocation in prepare())
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 2 (depends on Layer 0-1 only)
// - Principle X: DSP Constraints (COLA windows, proper overlap)
// - Principle XII: Test-First Development
//
// Reference: specs/080-spectral-morph-filter/spec.md
// ==============================================================================

#pragma once

// Layer 0: Core
#include <krate/dsp/core/db_utils.h>  // detail::isFinite, fast-math-immune
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/window_functions.h>

// Layer 1: Primitives
#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/primitives/stft.h>
#include <krate/dsp/primitives/spectral_buffer.h>
#include <krate/dsp/primitives/smoother.h>

// Standard library
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>


namespace Krate::DSP {

// =============================================================================
// PhaseSource Enumeration
// =============================================================================

/// @brief Phase source selection for spectral morphing
/// @note FR-005: System MUST provide setPhaseSource() with these options
enum class PhaseSource : uint8_t {
    A,      ///< Use phase from source A exclusively
    B,      ///< Use phase from source B exclusively
    Blend   ///< Interpolate via complex vector lerp (real/imag interpolation)
};

// =============================================================================
// SpectralMorphFilter Class
// =============================================================================

/// @brief Spectral Morph Filter - Layer 2 Processor
/// @note Morphs between two audio signals by interpolating magnitude spectra
///       while preserving phase from a selectable source.
class SpectralMorphFilter {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    /// FR-001: Supported FFT sizes
    static constexpr std::size_t kMinFFTSize = 256;
    static constexpr std::size_t kMaxFFTSize = 4096;
    static constexpr std::size_t kDefaultFFTSize = 2048;

    /// FR-004: Morph amount range
    static constexpr float kMinMorphAmount = 0.0f;
    static constexpr float kMaxMorphAmount = 1.0f;

    /// FR-007: Spectral shift range (semitones)
    static constexpr float kMinSpectralShift = -24.0f;
    static constexpr float kMaxSpectralShift = +24.0f;

    /// FR-008: Spectral tilt range (dB/octave) and pivot
    static constexpr float kMinSpectralTilt = -12.0f;
    static constexpr float kMaxSpectralTilt = +12.0f;
    static constexpr float kTiltPivotHz = 1000.0f;

    /// Per-bin tilt gain clamp (dB). Prevents extreme attenuation/boost at
    /// bins far from the pivot (e.g. 43 Hz bin is 4.5 octaves below 1 kHz,
    /// unclamped +12 dB/oct tilt would yield -54 dB there).
    static constexpr float kMinTiltGainDb = -24.0f;
    static constexpr float kMaxTiltGainDb = +24.0f;

    /// FR-006: Snapshot averaging
    static constexpr std::size_t kDefaultSnapshotFrames = 4;

    /// Smoothing time constant (ms)
    static constexpr float kSmoothingTimeMs = 50.0f;

    /// Shortest time for the half turn between two sources in antiphase (ms)
    static constexpr float kHalfTurnMs = 100.0f;

    /// Sentinel value for invalid bin mapping (source beyond Nyquist)
    static constexpr std::size_t kInvalidBin = std::numeric_limits<std::size_t>::max();

    // =========================================================================
    // Lifecycle
    // =========================================================================

    SpectralMorphFilter() noexcept = default;
    ~SpectralMorphFilter() noexcept = default;

    // Non-copyable, movable
    SpectralMorphFilter(const SpectralMorphFilter&) = delete;
    SpectralMorphFilter& operator=(const SpectralMorphFilter&) = delete;
    SpectralMorphFilter(SpectralMorphFilter&&) noexcept = default;
    SpectralMorphFilter& operator=(SpectralMorphFilter&&) noexcept = default;

    /// @brief Prepare for processing
    /// @param sampleRate Sample rate in Hz
    /// @param fftSize FFT size (power of 2, 256-4096)
    /// @pre fftSize is power of 2 within [kMinFFTSize, kMaxFFTSize]
    /// @note NOT real-time safe (allocates memory)
    /// @note FR-014
    void prepare(double sampleRate, std::size_t fftSize = kDefaultFFTSize) noexcept {
        // Clamp FFT size to valid range
        fftSize = std::max(fftSize, kMinFFTSize);
        fftSize = std::min(fftSize, kMaxFFTSize);

        sampleRate_ = sampleRate;
        fftSize_ = fftSize;
        hopSize_ = fftSize / 2;  // 50% overlap for COLA with sqrt-Hann^2 = Hann

        // sqrt-Hann at analysis AND synthesis (the pair of SpectralDelay). A morphed or
        // shifted frame no longer tapers to zero at its ends; the synthesis window tapers
        // it, so the output does not step at every hop (J. O. Smith, "Spectral Audio Signal
        // Processing", Weighted Overlap Add). An unmodified frame still reconstructs.
        // Prepare STFT analyzers (FR-009: reuse existing STFT)
        stftA_.prepare(fftSize, hopSize_, WindowType::SqrtHann);
        stftB_.prepare(fftSize, hopSize_, WindowType::SqrtHann);

        // Prepare overlap-add synthesizer
        overlapAdd_.prepare(fftSize, hopSize_, WindowType::SqrtHann,
                            kDefaultKaiserBeta, /*applySynthesisWindow=*/true);

        // Prepare spectral buffers (FR-010: reuse existing SpectralBuffer)
        spectrumA_.prepare(fftSize);
        spectrumB_.prepare(fftSize);
        outputSpectrum_.prepare(fftSize);

        // Snapshot buffers
        snapshotSpectrum_.prepare(fftSize);
        snapshotAccumulator_.prepare(fftSize);

        // Temp buffers for spectral shift
        const std::size_t numBins = fftSize / 2 + 1;
        shiftedMagnitudes_.resize(numBins, 0.0f);
        shiftedPhases_.resize(numBins, 0.0f);

        // Pre-compute octave distances from tilt pivot (eliminates log2 from hot loop)
        octavesFromPivot_.resize(numBins, 0.0f);
        const float binFreqStep = static_cast<float>(sampleRate) / static_cast<float>(fftSize);
        for (std::size_t bin = 1; bin < numBins; ++bin) {
            const float binFreq = static_cast<float>(bin) * binFreqStep;
            octavesFromPivot_[bin] = std::log2(binFreq / kTiltPivotHz);
        }

        // Pre-compute spectral shift bin mapping
        recomputeShiftMapping(numBins);

        // Configure smoothers (FR-018: smooth parameter changes)
        // Note: Smoothers are called once per frame, not once per sample,
        // so we configure them with the frame rate (sampleRate / hopSize)
        const float frameRate = static_cast<float>(sampleRate) / static_cast<float>(hopSize_);
        morphSmoother_.configure(kSmoothingTimeMs, frameRate);
        morphSmoother_.snapTo(morphAmount_);
        tiltSmoother_.configure(kSmoothingTimeMs, frameRate);
        tiltSmoother_.snapTo(spectralTilt_);

        turnStep_ = kPi / std::max(1.0f, kHalfTurnMs * 0.001f * frameRate);
        resetPolarity();

        // Clear snapshot state
        hasSnapshot_ = false;
        captureRequested_ = false;
        snapshotFramesAccumulated_ = 0;

        // Single-sample processing buffer for process(float)
        singleSampleInputBuffer_.resize(fftSize * 2, 0.0f);
        singleSampleOutputBuffer_.resize(fftSize * 2, 0.0f);
        singleSampleWritePos_ = 0;
        singleSampleReadPos_ = 0;

        // Zero buffer for nullptr input handling (pre-allocated for real-time safety)
        zeroBuffer_.resize(fftSize * 4, 0.0f);

        // processBlock's output FIFO. It never holds more than 2 * hopSize
        // (see processBlock); 2 * fftSize keeps the mask a power of two.
        blockFifo_.assign(fftSize * 2, 0.0f);
        blockFifoMask_ = blockFifo_.size() - 1;
        hopScratch_.assign(hopSize_, 0.0f);
        resetBlockFifo();

        prepared_ = true;
    }

    /// @brief Reset all internal state buffers
    /// @note Real-time safe
    /// @note FR-013
    void reset() noexcept {
        if (!prepared_) return;

        stftA_.reset();
        stftB_.reset();
        overlapAdd_.reset();

        spectrumA_.reset();
        spectrumB_.reset();
        outputSpectrum_.reset();

        snapshotAccumulator_.reset();
        snapshotFramesAccumulated_ = 0;
        captureRequested_ = false;
        // Note: hasSnapshot_ and snapshotSpectrum_ preserved intentionally

        resetPolarity();

        morphSmoother_.reset();
        morphSmoother_.snapTo(morphAmount_);
        tiltSmoother_.reset();
        tiltSmoother_.snapTo(spectralTilt_);

        std::fill(singleSampleInputBuffer_.begin(), singleSampleInputBuffer_.end(), 0.0f);
        std::fill(singleSampleOutputBuffer_.begin(), singleSampleOutputBuffer_.end(), 0.0f);
        singleSampleWritePos_ = 0;
        singleSampleReadPos_ = 0;

        resetBlockFifo();
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// @brief Process stereo block with dual inputs (cross-synthesis)
    /// @param inputA First input source buffer (nullptr treated as zeros)
    /// @param inputB Second input source buffer (nullptr treated as zeros)
    /// @param output Output buffer (must be at least numSamples)
    /// @param numSamples Number of samples to process
    /// @pre prepare() has been called
    /// @note Real-time safe, noexcept
    /// @note FR-002, FR-016
    /// @note The output is the morphed stream delayed by exactly
    ///       getLatencySamples(), whatever the block size: every frame's hop goes
    ///       into an output FIFO and each call pops exactly numSamples from it.
    ///       Pulling straight into the caller's block played silence whenever a
    ///       block ended without completing a frame (7 blocks in 8 at 64-sample
    ///       blocks) and left part of a hop in the OverlapAdd, which then added the
    ///       next frame at the wrong overlap offset.
    void processBlock(const float* inputA, const float* inputB,
                      float* output, std::size_t numSamples) noexcept {
        if (!prepared_) {
            // Zero output if not prepared
            if (output != nullptr) {
                std::fill(output, output + numSamples, 0.0f);
            }
            return;
        }

        // Process samples in chunks of at most one hop: the FIFO then holds at
        // most 2 * hopSize (one hop owed to the chunk plus one hop of lead), and
        // a nullptr input never needs more of the zero buffer than one hop.
        std::size_t processed = 0;
        while (processed < numSamples) {
            const std::size_t chunkSize = std::min(numSamples - processed, hopSize_);

            // Get pointers for this chunk
            const float* chunkA = (inputA != nullptr) ? inputA + processed : zeroBuffer_.data();
            const float* chunkB = (inputB != nullptr) ? inputB + processed : zeroBuffer_.data();

            // Check for NaN/Inf in inputs (FR-015)
            bool hasInvalidInput = false;
            for (std::size_t i = 0; i < chunkSize; ++i) {
                if (!detail::isFinite(chunkA[i]) || !detail::isFinite(chunkB[i])) {
                    hasInvalidInput = true;
                    break;
                }
            }

            if (hasInvalidInput) {
                // Reset state and output silence for remaining samples
                reset();
                if (output != nullptr) {
                    std::fill(output + processed, output + numSamples, 0.0f);
                }
                return;
            }

            // Push samples into STFT analyzers
            stftA_.pushSamples(chunkA, chunkSize);
            stftB_.pushSamples(chunkB, chunkSize);

            // Process spectral frames when ready
            while (stftA_.canAnalyze() && stftB_.canAnalyze()) {
                // Analyze both inputs
                stftA_.analyze(spectrumA_);
                stftB_.analyze(spectrumB_);

                // Process the spectral frame
                processSpectralFrame();

                // Synthesize output, then pull EXACTLY one hop: OverlapAdd adds
                // each frame at its read position, so the next frame lands one
                // hop later only if this one's whole hop was taken.
                overlapAdd_.synthesize(outputSpectrum_);
                overlapAdd_.pullSamples(hopScratch_.data(), hopSize_);
                for (std::size_t i = 0; i < hopSize_; ++i) {
                    blockFifo_[(blockFifoWrite_ + i) & blockFifoMask_] = hopScratch_[i];
                }
                blockFifoWrite_ = (blockFifoWrite_ + hopSize_) & blockFifoMask_;
                blockFifoCount_ += hopSize_;
            }

            popBlockFifo(output != nullptr ? output + processed : nullptr, chunkSize);
            processed += chunkSize;
        }
    }

    /// @brief Process single sample (snapshot morphing mode)
    /// @param input Input sample
    /// @return Processed output sample
    /// @pre prepare() has been called
    /// @note Real-time safe, noexcept
    /// @note If no snapshot captured, returns input unchanged (passthrough)
    /// @note FR-003, FR-017
    [[nodiscard]] float process(float input) noexcept {
        if (!prepared_) {
            return 0.0f;
        }

        // Check for NaN/Inf
        if (!detail::isFinite(input)) {
            reset();
            return 0.0f;
        }

        // Push sample to input buffer
        singleSampleInputBuffer_[singleSampleWritePos_] = input;
        singleSampleWritePos_ = (singleSampleWritePos_ + 1) % singleSampleInputBuffer_.size();

        // Push to STFT A for analysis
        stftA_.pushSamples(&input, 1);

        // Check if we can analyze
        if (stftA_.canAnalyze()) {
            stftA_.analyze(spectrumA_);

            // Handle snapshot capture
            if (captureRequested_) {
                accumulateSnapshotFrame(spectrumA_);
            }

            // Process frame
            if (hasSnapshot_) {
                // Morph between live input and snapshot
                processSpectralFrameWithSnapshot();
            } else {
                // No snapshot - passthrough (copy spectrum A to output)
                copySpectrum(spectrumA_, outputSpectrum_);
            }

            overlapAdd_.synthesize(outputSpectrum_);
        }

        // Pull output sample if available
        if (overlapAdd_.samplesAvailable() > 0) {
            float result = 0.0f;
            overlapAdd_.pullSamples(&result, 1);
            return result;
        }

        return 0.0f;
    }

    // =========================================================================
    // Snapshot
    // =========================================================================

    /// @brief Capture spectral snapshot from current input
    /// @note Averages NEXT N frames for smoother spectral fingerprint
    /// @note Replaces any existing snapshot
    /// @note FR-006
    void captureSnapshot() noexcept {
        if (!prepared_) return;

        // Reset accumulator
        snapshotAccumulator_.reset();
        snapshotFramesAccumulated_ = 0;
        captureRequested_ = true;
        hasSnapshot_ = false;  // Clear existing until new capture completes
    }

    /// @brief Set number of frames to average for snapshot
    /// @param frames Number of frames (typically 2-8)
    /// @note FR-006: Default 4 frames
    void setSnapshotFrameCount(std::size_t frames) noexcept {
        frames = std::max<size_t>(frames, 1);
        frames = std::min<size_t>(frames, 16);
        snapshotFrameCount_ = frames;
    }

    // =========================================================================
    // Parameters
    // =========================================================================

    /// @brief Set morph amount between sources
    /// @param amount 0.0 = source A only, 1.0 = source B only
    /// @note Smoothed internally to prevent clicks (FR-018)
    /// @note FR-004
    void setMorphAmount(float amount) noexcept {
        morphAmount_ = std::clamp(amount, kMinMorphAmount, kMaxMorphAmount);
        morphSmoother_.setTarget(morphAmount_);
    }

    /// @brief Set phase source for output
    /// @param source Phase source selection (A, B, or Blend)
    /// @note Blend uses complex vector interpolation
    /// @note FR-005
    void setPhaseSource(PhaseSource source) noexcept {
        phaseSource_ = source;
    }

    /// @brief Tell the filter that a source of processBlock() plays another waveform from
    ///        the next sample on
    /// @note PhaseSource::Blend then looks again whether the sources are in antiphase, in
    ///       every frame up to the first that holds only the new waveform (at 50 % overlap
    ///       the third). Nothing else may change that decision within a note: the phases of
    ///       detuned sources drift past each other all the time.
    /// @note Real-time safe
    void sourceWaveformChanged() noexcept { polarityFramesLeft_ = 3; }

    /// @brief Set spectral pitch shift
    /// @param semitones Shift amount (-24 to +24 semitones)
    /// @note Uses nearest-neighbor bin rounding
    /// @note Bins beyond Nyquist are zeroed
    /// @note FR-007
    void setSpectralShift(float semitones) noexcept {
        const float clamped = std::clamp(semitones, kMinSpectralShift, kMaxSpectralShift);
        if (clamped != spectralShift_) {
            spectralShift_ = clamped;
            if (prepared_) {
                recomputeShiftMapping(fftSize_ / 2 + 1);
            }
        }
    }

    /// @brief Set spectral tilt (brightness control)
    /// @param dBPerOctave Tilt amount (-12 to +12 dB/octave)
    /// @note Pivot point at 1 kHz
    /// @note Smoothed internally to prevent clicks (FR-018)
    /// @note FR-008
    void setSpectralTilt(float dBPerOctave) noexcept {
        spectralTilt_ = std::clamp(dBPerOctave, kMinSpectralTilt, kMaxSpectralTilt);
        tiltSmoother_.setTarget(spectralTilt_);
    }

    // =========================================================================
    // Query
    // =========================================================================

    /// @brief Get processing latency in samples
    /// @return Latency equal to FFT size
    /// @note FR-020
    [[nodiscard]] std::size_t getLatencySamples() const noexcept {
        return fftSize_;
    }

    /// @brief Get current FFT size
    [[nodiscard]] std::size_t getFftSize() const noexcept {
        return fftSize_;
    }

    /// @brief Get current morph amount
    [[nodiscard]] float getMorphAmount() const noexcept {
        return morphAmount_;
    }

    /// @brief Get current phase source
    [[nodiscard]] PhaseSource getPhaseSource() const noexcept {
        return phaseSource_;
    }

    /// @brief Get current spectral shift
    [[nodiscard]] float getSpectralShift() const noexcept {
        return spectralShift_;
    }

    /// @brief Get current spectral tilt
    [[nodiscard]] float getSpectralTilt() const noexcept {
        return spectralTilt_;
    }

    /// @brief Check if snapshot has been captured
    [[nodiscard]] bool hasSnapshot() const noexcept {
        return hasSnapshot_;
    }

    /// @brief Check if processor is prepared
    [[nodiscard]] bool isPrepared() const noexcept {
        return prepared_;
    }

private:
    // =========================================================================
    // Internal Processing Methods
    // =========================================================================

    /// @brief Empty processBlock's output FIFO and re-arm the latency warm-up.
    void resetBlockFifo() noexcept {
        std::fill(blockFifo_.begin(), blockFifo_.end(), 0.0f);
        blockFifoRead_ = 0;
        blockFifoWrite_ = 0;
        blockFifoCount_ = 0;
        warmupRemaining_ = fftSize_;
    }

    /// @brief Pop numSamples from processBlock's output FIFO (nullptr discards).
    ///
    /// The first fftSize samples after a reset are silence, so input sample n
    /// leaves at output sample n + fftSize for every partition: the frame holding
    /// input n completes by input count fftSize + floor(n / hop) * hop <= n + fftSize,
    /// so its hop is in the FIFO before output n + fftSize is popped. The empty
    /// branch is therefore unreachable; it degrades to silence, not stale data.
    void popBlockFifo(float* output, std::size_t numSamples) noexcept {
        for (std::size_t i = 0; i < numSamples; ++i) {
            float sample = 0.0f;
            if (warmupRemaining_ > 0) {
                --warmupRemaining_;
            } else if (blockFifoCount_ > 0) {
                sample = blockFifo_[blockFifoRead_];
                blockFifoRead_ = (blockFifoRead_ + 1) & blockFifoMask_;
                --blockFifoCount_;
            }
            if (output != nullptr) output[i] = sample;
        }
    }

    /// @brief Process a single spectral frame (dual-input mode)
    void processSpectralFrame() noexcept {
        // Get smoothed parameters
        const float morph = morphSmoother_.process();
        const float tilt = tiltSmoother_.process();

        if (phaseSource_ == PhaseSource::Blend) alignPolarity(morph);

        // Step 1: Magnitude interpolation (FR-004)
        applyMagnitudeInterpolation(spectrumA_, spectrumB_, outputSpectrum_, morph);

        // Step 2: Phase selection (FR-005)
        applyPhaseSelection(spectrumA_, spectrumB_, outputSpectrum_, morph, phaseSource_);

        // Step 3: Spectral shift (FR-007)
        if (std::abs(spectralShift_) > 0.001f) {
            applySpectralShift(outputSpectrum_, spectralShift_);
        }

        // Step 4: Spectral tilt (FR-008)
        if (std::abs(tilt) > 0.001f) {
            applySpectralTilt(outputSpectrum_, tilt);
        }
    }

    /// @brief Process a single spectral frame (snapshot mode)
    void processSpectralFrameWithSnapshot() noexcept {
        const float morph = morphSmoother_.process();
        const float tilt = tiltSmoother_.process();

        // Morph between live spectrum (A) and snapshot
        applyMagnitudeInterpolation(spectrumA_, snapshotSpectrum_, outputSpectrum_, morph);

        // Phase from live input (A) by default in snapshot mode
        applyPhaseSelection(spectrumA_, snapshotSpectrum_, outputSpectrum_, morph, phaseSource_);

        // Apply spectral effects
        if (std::abs(spectralShift_) > 0.001f) {
            applySpectralShift(outputSpectrum_, spectralShift_);
        }

        if (std::abs(tilt) > 0.001f) {
            applySpectralTilt(outputSpectrum_, tilt);
        }
    }

    /// @brief Accumulate a frame for snapshot averaging
    void accumulateSnapshotFrame(const SpectralBuffer& spectrum) noexcept {
        const std::size_t numBins = spectrum.numBins();

        // Accumulate magnitudes
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float currentMag = snapshotAccumulator_.getMagnitude(bin);
            const float newMag = spectrum.getMagnitude(bin);
            snapshotAccumulator_.setMagnitude(bin, currentMag + newMag);
        }

        // Store phase from last frame
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            snapshotAccumulator_.setPhase(bin, spectrum.getPhase(bin));
        }

        ++snapshotFramesAccumulated_;

        // Check if capture complete
        if (snapshotFramesAccumulated_ >= snapshotFrameCount_) {
            finalizeSnapshot();
        }
    }

    /// @brief Finalize snapshot by averaging accumulated frames
    void finalizeSnapshot() noexcept {
        const std::size_t numBins = snapshotAccumulator_.numBins();
        const float invFrames = 1.0f / static_cast<float>(snapshotFrameCount_);

        // Average magnitudes and copy phase
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float avgMag = snapshotAccumulator_.getMagnitude(bin) * invFrames;
            const float phase = snapshotAccumulator_.getPhase(bin);
            snapshotSpectrum_.setMagnitude(bin, avgMag);
            snapshotSpectrum_.setPhase(bin, phase);
        }

        hasSnapshot_ = true;
        captureRequested_ = false;
    }

    /// @brief Forget the polarity of the sources: the next frame in which both sound settles it
    void resetPolarity() noexcept {
        polarityFramesLeft_ = 1;
        antiphase_ = false;
        turn_ = 0.0;
    }

    /// @brief How far the output is turned at a morph amount when the sources are in antiphase
    ///
    /// Not at all up to the middle, so that the output keeps source A's polarity and
    /// waveform there, then up to half a turn at source B, which so keeps its own polarity.
    [[nodiscard]] static float turnAt(float morph) noexcept {
        return kPi * std::clamp(2.0f * morph - 1.0f, 0.0f, 1.0f);
    }

    /// @brief Blend: morph two sources in antiphase without passing through silence
    ///
    /// A saw and a square at the same pitch have opposite signs. Their blend passes through
    /// zero on the way from one to the other, where its phase flips from one frame to the
    /// next: the two frames cancel where they overlap, a dropout in the middle of a morph.
    /// So source B is blended with its sign turned over, and the half turn that is then
    /// missing at B's end is made gradually, as a phase rotation of both sources.
    void alignPolarity(float morph) noexcept {
        const std::size_t numBins = spectrumB_.numBins();
        if (polarityFramesLeft_ > 0) {
            const Complex* const a = std::as_const(spectrumA_).data();
            const Complex* const b = std::as_const(spectrumB_).data();
            double dot = 0.0;
            double energyA = 0.0;
            double energyB = 0.0;
            for (std::size_t bin = 0; bin < numBins; ++bin) {
                dot += static_cast<double>(a[bin].real * b[bin].real + a[bin].imag * b[bin].imag);
                energyA += static_cast<double>(a[bin].real * a[bin].real + a[bin].imag * a[bin].imag);
                energyB += static_cast<double>(b[bin].real * b[bin].real + b[bin].imag * b[bin].imag);
            }
            constexpr double kSilence = 1e-6;
            if (energyA > kSilence && energyB > kSilence) {
                --polarityFramesLeft_;
                const bool antiphase = dot < -0.5 * std::sqrt(energyA * energyB);
                // At once to its place, so that either end goes on playing its own source
                if (antiphase != antiphase_) turn_ = antiphase ? turnAt(morph) : 0.0;
                antiphase_ = antiphase;
            }
        }
        if (!antiphase_) return;

        // A jump of the morph is spread over several frames: a large turn between two
        // frames would cancel them as the flip does.
        turn_ += std::clamp(static_cast<double>(turnAt(morph)) - turn_, -turnStep_, turnStep_);
        const auto cosTurn = static_cast<float>(std::cos(turn_));
        const auto sinTurn = static_cast<float>(std::sin(turn_));
        Complex* const a = spectrumA_.data();
        Complex* const b = spectrumB_.data();
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            a[bin] = {.real = a[bin].real * cosTurn - a[bin].imag * sinTurn,
                      .imag = a[bin].real * sinTurn + a[bin].imag * cosTurn};
            b[bin] = {.real = b[bin].imag * sinTurn - b[bin].real * cosTurn,
                      .imag = -b[bin].real * sinTurn - b[bin].imag * cosTurn};
        }
    }

    /// @brief Apply magnitude interpolation between two spectra
    static void applyMagnitudeInterpolation(
        const SpectralBuffer& specA,
        const SpectralBuffer& specB,
        SpectralBuffer& output,
        float morphAmount
    ) noexcept {
        const std::size_t numBins = output.numBins();
        const float invMorph = 1.0f - morphAmount;

        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float magA = specA.getMagnitude(bin);
            const float magB = specB.getMagnitude(bin);
            const float blendedMag = magA * invMorph + magB * morphAmount;
            output.setMagnitude(bin, blendedMag);
        }
    }

    /// @brief Apply phase selection
    static void applyPhaseSelection(
        const SpectralBuffer& specA,
        const SpectralBuffer& specB,
        SpectralBuffer& output,
        float morphAmount,
        PhaseSource source
    ) noexcept {
        const std::size_t numBins = output.numBins();

        switch (source) {
            case PhaseSource::A:
                // Use phase from source A exclusively
                for (std::size_t bin = 0; bin < numBins; ++bin) {
                    output.setPhase(bin, specA.getPhase(bin));
                }
                break;

            case PhaseSource::B:
                // Use phase from source B exclusively
                for (std::size_t bin = 0; bin < numBins; ++bin) {
                    output.setPhase(bin, specB.getPhase(bin));
                }
                break;

            case PhaseSource::Blend:
                // Complex vector interpolation (FR-005)
                // Interpolate real and imaginary components separately
                {
                    const float invMorph = 1.0f - morphAmount;
                    for (std::size_t bin = 0; bin < numBins; ++bin) {
                        // Get complex values from both sources
                        const float realA = specA.getReal(bin);
                        const float imagA = specA.getImag(bin);
                        const float realB = specB.getReal(bin);
                        const float imagB = specB.getImag(bin);

                        // Interpolate complex values
                        const float blendedReal = realA * invMorph + realB * morphAmount;
                        const float blendedImag = imagA * invMorph + imagB * morphAmount;

                        // Extract phase from blended complex
                        const float blendedPhase = std::atan2(blendedImag, blendedReal);

                        // Set phase (magnitude already set)
                        output.setPhase(bin, blendedPhase);
                    }
                }
                break;
        }
    }

    /// @brief Apply spectral shift via bin rotation
    /// @note Uses pre-computed bin mapping from setSpectralShift() to avoid
    ///       division and rounding in the hot loop.
    void applySpectralShift(SpectralBuffer& spectrum, [[maybe_unused]] float semitones) noexcept {
        const std::size_t numBins = spectrum.numBins();

        // Clear temp buffers
        std::fill(shiftedMagnitudes_.begin(), shiftedMagnitudes_.end(), 0.0f);
        std::fill(shiftedPhases_.begin(), shiftedPhases_.end(), 0.0f);

        // Use pre-computed bin mapping (recomputed in setSpectralShift)
        for (std::size_t outBin = 0; outBin < numBins; ++outBin) {
            const std::size_t srcBin = shiftBinMapping_[outBin];

            // kInvalidBin sentinel means source bin was beyond Nyquist
            if (srcBin != kInvalidBin && srcBin < numBins) {
                shiftedMagnitudes_[outBin] = spectrum.getMagnitude(srcBin);
                shiftedPhases_[outBin] = spectrum.getPhase(srcBin);
            }
            // else: bin stays at zero (beyond Nyquist)
        }

        // Copy back to spectrum
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            spectrum.setMagnitude(bin, shiftedMagnitudes_[bin]);
            spectrum.setPhase(bin, shiftedPhases_[bin]);
        }
    }

    /// @brief Apply spectral tilt with 1 kHz pivot
    /// @note Uses pre-computed octave distances from prepare() to avoid
    ///       log2() in the hot loop. Only pow() remains per bin.
    /// @note Per-bin gain is clamped to ±24 dB to prevent extreme
    ///       attenuation (inaudible fundamentals) and boost (clipping artifacts)
    ///       at bins far from the pivot frequency.
    void applySpectralTilt(SpectralBuffer& spectrum, float dBPerOctave) noexcept {
        const std::size_t numBins = spectrum.numBins();

        for (std::size_t bin = 1; bin < numBins; ++bin) {  // Skip DC bin
            // octavesFromPivot_[bin] was pre-computed in prepare()
            const float gainDb = std::clamp(dBPerOctave * octavesFromPivot_[bin],
                                            kMinTiltGainDb, kMaxTiltGainDb);
            const float gainLinear = std::pow(10.0f, gainDb / 20.0f);

            const float currentMag = spectrum.getMagnitude(bin);
            spectrum.setMagnitude(bin, currentMag * gainLinear);
        }
    }

    /// @brief Recompute the bin mapping table for spectral shift
    /// @note Called from setSpectralShift() and prepare()
    void recomputeShiftMapping(std::size_t numBins) noexcept {
        // prepare() already sized shiftBinMapping_ through its own recomputeShiftMapping(numBins) call.
        // rt-alloc-ok: same size as prepare() set; the audio-thread callers pass the same fftSize_ / 2 + 1
        shiftBinMapping_.resize(numBins);

        if (std::abs(spectralShift_) <= 0.001f) {
            // Identity mapping when shift is effectively zero
            for (std::size_t bin = 0; bin < numBins; ++bin) {
                shiftBinMapping_[bin] = bin;
            }
            return;
        }

        const float ratio = std::pow(2.0f, spectralShift_ / 12.0f);

        for (std::size_t outBin = 0; outBin < numBins; ++outBin) {
            const float srcBinFloat = static_cast<float>(outBin) / ratio;
            const auto srcBin = static_cast<std::size_t>(std::round(srcBinFloat));
            shiftBinMapping_[outBin] = (srcBin < numBins) ? srcBin : kInvalidBin;
        }
    }

    /// @brief Copy spectrum from source to destination
    static void copySpectrum(const SpectralBuffer& src, SpectralBuffer& dst) noexcept {
        const std::size_t numBins = src.numBins();
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float real = src.getReal(bin);
            const float imag = src.getImag(bin);
            dst.setCartesian(bin, real, imag);
        }
    }

    // =========================================================================
    // State
    // =========================================================================

    // Configuration
    double sampleRate_ = 44100.0;
    std::size_t fftSize_ = kDefaultFFTSize;
    std::size_t hopSize_ = kDefaultFFTSize / 2;
    bool prepared_ = false;

    // STFT components
    STFT stftA_;
    STFT stftB_;
    OverlapAdd overlapAdd_;

    // Spectral buffers
    SpectralBuffer spectrumA_;
    SpectralBuffer spectrumB_;
    SpectralBuffer outputSpectrum_;

    // Snapshot state
    SpectralBuffer snapshotSpectrum_;
    SpectralBuffer snapshotAccumulator_;
    std::size_t snapshotFrameCount_ = kDefaultSnapshotFrames;
    std::size_t snapshotFramesAccumulated_ = 0;
    bool hasSnapshot_ = false;
    bool captureRequested_ = false;

    // Parameters
    float morphAmount_ = 0.0f;
    float spectralShift_ = 0.0f;
    float spectralTilt_ = 0.0f;
    PhaseSource phaseSource_ = PhaseSource::A;

    // Parameter smoothing
    OnePoleSmoother morphSmoother_;
    OnePoleSmoother tiltSmoother_;

    // alignPolarity()
    int polarityFramesLeft_ = 1;  ///< frames that still decide whether the sources are in antiphase
    bool antiphase_ = false;
    double turn_ = 0.0;           ///< rotation of both sources in radians, 0 to pi
    double turnStep_ = kPi;       ///< largest change of turn_ per frame

    // Temp buffers for spectral shift
    std::vector<float> shiftedMagnitudes_;
    std::vector<float> shiftedPhases_;

    // Pre-computed lookup tables (populated in prepare/setSpectralShift)
    std::vector<float> octavesFromPivot_;       // Tilt: octave distance per bin
    std::vector<std::size_t> shiftBinMapping_;  // Shift: source bin per output bin

    // Single-sample processing buffers
    std::vector<float> singleSampleInputBuffer_;
    std::vector<float> singleSampleOutputBuffer_;
    std::size_t singleSampleWritePos_ = 0;
    std::size_t singleSampleReadPos_ = 0;

    // Zero buffer for nullptr input handling (pre-allocated)
    std::vector<float> zeroBuffer_;

    // processBlock output FIFO (fixed latency of fftSize for any block size)
    std::vector<float> blockFifo_;
    std::vector<float> hopScratch_;
    std::size_t blockFifoMask_ = 0;
    std::size_t blockFifoRead_ = 0;
    std::size_t blockFifoWrite_ = 0;
    std::size_t blockFifoCount_ = 0;
    std::size_t warmupRemaining_ = 0;
};

} // namespace Krate::DSP

