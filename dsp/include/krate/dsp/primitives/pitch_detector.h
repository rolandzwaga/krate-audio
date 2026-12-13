// ==============================================================================
// Layer 1: DSP Primitive - PitchDetector
// ==============================================================================
// Lightweight autocorrelation-based pitch detector for real-time use.
//
// Uses normalized autocorrelation to detect the fundamental period of a signal.
// Designed for low-latency applications like pitch-synchronized granular
// processing where we need to detect pitch periods quickly.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 1 (depends only on Layer 0 / standard library)
// ==============================================================================

#pragma once

#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/fft_autocorrelation.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace Krate::DSP {

/// @brief Lightweight autocorrelation-based pitch detector
///
/// Detects the fundamental period of a signal using normalized autocorrelation.
/// Optimized for low-latency real-time use with small analysis windows.
///
/// Algorithm:
/// 1. Compute normalized autocorrelation over the analysis window
/// 2. Find the first significant peak after the initial decay
/// 3. Return the lag at that peak as the detected period
///
/// The detector uses a confidence threshold to distinguish pitched signals
/// from noise. When confidence is low, returns a default fallback period.
///
/// @par Usage
/// @code
/// PitchDetector detector;
/// detector.prepare(44100.0);
///
/// // In audio callback, feed samples and get period
/// for (size_t i = 0; i < numSamples; ++i) {
///     detector.push(samples[i]);
/// }
/// float period = detector.getDetectedPeriod();  // In samples
/// @endcode
class PitchDetector {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    /// Default analysis window size in samples (~5.8ms at 44.1kHz)
    static constexpr std::size_t kDefaultWindowSize = 256;

    /// prepare() window argument meaning "derive the window from the rate"
    /// (referenceWindowSize): the 44.1 kHz range, 173-1000 Hz, at every rate.
    static constexpr std::size_t kRateDerivedWindow = 0;

    /// Minimum detectable frequency (Hz) - sets max search lag
    static constexpr float kMinFrequency = 50.0f;

    /// Maximum detectable frequency (Hz) - sets min search lag
    static constexpr float kMaxFrequency = 1000.0f;

    /// Confidence threshold for valid pitch detection [0, 1]
    /// Higher = more strict, fewer false positives but may miss weak pitches
    static constexpr float kConfidenceThreshold = 0.3f;

    /// Default period when no pitch is detected (20ms at 44.1kHz = ~882 samples)
    static constexpr float kDefaultPeriodMs = 20.0f;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    PitchDetector() noexcept = default;

    /// @brief Smallest power-of-two window that holds the longest period searched
    /// for (kMinFrequency) at this sample rate. The search stops at the window, so
    /// the default 256 samples cannot see a pitch below 173 Hz at 44.1 kHz.
    [[nodiscard]] static std::size_t fullRangeWindowSize(double sampleRate) noexcept {
        std::size_t size = kDefaultWindowSize;
        while (static_cast<double>(size) <= sampleRate / kMinFrequency) size *= 2;
        return size;
    }

    /// @brief The rate-derived default window: the 44.1 kHz window (256 samples,
    /// 5.8 ms) in time, llround(256 x fs / 44100), exact at 44.1 kHz by
    /// referenceScaledSamples' branch. Not a power of two above 44.1 kHz; the FFT
    /// autocorrelation zero-pads to one.
    [[nodiscard]] static std::size_t referenceWindowSize(double fs) noexcept {
        return static_cast<std::size_t>(
            referenceScaledSamples(static_cast<double>(kDefaultWindowSize), fs));
    }

