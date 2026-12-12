// ==============================================================================
// LiveAnalysisPipeline Implementation
// ==============================================================================
// Phase 4: Full implementation of the real-time analysis pipeline.
//
// Orchestrates: PreProcessingPipeline -> YinPitchDetector -> STFT ->
// PartialTracker -> [MultiPitchDetector + MultiSourceSieve] ->
// HarmonicModelBuilder -> SpectralCoringEstimator
// ==============================================================================

#include "live_analysis_pipeline.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Innexus {

// ==============================================================================
// Prepare
// ==============================================================================
void LiveAnalysisPipeline::prepare(double hostRate, LatencyMode mode)
{
    // Block-rate T5.33 (BR-063): every component below runs at the analysis rate, the host rate decimated by 1, 2 or
    // 4, so the windows and hops (in analysis samples, dual_stft_config.h) and the F0 floors are the same in Hz and
    // seconds at every host rate.
    decimator_.prepare(hostRate);
    const double sampleRate = decimator_.analysisRate();
    sampleRate_ = static_cast<float>(sampleRate);
    latencyMode_ = mode;

    // The mode-switch fade in time (BR-066): k = (hop / analysis rate) / (hop / 44100); k = 1 by a branch at 44.1 kHz
    // (fast-math must not leave 0.25 one ulp off there)
    modeSwitchFadeStep_ = (sampleRate == Krate::DSP::kVoicingReferenceRateHz)
        ? 1.0f / static_cast<float>(kModeSwitchCrossfadeFrames)
        : static_cast<float>(Krate::DSP::kVoicingReferenceRateHz / sampleRate
                             / static_cast<double>(kModeSwitchCrossfadeFrames));

    // Pre-processing pipeline
    preProcessing_.prepare(sampleRate);

    // Determine YIN window size based on mode
    if (mode == LatencyMode::HighPrecision)
    {
        yinWindowSize_ = kHighPrecisionYinWindowSize; // 4096: W=2048 covers 40 Hz (period=1103)
    }
    else
    {
        yinWindowSize_ = kShortWindowConfig.fftSize; // 1024 for low latency
    }

    // Both YIN detectors, whichever mode is active: setLatencyMode() runs on the
    // audio thread and must not allocate (process_allocation_probe.h).
    yinShort_.prepare(sampleRate);
    yinLong_.prepare(sampleRate);

    // Short STFT (always active)
    shortStft_.prepare(
        kShortWindowConfig.fftSize,
        kShortWindowConfig.hopSize,
        kShortWindowConfig.windowType);
    shortSpectrum_.prepare(kShortWindowConfig.fftSize);

    // Long STFT: prepared in either mode for the same reason, used only in
    // HighPrecision mode.
    longStftActive_ = (mode == LatencyMode::HighPrecision);
    longStft_.prepare(
        kLongWindowConfig.fftSize,
        kLongWindowConfig.hopSize,
        kLongWindowConfig.windowType);
    longSpectrum_.prepare(kLongWindowConfig.fftSize);

    // Subharmonic validator (Hermes 1988) — prepared per-frame in runAnalysis()
    // to match whichever spectrum (short or long) is available.
    subharmonicValidator_.prepare(kShortWindowConfig.fftSize, sampleRate);

    // Partial tracker
    tracker_.prepare(kShortWindowConfig.fftSize, sampleRate);
    {
        float cg = Krate::DSP::Window::coherentGain(kShortWindowConfig.windowType);
        float ampScale = 2.0f / (static_cast<float>(kShortWindowConfig.fftSize) * cg);
        tracker_.setAmplitudeScale(ampScale);
    }

    // Harmonic model builder
    modelBuilder_.prepare(sampleRate);
    modelBuilder_.setHopSize(static_cast<int>(kShortWindowConfig.hopSize));

    // Spectral coring estimator
    coringEstimator_.prepare(kShortWindowConfig.fftSize, sampleRate_);

    // Multi-pitch detector
    multiPitchDetector_.prepare(kShortWindowConfig.fftSize, sampleRate);

    // Multi-source sieve
    multiSourceSieve_.prepare(sampleRate);

    // YIN circular buffer, sized for the larger window (see setLatencyMode)
    yinBuffer_.assign(kHighPrecisionYinWindowSize, 0.0f);
    yinContiguousBuffer_.assign(kHighPrecisionYinWindowSize, 0.0f);
    yinWriteIndex_ = 0;
    yinBufferFilled_ = false;

    // Reset output state
    latestFrame_ = {};
    latestPolyFrame_ = {};
    latestResidualFrame_ = {};
    previousModeFrame_ = {};
    newFrameAvailable_ = false;
    lastFrameWasPolyphonic_ = false;
    modeSwitchFadeNew_ = 1.0f;
    samplesPushed_ = 0;  // the short STFT was prepared: its hop grid (and the hop staging) restarts

    prepared_ = true;
}

