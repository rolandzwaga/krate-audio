// ==============================================================================
// Layer 4: User Feature - SpectralDelay
// ==============================================================================
// Applies delay to individual frequency bands using STFT analysis/resynthesis.
// Creates ethereal, frequency-dependent echo effects where different frequency
// bands can have different delay times.
//
// Composes:
// - STFT, OverlapAdd (Layer 1): Spectral analysis/resynthesis
// - SpectralBuffer (Layer 1): Spectrum storage
// - DelayLine (Layer 1): Per-bin delay lines
// - OnePoleSmoother (Layer 1): Parameter smoothing
//
// Feature: 033-spectral-delay
// Layer: 4 (User Feature)
// Reference: specs/033-spectral-delay/spec.md
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 4 (composes only from Layer 0-3)
// - Principle X: DSP Constraints (parameter smoothing, click-free)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/core/random.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/spectral_buffer.h>
#include <krate/dsp/primitives/stft.h>
#include <krate/dsp/systems/delay_engine.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>


namespace Krate::DSP {

// =============================================================================
// SpreadDirection - Delay time distribution modes
// =============================================================================

/// @brief Spread direction modes for delay time distribution across frequency bins
enum class SpreadDirection : std::uint8_t {
    LowToHigh,  ///< Higher bins get longer delays (rising effect)
    HighToLow,  ///< Lower bins get longer delays (falling effect)
    CenterOut,  ///< Edge bins get longer delays, center is base delay
    EdgesIn,    ///< Center bins get longer delays, the edges arrive first (closing in)
    Cross       ///< Left channel Low > High, right channel High > Low
};

/// Number of SpreadDirection values (plugins size their menus from it)
inline constexpr int kNumSpreadDirections = 5;

namespace detail {

/// Third-octave bands between 20 Hz and 20 kHz (Scatter / Random spread curves)
inline constexpr std::size_t kSpreadScatterBands = 30;

/// Scatter curve: the evenly spaced positions k / 29, shuffled once (Fisher-Yates
/// with a fixed seed), so every band gets its own delay and none clump together
[[nodiscard]] constexpr std::array<float, kSpreadScatterBands> makeSpreadScatterTable() noexcept {
    std::array<float, kSpreadScatterBands> table{};
    for (std::size_t i = 0; i < kSpreadScatterBands; ++i) {
        table[i] = static_cast<float>(i) / static_cast<float>(kSpreadScatterBands - 1);
    }
    Xorshift32 rng{0x5CA77E2Eu};
    for (std::size_t i = kSpreadScatterBands - 1; i > 0; --i) {
        const std::size_t j = rng.next() % (i + 1);
        const float t = table[i];
        table[i] = table[j];
        table[j] = t;
    }
    return table;
}

inline constexpr std::array<float, kSpreadScatterBands> kSpreadScatterTable =
    makeSpreadScatterTable();

}  // namespace detail

/// @brief Spread curve modes for delay time distribution scaling
/// All lay the spread over octaves (20 Hz to 20 kHz); see calculateBinDelayMs
enum class SpreadCurve : std::uint8_t {
    Linear,       ///< Equal share of the spread per octave
    Logarithmic,  ///< Low octaves get most of the spread (ln(1 + 9p) / ln(10))
    Exponential,  ///< High octaves get most of the spread ((10^p - 1) / 9)
    Steps,        ///< 8 bands of 1.25 octaves, band k at k / 7 of the spread
    Scatter,      ///< 30 third-octave bands in a fixed shuffled order
    Random        ///< 30 third-octave bands gliding to new random delays every 2 x spread
};

/// Number of SpreadCurve values (plugins size their menus from it)
inline constexpr int kNumSpreadCurves = 6;

// =============================================================================
// SpectralDelay - Layer 4 User Feature
// =============================================================================

/// @brief Spectral delay effect using per-bin delay lines
///
/// Applies independent delay times to each frequency bin, creating unique
/// frequency-dependent echo effects. Features include:
/// - Configurable FFT size (512-4096)
/// - Per-bin delay with spread control
/// - Spectral freeze mode
/// - Frequency-dependent feedback with tilt
/// - Spectral diffusion/blur
///
/// Two sizes (block-rate audit T5.2, design 2.16): the CONFIGURED size (setFFTSize, 512-4096) means
/// the frame at the 44.1 kHz voicing reference; the ACTIVE size (getFFTSize) is
/// rateScaledPow2(configured, sampleRate), so frame, hop and bin width keep their 44.1 kHz values in
/// ms and Hz at every rate. The first echo keeps the 44.1 kHz lateness in ms (the configured size at 44.1 kHz,
/// ruling R14 c) at every rate.
///
/// @note Latency is the wet FIFO's pre-fill + hop samples (getLatencySamples()) at any buffer size
class SpectralDelay {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr std::size_t kMinFFTSize = 512;             ///< configured
    static constexpr std::size_t kMaxConfiguredFFTSize = 4096;  ///< configured
    /// Active storage bound: rateScaledPow2(kMaxConfiguredFFTSize, 192 kHz)
    static constexpr std::size_t kMaxFFTSize = 16384;
    static constexpr std::size_t kDefaultFFTSize = 1024;

    static constexpr float kMinDelayMs = 0.0f;
    static constexpr float kMaxDelayMs = 2000.0f;  ///< Default maximum (prepare()'s maxDelayMs)
    static constexpr float kDefaultDelayMs = 250.0f;

    static constexpr float kMinSpreadMs = 0.0f;
    static constexpr float kMaxSpreadMs = 2000.0f;

    static constexpr float kMinFeedback = 0.0f;
    static constexpr float kMaxFeedback = 1.2f;  // Allow slight overdrive
    /// Soft-limit scale of the fed-back frame's RMS (time-domain units), the RMS
    /// of a full-scale sine: the loop settles near 0.66x this at kMaxFeedback.
    static constexpr float kFeedbackLimitRms = 0.70710678f;

    static constexpr float kMinTilt = -1.0f;
    static constexpr float kMaxTilt = 1.0f;

    static constexpr float kMinDiffusion = 0.0f;
    static constexpr float kMaxDiffusion = 1.0f;

    static constexpr float kMinDryWet = 0.0f;
    static constexpr float kMaxDryWet = 1.0f;
    static constexpr float kDefaultDryWet = 0.5f;

    // Phase 3.2: Stereo width/decorrelation
    static constexpr float kMinStereoWidth = 0.0f;
    static constexpr float kMaxStereoWidth = 1.0f;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    SpectralDelay() noexcept = default;
    ~SpectralDelay() = default;

    // Non-copyable, movable
    SpectralDelay(const SpectralDelay&) = delete;
    SpectralDelay& operator=(const SpectralDelay&) = delete;
    SpectralDelay(SpectralDelay&&) noexcept = default;
    SpectralDelay& operator=(SpectralDelay&&) noexcept = default;

    /// @brief Prepare for processing at given sample rate
    /// @param sampleRate Sample rate in Hz
    /// @param maxBlockSize Maximum samples per process() call
    /// @param maxDelayMs Longest per-bin delay the lines hold; setBaseDelayMs() and the synced
    ///        time stop there (default kMaxDelayMs)
    void prepare(double sampleRate, std::size_t maxBlockSize,
                 float maxDelayMs = kMaxDelayMs) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;
        maxDelayMs_ = maxDelayMs;
        preparedMinReserved_ = reservedMinFFTSize_;
        preparedMaxReserved_ = reservedMaxFFTSize_;
        requestedFFTSize_ = std::clamp(requestedFFTSize_, preparedMinReserved_, preparedMaxReserved_);
        // Active sizes at this rate of the smallest and largest reserved configured size
        const std::size_t minActive = rateScaledPow2(preparedMinReserved_, sampleRate);
        const std::size_t maxActive = rateScaledPow2(preparedMaxReserved_, sampleRate);

        // Storage is allocated ONCE for every reserved FFT size (at this rate's
        // active sizes), so a size requested while running (setFFTSize) is
        // switched to inside process() without allocating: the STFT / overlap-add
        // hold the largest size plus a transform for each smaller one, the spectra
        // hold the largest bin count, and the per-bin delay ring holds the largest
        // rows x bins any reserved size needs.
        //
        // sqrt-Hann at analysis AND synthesis (R-195). Fractional per-bin reads
        // and recirculated feedback leave a frame whose IFFT no longer tapers to
        // zero; with Hann analysis only, every hop boundary of the output then
        // stepped. The synthesis window tapers each modified frame, and an
        // unmodified one still reconstructs exactly (sqrt-Hann^2 = Hann, COLA
        // at 50 % overlap; OverlapAdd's normalisation is then 1).
        stftL_.prepare(maxActive, maxActive / 2, WindowType::SqrtHann);
        stftR_.prepare(maxActive, maxActive / 2, WindowType::SqrtHann);
        stftL_.prepareActiveSizes(minActive);
        stftR_.prepareActiveSizes(minActive);
        overlapAddL_.prepare(maxActive, maxActive / 2, WindowType::SqrtHann,
                             kDefaultKaiserBeta, /*applySynthesisWindow=*/true);
        overlapAddR_.prepare(maxActive, maxActive / 2, WindowType::SqrtHann,
                             kDefaultKaiserBeta, /*applySynthesisWindow=*/true);
        overlapAddL_.prepareActiveSizes(minActive);
        overlapAddR_.prepareActiveSizes(minActive);

        for (SpectralBuffer* s : {&inputSpectrumL_, &inputSpectrumR_, &outputSpectrumL_,
                                  &outputSpectrumR_, &frozenSpectrumL_, &frozenSpectrumR_,
                                  &previousInputL_, &previousInputR_}) {
            s->prepare(maxActive);
        }

        // Complex delay ring (real + imaginary parts) at capacity: the most
        // rows x bins of any reserved active size
        const std::size_t maxBins = maxActive / 2 + 1;
        std::size_t ringCapacity = 0;
        for (std::size_t size = minActive; size <= maxActive; size <<= 1) {
            ringCapacity = std::max(ringCapacity, ringRowsFor(size / 2) * 2 * (size / 2 + 1));
        }
        delayRingL_.assign(ringCapacity, 0.0f);
        delayRingR_.assign(ringCapacity, 0.0f);

        // Allocate temp buffers
        tempBufferL_.resize(maxBlockSize, 0.0f);
        tempBufferR_.resize(maxBlockSize, 0.0f);
        dryBufferL_.resize(maxBlockSize, 0.0f);
        dryBufferR_.resize(maxBlockSize, 0.0f);
        // Wet FIFO: the pre-fill (at most sqrt(2) x the active size, see
        // applyFFTSize) plus one hop plus one block at most
        wetFifoL_.assign(2 * maxActive + maxBlockSize, 0.0f);
        wetFifoR_.assign(2 * maxActive + maxBlockSize, 0.0f);
        blurredMag_.assign(maxBins, 0.0f);
        binDelayFrames_.assign(maxBins, 0.0f);
        binDelayFramesR_.assign(maxBins, 0.0f);
        peaks_.assign(maxBins, 0);
        regionPeak_.assign(maxBins, 0);
        for (DelayedSpectrum* s : {&delayedL_, &delayedR_}) {
            s->magNew.assign(maxBins, 0.0f);
            s->advance.assign(maxBins, 0.0f);
            s->mag.assign(maxBins, 0.0f);
            s->phase.assign(maxBins, 0.0f);
            s->magOld.assign(maxBins, 0.0f);
            s->phaseNew.assign(maxBins, 0.0f);
            s->phaseOld.assign(maxBins, 0.0f);
            s->step.assign(maxBins, 0.0f);
            s->complexNew.assign(2 * maxBins, 0.0f);
            s->complexOld.assign(2 * maxBins, 0.0f);
            s->feedbackMag.assign(maxBins, 0.0f);
            s->feedbackComplex.assign(2 * maxBins, 0.0f);
        }
        prepareSpreadPositions(maxActive);
        stereoPhaseL_.assign(maxBins, 0.0f);
        stereoPhaseR_.assign(maxBins, 0.0f);
        frozenAdvanceL_.assign(maxBins, 0.0f);
        frozenAdvanceR_.assign(maxBins, 0.0f);

