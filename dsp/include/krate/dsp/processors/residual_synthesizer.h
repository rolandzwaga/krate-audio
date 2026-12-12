// ==============================================================================
// Layer 2: DSP Processor - Residual Synthesizer
// ==============================================================================
// Resynthesizes the noise (stochastic) component in real time from stored
// ResidualFrame data using FFT-domain spectral envelope shaping.
//
// Algorithm (per synthesis hop):
//   1. Generate white noise (fftSize samples) from deterministic PRNG (FR-013, FR-030)
//   2. Forward FFT the noise via fft_ into spectralBuffer_
//   3. Multiply noise spectrum by interpolated spectral envelope (FR-014)
//   4. Apply brightness tilt to envelope (FR-022)
//   5. Scale by frame energy * transient emphasis (FR-016, FR-023)
//   6. Feed shaped spectrum to OverlapAdd for overlap-add reconstruction
//
// Rates (block-rate audit T5.19, BR-064, BR-065, BR-187, BR-188):
//   - The band layout is in Hz at every rate: bin k sits at k x fs / N Hz, read
//     against the band tables as binHz / 22050 (residual_types.h); bins above
//     22.05 kHz get no envelope.
//   - The synthesizer runs its own overlap-add clock: a frame of
//     N = rateScaledPow2(1024, fs) samples (the same duration at every rate), hop
//     N / 2. loadFrame() LATCHES the frame; each load GRANTS the residual
//     llround(hopSeconds x fs) samples of sound, the samples the processor's frame
//     clock waits before the next load. While the grant lasts, a used-up hop is
//     followed by the next hop synthesized from the latched frame; when it runs out
//     without a new load, the output is 0. So the frames may arrive on any clock
//     (a 44.1 kHz analysis at a 96 kHz host, a 48 kHz analysis at 44.1 kHz) and the
//     noise stays continuous. The hop is a power of two on purpose: a hop equal to
//     the frame clock (557 samples at 48 kHz) would need a non-power-of-two FFT and
//     would break the Hann COLA sum.
//   - When the frame clock IS the synthesis hop (grant == hop: a 44.1 kHz analysis
//     at 44.1 kHz, live mode at 44.1 / 48 kHz), a load starts its hop at once,
//     exactly as before T5.19, so those renders do not move.
//
// Spec: specs/116-residual-noise-model/spec.md
// Covers: FR-013 to FR-020, FR-029, FR-030
// ==============================================================================

#pragma once