// ==============================================================================
// Mode-switch crossfade
// ==============================================================================
void LiveAnalysisPipeline::crossfadeFrames(Krate::DSP::HarmonicFrame& target,
                                           const Krate::DSP::HarmonicFrame& previous,
                                           float fadeNew) noexcept
{
    constexpr int kMaxP = static_cast<int>(Krate::DSP::kMaxPartials);
    const float fadeOld = 1.0f - fadeNew;
    const int numNew = std::min(target.numPartials, kMaxP);
    const int numOld = std::min(previous.numPartials, kMaxP);

    // Pair partials by harmonic index where both frames assign one. Where an
    // index is absent (0 = unassigned, e.g. sieve-free polyphonic frames),
    // fall back to nearest frequency within a small tolerance.
    constexpr float kFreqMatchTolerance = 0.03f; // 3%
    auto findMatch = [&](const Krate::DSP::Partial& p, int count,
                         const Krate::DSP::Partial* pool) noexcept -> int {
        if (p.harmonicIndex > 0) {
            for (int j = 0; j < count; ++j) {
                if (pool[j].harmonicIndex == p.harmonicIndex) return j;
            }
        }
        if (p.frequency <= 0.0f) return -1;
        int best = -1;
        float bestErr = kFreqMatchTolerance * p.frequency;
        for (int j = 0; j < count; ++j) {
            const float err = std::abs(pool[j].frequency - p.frequency);
            if (err < bestErr) { bestErr = err; best = j; }
        }
        return best;
    };

    // Partials in the target: blend against their counterpart, or fade in.
    for (int i = 0; i < numNew; ++i) {
        const int j = findMatch(target.partials[static_cast<size_t>(i)],
                                numOld, previous.partials.data());
        const float oldAmp = (j >= 0)
            ? previous.partials[static_cast<size_t>(j)].amplitude : 0.0f;
        target.partials[static_cast<size_t>(i)].amplitude =
            target.partials[static_cast<size_t>(i)].amplitude * fadeNew
            + oldAmp * fadeOld;
    }

    // Partials only in the previous frame: append so they fade out at their own
    // frequency rather than leaking their amplitude onto a stale slot.
    int outIdx = numNew;
    for (int j = 0; j < numOld && outIdx < kMaxP; ++j) {
        const int i = findMatch(previous.partials[static_cast<size_t>(j)],
                                numNew, target.partials.data());
        if (i >= 0) continue; // already blended above
        auto& dst = target.partials[static_cast<size_t>(outIdx)];
        dst = previous.partials[static_cast<size_t>(j)];
        dst.amplitude *= fadeOld;
        ++outIdx;
    }

    target.numPartials = outIdx;
}

// ==============================================================================
// Reset
// ==============================================================================
void LiveAnalysisPipeline::reset()
{
    if (!prepared_)
        return;

    decimator_.reset();  // its partial group belongs to the hop grid that restarts here
    preProcessing_.reset();
    yinShort_.reset();
    yinLong_.reset();
    shortStft_.reset();
    samplesPushed_ = 0;  // the short STFT's hop grid (and the hop staging) restarts with it
    if (longStftActive_)
        longStft_.reset();
    tracker_.reset();
    modelBuilder_.reset();

    std::fill(yinBuffer_.begin(), yinBuffer_.end(), 0.0f);
    yinWriteIndex_ = 0;
    yinBufferFilled_ = false;

    latestFrame_ = {};
    latestPolyFrame_ = {};
    latestResidualFrame_ = {};
    previousModeFrame_ = {};
    newFrameAvailable_ = false;
    lastFrameWasPolyphonic_ = false;
    modeSwitchFadeNew_ = 1.0f;
}