        // Activate the requested size inside that storage
        applyFFTSize(requestedFFTSize_);
        resetWetFifo();
        wetSwitchGain_ = 1.0f;
        wetSwitchStep_ = 1.0f / std::max(1.0f, kFFTSwitchFadeMs * 0.001f
                                                   * static_cast<float>(sampleRate));

        // Initialize smoothers to current values
        baseDelaySmoother_.setTarget(baseDelayMs_);
        spreadSmoother_.setTarget(spreadMs_);
        feedbackSmoother_.setTarget(feedback_);
        tiltSmoother_.setTarget(feedbackTilt_);
        diffusionSmoother_.setTarget(diffusion_);
        dryWetSmoother_.setTarget(dryWetMix_);
        stereoWidthSmoother_.setTarget(stereoWidth_);

        // Snap smoothers to initial values
        snapParameters();

        // Seed the RNG from rngSeed_ (a constant unless seedRng() set one), never from
        // the object's address: the same settings must render the same audio on
        // every instance and every run (offline bounce, freeze, A/B).
        rng_.seed(rngSeed_);
        resetRandomCurve();

        // Phase buffers for stereo decorrelation (random walk approach) provide
        // smooth phase modulation without frame-boundary clicks. Initialize the
        // active bins with random values so each instance starts with unique
        // phase offsets.
        for (std::size_t i = 0; i < activeNumBins(); ++i) {
            // Start with random phase offsets in ±π/2. nextUnipolar() is [0, 1]; nextFloat() is
            // [-1, 1], which made this [-3π/2, π/2] and the walk below drift both channels together.
            stereoPhaseL_[i] = (rng_.nextUnipolar() - 0.5f) * kPi;
            stereoPhaseR_[i] = (rng_.nextUnipolar() - 0.5f) * kPi;
        }

        prepared_ = true;
    }

    /// @brief Reset all internal state (delay lines, STFT buffers)
    /// @note Applies a pending setFFTSize() request at once: everything it would
    ///       clear is cleared here anyway, so no fade is needed.
    void reset() noexcept {
        startIncrementalReset();
        std::size_t unlimited = SIZE_MAX;
        (void)continueIncrementalReset(unlimited);
    }

    /// @brief Start a reset() whose per-bin delay-line clear is left to
    ///        continueIncrementalReset(), so it fits a real-time callback (the
    ///        lines hold up to 5 s of frames per bin). Do not process until
    ///        that has returned true.
    /// @note A pending setFFTSize() is still applied here, and re-preparing the
    ///       lines it activates clears them in this call.
    void startIncrementalReset() noexcept {
        if (prepared_ && requestedFFTSize_ != configuredFFTSize_) {
            applyFFTSize(requestedFFTSize_);
        }
        wetSwitchGain_ = 1.0f;

        // Reset STFT
        stftL_.reset();
        stftR_.reset();

        // Reset overlap-add
        overlapAddL_.reset();
        overlapAddR_.reset();

        // Reset spectral buffers
        inputSpectrumL_.reset();
        inputSpectrumR_.reset();
        outputSpectrumL_.reset();
        outputSpectrumR_.reset();
        frozenSpectrumL_.reset();
        frozenSpectrumR_.reset();
        previousInputL_.reset();
        previousInputR_.reset();
        std::fill(frozenAdvanceL_.begin(), frozenAdvanceL_.end(), 0.0f);
        std::fill(frozenAdvanceR_.begin(), frozenAdvanceR_.end(), 0.0f);

        // Reset the active size's complex delay ring (real + imaginary parts);
        // continueIncrementalReset() clears it. The storage beyond it is not read,
        // and applyFFTSize() clears the region of each size it activates.
        ringWrite_ = 0;
        ringClearCursor_ = 0;
        pendingStage_ = FrameStage::None;  // its frame's state is cleared here

        // Reset freeze state
        wasFrozen_ = false;
        havePreviousInput_ = false;
        frozenAdvancePending_ = false;
        freezeCrossfade_ = 0.0f;

        // Re-seed, then re-draw the stereo phase state (random walk values), so a
        // reset restores the starting phases prepare() or seedRng() drew instead of
        // drawing new ones from the running stream.
        rng_.seed(rngSeed_);
        resetRandomCurve();
        for (std::size_t i = 0; i < std::min(activeNumBins(), stereoPhaseL_.size()); ++i) {
            stereoPhaseL_[i] = (rng_.nextUnipolar() - 0.5f) * kPi;
            stereoPhaseR_[i] = (rng_.nextUnipolar() - 0.5f) * kPi;
        }

        // Clear temp buffers
        std::fill(tempBufferL_.begin(), tempBufferL_.end(), 0.0f);
        std::fill(tempBufferR_.begin(), tempBufferR_.end(), 0.0f);
        std::fill(dryBufferL_.begin(), dryBufferL_.end(), 0.0f);
        std::fill(dryBufferR_.begin(), dryBufferR_.end(), 0.0f);
        resetWetFifo();
    }

    /// @brief Clear up to @p budget more delay-line samples (deducted from it).
    /// @return true once the started reset is complete.
    bool continueIncrementalReset(std::size_t& budget) noexcept {
        // The active region of the left ring, then of the right one
        const std::size_t region = ringRows_ * ringStride_;
        while (ringClearCursor_ < 2 * region) {
            if (budget == 0) return false;
            std::vector<float>& ring = ringClearCursor_ < region ? delayRingL_ : delayRingR_;
            const std::size_t start = ringClearCursor_ < region ? ringClearCursor_ : ringClearCursor_ - region;
            // Bounded by the region, never by the budget: callers pass SIZE_MAX for a full clear
            const std::size_t n = std::min(region - start, budget);
            std::fill_n(ring.data() + start, n, 0.0f);
            ringClearCursor_ += n;
            budget -= n;
        }
        return true;
    }