#include <krate/dsp/processors/residual_types.h>
#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/primitives/stft.h>           // OverlapAdd
#include <krate/dsp/primitives/spectral_buffer.h>
#include <krate/dsp/core/random.h>                // Xorshift32
#include <krate/dsp/core/rate_reference.h>        // rateScaledPow2, kVoicingReferenceRateHz

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Krate::DSP {

class ResidualSynthesizer {
public:
    /// PRNG seed constant -- reset on every prepare() for deterministic output (FR-030)
    static constexpr uint32_t kPrngSeed = 12345;

    /// Synthesis frame length at 44.1 kHz; other rates scale it by a power of two.
    static constexpr size_t kFftSizeAt44k1 = 1024;

    ResidualSynthesizer() noexcept = default;
    ~ResidualSynthesizer() noexcept = default;

    // Non-copyable, movable
    ResidualSynthesizer(const ResidualSynthesizer&) = delete;
    ResidualSynthesizer& operator=(const ResidualSynthesizer&) = delete;
    ResidualSynthesizer(ResidualSynthesizer&&) noexcept = default;
    ResidualSynthesizer& operator=(ResidualSynthesizer&&) noexcept = default;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    /// @brief Prepare for the host rate (allocates; never on the audio thread).
    /// The synthesis frame keeps its duration: N = rateScaledPow2(1024, fs), hop N / 2.
    /// The analysis geometry defaults to (fs, N, hopSeconds); setAnalysisGeometry()
    /// changes it without allocating.
    /// @param fs          Host sample rate in Hz
    /// @param hopSeconds  The analysis hop in seconds: the frame clock's period
    void prepare(double fs, double hopSeconds) noexcept
    {
        const size_t n = rateScaledPow2(kFftSizeAt44k1, fs);
        prepareBuffers(n, n / 2, fs);
        setAnalysisGeometry(fs, n, hopSeconds);
    }

    /// @brief Legacy prepare: synthesis N = fftSize, hop = hopSize at sampleRate;
    /// analysis geometry (sampleRate, fftSize, hopSize / sampleRate).
    void prepare(size_t fftSize, size_t hopSize, float sampleRate) noexcept
    {
        const double fs = static_cast<double>(sampleRate);
        prepareBuffers(fftSize, hopSize, fs);
        setAnalysisGeometry(fs, fftSize, fs > 0.0 ? static_cast<double>(hopSize) / fs : 0.0);
    }

    /// @brief The rate, FFT size and hop the frames were analysed with (real-time
    /// safe, no allocation). The level of a frame is scaled for its analysis
    /// geometry, and each loadFrame() grants llround(hopSeconds x fs) samples.
    void setAnalysisGeometry(double analysisRate, size_t analysisFftSize, double hopSeconds) noexcept
    {
        analysisRate_ = analysisRate > 0.0 ? analysisRate : sampleRate_;
        analysisFftSize_ = analysisFftSize > 0 ? analysisFftSize : fftSize_;
        const long long grant = std::llround(std::max(hopSeconds, 0.0) * sampleRate_);
        grantSamples_ = static_cast<size_t>(std::max(grant, 1LL));
        // Exactly 1 by a branch at fs == fsA (the fast-math rule), sqrt(fs / fsA) elsewhere.
        levelRateScale_ = (analysisRate_ == sampleRate_)
            ? 1.0f
            : static_cast<float>(std::sqrt(sampleRate_ / analysisRate_));
        clocksAgree_ = (grantSamples_ == hopSize_);
    }

    void reset() noexcept
    {
        overlapAdd_.reset();
        rng_.seed(kPrngSeed);
        frameLoaded_ = false;
        cursor_ = 0;
        grantRemaining_ = 0;
        transientPending_ = false;
        std::fill(outputBuffer_.begin(), outputBuffer_.end(), 0.0f);
    }

    // =========================================================================
    // Frame Loading (Real-Time Safe)
    // =========================================================================

    /// @brief Latch a frame and grant it one frame-clock period of sound. The
    /// frame starts a hop at once when nothing is playing, when the current hop is
    /// used up, or when the frame clock is the synthesis hop (as before T5.19);
    /// otherwise the running hop plays to its end and the next hop is this frame's.
    void loadFrame(
        const ResidualFrame& frame,
        float brightness = 0.0f,
        float transientEmphasis = 0.0f) noexcept
    {
        if (!prepared_)
            return;

        ++loadFrameCallCount_;

        latchedFrame_ = frame;
        latchedBrightness_ = brightness;
        latchedEmphasis_ = transientEmphasis;
        transientPending_ = frame.transientFlag && transientEmphasis > 0.0f;
        grantRemaining_ = grantSamples_;

        if (!frameLoaded_ || cursor_ >= hopSize_ || clocksAgree_)
            synthesizeHop();

        frameLoaded_ = true;
    }

    // =========================================================================
    // Audio Output (Real-Time Safe)
    // =========================================================================
    // SC-007 Audit (2026-03-04, implementation agent; T5.19 re-checked):
    // loadFrame(), process(), processBlock(), setAnalysisGeometry() use ONLY
    // pre-allocated buffers:
    //   - noiseBuffer_ (vector, sized in prepare())
    //   - envelopeBuffer_ (vector, sized in prepare())
    //   - outputBuffer_ (vector, sized in prepare())
    //   - spectralBuffer_ (SpectralBuffer, prepared in prepare())
    //   - fft_ (FFT, prepared in prepare())
    //   - overlapAdd_ (OverlapAdd, prepared in prepare())
    //   - rng_ (Xorshift32, no alloc)
    // No std::vector::push_back(), new, malloc, or container resize in these paths.
    // No locks, exceptions, or I/O. All real-time safe.

    /// @param feedbackVelocity Resonator feedback velocity (unused by residual model,
    ///        accepted for unified exciter interface FR-015).
    [[nodiscard]] float process(float /*feedbackVelocity*/) noexcept
    {
        if (!frameLoaded_)
            return 0.0f;

        if (grantRemaining_ == 0)
        {
            // The grant ran out without a new load: silence, and the hop is used up.
            cursor_ = hopSize_;
            return 0.0f;
        }

        if (cursor_ >= hopSize_)
            synthesizeHop();

        const float out = outputBuffer_[cursor_++];
        --grantRemaining_;

        if (cursor_ >= hopSize_ && grantRemaining_ > 0)
            synthesizeHop();

        return out;
    }

    void processBlock(float* output, size_t numSamples) noexcept
    {
        for (size_t i = 0; i < numSamples; ++i)
            output[i] = process(0.0f);
    }

    // =========================================================================
    // Query
    // =========================================================================

    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }
    [[nodiscard]] size_t fftSize() const noexcept { return fftSize_; }
    [[nodiscard]] size_t hopSize() const noexcept { return hopSize_; }

    /// @brief True if already prepared for exactly these sizes.
    /// Callers on the audio thread use this to skip prepare() (which allocates)
    /// when the incoming analysis carries the sizes already prepared. (WI-3)
    [[nodiscard]] bool isPreparedFor(size_t fftSize, size_t hopSize) const noexcept
    {
        return prepared_ && fftSize_ == fftSize && hopSize_ == hopSize;
    }

    /// @brief Number of times prepare() has run (test hook for RT-alloc guards).
    [[nodiscard]] size_t prepareCallCount() const noexcept { return prepareCallCount_; }

    /// @brief Number of times loadFrame() has run (test hook for hop-rate gating).
    [[nodiscard]] size_t loadFrameCallCount() const noexcept { return loadFrameCallCount_; }

    /// @brief Reset the loadFrame() call counter (test hook).
    void resetLoadFrameCallCount() noexcept { loadFrameCallCount_ = 0; }

private:
    // =========================================================================
    // Internal methods
    // =========================================================================

    void prepareBuffers(size_t fftSize, size_t hopSize, double sampleRate) noexcept
    {
        fftSize_ = fftSize;
        hopSize_ = hopSize;
        sampleRate_ = sampleRate;
        numBins_ = fftSize / 2 + 1;

        // Pre-allocate all buffers (FR-020)
        noiseBuffer_.resize(fftSize, 0.0f);
        envelopeBuffer_.resize(numBins_, 0.0f);
        outputBuffer_.resize(hopSize, 0.0f);

        fft_.prepare(fftSize);
        overlapAdd_.prepare(fftSize, hopSize, WindowType::Hann, 0.0f, true);
        spectralBuffer_.prepare(fftSize);

        rng_.seed(kPrngSeed);

        // Bin k is at k x fs / N Hz, which is k / (numBins - 1) x (fs / 44100) of
        // the reference Nyquist (22050 Hz). The scale is exactly 1 by a branch at
        // 44.1 kHz, where the layout position is the plain k / (numBins - 1).
        binLayoutScale_ = (sampleRate == kVoicingReferenceRateHz)
            ? 1.0f
            : static_cast<float>(sampleRate / kVoicingReferenceRateHz);
        inBandBins_ = 0;
        for (size_t k = 0; k < numBins_; ++k)
        {
            if (layoutPosition(k) <= 1.0f)
                ++inBandBins_;
        }

        prepared_ = true;
        frameLoaded_ = false;
        cursor_ = 0;
        grantRemaining_ = 0;
        transientPending_ = false;
        ++prepareCallCount_;
    }

    /// Position of bin k in the band layout (fraction of the 22050 Hz reference Nyquist).
    [[nodiscard]] float layoutPosition(size_t k) const noexcept
    {
        const float ratio = static_cast<float>(k) / static_cast<float>(numBins_ - 1);
        return (binLayoutScale_ == 1.0f) ? ratio : ratio * binLayoutScale_;
    }

    /// Synthesizes the next hop from the latched frame into outputBuffer_.
    void synthesizeHop() noexcept
    {
        // Step 1: Generate white noise (FR-013)
        for (size_t i = 0; i < fftSize_; ++i)
        {
            noiseBuffer_[i] = rng_.nextFloat();
        }

        // Step 2: Forward FFT noise into spectralBuffer_
        fft_.forward(noiseBuffer_.data(), spectralBuffer_.data());

        // Step 3: Interpolate spectral envelope from band energies
        interpolateEnvelope(latchedFrame_.bandEnergies);

        // Step 4: Apply brightness tilt (FR-022)
        if (latchedBrightness_ != 0.0f)
        {
            applyBrightnessTilt(latchedBrightness_);
        }

        // Step 4b: Normalize envelope to unit RMS over the bins at or below
        // 22.05 kHz (shape only, no amplitude). Band energies are FFT-domain
        // magnitudes. Normalizing ensures the envelope only controls spectral
        // shape while energyScale controls level. At 44.1 kHz every bin is in band.
        float envSumSq = 0.0f;
        for (size_t k = 0; k < numBins_; ++k)
            envSumSq += envelopeBuffer_[k] * envelopeBuffer_[k];
        if (envSumSq > 1e-20f)
        {
            float invEnvRms = std::sqrt(static_cast<float>(inBandBins_) / envSumSq);
            for (size_t k = 0; k < numBins_; ++k)
                envelopeBuffer_[k] *= invEnvRms;
        }

        // Step 5: Compute energy scale (FR-016, FR-023)
        // totalEnergy is RMS of residual FFT magnitudes (N-scaled from pffft) of
        // an Na-point analysis at fsA. Divide by sqrt(Na) to convert to a scale
        // compatible with the harmonic oscillator bank output. The sqrt accounts
        // for the noise FFT's per-bin magnitude being ~sqrt(N) (white noise property).
        // Rate (T5.19): an analysed |X|^2 mean equals Na x PSD x fsA / 2, and the
        // synthesized PSD per Hz is 2 x env^2 x energyScale^2 / fs whatever N is,
        // so totalEnergy / sqrt(Na) x sqrt(fs / fsA) reproduces the analysed PSD
        // per Hz at any host rate (the factor is exactly 1 by a branch at fs == fsA).
        float energyScale = latchedFrame_.totalEnergy
            / std::sqrt(static_cast<float>(analysisFftSize_));
        if (levelRateScale_ != 1.0f)
        {
            energyScale *= levelRateScale_;
        }
        // A transient frame's emphasis applies to the first hop synthesized from it only.
        if (transientPending_)
        {
            energyScale *= (1.0f + latchedEmphasis_);
            transientPending_ = false;
        }

        // Step 6: Multiply spectral bins by envelope * energyScale
        Complex* data = spectralBuffer_.data();
        for (size_t k = 0; k < numBins_; ++k)
        {
            float scale = envelopeBuffer_[k] * energyScale;
            data[k].real *= scale;
            data[k].imag *= scale;
        }

        // Step 7: Overlap-add synthesis (FR-015, FR-017)
        overlapAdd_.synthesize(spectralBuffer_);

        if (overlapAdd_.samplesAvailable() >= hopSize_)
        {
            overlapAdd_.pullSamples(outputBuffer_.data(), hopSize_);
        }
        else
        {
            std::fill(outputBuffer_.begin(), outputBuffer_.end(), 0.0f);
        }

        cursor_ = 0;
    }

    void interpolateEnvelope(
        const std::array<float, kResidualBands>& bandEnergies) noexcept
    {
        const auto& edges = getResidualBandEdges();
        const auto& centers = getResidualBandCenters();

        // For each FFT bin, find the surrounding band centers and interpolate
        for (size_t k = 0; k < numBins_; ++k)
        {
            // Position of this bin in the layout (0.0 to 1.0 of the 22050 Hz reference Nyquist)
            float freqRatio = layoutPosition(k);

            // Above 22.05 kHz: no band, no envelope (BR-064)
            if (freqRatio > 1.0f)
            {
                envelopeBuffer_[k] = 0.0f;
                continue;
            }

            // Find which band this bin falls into
            size_t bandIdx = 0;
            for (size_t b = 0; b < kResidualBands; ++b)
            {
                if (freqRatio >= edges[b] && freqRatio < edges[b + 1])
                {
                    bandIdx = b;
                    break;
                }
                if (b == kResidualBands - 1)
                    bandIdx = kResidualBands - 1;
            }

            // Linear interpolation between this band and adjacent
            float center = centers[bandIdx];
            float energy = bandEnergies[bandIdx];

            if (freqRatio <= center && bandIdx > 0)
            {
                // Interpolate between previous band and this band
                float prevCenter = centers[bandIdx - 1];
                float prevEnergy = bandEnergies[bandIdx - 1];
                float t = (center > prevCenter)
                    ? (freqRatio - prevCenter) / (center - prevCenter)
                    : 0.0f;
                t = std::clamp(t, 0.0f, 1.0f);
                envelopeBuffer_[k] = prevEnergy + t * (energy - prevEnergy);
            }
            else if (freqRatio > center && bandIdx < kResidualBands - 1)
            {
                // Interpolate between this band and next band
                float nextCenter = centers[bandIdx + 1];
                float nextEnergy = bandEnergies[bandIdx + 1];
                float t = (nextCenter > center)
                    ? (freqRatio - center) / (nextCenter - center)
                    : 0.0f;
                t = std::clamp(t, 0.0f, 1.0f);
                envelopeBuffer_[k] = energy + t * (nextEnergy - energy);
            }
            else
            {
                envelopeBuffer_[k] = energy;
            }
        }
    }

    void applyBrightnessTilt(float brightness) noexcept
    {
        for (size_t k = 0; k < numBins_; ++k)
        {
            // Pivot at 11.025 kHz at every rate (BR-187)
            float normalizedBin = std::min(layoutPosition(k), 1.0f);
            float tilt = 1.0f + brightness * (2.0f * normalizedBin - 1.0f);
            tilt = std::max(tilt, 0.0f);
            envelopeBuffer_[k] *= tilt;
        }
    }

    // =========================================================================
    // Internal state
    // =========================================================================
    FFT fft_;
    OverlapAdd overlapAdd_;
    SpectralBuffer spectralBuffer_;
    Xorshift32 rng_{kPrngSeed};

    std::vector<float> noiseBuffer_;
    std::vector<float> envelopeBuffer_;
    std::vector<float> outputBuffer_;

    ResidualFrame latchedFrame_{};
    float latchedBrightness_ = 0.0f;
    float latchedEmphasis_ = 0.0f;
    bool transientPending_ = false;

    double sampleRate_ = 0.0;
    double analysisRate_ = 0.0;
    size_t analysisFftSize_ = 0;
    float levelRateScale_ = 1.0f;
    float binLayoutScale_ = 1.0f;
    size_t inBandBins_ = 0;
    size_t grantSamples_ = 0;
    size_t grantRemaining_ = 0;
    bool clocksAgree_ = true;

    size_t fftSize_ = 0;
    size_t hopSize_ = 0;
    size_t numBins_ = 0;
    size_t cursor_ = 0;
    bool prepared_ = false;
    bool frameLoaded_ = false;
    size_t prepareCallCount_ = 0;
    size_t loadFrameCallCount_ = 0;
};

} // namespace Krate::DSP