// ==============================================================================
// Set Latency Mode
// ==============================================================================
// Runs on the audio thread (processParameterChanges): no allocation. prepare()
// built both YIN detectors, the long STFT and YIN buffers of the larger window,
// so a switch selects them and resets the one it switches to. reset() leaves the
// state a fresh prepare() leaves (STFT: input cleared, indices 0; YIN: no
// previous F0), and the YIN window restarts empty (write index 0, not filled),
// so it is rewritten in full before the next detection: the analysis after a
// switch is the one a re-prepared detector gave.
void LiveAnalysisPipeline::setLatencyMode(LatencyMode mode) noexcept
{
    if (mode == latencyMode_)
        return;

    latencyMode_ = mode;

    if (mode == LatencyMode::HighPrecision && !longStftActive_)
    {
        // Activate long STFT
        longStft_.reset();
        longStftActive_ = true;

        // Expand YIN window
        yinWindowSize_ = kHighPrecisionYinWindowSize;
        yinLong_.reset();
        yinWriteIndex_ = 0;
        yinBufferFilled_ = false;
    }
    else if (mode == LatencyMode::LowLatency && longStftActive_)
    {
        // Deactivate long STFT (just stop using it, no reset needed)
        longStftActive_ = false;

        // Shrink YIN window back
        yinWindowSize_ = kShortWindowConfig.fftSize;
        yinShort_.reset();
        yinWriteIndex_ = 0;
        yinBufferFilled_ = false;
    }
}

// ==============================================================================
// Push Samples
// ==============================================================================
void LiveAnalysisPipeline::pushSamples(const float* data, size_t count)
{
    if (!prepared_ || data == nullptr || count == 0)
        return;

    constexpr size_t fft = kShortWindowConfig.fftSize;
    constexpr size_t hop = kShortWindowConfig.hopSize;

    // Process in host chunks whose decimated output fits our pre-processing buffer (T5.33: kMaxPreProcBlockSize x D
    // host samples give at most kMaxPreProcBlockSize analysis samples, the partial group included)
    const size_t factor = decimator_.factor();
    size_t offset = 0;
    while (offset < count)
    {
        const size_t hostChunk = std::min(count - offset, kMaxPreProcBlockSize * factor);
        offset += hostChunk;

        // Decimate to the analysis rate into the pre-processing buffer (D = 1: a copy) for in-place processing
        const size_t chunkSize = decimator_.process(data + offset - hostChunk, hostChunk, preProcBuffer_.data(),
                                                    kMaxPreProcBlockSize);

        // Apply pre-processing (DC removal, HPF, transient suppression): per sample, whatever the span
        preProcessing_.processBlockUngated(preProcBuffer_.data(), chunkSize);

        // Stage the samples on the short STFT's hop grid (samplesToNextFrame): it emits at fftSize pushed samples,
        // then every hopSize. The noise gate decides on the RMS of each whole hop (block-rate T4.2, ruling R25 (b)),
        // so what is gated and how many gated frames are emitted depend on pipeline time, never on the push span.
        // A partial hop waits here; no STFT frame can be due before it completes.
        size_t staged = 0;
        while (staged < chunkSize)
        {
            const size_t fill = samplesPushed_ % hop;
            const size_t n = std::min(chunkSize - staged, hop - fill);
            std::memcpy(hopStaging_.data() + fill, preProcBuffer_.data() + staged, n * sizeof(float));
            staged += n;
            samplesPushed_ += n;
            if (samplesPushed_ >= fft)
                samplesPushed_ = fft + (samplesPushed_ - fft) % hop;
            if (fill + n < hop)
                continue;

            // Noise gate (FR-007) on the completed hop
            const bool gated = preProcessing_.gateHop(hopStaging_.data(), hop);

            // Feed the hop to the STFTs
            shortStft_.pushSamples(hopStaging_.data(), hop);
            if (longStftActive_)
            {
                longStft_.pushSamples(hopStaging_.data(), hop);
            }

            // Accumulate in YIN buffer
            for (size_t i = 0; i < hop; ++i)
            {
                yinBuffer_[yinWriteIndex_] = hopStaging_[i];
                yinWriteIndex_ = (yinWriteIndex_ + 1) % yinWindowSize_;
                if (yinWriteIndex_ == 0)
                    yinBufferFilled_ = true;
            }

            // If the noise gate fired, skip STFT analysis entirely and emit a
            // zero-confidence frame for this hop.  This prevents the overlapping
            // STFT window from producing spurious pitch detections during silence.
            if (gated)
            {
                // Drain any pending STFT hops so the internal ring buffer stays
                // in sync, but discard the spectra.
                while (shortStft_.canAnalyze())
                    shortStft_.analyze(shortSpectrum_);
                if (longStftActive_)
                {
                    while (longStft_.canAnalyze())
                        longStft_.analyze(longSpectrum_);
                }

                latestFrame_ = {};
                latestPolyFrame_ = {};
                latestResidualFrame_ = {};
                newFrameAvailable_ = true;
                lastFrameWasPolyphonic_ = false;
                continue;
            }

            // Check if short STFT has enough data for analysis
            while (shortStft_.canAnalyze())
            {
                shortStft_.analyze(shortSpectrum_);

                // Also analyze long STFT if it's ready
                longSpectrumReady_ = false;
                if (longStftActive_ && longStft_.canAnalyze())
                {
                    longStft_.analyze(longSpectrum_);
                    longSpectrumReady_ = true;
                }

                runAnalysis();
            }
        }
    }
}