    /// @brief Prepare the detector for given sample rate
    /// @param sampleRate Sample rate in Hz
    /// @param windowSize Analysis window size in samples; kRateDerivedWindow (the
    ///        default) derives it from the rate so the detector keeps its 44.1 kHz
    ///        range (173-1000 Hz) and detection hop (1.45 ms) at every rate.
    void prepare(double sampleRate, std::size_t windowSize = kRateDerivedWindow) noexcept {
        sampleRate_ = static_cast<float>(sampleRate);
        const bool rateDerived = (windowSize == kRateDerivedWindow);
        windowSize_ = rateDerived ? referenceWindowSize(sampleRate) : windowSize;

        // Calculate search range in samples
        minLag_ = static_cast<std::size_t>(sampleRate_ / kMaxFrequency);
        maxLag_ = static_cast<std::size_t>(sampleRate_ / kMinFrequency);

        // Clamp max lag to window size (can't search beyond what we have)
        maxLag_ = std::min(maxLag_, windowSize_ - 1);

        if (rateDerived) {
            // The 44.1 kHz lag cap (255 samples, 172.9 Hz) and hop (64 samples,
            // 1.45 ms) in time at every rate; exact at 44.1 kHz by the helper's branch.
            maxLag_ = std::min(maxLag_, static_cast<std::size_t>(referenceScaledSamples(
                static_cast<double>(kDefaultWindowSize - 1), sampleRate)));
            hop_ = static_cast<std::size_t>(referenceScaledSamples(
                static_cast<double>(kDefaultWindowSize) / 4.0, sampleRate));
        } else {
            hop_ = windowSize_ / 4;
        }

        // Calculate default period in samples
        defaultPeriod_ = kDefaultPeriodMs * 0.001f * sampleRate_;

        // Allocate buffers
        buffer_.resize(windowSize_, 0.0f);
        linearBuffer_.resize(windowSize_, 0.0f);
        prefixEnergy_.resize(windowSize_ + 1, 0.0f);
        autocorr_.resize(maxLag_ + 1, 0.0f);

        // Prepare FFT-based autocorrelation (O(N log N) instead of O(N * maxLag))
        fftAutocorr_.prepare(windowSize_);

        reset();
    }