    /// @brief Seed the internal RNG (replaces the constant default seed)
    /// @param seed The seed value to use; prepare() and reset() re-seed from it too
    /// @note After seeding, call reset() to reinitialize phase buffers.
    void seedRng(uint32_t seed) noexcept {
        rngSeed_ = seed;
        rng_.seed(seed);
        // Reinitialize stereo phase buffers with deterministic values
        for (std::size_t i = 0; i < std::min(activeNumBins(), stereoPhaseL_.size()); ++i) {
            stereoPhaseL_[i] = (rng_.nextUnipolar() - 0.5f) * kPi;
            stereoPhaseR_[i] = (rng_.nextUnipolar() - 0.5f) * kPi;
        }
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// @brief Process stereo audio block
    /// @param left Left channel buffer (in-place)
    /// @param right Right channel buffer (in-place)
    /// @param numSamples Number of samples to process
    /// @param ctx Block processing context
    void process(float* left, float* right, std::size_t numSamples,
                 const BlockContext& ctx) noexcept {
        if (!prepared_ || left == nullptr || right == nullptr || numSamples == 0) {
            return;
        }

        // A requested FFT size is switched to once the wet output has faded out
        // (see applyWetSwitchFade). The switch clears every frame and delay line,
        // so the new size's output starts from silence and rises with its first
        // windowed frame.
        if (requestedFFTSize_ != configuredFFTSize_ && wetSwitchGain_ <= 0.0f) {
            reset();
        }

        // Update base delay from tempo if in synced mode (spec 041, FR-003)
        if (timeMode_ == TimeMode::Synced) {
            // Get tempo with fallback to 120 BPM if unavailable (FR-007)
            double tempo = ctx.tempoBPM;
            if (tempo <= 0.0) {
                tempo = 120.0;  // Fallback default
            }

            // Calculate base delay from note value and tempo
            float syncedMs = dropdownToDelayMs(noteValueIndex_, tempo);

            // Clamp to max delay buffer (FR-006)
            syncedMs = std::clamp(syncedMs, kMinDelayMs, maxDelayMs_);

            // Update smoother target for smooth transitions - unless a snap is
            // pending: snapParameters() cannot know the host tempo, so a snap
            // in Synced mode lands here, on the first block that carries it.
            if (syncSnapPending_) {
                baseDelaySmoother_.snapTo(syncedMs);
            } else {
                baseDelaySmoother_.setTarget(syncedMs);
            }
        }
        // In Free mode (FR-004), base delay is set via setBaseDelayMs() - no change needed
        // (and the snap, if any, already happened in snapParameters())
        syncSnapPending_ = false;

        // Store dry signal for mixing
        std::copy(left, left + numSamples, dryBufferL_.begin());
        std::copy(right, right + numSamples, dryBufferR_.begin());

        // Push samples into STFT analyzers
        stftL_.pushSamples(left, numSamples);
        stftR_.pushSamples(right, numSamples);

        // Process spectral frames, DRAINING THE ACCUMULATOR AFTER EVERY FRAME.
        //
        // OverlapAdd::synthesize accumulates the new frame at the read position
        // (primitives/stft.h:375-401), so a frame lands one hop after the last
        // one only if that one's whole hop was pulled first. Synthesizing onto
        // an undrained accumulator (a) stacks the frame early and (b) lets
        // samplesReady_ claim more samples than outputBuffer_ (2 * fftSize)
        // physically holds. Every synthesized hop is therefore moved whole into
        // the wet FIFO, which is the contract every other spectral component in
        // this library observes: processors/spectral_gate.h:319-330,
        // processors/spectral_distortion.h:293-305,
        // processors/spectral_morph_filter.h:290-307 and
        // effects/aether_reverb.h:4062-4093.
        //
        // A frame's work runs in three stages (block-rate audit T5.71): analysis
        // and the parameter reads at the frame's last sample, the rest of the
        // spectral processing stageSpacing_ samples later, synthesis another
        // stageSpacing_ later. The wet FIFO holds wetPrefill - fftSize samples
        // beyond a frame's last input (its pre-fill past the frame), so the
        // frame's hop is in it before it is read; at 192 kHz the 4096-point
        // frame no longer lands in one 64-sample block. The stages compute what
        // the one call did, so the output is the same, and when each runs
        // depends on the sample count only.
        while (stftL_.canAnalyze() && stftR_.canAnalyze()) {
            runFrameStages(SIZE_MAX);  // the last frame's, at once: a long call holds several hops

            // Analyze
            stftL_.analyze(inputSpectrumL_);
            stftR_.analyze(inputSpectrumR_);

            // Process the spectral frame (first stage)
            beginSpectralFrame(inputSpectrumL_, inputSpectrumR_);
            pendingStage_ = FrameStage::Finish;
        }
        // The stages whose sample this call holds. Samples since the frame's last
        // input, at the call's end: the FIFO held wetPrefill - fftSize when the
        // frame completed, and has been read one per sample since.
        if (pendingStage_ != FrameStage::None) {
            const std::size_t held = wetPrefill_ - fftSize_ + numSamples;
            runFrameStages(held > wetFifoCount_ ? held - wetFifoCount_ : 0);
        }

        // The wet stream leaves the FIFO exactly wetPrefill samples after its
        // input, whatever lengths the caller cuts its buffers into: the FIFO
        // starts with wetPrefill (>= fftSize) samples of silence and the frame
        // holding a sample is always complete fftSize - 1 samples after it (R-150).
        // Pulled straight from the accumulator, the wet stream started at the
        // start of the call in which the first frame completed, so its delay
        // was fftSize minus up to one buffer and depended on the buffer size,
        // and a call that found too little left a gap of silence.
        popWetFifo(numSamples);

        if (requestedFFTSize_ != configuredFFTSize_ || wetSwitchGain_ < 1.0f) {
            applyWetSwitchFade(numSamples, numSamples);
        }

        // Apply dry/wet mix (smoothed per sample)
        for (std::size_t i = 0; i < numSamples; ++i) {
            const float wetMix = dryWetSmoother_.process();
            const float dryMix = 1.0f - wetMix;
            left[i] = dryBufferL_[i] * dryMix + tempBufferL_[i] * wetMix;
            right[i] = dryBufferR_[i] * dryMix + tempBufferR_[i] * wetMix;
        }
    }

    // =========================================================================
    // FFT Configuration
    // =========================================================================

    /// @brief Request a CONFIGURED FFT size, the frame at 44.1 kHz (512, 1024,
    ///        2048 or 4096; others round up to a power of two within that range,
    ///        and into the reserved range once prepared)
    /// @note Real-time safe. Before prepare() the size takes effect at once. On a
    ///       prepared delay, process() fades the wet output out over
    ///       kFFTSwitchFadeMs, then switches to the new size inside the storage
    ///       prepare() allocated and clears the spectral state (the echoes
    ///       restart); reset() switches at once. Until then getFFTSize() and
    ///       getLatencySamples() report the size in use.
    void setFFTSize(std::size_t fftSize) noexcept {
        const std::size_t pow2 = configuredPow2(fftSize);
        if (!prepared_) {
            requestedFFTSize_ = pow2;
            // The rate is not known yet: the configured size stands for the active one
            configuredFFTSize_ = pow2;
            fftSize_ = pow2;
            hopSize_ = pow2 / 2;
            wetPrefill_ = pow2;
        } else {
            requestedFFTSize_ = std::clamp(pow2, preparedMinReserved_, preparedMaxReserved_);
        }
    }

    /// @brief Get the ACTIVE FFT size in use, rateScaledPow2(configured size,
    ///        sampleRate) once prepared (hop = getFFTSize() / 2)
    [[nodiscard]] std::size_t getFFTSize() const noexcept { return fftSize_; }

    /// @brief Configuration-time (before prepare): reserve storage only for the
    ///        configured sizes in [minSize, maxSize] (default: the full range).
    ///        setFFTSize() clamps into it once prepared. An owner that runs one
    ///        fixed size reserves only that size.
    /// @note Takes effect at the next prepare().
    void setReservedFFTSizeRange(std::size_t minSize, std::size_t maxSize) noexcept {
        const std::size_t lo = configuredPow2(minSize);
        const std::size_t hi = configuredPow2(maxSize);
        reservedMinFFTSize_ = std::min(lo, hi);
        reservedMaxFFTSize_ = std::max(lo, hi);
    }
    /// @brief Smallest reserved configured size, as set (default kMinFFTSize)
    [[nodiscard]] std::size_t getMinReservedFFTSize() const noexcept { return reservedMinFFTSize_; }
    /// @brief Largest reserved configured size, as set (default kMaxConfiguredFFTSize)
    [[nodiscard]] std::size_t getMaxReservedFFTSize() const noexcept { return reservedMaxFFTSize_; }

    // =========================================================================
    // Delay Controls
    // =========================================================================

    /// @brief Set base delay time in milliseconds
    void setBaseDelayMs(float ms) noexcept {
        baseDelayMs_ = std::clamp(ms, kMinDelayMs, maxDelayMs_);
        baseDelaySmoother_.setTarget(baseDelayMs_);
    }
    [[nodiscard]] float getBaseDelayMs() const noexcept { return baseDelayMs_; }

    /// @brief Set spread amount in milliseconds
    void setSpreadMs(float ms) noexcept {
        spreadMs_ = std::clamp(ms, kMinSpreadMs, kMaxSpreadMs);
        spreadSmoother_.setTarget(spreadMs_);
    }
    [[nodiscard]] float getSpreadMs() const noexcept { return spreadMs_; }

    /// @brief Set spread direction mode
    void setSpreadDirection(SpreadDirection dir) noexcept {
        spreadDirection_ = dir;
    }
    [[nodiscard]] SpreadDirection getSpreadDirection() const noexcept {
        return spreadDirection_;
    }

    /// @brief Set spread curve mode (Linear or Logarithmic)
    /// Linear: equal share per octave; Logarithmic: the low octaves get most of it
    void setSpreadCurve(SpreadCurve curve) noexcept {
        spreadCurve_ = curve;
    }
    [[nodiscard]] SpreadCurve getSpreadCurve() const noexcept {
        return spreadCurve_;
    }

    // =========================================================================
    // Feedback Controls
    // =========================================================================

    /// @brief Set global feedback amount (0.0 to 1.2)
    void setFeedback(float amount) noexcept {
        feedback_ = std::clamp(amount, kMinFeedback, kMaxFeedback);
        feedbackSmoother_.setTarget(feedback_);
    }
    [[nodiscard]] float getFeedback() const noexcept { return feedback_; }

    /// @brief Set feedback tilt (-1.0 to +1.0)
    /// Negative = more low-frequency feedback, Positive = more high-frequency
    void setFeedbackTilt(float tilt) noexcept {
        feedbackTilt_ = std::clamp(tilt, kMinTilt, kMaxTilt);
        tiltSmoother_.setTarget(feedbackTilt_);
    }
    [[nodiscard]] float getFeedbackTilt() const noexcept { return feedbackTilt_; }

    // =========================================================================
    // Freeze
    // =========================================================================

    /// @brief Enable/disable spectral freeze
    void setFreezeEnabled(bool enabled) noexcept {
        freezeEnabled_ = enabled;
    }
    [[nodiscard]] bool isFreezeEnabled() const noexcept { return freezeEnabled_; }

    // =========================================================================
    // Diffusion
    // =========================================================================

    /// @brief Set diffusion amount (0.0 to 1.0)
    void setDiffusion(float amount) noexcept {
        diffusion_ = std::clamp(amount, kMinDiffusion, kMaxDiffusion);
        diffusionSmoother_.setTarget(diffusion_);
    }
    [[nodiscard]] float getDiffusion() const noexcept { return diffusion_; }

    // =========================================================================
    // Output
    // =========================================================================

    /// @brief Set dry/wet mix (0.0 to 1.0)
    void setDryWetMix(float mix) noexcept {
        dryWetMix_ = std::clamp(mix, kMinDryWet, kMaxDryWet);
        dryWetSmoother_.setTarget(dryWetMix_);
    }
    [[nodiscard]] float getDryWetMix() const noexcept { return dryWetMix_; }

    // =========================================================================
    // Stereo Width (Phase 3.2)
    // =========================================================================

    /// @brief Set stereo width/decorrelation amount (0.0 to 1.0)
    /// 0.0 = mono-like processing, 1.0 = full stereo decorrelation
    void setStereoWidth(float amount) noexcept {
        stereoWidth_ = std::clamp(amount, kMinStereoWidth, kMaxStereoWidth);
        stereoWidthSmoother_.setTarget(stereoWidth_);
    }
    [[nodiscard]] float getStereoWidth() const noexcept { return stereoWidth_; }

    // =========================================================================
    // Tempo Sync (spec 041)
    // =========================================================================

    /// @brief Set time mode: 0 = Free (ms), 1 = Synced (note value + tempo)
    /// @param mode 0 for Free, 1 for Synced
    void setTimeMode(int mode) noexcept {
        timeMode_ = (mode == 1) ? TimeMode::Synced : TimeMode::Free;
    }
    [[nodiscard]] TimeMode getTimeMode() const noexcept { return timeMode_; }

    /// @brief Set note value index for tempo sync (0-9)
    /// Maps to: 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4T, 1/4, 1/2T, 1/2, 1/1
    /// @param index Dropdown index (0-9), default 4 = 1/8 note
    void setNoteValue(int index) noexcept {
        noteValueIndex_ = std::clamp(index, 0, 9);
    }
    [[nodiscard]] int getNoteValue() const noexcept { return noteValueIndex_; }

    // =========================================================================
    // Query
    // =========================================================================

    /// @brief Get latency in samples: the wet FIFO's pre-fill plus the one
    ///        frame (hop) the per-bin delay loop costs, so at base delay 0 the
    ///        wet output is the input delayed by exactly this many samples,
    ///        whatever lengths the caller's buffers have (R-150).
    ///        The fixed lateness of the first echo is
    ///        getLatencySamples() - getFFTSize() / 2 = the pre-fill =
    ///        referenceScaledSamples(configured size, sampleRate): the
    ///        configured size's 44.1 kHz duration in ms at every rate (R14 c).
    [[nodiscard]] std::size_t getLatencySamples() const noexcept {
        return wetPrefill_ + hopSize_;
    }

    /// @brief Check if prepared for processing
    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }

    /// @brief Phase the frozen spectrum turns by per frame (rad), kept at its
    ///        44.1 kHz speed in rad/s at every rate
    [[nodiscard]] float getFreezeDriftPerFrame() const noexcept { return driftPerFrame_; }
    /// @brief Largest stereo random-walk step per frame (rad), kept at its
    ///        44.1 kHz spread per second at every rate
    [[nodiscard]] float getStereoWalkPerFrame() const noexcept { return walkPerFrame_; }

    /// @brief Base delay the spectral frames are currently using (the smoothed
    ///        value, in ms), as opposed to getBaseDelayMs(), the free-mode setting
    [[nodiscard]] float getSmoothedBaseDelayMs() const noexcept {
        return baseDelaySmoother_.getCurrentValue();
    }

    /// @brief Snap all smoothers to target for instant parameter changes
    /// @note In Synced mode the base delay's target is derived from the host
    ///       tempo, which only process() receives, so the base delay snaps to the
    ///       synced time at the start of the next process() call instead.
    void snapParameters() noexcept {
        syncSnapPending_ = true;
        baseDelaySmoother_.snapToTarget();
        spreadSmoother_.snapToTarget();
        feedbackSmoother_.snapToTarget();
        tiltSmoother_.snapToTarget();
        diffusionSmoother_.snapToTarget();
        dryWetSmoother_.snapToTarget();
        stereoWidthSmoother_.snapToTarget();
    }

private:
    // =========================================================================
    // Internal Helpers
    // =========================================================================

    /// Bins of the FFT size in use
    [[nodiscard]] std::size_t activeNumBins() const noexcept { return fftSize_ / 2 + 1; }