// ==============================================================================
// Run Analysis
// ==============================================================================
void LiveAnalysisPipeline::runAnalysis()
{
    // Run YIN pitch detection on the accumulated buffer
    Krate::DSP::F0Estimate f0;
    if (yinBufferFilled_)
    {
        // YIN needs a contiguous window. We have a circular buffer.
        // Unwrap into pre-allocated contiguous buffer (FR-008: no audio-thread allocation).
        for (size_t i = 0; i < yinWindowSize_; ++i)
        {
            yinContiguousBuffer_[i] = yinBuffer_[(yinWriteIndex_ + i) % yinWindowSize_];
        }
        f0 = activeYin().detect(yinContiguousBuffer_.data(), yinWindowSize_);

        // Subharmonic validation (Hermes 1988): correct YIN octave errors.
        // Use the long spectrum when available — its finer bin spacing
        // (10.8 Hz vs 43 Hz) is essential for validating low frequencies.
        // When only the short spectrum is available, skip validation for
        // frequencies below 2 bins of the short spectrum (the validator
        // can't distinguish the fundamental from DC at that resolution).
        if (f0.voiced) {
            if (longSpectrumReady_) {
                subharmonicValidator_.prepare(kLongWindowConfig.fftSize,
                                              static_cast<double>(sampleRate_));
                f0 = subharmonicValidator_.validate(f0, longSpectrum_);
            } else {
                const float shortBinSpacing = sampleRate_
                    / static_cast<float>(kShortWindowConfig.fftSize);
                if (f0.frequency > shortBinSpacing * 2.0f) {
                    subharmonicValidator_.prepare(kShortWindowConfig.fftSize,
                                                  static_cast<double>(sampleRate_));
                    f0 = subharmonicValidator_.validate(f0, shortSpectrum_);
                }
            }
        }
    }
    else
    {
        f0 = {};
    }

    // Compute input RMS from the short spectrum (approximation)
    float inputRms = 0.0f;
    {
        const size_t numBins = shortSpectrum_.numBins();
        float sumSqr = 0.0f;
        for (size_t b = 0; b < numBins; ++b)
        {
            float mag = shortSpectrum_.getMagnitude(b);
            sumSqr += mag * mag;
        }
        if (numBins > 0)
        {
            inputRms = std::sqrt(sumSqr / static_cast<float>(numBins));
        }
    }

    // Decide mono vs poly based on analysis mode.
    // Auto mode uses two heuristics:
    //   1. YIN confidence below threshold (pitch ambiguity)
    //   2. Multi-pitch detector finds >1 F0 in the previous frame's partials
    //      (handles guitar chords where YIN locks onto the root with high
    //       confidence despite multiple voices being present)
    bool usePolyPath = false;
    switch (analysisMode_)
    {
    case Krate::DSP::AnalysisMode::Mono:
        usePolyPath = false;
        break;
    case Krate::DSP::AnalysisMode::Poly:
        usePolyPath = true;
        break;
    case Krate::DSP::AnalysisMode::Auto:
    {
        // Primary: YIN confidence drop
        bool yinSuggestsPoly = (f0.confidence <= kPolyConfidenceThreshold);

        // Secondary: check if multi-pitch detector finds multiple F0s
        // using the previous frame's tracked partials (still in tracker_).
        //
        // Skip this check when the YIN F0 is below the short spectrum's
        // frequency resolution (~2 bins). At such low frequencies the
        // short FFT can't resolve the fundamental, so the partial tracker
        // sees only harmonics and the multi-pitch detector produces false
        // positives — overriding a correct time-domain estimate with a
        // spectral artefact. (Hermes 1988; PMC6445256 §harmonic features)
        bool multiF0SuggestsPoly = false;
        const float shortBinSpacing = sampleRate_
            / static_cast<float>(kShortWindowConfig.fftSize);
        const bool spectrumCanResolveF0 =
            !f0.voiced || f0.frequency > shortBinSpacing * 2.5f;

        int prevCount = tracker_.getActiveCount();
        if (prevCount > 0 && f0.voiced && spectrumCanResolveF0)
        {
            const auto& prevPartials = tracker_.getPartials();
            std::array<float, Krate::DSP::kMaxPartials> freqs{};
            std::array<float, Krate::DSP::kMaxPartials> amps{};
            for (int i = 0; i < prevCount; ++i)
            {
                freqs[static_cast<size_t>(i)] = prevPartials[static_cast<size_t>(i)].frequency;
                amps[static_cast<size_t>(i)] = prevPartials[static_cast<size_t>(i)].amplitude;
            }
            auto multiResult = multiPitchDetector_.detect(
                freqs.data(), amps.data(), prevCount);
            multiF0SuggestsPoly = (multiResult.numDetected > 1);
        }

        usePolyPath = yinSuggestsPoly || multiF0SuggestsPoly;
        break;
    }
    }

    // Detect mode switch and initiate crossfade
    bool modeChanged = (usePolyPath != lastFrameWasPolyphonic_);
    if (modeChanged)
    {
        // Snapshot the current frame before switching modes
        previousModeFrame_ = latestFrame_;
        modeSwitchFadeNew_ = 0.0f;
    }

    if (usePolyPath)
    {
        runPolyphonicAnalysis(f0, inputRms);
        lastFrameWasPolyphonic_ = true;
    }
    else
    {
        runMonophonicAnalysis(f0, inputRms);
        lastFrameWasPolyphonic_ = false;
    }

    // Apply crossfade between old mode's frame and new mode's frame: in time (T5.33, BR-066), kModeSwitchCrossfadeFrames
    // frames of 512 samples at 44.1 kHz
    if (modeSwitchFadeNew_ < 1.0f)
    {
        float fadeNew = modeSwitchFadeNew_;
        float fadeOld = 1.0f - fadeNew;

        crossfadeFrames(latestFrame_, previousModeFrame_, fadeNew);

        // Also crossfade global amplitude
        latestFrame_.globalAmplitude =
            previousModeFrame_.globalAmplitude * fadeOld +
            latestFrame_.globalAmplitude * fadeNew;

        modeSwitchFadeNew_ += modeSwitchFadeStep_;
    }

    newFrameAvailable_ = true;
}