    /// @brief Reset detector state
    void reset() noexcept {
        std::fill(buffer_.begin(), buffer_.end(), 0.0f);
        writePos_ = 0;
        detectedPeriod_ = defaultPeriod_;
        confidence_ = 0.0f;
        samplesSinceLastDetect_ = 0;
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// @brief Push a sample into the analysis buffer
    /// @param sample Input sample
    void push(float sample) noexcept {
        buffer_[writePos_] = sample;
        writePos_ = (writePos_ + 1) % windowSize_;
        ++samplesSinceLastDetect_;

        // Run detection periodically (every hop: windowSize/4 samples for an
        // explicit window, 1.45 ms for the rate-derived one)
        if (samplesSinceLastDetect_ >= hop_) {
            detect();
            samplesSinceLastDetect_ = 0;
        }
    }

    /// @brief Push a block of samples
    /// @param samples Input samples
    /// @param numSamples Number of samples
    void pushBlock(const float* samples, std::size_t numSamples) noexcept {
        for (std::size_t i = 0; i < numSamples; ++i) {
            push(samples[i]);
        }
    }

    /// @brief Force detection now (useful at block boundaries)
    void detect() noexcept {
        computeAutocorrelation();
        findPeriod();
    }

    // =========================================================================
    // Query
    // =========================================================================

    /// @brief Get the detected pitch period in samples
    /// @return Period in samples, or default period if no pitch detected
    [[nodiscard]] float getDetectedPeriod() const noexcept {
        return detectedPeriod_;
    }

    /// @brief Get detected frequency in Hz
    /// @return Frequency in Hz, or default frequency if no pitch detected
    [[nodiscard]] float getDetectedFrequency() const noexcept {
        return sampleRate_ / detectedPeriod_;
    }

    /// @brief Get confidence of the last detection [0, 1]
    /// @return Confidence value (higher = more certain)
    [[nodiscard]] float getConfidence() const noexcept {
        return confidence_;
    }

    /// @brief Check if a valid pitch was detected
    /// @return true if confidence exceeds threshold
    [[nodiscard]] bool isPitchValid() const noexcept {
        return confidence_ >= kConfidenceThreshold;
    }

    /// @brief Get the default period used when no pitch is detected
    [[nodiscard]] float getDefaultPeriod() const noexcept {
        return defaultPeriod_;
    }

    /// @brief Samples between detections (set by prepare())
    [[nodiscard]] std::size_t hopSize() const noexcept {
        return hop_;
    }

private:
    /// @brief Compute normalized autocorrelation using FFT (O(N log N))
    void computeAutocorrelation() noexcept {
        // Linearize the circular buffer: copy from writePos_ to end, then start to writePos_
        // This gives us a contiguous signal with the oldest sample first.
        const std::size_t tail = windowSize_ - writePos_;
        std::copy_n(buffer_.data() + writePos_, tail, linearBuffer_.data());
        std::copy_n(buffer_.data(), writePos_, linearBuffer_.data() + tail);

        // Delegate to FFT-based autocorrelation (SIMD-accelerated via pffft)
        fftAutocorr_.compute(linearBuffer_.data(), windowSize_,
                             autocorr_.data(), minLag_, maxLag_);

        // Window energy from the oldest sample on, for the overlap normalisation
        // of the peak estimate (overlapCorrelation).
        prefixEnergy_[0] = 0.0f;
        for (std::size_t i = 0; i < windowSize_; ++i) {
            prefixEnergy_[i + 1] = prefixEnergy_[i] + linearBuffer_[i] * linearBuffer_[i];
        }
    }

    /// @brief Autocorrelation at `lag` normalised by the energy of the overlap
    /// only: sum(x[i] x[i+lag]) / sqrt(E_head(lag) E_tail(lag)). autocorr_ divides
    /// by the whole window's energy instead, which tapers it by about
    /// sqrt((N - lag) / N) and pulls its peaks toward shorter lags.
    [[nodiscard]] float overlapCorrelation(std::size_t lag) const noexcept {
        const float eHead = prefixEnergy_[windowSize_ - lag];
        if (eHead < 1e-10f) return 0.0f;
        return autocorr_[lag] * std::sqrt(prefixEnergy_[windowSize_] / eHead);
    }

    /// @brief Find the pitch period from autocorrelation peaks
    void findPeriod() noexcept {
        float maxCorr = 0.0f;
        std::size_t bestLag = 0;

        // Find the highest peak inside the search range. A maximum on the range's
        // edge is the slope of a period outside the range, not a pitch in it.
        for (std::size_t lag = minLag_ + 1; lag < maxLag_; ++lag) {
            const float y = autocorr_[lag];
            if (y > maxCorr && y > autocorr_[lag - 1] && y >= autocorr_[lag + 1]) {
                maxCorr = y;
                bestLag = lag;
            }
        }

        confidence_ = maxCorr;

        if (maxCorr >= kConfidenceThreshold && bestLag > 0) {
            // The tapered peak lies short of the period: climb to the peak of the
            // overlap-normalised autocorrelation, which has no taper.
            std::size_t peakLag = bestLag;
            while (peakLag < maxLag_ &&
                   overlapCorrelation(peakLag + 1) > overlapCorrelation(peakLag)) {
                ++peakLag;
            }
            while (peakLag > minLag_ &&
                   overlapCorrelation(peakLag - 1) > overlapCorrelation(peakLag)) {
                --peakLag;
            }

            // Parabolic interpolation for sub-sample accuracy
            if (peakLag > minLag_ && peakLag < maxLag_) {
                const float y0 = overlapCorrelation(peakLag - 1);
                const float y1 = overlapCorrelation(peakLag);
                const float y2 = overlapCorrelation(peakLag + 1);

                // Parabola vertex: x = (y0 - y2) / (2 * (y0 - 2*y1 + y2))
                const float denom = 2.0f * (y0 - 2.0f * y1 + y2);
                if (std::abs(denom) > 1e-10f) {
                    const float delta = (y0 - y2) / denom;
                    detectedPeriod_ = static_cast<float>(peakLag) + delta;
                } else {
                    detectedPeriod_ = static_cast<float>(peakLag);
                }
            } else {
                detectedPeriod_ = static_cast<float>(peakLag);
            }

            // Clamp to valid range
            detectedPeriod_ = std::clamp(detectedPeriod_,
                                          static_cast<float>(minLag_),
                                          static_cast<float>(maxLag_));
        } else {
            // No valid pitch detected - use default
            detectedPeriod_ = defaultPeriod_;
        }
    }

    // Configuration
    float sampleRate_ = 44100.0f;
    std::size_t windowSize_ = kDefaultWindowSize;
    std::size_t minLag_ = 44;    // ~1000Hz at 44.1kHz
    std::size_t maxLag_ = 882;   // ~50Hz at 44.1kHz
    float defaultPeriod_ = 882.0f;
    std::size_t hop_ = kDefaultWindowSize / 4;

    // State
    std::vector<float> buffer_;
    std::vector<float> linearBuffer_;  // Linearized copy of circular buffer for FFT
    std::vector<float> prefixEnergy_;  // prefixEnergy_[k] = energy of linearBuffer_[0..k)
    std::vector<float> autocorr_;
    FFTAutocorrelation fftAutocorr_;   // O(N log N) autocorrelation via pffft
    std::size_t writePos_ = 0;
    std::size_t samplesSinceLastDetect_ = 0;

    // Results
    float detectedPeriod_ = 882.0f;
    float confidence_ = 0.0f;
};

} // namespace Krate::DSP