    /// @brief A configured size: clamped to [kMinFFTSize, kMaxConfiguredFFTSize],
    ///        rounded up to a power of two
    [[nodiscard]] static std::size_t configuredPow2(std::size_t size) noexcept {
        const std::size_t clamped = std::clamp(size, kMinFFTSize, kMaxConfiguredFFTSize);
        std::size_t pow2 = 1;
        while (pow2 < clamped) pow2 <<= 1;
        return pow2;
    }

    /// @brief Make the configured size @p configuredSize the size in use (its
    ///        active size at this rate), inside the storage prepare() allocated
    ///        for every reserved size
    /// @note Real-time safe (no allocation): every transform is reserved and
    ///       every per-bin delay line was sized for its highest frame rate, so
    ///       re-preparing it at this size's frame rate only shrinks or regrows
    ///       it within its capacity. Clears the frames, spectra and the active
    ///       delay lines; the caller clears the rest (reset()).
    void applyFFTSize(std::size_t configuredSize) noexcept {
        configuredFFTSize_ = configuredSize;
        // Active size: the configured 44.1 kHz frame brought to this rate's octave
        fftSize_ = rateScaledPow2(configuredSize, sampleRate_);
        hopSize_ = fftSize_ / 2;  // 50% overlap

        // Wet pre-fill: the configured size's 44.1 kHz duration in samples at
        // this rate (R14 c, the law of ReferenceLatencyPad: stage + pad), never
        // less than the active frame the FIFO needs. At most sqrt(2) x fftSize_
        // (rateScaledPow2 rounds the octave), inside prepare()'s FIFO capacity.
        const std::int64_t reference =
            referenceScaledSamples(static_cast<double>(configuredSize), sampleRate_);
        wetPrefill_ = std::max(fftSize_, static_cast<std::size_t>(std::max<std::int64_t>(reference, 0)));
        // A frame's later stages share what the pre-fill leaves beyond the frame
        // (process()); none at the octave rates, where it leaves nothing
        stageSpacing_ = (wetPrefill_ - fftSize_) / 2;
        pendingStage_ = FrameStage::None;

        // Per-frame increments and frequency maps in time and Hz at the
        // reference geometry. The frame-time ratio = (activeHop / fs) /
        // (configuredHop / 44.1 kHz); refBinScale_ = its inverse turns an active bin
        // into the configured size's bin at 44.1 kHz. Exact at 44.1 kHz by the
        // branch (the macOS fast-math rule).
        if (sampleRate_ == kVoicingReferenceRateHz) {
            refBinScale_ = 1.0f;
            driftPerFrame_ = kPhaseDriftRate;
            walkPerFrame_ = kPhaseWalkRate;
            walkClampDecay_ = kPhaseWalkClampDecay;
        } else {
            const double ratio = std::max(
                (static_cast<double>(fftSize_) / static_cast<double>(configuredSize)) *
                    (kVoicingReferenceRateHz / std::max(sampleRate_, 1.0)),
                1e-6);
            refBinScale_ = static_cast<float>(1.0 / ratio);
            driftPerFrame_ = static_cast<float>(static_cast<double>(kPhaseDriftRate) * ratio);
            // A random walk's spread grows with the square root of its step count
            walkPerFrame_ = static_cast<float>(static_cast<double>(kPhaseWalkRate) * std::sqrt(ratio));
            walkClampDecay_ = static_cast<float>(
                std::pow(std::clamp(static_cast<double>(kPhaseWalkClampDecay), 0.0, 1.0), ratio));
        }

        // Every reserved size is prepared, so none of these can fail for a
        // size setFFTSize() produced.
        (void)stftL_.setActiveSize(fftSize_, hopSize_);
        (void)stftR_.setActiveSize(fftSize_, hopSize_);
        (void)overlapAddL_.setActiveSize(fftSize_, hopSize_);
        (void)overlapAddR_.setActiveSize(fftSize_, hopSize_);
        for (SpectralBuffer* s : {&inputSpectrumL_, &inputSpectrumR_, &outputSpectrumL_,
                                  &outputSpectrumR_, &frozenSpectrumL_, &frozenSpectrumR_,
                                  &previousInputL_, &previousInputR_}) {
            s->setActiveSize(fftSize_);
        }
        havePreviousInput_ = false;  // cleared with the spectra above

        // The per-bin delay ring works at spectral frame rate (sampleRate / hopSize):
        // one row per frame, the active bins' complex values side by side.
        // Runs inside process() on an FFT size switch (process -> reset -> startIncrementalReset); prepare()
        // sized the ring for the largest rows x bins of every reserved size, so this only re-addresses
        // it: "SpectralDelay FFT size switches inside process() allocate nothing, every size in both
        // directions" (spectral_delay_test.cpp).
        const double frameRate = sampleRate_ / static_cast<double>(hopSize_);
        ringRows_ = ringRowsFor(hopSize_);
        ringMaxDelay_ = ringMaxDelayFor(hopSize_);
        ringStride_ = 2 * activeNumBins();
        ringWrite_ = 0;
        ringClearCursor_ = 2 * ringRows_ * ringStride_;
        const std::size_t region = std::min(ringRows_ * ringStride_, delayRingL_.size());
        std::fill_n(delayRingL_.data(), region, 0.0f);
        std::fill_n(delayRingR_.data(), region, 0.0f);

        // Configure parameter smoothers (50ms smoothing time for spectral processing)
        // Increased from 10ms to reduce artifacts during parameter changes.
        // Each smoother is configured at the rate it is ADVANCED at, so 50 ms is
        // 50 ms of real time: the spectral-parameter smoothers step once per frame
        // in processSpectralFrame() (frame rate = sampleRate / hop), dry/wet once
        // per sample in process(). Configured per sample but stepped per frame,
        // they took 'hop' times longer (~26 s at the 1024-point default).
        // configure() keeps each smoother's current value.
        const float smoothTimeMs = 50.0f;
        const auto frameRateF = static_cast<float>(frameRate);
        baseDelaySmoother_.configure(smoothTimeMs, frameRateF);
        spreadSmoother_.configure(smoothTimeMs, frameRateF);
        feedbackSmoother_.configure(smoothTimeMs, frameRateF);
        tiltSmoother_.configure(smoothTimeMs, frameRateF);
        diffusionSmoother_.configure(smoothTimeMs, frameRateF);
        stereoWidthSmoother_.configure(smoothTimeMs, frameRateF);
        dryWetSmoother_.configure(smoothTimeMs, static_cast<float>(sampleRate_));

        // Freeze crossfade increment (per frame, not per sample)
        freezeCrossfadeIncrement_ = static_cast<float>(hopSize_) /
                                    (kFreezeCrossfadeTimeMs * 0.001f *
                                     static_cast<float>(sampleRate_));
    }

    /// @brief Empty the wet FIFO and fill it with wetPrefill samples of silence:
    ///        the fixed pipeline part of getLatencySamples() (the active frame
    ///        plus the pad that keeps the 44.1 kHz lateness in ms, R14 c).
    void resetWetFifo() noexcept {
        std::fill(wetFifoL_.begin(), wetFifoL_.end(), 0.0f);
        std::fill(wetFifoR_.begin(), wetFifoR_.end(), 0.0f);
        wetFifoRead_ = 0;
        wetFifoCount_ = std::min(wetPrefill_, wetFifoL_.size());
    }

    /// @brief Run the pending frame's stages that are due @p age samples after its
    ///        last input (SIZE_MAX: all of them). The last one moves its hop into
    ///        the wet FIFO by 2 x stageSpacing_ <= wetPrefill - fftSize samples.
    void runFrameStages(std::size_t age) noexcept {
        if (pendingStage_ == FrameStage::Finish && age >= stageSpacing_) {
            finishSpectralFrame(inputSpectrumL_, inputSpectrumR_, outputSpectrumL_, outputSpectrumR_);
            pendingStage_ = FrameStage::Synthesize;
        }
        if (pendingStage_ == FrameStage::Synthesize && age >= 2 * stageSpacing_) {
            overlapAddL_.synthesize(outputSpectrumL_);
            overlapAddR_.synthesize(outputSpectrumR_);
            drainHopIntoWetFifo();
            pendingStage_ = FrameStage::None;
        }
    }

    /// @brief Move the hop the last synthesize() completed into the wet FIFO.
    void drainHopIntoWetFifo() noexcept {
        const std::size_t capacity = wetFifoL_.size();
        const std::size_t ready = std::min(overlapAddL_.samplesAvailable(),
                                           overlapAddR_.samplesAvailable());
        // Occupancy stays below wetPrefill + hop + one block (see process()),
        // inside the capacity prepare() allocated; the bound keeps an
        // impossible overflow inert.
        const std::size_t n = std::min(ready, capacity - wetFifoCount_);
        std::size_t write = wetFifoRead_ + wetFifoCount_;
        if (write >= capacity) write -= capacity;
        const std::size_t first = std::min(n, capacity - write);
        overlapAddL_.pullSamples(wetFifoL_.data() + write, first);
        overlapAddR_.pullSamples(wetFifoR_.data() + write, first);
        if (n > first) {
            overlapAddL_.pullSamples(wetFifoL_.data(), n - first);
            overlapAddR_.pullSamples(wetFifoR_.data(), n - first);
        }
        wetFifoCount_ += n;
    }

    /// @brief Take the next @p numSamples of the wet stream into tempBuffer.
    void popWetFifo(std::size_t numSamples) noexcept {
        const std::size_t capacity = wetFifoL_.size();
        // The FIFO always holds a block by construction; silence pads the
        // impossible shortfall rather than reading stale samples.
        const std::size_t n = std::min(numSamples, wetFifoCount_);
        const std::size_t first = std::min(n, capacity - wetFifoRead_);
        std::copy_n(wetFifoL_.data() + wetFifoRead_, first, tempBufferL_.data());
        std::copy_n(wetFifoR_.data() + wetFifoRead_, first, tempBufferR_.data());
        std::copy_n(wetFifoL_.data(), n - first, tempBufferL_.data() + first);
        std::copy_n(wetFifoR_.data(), n - first, tempBufferR_.data() + first);
        std::fill(tempBufferL_.data() + n, tempBufferL_.data() + numSamples, 0.0f);
        std::fill(tempBufferR_.data() + n, tempBufferR_.data() + numSamples, 0.0f);
        wetFifoRead_ += n;
        if (wetFifoRead_ >= capacity) wetFifoRead_ -= capacity;
        wetFifoCount_ -= n;
    }

    /// @brief Ramp the wet output (tempBuffer) toward silence while an FFT size
    ///        request is pending, and back up if the request is withdrawn
    /// @param produced Wet samples in tempBuffer this block
    /// @param numSamples Block length (the gain advances once per sample)
    void applyWetSwitchFade(std::size_t produced, std::size_t numSamples) noexcept {
        const bool fadingOut = requestedFFTSize_ != configuredFFTSize_;
        for (std::size_t i = 0; i < numSamples; ++i) {
            wetSwitchGain_ = fadingOut ? std::max(0.0f, wetSwitchGain_ - wetSwitchStep_)
                                       : std::min(1.0f, wetSwitchGain_ + wetSwitchStep_);
            if (i < produced) {
                tempBufferL_[i] *= wetSwitchGain_;
                tempBufferR_[i] *= wetSwitchGain_;
            }
        }
    }