// ==============================================================================
// Monophonic Analysis (original behavior)
// ==============================================================================
void LiveAnalysisPipeline::runMonophonicAnalysis(
    const Krate::DSP::F0Estimate& f0, float inputRms)
{
    // Run partial tracker
    tracker_.processFrame(
        shortSpectrum_,
        f0,
        kShortWindowConfig.fftSize,
        sampleRate_);

    // Build harmonic model
    latestFrame_ = modelBuilder_.build(
        tracker_.getPartials(),
        tracker_.getActiveCount(),
        f0,
        inputRms);

    // Spectral coring residual estimation
    if (residualEnabled_)
    {
        latestResidualFrame_ = coringEstimator_.estimateResidual(
            shortSpectrum_, latestFrame_);
    }
    else
    {
        latestResidualFrame_ = {};
    }

    // Clear polyphonic frame in mono mode
    latestPolyFrame_ = {};
    latestPolyFrame_.numSources = 1;
    latestPolyFrame_.sources[0] = latestFrame_;
    latestPolyFrame_.f0s.numDetected = 1;
    latestPolyFrame_.f0s.estimates[0] = f0;
    latestPolyFrame_.globalAmplitude = latestFrame_.globalAmplitude;
}

// ==============================================================================
// Polyphonic Analysis
// ==============================================================================
void LiveAnalysisPipeline::runPolyphonicAnalysis(
    const Krate::DSP::F0Estimate& yinF0, float inputRms)
{
    // Step 1: Run partial tracker with YIN F0 (still needed for peak detection)
    // Use a neutral F0 so the sieve doesn't constrain peak assignment
    Krate::DSP::F0Estimate neutralF0{};
    neutralF0.frequency = yinF0.frequency;
    neutralF0.confidence = yinF0.confidence;
    neutralF0.voiced = false; // Don't apply monophonic sieve

    tracker_.processFrame(
        shortSpectrum_,
        neutralF0,
        kShortWindowConfig.fftSize,
        sampleRate_);

    // Step 2: Multi-pitch detection from the tracker's detected peaks
    // We need the raw peak data. Since PartialTracker now tracks peaks,
    // we extract frequencies and amplitudes from the tracked partials.
    const auto& trackedPartials = tracker_.getPartials();
    int numTracked = tracker_.getActiveCount();

    // Collect frequencies and amplitudes for multi-pitch detection
    std::array<float, Krate::DSP::kMaxPartials> peakFreqs{};
    std::array<float, Krate::DSP::kMaxPartials> peakAmps{};
    for (int i = 0; i < numTracked; ++i) {
        peakFreqs[static_cast<size_t>(i)] = trackedPartials[static_cast<size_t>(i)].frequency;
        peakAmps[static_cast<size_t>(i)] = trackedPartials[static_cast<size_t>(i)].amplitude;
    }

    auto multiF0 = multiPitchDetector_.detect(
        peakFreqs.data(), peakAmps.data(), numTracked);

    // Step 3: If no F0s detected, fall back to mono path
    if (multiF0.numDetected == 0) {
        runMonophonicAnalysis(yinF0, inputRms);
        return;
    }

    // Step 4: Multi-source sieve - assign partials to sources
    auto partials = trackedPartials; // Copy so we can modify sourceId
    multiSourceSieve_.assignSources(partials, numTracked, multiF0);

    // Step 5: Build polyphonic frame
    latestPolyFrame_ = Krate::DSP::MultiSourceSieve::buildPolyphonicFrame(
        partials, numTracked, multiF0, inputRms);

    // Step 6: Run HarmonicModelBuilder on each source independently
    for (int s = 0; s < multiF0.numDetected; ++s) {
        auto& srcFrame = latestPolyFrame_.sources[static_cast<size_t>(s)];
        // Build smoothed model for this source
        // Note: We use the same model builder for simplicity;
        // in a future upgrade, each source could have its own builder
        // for independent smoothing timescales.
        Krate::DSP::F0Estimate srcF0;
        srcF0.frequency = multiF0.estimates[static_cast<size_t>(s)].frequency;
        srcF0.confidence = multiF0.estimates[static_cast<size_t>(s)].confidence;
        srcF0.voiced = true;

        // For the first/primary source, use the main model builder
        if (s == 0) {
            srcFrame = modelBuilder_.build(
                srcFrame.partials, srcFrame.numPartials, srcF0, inputRms);
        }
        // Secondary sources get basic frame data without full model building
        // (to keep CPU budget manageable)
    }

    // The primary (strongest) source becomes the latestFrame_ for
    // backward compatibility with mono consumers
    if (multiF0.numDetected > 0) {
        latestFrame_ = latestPolyFrame_.sources[0];
    } else {
        latestFrame_ = {};
    }

    // Spectral coring residual estimation (based on primary source)
    if (residualEnabled_)
    {
        latestResidualFrame_ = coringEstimator_.estimateResidual(
            shortSpectrum_, latestFrame_);
    }
    else
    {
        latestResidualFrame_ = {};
    }
}

} // namespace Innexus