    /// Spread runs over octave position from kSpreadLowHz (0) to kSpreadHighHz (1)
    static constexpr float kSpreadLowHz = 20.0f;
    static constexpr float kSpreadHighHz = 20000.0f;
    /// Logarithmic curve: ln(1 + k p) / ln(1 + k), front-loaded (p = 0.5 -> 0.74);
    /// Exponential is its inverse, (e^(p ln(1 + k)) - 1) / k
    static constexpr float kSpreadLogShape = 9.0f;
    /// Steps curve: bands of 1.25 octaves
    static constexpr std::size_t kSpreadSteps = 8;
    /// Scatter / Random curves: third-octave bands
    static constexpr std::size_t kSpreadBands = detail::kSpreadScatterBands;
    /// Random curve: each band glides to a new delay every 2 x spread, at least this often
    static constexpr float kRandomMinIntervalMs = 200.0f;
    static constexpr uint32_t kRandomCurveSeed = 0x2A5C0FFEu;

    /// @brief Restart the Random curve from its seed (prepare / reset): the same
    ///        settings render the same audio on every instance
    void resetRandomCurve() noexcept {
        randomCurveRng_.seed(kRandomCurveSeed);
        for (std::size_t b = 0; b < kSpreadBands; ++b) {
            randomFrom_[b] = randomCurveRng_.nextUnipolar();
            randomTo_[b] = randomCurveRng_.nextUnipolar();
            randomNow_[b] = randomFrom_[b];
        }
        randomPhase_ = 0.0f;
    }

    /// @brief Advance the Random curve by one hop: every band glides (smoothstep)
    ///        from its last random position to the next over 2 x spread
    void advanceRandomCurve(float hopMs, float spread) noexcept {
        const float intervalMs = std::max(2.0f * spread, kRandomMinIntervalMs);
        randomPhase_ += hopMs / intervalMs;
        if (randomPhase_ >= 1.0f) {
            randomPhase_ = std::min(randomPhase_ - 1.0f, 1.0f);
            for (std::size_t b = 0; b < kSpreadBands; ++b) {
                randomFrom_[b] = randomTo_[b];
                randomTo_[b] = randomCurveRng_.nextUnipolar();
            }
        }
        const float t = randomPhase_;
        const float s = t * t * (3.0f - 2.0f * t);
        for (std::size_t b = 0; b < kSpreadBands; ++b) {
            randomNow_[b] = randomFrom_[b] + (randomTo_[b] - randomFrom_[b]) * s;
        }
    }

    /// @brief Longest delay in frames the per-bin ring holds at hop @p hop:
    ///        maxDelayMs at that frame rate (DelayLine::prepare's rule)
    [[nodiscard]] std::size_t ringMaxDelayFor(std::size_t hop) const noexcept {
        const double frameRate = sampleRate_ / static_cast<double>(hop);
        return static_cast<std::size_t>(frameRate * static_cast<double>(maxDelayMs_ / 1000.0f));
    }

    /// @brief Rows (frames) of the per-bin ring at hop @p hop: a power of two
    ///        that can always read ringMaxDelayFor(hop) frames back
    [[nodiscard]] std::size_t ringRowsFor(std::size_t hop) const noexcept {
        return nextPowerOf2(ringMaxDelayFor(hop) + 1);
    }

    /// @brief The ring's frame @p delay frames before the newest one (0 = the
    ///        newest), clamped to ringMaxDelay_ (DelayLine::read's rule)
    [[nodiscard]] const float* ringFrame(const std::vector<float>& ring, std::size_t delay) const noexcept {
        const std::size_t row = (ringWrite_ - 1 - std::min(delay, ringMaxDelay_)) & (ringRows_ - 1);
        return ring.data() + row * ringStride_;
    }

    /// @brief Fill the spread's per-bin octave positions for the largest active
    ///        size at this rate (prepare): calculateBinDelayMs looks them up instead
    ///        of taking a log per bin per frame (block-rate audit T5.71). A bin b of
    ///        a smaller active size N is bin b * (maxActive / N) here, the same Hz.
    void prepareSpreadPositions(std::size_t maxActive) {
        spreadTableSize_ = maxActive;
        const std::size_t bins = maxActive / 2 + 1;
        spreadPosition_.assign(bins, 0.0f);
        spreadPositionLog_.assign(bins, 0.0f);
        spreadPositionExp_.assign(bins, 0.0f);
        spreadBand_.assign(bins, 0);
        for (std::size_t bin = 0; bin < bins; ++bin) {
            const float binHz = static_cast<float>(bin) * static_cast<float>(sampleRate_)
                              / static_cast<float>(maxActive);
            // Clamped below the log, so DC and sub-20 Hz bins sit exactly at 0
            float position = 0.0f;
            if (binHz > kSpreadLowHz) {
                position = std::clamp(std::log(binHz / kSpreadLowHz)
                                          / std::log(kSpreadHighHz / kSpreadLowHz),
                                      0.0f, 1.0f);
            }
            spreadPosition_[bin] = position;
            // Bands for Scatter / Random: thirds of an octave (30 between 20 Hz and 20 kHz)
            spreadBand_[bin] = static_cast<std::uint8_t>(
                std::min(static_cast<std::size_t>(position * kSpreadBands), kSpreadBands - 1));
            spreadPositionLog_[bin] = std::log1p(kSpreadLogShape * position) / std::log1p(kSpreadLogShape);
            // The inverse of Logarithmic: the high octaves get most of the spread
            spreadPositionExp_[bin] = std::expm1(position * std::log1p(kSpreadLogShape)) / kSpreadLogShape;
        }
    }

    /// @brief Calculate delay time for a specific bin based on spread settings
    ///
    /// The spread is laid out over octaves, not over the bin index. Linear in the
    /// bin index (linear in Hz) gave everything below ~2 kHz the first ~9 % of the
    /// spread at 44.1 kHz, so Low > High sounded like a plain echo and High > Low
    /// / Center Out like a plain longer one (measured 2026-11-23). On the octave
    /// scale each octave gets an equal share (Linear), or the low octaves most of
    /// it (Logarithmic), independent of sample rate and FFT size.
    /// Cross lays the left channel out Low > High and the right High > Low;
    /// every other direction is the same on both channels (rightChannel ignored).
    [[nodiscard]] float calculateBinDelayMs(std::size_t bin,
                                            std::size_t numBins,
                                            float baseDelay,
                                            float spread,
                                            bool rightChannel = false) const noexcept {
        if (numBins <= 1) return baseDelay;

        // The bin's octave position and curves, from the tables prepare() filled
        // (prepareSpreadPositions): the same bin of the largest active size has the same Hz
        const std::size_t tableBin = bin * (spreadTableSize_ / fftSize_);
        float position = spreadPosition_[tableBin];
        const std::size_t band = spreadBand_[tableBin];
        switch (spreadCurve_) {
            case SpreadCurve::Linear:
                break;
            case SpreadCurve::Logarithmic:
                position = spreadPositionLog_[tableBin];
                break;
            case SpreadCurve::Exponential:
                position = spreadPositionExp_[tableBin];
                break;
            case SpreadCurve::Steps:
                position = std::min(std::floor(position * static_cast<float>(kSpreadSteps)),
                                    static_cast<float>(kSpreadSteps - 1))
                         / static_cast<float>(kSpreadSteps - 1);
                break;
            case SpreadCurve::Scatter:
                position = detail::kSpreadScatterTable[band];
                break;
            case SpreadCurve::Random:
                position = randomNow_[band];
                break;
        }
        position = std::clamp(position, 0.0f, 1.0f);

        float delayOffset = 0.0f;

        switch (spreadDirection_) {
            case SpreadDirection::LowToHigh:
                delayOffset = position * spread;
                break;
            case SpreadDirection::HighToLow:
                delayOffset = (1.0f - position) * spread;
                break;
            case SpreadDirection::CenterOut:
                delayOffset = std::abs(position - 0.5f) * 2.0f * spread;
                break;
            case SpreadDirection::EdgesIn:
                delayOffset = (1.0f - std::abs(position - 0.5f) * 2.0f) * spread;
                break;
            case SpreadDirection::Cross:
                delayOffset = (rightChannel ? 1.0f - position : position) * spread;
                break;
        }

        return baseDelay + delayOffset;
    }

    /// Per-channel scratch for readDelayedSpectrum (sized in prepare)
    struct DelayedSpectrum {
        std::vector<float> magNew;   ///< newer frame's magnitude (peak picking)
        std::vector<float> advance;  ///< phase advance per hop, locked to the region's peak
        std::vector<float> mag;      ///< delayed magnitude
        std::vector<float> phase;    ///< delayed phase
        // Bulk (SIMD) polar conversion scratch, block-rate audit T5.71: the frame's
        // per-bin atan2 / sqrt / sin / cos run through computePolarBulk and
        // reconstructCartesianBulk instead of one scalar call per bin
        std::vector<float> magOld;           ///< older frame's magnitude
        std::vector<float> phaseNew;         ///< newer frame's phase
        std::vector<float> phaseOld;         ///< older frame's phase
        std::vector<float> step;             ///< signed hops from the nearer frame (pass 1 -> pass 3)
        std::vector<float> complexNew;       ///< newer frame, interleaved re / im
        std::vector<float> complexOld;       ///< older frame, interleaved re / im
        std::vector<float> feedbackMag;      ///< fed-back magnitude
        std::vector<float> feedbackComplex;  ///< fed-back value, interleaved re / im
    };

    /// Bins quieter than this are never peaks (silence keeps per-bin advances)
    static constexpr float kPeakFloor = 1e-9f;

    /// @brief Give every bin the phase advance of its region's peak, and note that peak
    ///        in regionPeak_. A region runs from one peak of @p mag to the lowest bin
    ///        between it and the next.
    void lockAdvanceToPeaks(const std::vector<float>& mag, std::vector<float>& advance,
                            std::size_t numBins) noexcept {
        std::size_t peakCount = 0;
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float m = mag[bin];
            // Branch-free (every comparison evaluated, the neighbour index clamped):
            // on noise, whether a bin is a peak is a coin toss
            const auto aboveLeft = static_cast<std::size_t>(bin == 0) |
                                   static_cast<std::size_t>(m > mag[bin == 0 ? 0 : bin - 1]);
            const auto notBelowRight =
                static_cast<std::size_t>(bin + 1 == numBins) |
                static_cast<std::size_t>(m >= mag[bin + 1 == numBins ? bin : bin + 1]);
            peaks_[peakCount] = bin;
            peakCount += aboveLeft & notBelowRight & static_cast<std::size_t>(m > kPeakFloor);
        }
        for (std::size_t bin = 0; bin < numBins; ++bin) regionPeak_[bin] = bin;
        if (peakCount > 0) {
            for (std::size_t bin = 0; bin < peaks_[0]; ++bin) {
                advance[bin] = advance[peaks_[0]];
                regionPeak_[bin] = peaks_[0];
            }
            for (std::size_t p = 0; p + 1 < peakCount; ++p) {
                const std::size_t left = peaks_[p];
                const std::size_t right = peaks_[p + 1];
                std::size_t lowest = left;
                float lowestMag = mag[left];
                for (std::size_t bin = left + 1; bin < right; ++bin) {
                    if (mag[bin] < lowestMag) {
                        lowest = bin;
                        lowestMag = mag[bin];
                    }
                }
                // (left, lowest] belongs to the left peak, (lowest, right) to the right one
                for (std::size_t bin = left + 1; bin <= lowest; ++bin) {
                    advance[bin] = advance[left];
                    regionPeak_[bin] = left;
                }
                for (std::size_t bin = lowest + 1; bin < right; ++bin) {
                    advance[bin] = advance[right];
                    regionPeak_[bin] = right;
                }
            }
            for (std::size_t bin = peaks_[peakCount - 1] + 1; bin < numBins; ++bin) {
                advance[bin] = advance[peaks_[peakCount - 1]];
                regionPeak_[bin] = peaks_[peakCount - 1];
            }
        }
    }

    /// @brief Read one channel's spectrum at each bin's fractional frame delay
    ///        (delayFrames) into out.mag / out.phase
    ///
    /// Most delay times fall between two STFT frames. Blending the frames' complex
    /// values linearly cancels: at 50 % overlap a bin's phase turns by up to pi per
    /// hop, so the blend lost ~5 dB at the 250 ms default. Instead the magnitude is
    /// blended, and the phase steps back from the newer frame by the fraction of
    /// the phase advance between the two frames, as a phase vocoder does. The
    /// advance is measured at each spectral peak and shared by every bin in the
    /// peak's region (phase locking): 50 % overlap only resolves a component within
    /// one bin of a bin's centre, and a window's main lobe spans three or more, so per-bin
    /// estimates came out +1.3 dB on a steady tone. Locked, the bins around a
    /// component turn together, which is a time shift of that component. A
    /// whole-frame delay reads the newer frame unchanged.
    void readDelayedSpectrum(const std::vector<float>& ring,
                             const std::vector<float>& delayFrames,
                             DelayedSpectrum& out, std::size_t numBins) noexcept {
        // Pass 1: newer-frame magnitude and phase, blended magnitude, and each
        // bin's own true phase advance per hop (expected plus wrapped deviation).
        // The two frames' values are gathered first and turned polar in bulk.
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const auto newer = static_cast<std::size_t>(delayFrames[bin]);
            const float* frameNew = ringFrame(ring, newer);
            const float* frameOld = ringFrame(ring, newer + 1);
            out.complexNew[2 * bin] = frameNew[2 * bin];
            out.complexNew[2 * bin + 1] = frameNew[2 * bin + 1];
            out.complexOld[2 * bin] = frameOld[2 * bin];
            out.complexOld[2 * bin + 1] = frameOld[2 * bin + 1];
        }
        computePolarBulk(out.complexNew.data(), numBins, out.magNew.data(), out.phaseNew.data());
        computePolarBulk(out.complexOld.data(), numBins, out.magOld.data(), out.phaseOld.data());
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float binDelay = delayFrames[bin];
            const auto newer = static_cast<std::size_t>(binDelay);
            const float frac = binDelay - static_cast<float>(newer);

            const float magNew = out.magNew[bin];
            const float magOld = out.magOld[bin];
            const float phaseNew = out.phaseNew[bin];
            const float phaseOld = out.phaseOld[bin];

            const float expected = kTwoPi * static_cast<float>(bin) * static_cast<float>(hopSize_)
                                 / static_cast<float>(fftSize_);
            float deviation = phaseNew - phaseOld - expected;
            deviation -= kTwoPi * std::round(deviation / kTwoPi);

            // Magnitude and phase come from the nearer frame, so the phase is never
            // projected more than half a hop (pass 3 steps it by its signed
            // distance). Blending the two magnitudes instead dimmed the echo of a
            // note onset, which the older frame holds less of, by up to 3.5 dB.
            const bool newerIsNearer = frac <= 0.5f;
            out.phase[bin] = newerIsNearer ? phaseNew : phaseOld;
            out.mag[bin] = newerIsNearer ? magNew : magOld;
            out.advance[bin] = expected + deviation;
            out.step[bin] = newerIsNearer ? -frac : (1.0f - frac);
        }

        // Pass 2: lock every bin to the advance of its region's peak
        lockAdvanceToPeaks(out.magNew, out.advance, numBins);

        // Pass 3: step each bin's phase from its nearer frame by the locked advance:
        // back by frac from the newer frame, forward by (1 - frac) from the older
        // (the step pass 1 took from the same frac: binDelay >= 0, so its truncation is the floor)
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            out.phase[bin] += out.step[bin] * out.advance[bin];
        }

        // Pass 4: identity phase locking. A component spans several bins (the
        // window's main lobe); with Spread they read different frames, so their
        // phases no longer line up and the component partly cancelled itself in
        // the resynthesis (-1.4 to -5.6 dB depending on the exact spread, measured
        // 2026-11-23). Every bin of a region takes its phase relative to the peak
        // from the PEAK's nearer frame, so the component leaves whole at the peak's
        // timing; each bin keeps its own delayed magnitude. With no spread every
        // bin reads the peak's frame already, and this changes nothing.
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const std::size_t peak = regionPeak_[bin];
            if (peak == bin) continue;
            const float peakDelay = delayFrames[peak];
            const auto peakNewer = static_cast<std::size_t>(peakDelay);
            const std::size_t peakFrame =
                peakNewer + ((peakDelay - static_cast<float>(peakNewer)) <= 0.5f ? 0u : 1u);
            // Pass 1 already holds the phase of every frame it read: the peak's
            // nearer frame, and the bin's own two frames (with no spread, peakFrame
            // is one of them); only a bin more than a frame from its peak reads again.
            const auto binNewer = static_cast<std::size_t>(delayFrames[bin]);
            float phaseBin = 0.0f;
            if (peakFrame == binNewer) {
                phaseBin = out.phaseNew[bin];
            } else if (peakFrame == binNewer + 1u) {
                phaseBin = out.phaseOld[bin];
            } else {
                const float* frame = ringFrame(ring, peakFrame);
                phaseBin = std::atan2(frame[2 * bin + 1], frame[2 * bin]);
            }
            const float phasePeak = peakFrame == peakNewer ? out.phaseNew[peak] : out.phaseOld[peak];
            out.phase[bin] = out.phase[peak] + (phaseBin - phasePeak);
        }
    }

    /// @brief Calculate tilted feedback gain for a specific bin
    /// The tilt is laid over 0 Hz to the 44.1 kHz Nyquist (22.05 kHz) at every
    /// rate: the position is the bin of the configured size at 44.1 kHz over its
    /// half size; bins above 22.05 kHz take the top value.
    [[nodiscard]] float calculateTiltedFeedback(std::size_t bin,
                                                std::size_t numBins,
                                                float globalFeedback,
                                                float tilt) const noexcept {
        if (numBins <= 1) return globalFeedback;

        const float refBin = static_cast<float>(bin) * refBinScale_;
        const float normalizedBin = std::min(refBin / (static_cast<float>(configuredFFTSize_) * 0.5f), 1.0f);
        // tilt: -1.0 = full low bias, 0.0 = uniform, +1.0 = full high bias
        const float tiltFactor = 1.0f + tilt * (normalizedBin - 0.5f) * 2.0f;
        return std::clamp(globalFeedback * tiltFactor, 0.0f, kMaxFeedback);
    }

    /// @brief Apply diffusion blur to magnitude spectrum
    void applyDiffusion(const SpectralBuffer& input,
                        float diffusionAmount) noexcept {
        const std::size_t numBins = input.numBins();
        if (numBins < 3 || diffusionAmount < 0.001f) return;

        // 3-tap blur kernel
        const float side = diffusionAmount * 0.25f;
        const float center = 1.0f - diffusionAmount * 0.5f;

        // Store original magnitudes
        for (std::size_t i = 0; i < numBins; ++i) {
            blurredMag_[i] = input.getMagnitude(i);
        }

        // Apply blur (skip edges)
        for (std::size_t i = 1; i < numBins - 1; ++i) {
            blurredMag_[i] = input.getMagnitude(i - 1) * side +
                             input.getMagnitude(i) * center +
                             input.getMagnitude(i + 1) * side;
        }
    }

    /// @brief The phase each bin of @p frozen turns by per hop: what it turned from
    ///        @p previous to @p current, its frequency times the hop up to whole turns,
    ///        which change nothing. The bins of a partial keep turning together: a small
    ///        difference between their own estimates would pull them apart during a long
    ///        freeze. @p mag is scratch.
    void estimateFrozenAdvance(const SpectralBuffer& current, const SpectralBuffer& previous,
                               const SpectralBuffer& frozen, std::vector<float>& mag,
                               std::vector<float>& advance, std::size_t numBins) noexcept {
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            advance[bin] = current.getPhase(bin) - previous.getPhase(bin);
            mag[bin] = frozen.getMagnitude(bin);
        }
        lockAdvanceToPeaks(mag, advance, numBins);
    }

    /// @brief Turn each bin of a frozen spectrum by its phase advance per hop
    static void advanceFrozenPhases(SpectralBuffer& frozen, const std::vector<float>& advance,
                                    std::size_t numBins) noexcept {
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float phase = frozen.getPhase(bin) + advance[bin];
            frozen.setPhase(bin, phase - kTwoPi * std::round(phase / kTwoPi));
        }
    }

    /// @brief Crossfade one channel's delayed spectrum (out.mag / out.phase) to its
    ///        frozen one by freezeCrossfade_. While both sound they are added as complex
    ///        values: each keeps its own phase advance, and so its own pitch.
    void mixFrozenSpectrum(const SpectralBuffer& frozen, DelayedSpectrum& out,
                           std::size_t numBins) const noexcept {
        const float frozenGain = freezeCrossfade_;
        const float delayedGain = 1.0f - frozenGain;
        if (delayedGain > 0.0f) {
            reconstructCartesianBulk(out.mag.data(), out.phase.data(), numBins, out.complexOld.data());
        }
        // Phase 2.2: the slow drift, with slight frequency variation: higher bins drift
        // slightly faster for more natural evolution, laid over 0 Hz to 22.05 kHz (the
        // configured size at 44.1 kHz)
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float refBin = static_cast<float>(bin) * refBinScale_;
            const float binFactor =
                1.0f + std::min(0.5f * refBin / (static_cast<float>(configuredFFTSize_) * 0.5f + 1.0f), 0.5f);
            out.mag[bin] = frozen.getMagnitude(bin);
            out.phase[bin] = frozen.getPhase(bin) + freezePhaseDrift_ * binFactor;
        }
        if (delayedGain <= 0.0f) return;  // fully frozen: new input has no effect on the output
        reconstructCartesianBulk(out.mag.data(), out.phase.data(), numBins, out.complexNew.data());
        for (std::size_t i = 0; i < 2 * numBins; ++i) {
            out.complexNew[i] = delayedGain * out.complexOld[i] + frozenGain * out.complexNew[i];
        }
        computePolarBulk(out.complexNew.data(), numBins, out.mag.data(), out.phase.data());
    }

    /// @brief Process one spectral frame, first stage (see process()): every
    ///        parameter the frame uses is read here, at the frame's last sample;
    ///        finishSpectralFrame() completes it from those values.
    void beginSpectralFrame(SpectralBuffer& inputL, SpectralBuffer& inputR) noexcept {
        const std::size_t numBins = inputL.numBins();
        if (numBins == 0) return;

        // Get smoothed parameters
        const float baseDelay = baseDelaySmoother_.process();
        const float spread = spreadSmoother_.process();
        frameFeedback_ = feedbackSmoother_.process();
        frameTilt_ = tiltSmoother_.process();
        frameDiffusion_ = diffusionSmoother_.process();
        frameStereoWidth_ = stereoWidthSmoother_.process();

        // =====================================================================
        // Frame-Continuous Phase Update (Random Walk) for Stereo Decorrelation
        // =====================================================================
        // Uses a random walk approach where phase drifts smoothly with small
        // random increments. This creates stereo decorrelation without
        // discontinuities at frame boundaries.
        for (std::size_t i = 0; i < numBins && i < stereoPhaseL_.size(); ++i) {
            // Random walk for stereo decorrelation
            stereoPhaseL_[i] += (rng_.nextUnipolar() - 0.5f) * walkPerFrame_;
            stereoPhaseR_[i] += (rng_.nextUnipolar() - 0.5f) * walkPerFrame_;

            // Soft clamp to prevent unbounded growth while maintaining smoothness
            constexpr float kMaxPhase = kPi;

            if (std::abs(stereoPhaseL_[i]) > kMaxPhase) {
                stereoPhaseL_[i] *= walkClampDecay_;
            }
            if (std::abs(stereoPhaseR_[i]) > kMaxPhase) {
                stereoPhaseR_[i] *= walkClampDecay_;
            }
        }

        // Handle freeze transition. Without a previous frame (the spectra were cleared) a
        // freeze starts anew, whatever it held before
        const bool freezing = freezeEnabled_;
        if (freezing && (!wasFrozen_ || !havePreviousInput_)) {
            // Just entered freeze: capture current spectrum, and the phase each bin turned
            // by in the last hop
            for (std::size_t i = 0; i < numBins; ++i) {
                frozenSpectrumL_.setMagnitude(i, inputL.getMagnitude(i));
                frozenSpectrumL_.setPhase(i, inputL.getPhase(i));
                frozenSpectrumR_.setMagnitude(i, inputR.getMagnitude(i));
                frozenSpectrumR_.setPhase(i, inputR.getPhase(i));
            }
            // The first frame after the spectra were cleared has no frame before it: its
            // turn is the one to the next frame, taken there
            frozenAdvancePending_ = !havePreviousInput_;
            if (!frozenAdvancePending_) {
                estimateFrozenAdvance(inputL, previousInputL_, frozenSpectrumL_, delayedL_.mag, frozenAdvanceL_, numBins);
                estimateFrozenAdvance(inputR, previousInputR_, frozenSpectrumR_, delayedR_.mag, frozenAdvanceR_, numBins);
            }
            freezeCrossfade_ = 0.0f;
            freezePhaseDrift_ = 0.0f;  // Reset phase drift when entering freeze
        } else if (freezeCrossfade_ > 0.0f) {
            // Still sounding, the fade back out included: turn every bin by its advance, so
            // that successive frames add up to the frozen partials. A frame repeated
            // unchanged is periodic in the hop and sounds at multiples of sampleRate / hop
            // whatever was frozen (Laroche and Dolson, "New phase-vocoder techniques for
            // pitch-shifting, harmonizing and other exotic effects", IEEE WASPAA 1999,
            // sections 3.1 and 3.5).
            if (frozenAdvancePending_) {
                frozenAdvancePending_ = false;
                estimateFrozenAdvance(inputL, previousInputL_, frozenSpectrumL_, delayedL_.mag, frozenAdvanceL_, numBins);
                estimateFrozenAdvance(inputR, previousInputR_, frozenSpectrumR_, delayedR_.mag, frozenAdvanceR_, numBins);
            }
            advanceFrozenPhases(frozenSpectrumL_, frozenAdvanceL_, numBins);
            advanceFrozenPhases(frozenSpectrumR_, frozenAdvanceR_, numBins);
        }
        // Kept as complex values: only a frame whose turn a freeze takes needs its phases
        std::copy_n(std::as_const(inputL).data(), numBins, previousInputL_.data());
        std::copy_n(std::as_const(inputR).data(), numBins, previousInputR_.data());
        havePreviousInput_ = true;
        wasFrozen_ = freezing;

        // Update freeze crossfade
        if (freezing && freezeCrossfade_ < 1.0f) {
            freezeCrossfade_ = std::min(1.0f, freezeCrossfade_ + freezeCrossfadeIncrement_);
        } else if (!freezing && freezeCrossfade_ > 0.0f) {
            freezeCrossfade_ = std::max(0.0f, freezeCrossfade_ - freezeCrossfadeIncrement_);
        }

        // Phase 2.2: Accumulate phase drift when fully frozen
        // This prevents static resonance by slowly evolving the frozen spectrum
        if (freezing && freezeCrossfade_ >= 0.99f) {
            freezePhaseDrift_ += driftPerFrame_;
            // Wrap to prevent float precision issues over long freezes
            if (freezePhaseDrift_ > kTwoPi) {
                freezePhaseDrift_ -= kTwoPi;
            }
        }

        // Per-bin delay time in frames
        const float frameRate = static_cast<float>(sampleRate_) /
                                static_cast<float>(hopSize_);
        advanceRandomCurve(1000.0f / frameRate, spread);
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float binDelayMs = calculateBinDelayMs(bin, numBins, baseDelay, spread);
            // ONE FRAME of the requested delay is spent by the loop itself. The
            // read below happens BEFORE this frame's write, and DelayLine::read(0)
            // returns the most recent write (primitives/delay_line.h:287-300), so
            // a value written at frame n is read back at frame n + 1 + d: the
            // realized delay is d + 1 frames, not d. Uncompensated, every echo
            // lands one hop late - 10.7 ms at the 1024-point default and 42.7 ms
            // at 4096 points, which for a TEMPO-SYNCED delay is an audible,
            // FFT-size-dependent offset from the beat the user selected.
            // Clamped at zero, so the shortest realizable delay stays the one
            // frame the loop structurally costs.
            binDelayFrames_[bin] =
                std::max(0.0f, (binDelayMs / 1000.0f) * frameRate - 1.0f);
        }
        // Cross gives the right channel its own (mirrored) layout
        const bool cross = spreadDirection_ == SpreadDirection::Cross;
        if (cross) {
            for (std::size_t bin = 0; bin < numBins; ++bin) {
                const float binDelayMs =
                    calculateBinDelayMs(bin, numBins, baseDelay, spread, /*rightChannel=*/true);
                binDelayFramesR_[bin] = std::max(0.0f, (binDelayMs / 1000.0f) * frameRate - 1.0f);
            }
        }

        // Read the delayed spectra (before this frame's write, see above): the
        // left one here, the right one in finishSpectralFrame()
        readDelayedSpectrum(delayRingL_, binDelayFrames_, delayedL_, numBins);
        frameFreezing_ = freezing;
        frameCross_ = cross;
    }

    /// @brief Process one spectral frame, second stage (see process()): from the
    ///        values beginSpectralFrame() read, whatever setter ran since
    void finishSpectralFrame(SpectralBuffer& inputL, SpectralBuffer& inputR,
                             SpectralBuffer& outputL, SpectralBuffer& outputR) noexcept {
        const std::size_t numBins = inputL.numBins();
        if (numBins == 0) return;
        const float feedback = frameFeedback_;
        const float tilt = frameTilt_;
        const float diffusion = frameDiffusion_;
        const float stereoWidth = frameStereoWidth_;
        const bool freezing = frameFreezing_;

        readDelayedSpectrum(delayRingR_, frameCross_ ? binDelayFramesR_ : binDelayFrames_, delayedR_, numBins);

        // Feedback soft limiter, in the signal's own (time-domain) scale (R-057).
        // tanh() on raw FFT magnitudes (FFT::forward is unnormalised: a sine of
        // amplitude A peaks near A * fftSize / 4) clamped every strong bin to ~1
        // and put echo 2 ~33 dB below echo 1 at 90 % feedback. A per-bin limiter
        // cannot bound feedback above unity either: every weak bin keeps growing
        // until it saturates on its own, flattening the echo into broadband noise.
        // So the whole frame gets one gain: its RMS (Parseval, sqrt-Hann window,
        // mean(w^2) = 1/2, so sum|X|^2 over the half spectrum ~= fftSize^2 *
        // rms^2 / 4) is soft-limited with C * tanh(rms / C). Near-linear at
        // normal levels, smooth (always applied, so no switch when feedback
        // drops), spectrum preserved.
        float feedbackPowL = 0.0f;
        float feedbackPowR = 0.0f;
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float binFeedback = calculateTiltedFeedback(bin, numBins,
                                                              feedback, tilt);
            const float fbL = delayedL_.mag[bin] * binFeedback;
            const float fbR = delayedR_.mag[bin] * binFeedback;
            delayedL_.feedbackMag[bin] = fbL;
            delayedR_.feedbackMag[bin] = fbR;
            feedbackPowL += fbL * fbL;
            feedbackPowR += fbR * fbR;
        }
        const float feedbackRms = std::sqrt(std::max(feedbackPowL, feedbackPowR) * 4.0f) /
                                  static_cast<float>(fftSize_);
        const float feedbackLimitGain =
            feedbackRms > 1e-9f
                ? kFeedbackLimitRms * std::tanh(feedbackRms / kFeedbackLimitRms) / feedbackRms
                : 1.0f;

        // Apply feedback with the frame-wide soft limit computed above, and turn it
        // complex at the delayed phase, in bulk
        for (DelayedSpectrum* d : {&delayedL_, &delayedR_}) {
            for (std::size_t bin = 0; bin < numBins; ++bin) d->feedbackMag[bin] *= feedbackLimitGain;
            reconstructCartesianBulk(d->feedbackMag.data(), d->phase.data(), numBins,
                                     d->feedbackComplex.data());
        }

        // Freeze: the frozen spectrum takes over from the delayed one, which the
        // feedback above no longer needs
        if (freezeCrossfade_ > 0.0f) {
            mixFrozenSpectrum(frozenSpectrumL_, delayedL_, numBins);
            mixFrozenSpectrum(frozenSpectrumR_, delayedR_, numBins);
        }

        // This frame's row of the delay rings
        float* const writeL = delayRingL_.data() + ringWrite_ * ringStride_;
        float* const writeR = delayRingR_.data() + ringWrite_ * ringStride_;

        // Process each bin
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            // The input as complex (real + imaginary) for delay line storage: the
            // analysis frame's own values. This avoids phase wrapping issues during
            // linear interpolation.
            const float inputRealL = inputL.getReal(bin);
            const float inputImagL = inputL.getImag(bin);
            const float inputRealR = inputR.getReal(bin);
            const float inputImagR = inputR.getImag(bin);

            const float feedbackRealL = delayedL_.feedbackComplex[2 * bin];
            const float feedbackImagL = delayedL_.feedbackComplex[2 * bin + 1];
            const float feedbackRealR = delayedR_.feedbackComplex[2 * bin];
            const float feedbackImagR = delayedR_.feedbackComplex[2 * bin + 1];

            // Only write to delay lines when not frozen
            // This ensures freeze truly ignores new input
            if (!freezing) {
                // Write complex values (input + feedback) to delay lines
                writeL[2 * bin] = inputRealL + feedbackRealL;
                writeL[2 * bin + 1] = inputImagL + feedbackImagL;
                writeR[2 * bin] = inputRealR + feedbackRealR;
                writeR[2 * bin + 1] = inputImagR + feedbackImagR;
            }

            // Output is the delayed magnitude and phase (the frozen ones in a freeze)
            const float outMagL = delayedL_.mag[bin];
            const float outMagR = delayedR_.mag[bin];
            float outPhaseL = delayedL_.phase[bin];
            float outPhaseR = delayedR_.phase[bin];

            // Phase 3.2: Apply stereo decorrelation using frame-continuous phase
            // Uses smoothly interpolating phase offsets instead of per-frame random values
            // to avoid clicks at frame boundaries
            if (stereoWidth > 0.001f) {
                // Scale the smoothed per-bin phase offsets by stereo width
                const float stereoScaleL = stereoPhaseL_[bin] * stereoWidth;
                const float stereoScaleR = stereoPhaseR_[bin] * stereoWidth;
                outPhaseL += stereoScaleL;
                outPhaseR -= stereoScaleR;  // Opposite direction for maximum decorrelation
            }

            // Set output spectrum
            outputL.setMagnitude(bin, outMagL);
            outputL.setPhase(bin, outPhaseL);
            outputR.setMagnitude(bin, outMagR);
            outputR.setPhase(bin, outPhaseR);
        }
        if (!freezing) ringWrite_ = (ringWrite_ + 1) & (ringRows_ - 1);

        // Apply diffusion magnitude blur if enabled
        // This spreads energy across neighboring frequency bins
        if (diffusion > 0.001f) {
            applyDiffusion(outputL, diffusion);
            for (std::size_t i = 0; i < numBins; ++i) {
                outputL.setMagnitude(i, blurredMag_[i]);
            }
            applyDiffusion(outputR, diffusion);
            for (std::size_t i = 0; i < numBins; ++i) {
                outputR.setMagnitude(i, blurredMag_[i]);
            }
        }
    }

    // =========================================================================
    // State
    // =========================================================================

    double sampleRate_ = 44100.0;
    std::size_t maxBlockSize_ = 512;
    bool prepared_ = false;

    // Random number generator for phase randomization. prepare() and reset() seed it
    // from rngSeed_, so a render does not depend on the object's address.
    static constexpr uint32_t kDefaultRngSeed = 0x5DE1A7u;
    uint32_t rngSeed_ = kDefaultRngSeed;
    Xorshift32 rng_{kDefaultRngSeed};

    // FFT Configuration
    std::size_t fftSize_ = kDefaultFFTSize;           ///< ACTIVE size in use
    std::size_t hopSize_ = kDefaultFFTSize / 2;       // 50% overlap
    std::size_t requestedFFTSize_ = kDefaultFFTSize;  ///< last setFFTSize() (configured), applied by process()
    std::size_t configuredFFTSize_ = kDefaultFFTSize; ///< configured size in use (the 44.1 kHz frame)
    std::size_t wetPrefill_ = kDefaultFFTSize;        ///< wet FIFO pre-fill: the first echo's fixed lateness
    std::size_t reservedMinFFTSize_ = kMinFFTSize;            ///< setReservedFFTSizeRange(), configured
    std::size_t reservedMaxFFTSize_ = kMaxConfiguredFFTSize;  ///< setReservedFFTSizeRange(), configured
    std::size_t preparedMinReserved_ = kMinFFTSize;           ///< the range prepare() reserved storage for
    std::size_t preparedMaxReserved_ = kMaxConfiguredFFTSize;
    // Reference geometry (applyFFTSize): (configuredHop / 44.1 kHz) / (activeHop / fs)
    float refBinScale_ = 1.0f;

    // Wet fade-out before a live FFT size switch (applyWetSwitchFade)
    static constexpr float kFFTSwitchFadeMs = 10.0f;
    float wetSwitchGain_ = 1.0f;
    float wetSwitchStep_ = 1.0f;

    // STFT Analysis (stereo)
    STFT stftL_;
    STFT stftR_;

    // Overlap-Add Synthesis (stereo)
    OverlapAdd overlapAddL_;
    OverlapAdd overlapAddR_;

    // Spectral Buffers
    SpectralBuffer inputSpectrumL_;
    SpectralBuffer inputSpectrumR_;
    SpectralBuffer outputSpectrumL_;
    SpectralBuffer outputSpectrumR_;
    SpectralBuffer frozenSpectrumL_;
    SpectralBuffer frozenSpectrumR_;
    SpectralBuffer previousInputL_;  ///< the input frame before the current one (freeze entry)
    SpectralBuffer previousInputR_;

    // Per-Bin Delay Lines for Complex Values (stereo)
    // We delay real and imaginary parts instead of magnitude and phase
    // to avoid phase wrapping issues during linear interpolation.
    // When phase wraps from +π to -π, linear interpolation produces incorrect
    // values (e.g., interp(3.1, -3.1, 0.5) = 0.0 instead of ~±π).
    // Complex interpolation handles this correctly.
    // Stored frame-major (block-rate audit T5.71): one ring per channel, a row per
    // frame holding every active bin's re / im side by side, so a frame's reads and
    // its write walk memory in order instead of touching 4 lines per bin.
    std::vector<float> delayRingL_;
    std::vector<float> delayRingR_;
    std::size_t ringRows_ = 0;         ///< rows of the active size (power of two)
    std::size_t ringStride_ = 0;       ///< floats per row: 2 x active bins
    std::size_t ringMaxDelay_ = 0;     ///< longest readable delay in frames
    std::size_t ringWrite_ = 0;        ///< row the next frame is written to
    std::size_t ringClearCursor_ = 0;  ///< floats continueIncrementalReset() has cleared (L, then R)

    // Parameters
    float maxDelayMs_ = kMaxDelayMs;  ///< prepare()'s maxDelayMs
    float baseDelayMs_ = kDefaultDelayMs;
    float spreadMs_ = 0.0f;
    SpreadDirection spreadDirection_ = SpreadDirection::LowToHigh;
    SpreadCurve spreadCurve_ = SpreadCurve::Linear;  // Phase 3.1: Default to linear
    // Random curve state (resetRandomCurve / advanceRandomCurve)
    Xorshift32 randomCurveRng_{kRandomCurveSeed};
    std::array<float, detail::kSpreadScatterBands> randomFrom_{};
    std::array<float, detail::kSpreadScatterBands> randomTo_{};
    std::array<float, detail::kSpreadScatterBands> randomNow_{};
    float randomPhase_ = 0.0f;
    float feedback_ = 0.0f;
    float feedbackTilt_ = 0.0f;
    float diffusion_ = 0.0f;
    float dryWetMix_ = kDefaultDryWet;
    float stereoWidth_ = 0.0f;  // Phase 3.2: Stereo decorrelation amount
    bool freezeEnabled_ = false;

    // Tempo Sync State (spec 041)
    TimeMode timeMode_ = TimeMode::Free;  // Default to free (ms) mode
    int noteValueIndex_ = 4;              // Default to 1/8 note (index 4)
    bool syncSnapPending_ = false;        // snapParameters() ran; next process() snaps the synced delay

    // Parameter Smoothers
    OnePoleSmoother baseDelaySmoother_;
    OnePoleSmoother spreadSmoother_;
    OnePoleSmoother feedbackSmoother_;
    OnePoleSmoother tiltSmoother_;
    OnePoleSmoother diffusionSmoother_;
    OnePoleSmoother dryWetSmoother_;

    // Freeze State
    bool wasFrozen_ = false;
    bool havePreviousInput_ = false;     ///< previousInputL_ / R_ hold a frame
    bool frozenAdvancePending_ = false;  ///< frozen without a previous frame: the next one tells the advance
    float freezeCrossfade_ = 0.0f;
    static constexpr float kFreezeCrossfadeTimeMs = 75.0f;  // 50-100ms per spec
    float freezeCrossfadeIncrement_ = 0.0f;
    std::vector<float> frozenAdvanceL_;  ///< phase each frozen bin turns by per hop (rad)
    std::vector<float> frozenAdvanceR_;

    // Phase 2.2: Phase drift during freeze to prevent static resonance
    // Accumulates slowly over time when frozen to add subtle variation
    float freezePhaseDrift_ = 0.0f;
    static constexpr float kPhaseDriftRate = 0.01f;  // Radians per frame at 44.1 kHz (slow drift)
    float driftPerFrame_ = kPhaseDriftRate;          // per frame at this rate (applyFFTSize)

    // =========================================================================
    // Stereo Decorrelation Phase System (Random Walk)
    // =========================================================================
    // Uses a random walk approach where phase drifts smoothly with small random
    // increments. This creates stereo decorrelation without discontinuities.
    //
    // Per-bin phase offsets for stereo width decorrelation (random walk values)
    std::vector<float> stereoPhaseL_;
    std::vector<float> stereoPhaseR_;

    // Random walk rate: small random increment per frame at 44.1 kHz (±0.04 radians max)
    static constexpr float kPhaseWalkRate = 0.04f;
    // Soft clamp of the walk beyond ±π: decay per frame at 44.1 kHz
    static constexpr float kPhaseWalkClampDecay = 0.995f;
    float walkPerFrame_ = kPhaseWalkRate;              // per frame at this rate (applyFFTSize)
    float walkClampDecay_ = kPhaseWalkClampDecay;      // per frame at this rate (applyFFTSize)

    // Stereo width parameter smoother
    OnePoleSmoother stereoWidthSmoother_;

    // Internal Buffers
    std::vector<float> tempBufferL_;
    std::vector<float> tempBufferR_;
    std::vector<float> dryBufferL_;
    std::vector<float> dryBufferR_;
    std::vector<float> blurredMag_;

    // Wet stream FIFO (ring): synthesized hops in, one block out per call,
    // fftSize samples behind the input
    std::vector<float> wetFifoL_;
    std::vector<float> wetFifoR_;
    std::size_t wetFifoRead_ = 0;
    std::size_t wetFifoCount_ = 0;

    // Fractional-frame read (readDelayedSpectrum)
    std::vector<float> binDelayFrames_;
    std::vector<float> binDelayFramesR_;  ///< right channel's layout, used only by SpreadDirection::Cross
    std::vector<std::size_t> peaks_;
    std::vector<std::size_t> regionPeak_;  ///< each bin's region peak (readDelayedSpectrum)
    DelayedSpectrum delayedL_;
    DelayedSpectrum delayedR_;

    // The frame in progress (process(): beginSpectralFrame -> finishSpectralFrame ->
    // synthesizeFrame, spread over the samples the wet FIFO's pre-fill leaves)
    enum class FrameStage : std::uint8_t { None, Finish, Synthesize };
    FrameStage pendingStage_ = FrameStage::None;  ///< the frame's next stage
    std::size_t stageSpacing_ = 0;                ///< samples between its stages
    float frameFeedback_ = 0.0f;                  ///< values beginSpectralFrame() read
    float frameTilt_ = 0.0f;
    float frameDiffusion_ = 0.0f;
    float frameStereoWidth_ = 0.0f;
    bool frameFreezing_ = false;
    bool frameCross_ = false;

    // Spread octave positions per bin of the largest active size (prepareSpreadPositions)
    std::size_t spreadTableSize_ = kMaxFFTSize;
    std::vector<float> spreadPosition_;     ///< Linear curve
    std::vector<float> spreadPositionLog_;  ///< Logarithmic curve
    std::vector<float> spreadPositionExp_;  ///< Exponential curve
    std::vector<std::uint8_t> spreadBand_;  ///< third-octave band (Scatter / Random)
};

} // namespace Krate::DSP

