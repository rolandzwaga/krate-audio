// ==============================================================================
// Layer 2: DSP Processor - Additive Synthesis Oscillator
// ==============================================================================
// IFFT-based additive synthesis oscillator implementing up to 128 sinusoidal
// partials. Uses overlap-add resynthesis with Hann windowing at 75% overlap
// for efficient O(N log N) synthesis independent of partial count.
//
// Features:
// - Per-partial amplitude, frequency ratio, and phase control
// - Spectral tilt (dB/octave brightness control)
// - Piano-string inharmonicity for bell/metallic timbres
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (process/setters: noexcept, no alloc)
// - Principle III: Modern C++ (C++20, [[nodiscard]], value semantics)
// - Principle IX: Layer 2 (depends on Layer 0-1 only)
// - Principle XII: Test-First Development
//
// Reference: specs/025-additive-oscillator/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/core/window_functions.h>
#include <krate/dsp/core/phase_utils.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/db_utils.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>


namespace Krate::DSP {

// =============================================================================
// AdditiveOscillator Class
// =============================================================================

/// @brief IFFT-based additive synthesis oscillator.
///
/// Generates sound by summing up to 128 sinusoidal partials, with efficient
/// IFFT overlap-add processing. Provides per-partial control and macro
/// parameters for spectral tilt and inharmonicity.
///
/// @par Layer: 2 (processors/)
/// @par Dependencies: primitives/fft.h, core/window_functions.h, core/phase_utils.h
///
/// @par Memory Model
/// All buffers allocated in prepare(). Processing is allocation-free.
///
/// @par Thread Safety
/// Single-threaded. All methods must be called from the same thread.
///
/// @par Real-Time Safety
/// - prepare(): NOT real-time safe (allocates memory)
/// - All other methods: Real-time safe (noexcept, no allocations)
class AdditiveOscillator {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    /// Maximum number of partials supported
    static constexpr size_t kMaxPartials = 128;

    /// Minimum supported FFT size
    static constexpr size_t kMinFFTSize = 512;

    /// Maximum supported FFT size
    static constexpr size_t kMaxFFTSize = 4096;

    /// Default FFT size
    static constexpr size_t kDefaultFFTSize = 2048;

    /// Minimum fundamental frequency
    static constexpr float kMinFundamental = 0.1f;

    /// Minimum spectral tilt (dB/octave)
    static constexpr float kMinSpectralTilt = -24.0f;

    /// Maximum spectral tilt (dB/octave)
    static constexpr float kMaxSpectralTilt = 12.0f;

    /// Maximum inharmonicity coefficient
    static constexpr float kMaxInharmonicity = 0.1f;

    /// Maximum frequency ratio for partials
    static constexpr float kMaxFrequencyRatio = 64.0f;

    /// Minimum frequency ratio (for clamping invalid values)
    static constexpr float kMinFrequencyRatio = 0.001f;

    // =========================================================================
    // Lifecycle (FR-001, FR-002, FR-003)
    // =========================================================================

    /// @brief Default constructor.
    ///
    /// Initializes to default state:
    /// - fundamental = 440 Hz
    /// - numPartials = 1
    /// - spectralTilt = 0 dB/octave
    /// - inharmonicity = 0
    /// - partial 1 amplitude = 1.0, others = 0.0
    /// - unprepared state (processBlock() outputs zeros)
    AdditiveOscillator() noexcept {
        initializeDefaultState();
    }

    /// @brief Destructor.
    ~AdditiveOscillator() noexcept = default;

    // Non-copyable, movable
    AdditiveOscillator(const AdditiveOscillator&) = delete;
    AdditiveOscillator& operator=(const AdditiveOscillator&) = delete;
    AdditiveOscillator(AdditiveOscillator&&) noexcept = default;
    AdditiveOscillator& operator=(AdditiveOscillator&&) noexcept = default;

    /// @brief Initialize for processing at given sample rate (FR-001, FR-002).
    ///
    /// @param sampleRate Sample rate in Hz (44100-192000)
    /// @param fftSize FFT size (512, 1024, 2048, or 4096). Default: 2048.
    ///
    /// @pre fftSize is power of 2 in [512, 4096]
    /// @post isPrepared() returns true
    ///
    /// @note NOT real-time safe (allocates memory)
    void prepare(double sampleRate, size_t fftSize = kDefaultFFTSize) noexcept {
        // Validate and clamp FFT size
        fftSize = std::max(fftSize, kMinFFTSize);
        fftSize = std::min(fftSize, kMaxFFTSize);

        // Ensure power of 2
        if ((fftSize & (fftSize - 1)) != 0) {
            fftSize = kDefaultFFTSize;
        }

        sampleRate_ = sampleRate;
        fftSize_ = fftSize;
        hopSize_ = fftSize / 4;  // 75% overlap for COLA
        numBins_ = fftSize / 2 + 1;
        nyquist_ = static_cast<float>(sampleRate / 2.0);

        // Prepare FFT
        fft_.prepare(fftSize);

        // Allocate buffers
        spectrum_.resize(numBins_);
        ifftBuffer_.resize(fftSize);
        window_.resize(fftSize);
        outputBuffer_.resize(fftSize * 2);  // Double-buffered

        // Generate Hann window (FR-019, FR-020)
        Window::generateHann(window_.data(), fftSize);
        prepareStartWindow();

        // Initialize state
        reset();

        prepared_ = true;
    }

    /// @brief Reset internal state without changing configuration (FR-003).
    ///
    /// Clears phase accumulators and output buffer. Configuration (fundamental,
    /// partials, tilt, inharmonicity) is preserved. Phase values set via
    /// setPartialPhase() take effect here.
    ///
    /// @note Real-time safe
    void reset() noexcept {
        // Copy initial phases to accumulated phases (FR-011)
        for (size_t i = 0; i < kMaxPartials; ++i) {
            accumulatedPhases_[i] = static_cast<double>(partialInitialPhases_[i]);
        }

        // Clear output buffer
        std::fill(outputBuffer_.begin(), outputBuffer_.end(), 0.0f);
        outputWriteIndex_ = 0;
        outputReadIndex_ = 0;
        samplesInBuffer_ = 0;
        framesGenerated_ = 0;
        startsInFull_ = false;
    }

    /// @brief reset(), then start a note: partial n begins n * cycles after its initial
    ///        phase, and the first sample already has the full level.
    ///
    /// After a plain reset() the overlap-add fades in over its first three hops, because the
    /// frames before the first one are missing (17 ms at 1024 points and 44.1 kHz).
    ///
    /// @param cycles Start phase of the fundamental in cycles; whole cycles change nothing
    ///
    /// @note Real-time safe; the first frame costs two inverse FFTs
    void startNote(double cycles) noexcept {
        reset();
        for (size_t i = 0; i < kMaxPartials; ++i) {
            accumulatedPhases_[i] = wrapPhase(accumulatedPhases_[i] + static_cast<double>(i + 1) * cycles);
        }
        startsInFull_ = true;
    }

    // =========================================================================
    // Fundamental Frequency (FR-005, FR-006, FR-007)
    // =========================================================================

    /// @brief Set the fundamental frequency for all partials (FR-005).
    ///
    /// @param hz Frequency in Hz, clamped to [0.1, sampleRate/2)
    ///        Setting to 0 or below minimum produces silence (FR-007)
    ///
    /// @note NaN and Infinity inputs are sanitized to safe defaults
    /// @note Real-time safe
    void setFundamental(float hz) noexcept {
        // Sanitize NaN/Inf
        if (detail::isNaN(hz) || detail::isInf(hz)) {
            fundamental_ = 0.0f;  // Will produce silence
            return;
        }

        // Clamp to valid range (FR-006)
        // Values below kMinFundamental are stored as-is for silence check (FR-007)
        if (hz < 0.0f) {
            fundamental_ = 0.0f;
        } else if (prepared_ && hz >= nyquist_) {
            fundamental_ = nyquist_ - 0.001f;
        } else {
            fundamental_ = hz;
        }
    }

    // =========================================================================
    // Per-Partial Control (FR-008 to FR-012)
    // =========================================================================

    /// @brief Set amplitude of a specific partial (FR-009).
    ///
    /// @param partialNumber Partial number [1, kMaxPartials] (1 = fundamental).
    ///        Out-of-range values are silently ignored (FR-012).
    /// @param amplitude Amplitude in [0, 1]. Values outside range are clamped.
    ///
    /// @note Real-time safe
    void setPartialAmplitude(size_t partialNumber, float amplitude) noexcept {
        // FR-012: Out-of-range silently ignored
        if (partialNumber < 1 || partialNumber > kMaxPartials) {
            return;
        }

        // Sanitize NaN/Inf
        if (detail::isNaN(amplitude) || detail::isInf(amplitude)) {
            return;
        }

        // Convert to 0-based index and clamp amplitude
        size_t index = partialNumber - 1;
        partialAmplitudes_[index] = std::clamp(amplitude, 0.0f, 1.0f);
    }

    /// @brief Set frequency ratio of a specific partial relative to fundamental (FR-010).
    ///
    /// @param partialNumber Partial number [1, kMaxPartials] (1 = fundamental).
    ///        Out-of-range values are silently ignored (FR-012).
    /// @param ratio Frequency ratio in range (0, 64.0]. Invalid values (<=0, NaN, Inf)
    ///        are clamped to 0.001. Default for partial N is N.
    ///
    /// @note Real-time safe
    void setPartialFrequencyRatio(size_t partialNumber, float ratio) noexcept {
        // FR-012: Out-of-range silently ignored
        if (partialNumber < 1 || partialNumber > kMaxPartials) {
            return;
        }

        // Sanitize invalid values
        if (detail::isNaN(ratio) || detail::isInf(ratio) || ratio <= 0.0f) {
            ratio = kMinFrequencyRatio;
        }

        // Clamp to maximum
        ratio = std::min(ratio, kMaxFrequencyRatio);

        size_t index = partialNumber - 1;
        partialRatios_[index] = ratio;
    }

    /// @brief Set initial phase of a specific partial (FR-011).
    ///
    /// @param partialNumber Partial number [1, kMaxPartials] (1 = fundamental).
    ///        Out-of-range values are silently ignored (FR-012).
    /// @param phase Phase in [0, 1) where 1.0 = 2*pi radians. Wrapped to [0, 1).
    ///
    /// @note Phase takes effect at next reset() call, not applied mid-playback.
    /// @note Real-time safe
    void setPartialPhase(size_t partialNumber, float phase) noexcept {
        // FR-012: Out-of-range silently ignored
        if (partialNumber < 1 || partialNumber > kMaxPartials) {
            return;
        }

        // Sanitize NaN/Inf
        if (detail::isNaN(phase) || detail::isInf(phase)) {
            return;
        }

        // Wrap to [0, 1)
        while (phase >= 1.0f) phase -= 1.0f;
        while (phase < 0.0f) phase += 1.0f;

        size_t index = partialNumber - 1;
        partialInitialPhases_[index] = phase;
    }

    // =========================================================================
    // Macro Controls (FR-013 to FR-017)
    // =========================================================================

    /// @brief Set number of active partials (FR-013).
    ///
    /// @param count Number of partials [1, kMaxPartials]. Clamped to range.
    ///
    /// @note Real-time safe
    void setNumPartials(size_t count) noexcept {
        numPartials_ = std::clamp(count, size_t{1}, kMaxPartials);
    }

    /// @brief Apply spectral tilt (dB/octave rolloff) to partial amplitudes (FR-014).
    ///
    /// @param tiltDb Tilt in dB/octave [-24, +12]. Positive boosts highs.
    ///
    /// @note Modifies effective amplitudes; does not change stored values.
    /// @note Real-time safe
    void setSpectralTilt(float tiltDb) noexcept {
        // Sanitize NaN/Inf
        if (detail::isNaN(tiltDb) || detail::isInf(tiltDb)) {
            return;
        }

        spectralTilt_ = std::clamp(tiltDb, kMinSpectralTilt, kMaxSpectralTilt);
    }

    /// @brief Set inharmonicity coefficient for partial frequency stretching (FR-016).
    ///
    /// @param B Inharmonicity coefficient [0, 0.1]. 0 = harmonic, higher = bell-like.
    ///
    /// @note Applies formula: f_n = n * f1 * sqrt(1 + B * n^2) where n is 1-based
    /// @note Real-time safe
    void setInharmonicity(float B) noexcept {
        // Sanitize NaN/Inf
        if (detail::isNaN(B) || detail::isInf(B)) {
            return;
        }

        inharmonicity_ = std::clamp(B, 0.0f, kMaxInharmonicity);
    }

    // =========================================================================
    // Processing (FR-018, FR-018a, FR-019 to FR-023)
    // =========================================================================

    /// @brief Generate output samples using IFFT overlap-add synthesis (FR-018).
    ///
    /// @param output Destination buffer (must hold numSamples floats)
    /// @param numSamples Number of samples to generate
    ///
    /// @pre prepare() has been called, otherwise outputs zeros (FR-018a)
    ///
    /// @note Real-time safe: noexcept, no allocations (FR-024, FR-025)
    void processBlock(float* output, size_t numSamples) noexcept {
        if (output == nullptr || numSamples == 0) {
            return;
        }

        // FR-018a: Output zeros if not prepared
        if (!prepared_) {
            std::fill(output, output + numSamples, 0.0f);
            return;
        }

        // FR-007: Output silence if fundamental is too low
        if (fundamental_ < kMinFundamental) {
            std::fill(output, output + numSamples, 0.0f);
            return;
        }

        // Generate samples via overlap-add
        for (size_t i = 0; i < numSamples; ++i) {
            // Synthesize new frames as needed
            while (samplesInBuffer_ < hopSize_) {
                synthesizeFrame();
            }

            // Pull sample from output buffer and sanitize (FR-022)
            float sample = outputBuffer_[outputReadIndex_];
            output[i] = sanitizeOutput(sample);
            outputBuffer_[outputReadIndex_] = 0.0f;  // Clear for next overlap-add
            outputReadIndex_ = (outputReadIndex_ + 1) % outputBuffer_.size();
            --samplesInBuffer_;
        }
    }

    // =========================================================================
    // Query
    // =========================================================================

    /// @brief Get processing latency in samples (FR-004).
    ///
    /// @return FFT size (latency equals one full FFT frame), or 0 if not prepared
    [[nodiscard]] size_t latency() const noexcept {
        return prepared_ ? fftSize_ : 0;
    }

    /// @brief Check if processor is prepared.
    ///
    /// @return true if prepare() has been called successfully
    [[nodiscard]] bool isPrepared() const noexcept {
        return prepared_;
    }

    /// @brief Get current sample rate.
    ///
    /// @return Sample rate in Hz, or 0 if not prepared
    [[nodiscard]] double sampleRate() const noexcept {
        return prepared_ ? sampleRate_ : 0.0;
    }

    /// @brief Get current FFT size.
    ///
    /// @return FFT size, or 0 if not prepared
    [[nodiscard]] size_t fftSize() const noexcept {
        return prepared_ ? fftSize_ : 0;
    }

    /// @brief Get current fundamental frequency.
    ///
    /// @return Fundamental in Hz
    [[nodiscard]] float fundamental() const noexcept {
        return fundamental_;
    }

    /// @brief Get number of active partials.
    ///
    /// @return Partial count [1, kMaxPartials]
    [[nodiscard]] size_t numPartials() const noexcept {
        return numPartials_;
    }

private:
    // =========================================================================
    // Partial placement kernel (R-158)
    // =========================================================================

    /// Bins per partial: the main lobe of the Blackman window (+-3 bins).
    static constexpr size_t kKernelBins = 6;

    /// Fourier coefficients c_m (m = -2..2) of the periodic Blackman window
    /// 0.42 - 0.5 cos(2 pi n / N) + 0.08 cos(4 pi n / N).
    static constexpr std::array<double, 5> kKernelCoeffs{0.04, -0.25, 0.42, -0.25, 0.04};

    /// Overlap-add gain of Blackman times Hann at 75 % overlap: 4 * (0.42 * 0.5 + 2 * 0.25 * 0.25).
    static constexpr float kKernelOlaGain = 1.34f;

    // =========================================================================
    // Private Methods
    // =========================================================================

    /// @brief Initialize default partial state
    void initializeDefaultState() noexcept {
        // Default values
        fundamental_ = 440.0f;
        numPartials_ = 1;
        spectralTilt_ = 0.0f;
        inharmonicity_ = 0.0f;

        // Initialize all partial amplitudes to 1.0 (full).
        // numPartials_ controls how many are actually processed, and
        // spectralTilt_ shapes relative levels. This ensures that
        // increasing numPartials via setNumPartials() immediately
        // activates partials with audible amplitude.
        partialAmplitudes_.fill(1.0f);

        // Default ratios: partial N has ratio N
        for (size_t i = 0; i < kMaxPartials; ++i) {
            partialRatios_[i] = static_cast<float>(i + 1);
        }

        partialInitialPhases_.fill(0.0f);
        accumulatedPhases_.fill(0.0);
    }

    /// @brief Calculate partial frequency with inharmonicity (FR-017)
    ///
    /// @param partialNumber 1-based partial number
    /// @return Frequency in Hz
    [[nodiscard]] float calculatePartialFrequency(size_t partialNumber) const noexcept {
        size_t index = partialNumber - 1;
        float ratio = partialRatios_[index];
        float n = static_cast<float>(partialNumber);

        // f_n = ratio * fundamental * sqrt(1 + B * n^2)
        float stretch = std::sqrt(1.0f + inharmonicity_ * n * n);
        return ratio * fundamental_ * stretch;
    }

    /// @brief Calculate tilt factor for a partial (FR-015)
    ///
    /// @param partialNumber 1-based partial number
    /// @return Amplitude multiplier
    [[nodiscard]] float calculateTiltFactor(size_t partialNumber) const noexcept {
        if (spectralTilt_ == 0.0f || partialNumber <= 1) {
            return 1.0f;
        }

        float n = static_cast<float>(partialNumber);
        // amplitude[n] = amplitude[n] * pow(10, tiltDb * log2(n) / 20)
        float log2n = std::log2(n);
        float dbChange = spectralTilt_ * log2n;
        return std::pow(10.0f, dbChange / 20.0f);
    }

    /// @brief Construct spectrum from partials
    void constructSpectrum() noexcept {
        // Clear spectrum
        for (size_t i = 0; i < numBins_; ++i) {
            spectrum_[i] = {.real = 0.0f, .imag = 0.0f};
        }

        // Amplitude scaling factor (SC-007: one partial at amplitude 1.0 peaks at 1.0):
        // - the inverse FFT applies 1/N, and a real partial of weight g gives
        //   (2 g / N) cos(...) times the kernel's window
        // - the Blackman kernel times the Hann synthesis window overlap-adds to
        //   kKernelOlaGain at 75% overlap
        // so g = N / (2 * kKernelOlaGain). (The single rounded bin this replaced
        // used an empirical N / 3.5: 1.14 on a bin centre, down to 0.97 half a bin off.)
        const float ampScale = static_cast<float>(fftSize_) / (2.0f * kKernelOlaGain);

        // Each partial is placed as the spectrum of a Blackman-windowed sinusoid at
        // its exact (fractional) bin: the 6 bins of the main lobe, so the IFFT frame
        // holds the partial at its true frequency (R-158). Rounding it to one bin
        // played every frame at the bin centre, up to half a bin off; the overlap-add
        // of those frames modulated each partial at the hop rate, a -42 dBc
        // inharmonic floor. Truncated to the main lobe and multiplied by the Hann
        // window below, the sidebands stay under -70 dBc at every fractional offset.
        //
        // The periodic Blackman window w(n) = sum_m c_m e^{j 2 pi m n / N}
        // (m = -2..2) times e^{j 2 pi b n / N} has, at bin k, the DFT
        //   X_k / N = e^{j pi b} sin(pi b) / N * sum_m c_m cot(pi (b - k + m) / N)
        // (the -j parts of e^{-jx} / sin(x) = cot(x) - j cancel since sum_m c_m = 0,
        // and the (-1)^k of e^{j pi (b - k)} and sin(pi (b - k)) cancel each other).
        const double binScale = static_cast<double>(fftSize_) / sampleRate_;
        const double piOverN = std::numbers::pi / static_cast<double>(fftSize_);

        // Add each active partial to spectrum (FR-019)
        for (size_t p = 1; p <= numPartials_; ++p) {
            size_t index = p - 1;
            float amplitude = partialAmplitudes_[index];

            // Skip zero-amplitude partials
            if (amplitude < 1e-10f) {
                continue;
            }

            // Calculate frequency with inharmonicity
            float freq = calculatePartialFrequency(p);

            // FR-021: Skip partials above Nyquist
            if (freq >= nyquist_) {
                continue;
            }

            // Apply spectral tilt
            float tiltFactor = calculateTiltFactor(p);
            float effectiveAmp = amplitude * tiltFactor * ampScale;

            // Fractional FFT bin of the partial
            const double b = static_cast<double>(freq) * binScale;
            const double bFloor = std::floor(b);
            const auto kFirst = static_cast<long>(bFloor) - 2;  // main lobe: floor(b) - 2 .. floor(b) + 3

            // Real kernel weights S_k = sum_m c_m cot(pi (b - k + m) / N) / N times
            // sin(pi b); on an exact bin the limit is c_{k - b}.
            std::array<double, kKernelBins> weight{};
            const double frac = b - bFloor;
            if (frac < 1e-9 || frac > 1.0 - 1e-9) {
                const auto centre = static_cast<long>(std::llround(b));
                for (size_t i = 0; i < kKernelBins; ++i) {
                    const long c = kFirst + static_cast<long>(i) - centre + 2;  // index of c_{k - b}
                    weight[i] = (c >= 0 && c <= 4) ? kKernelCoeffs[static_cast<size_t>(c)] : 0.0;
                }
            } else {
                // e^{j pi b} sin(pi b) = e^{j pi frac} sin(pi frac): the (-1)^floor(b)
                // of the two factors cancel.
                const double sinPiB = std::sin(std::numbers::pi * frac);
                // cot(pi (b - j) / N) for j = kFirst - 2 .. kFirst + kKernelBins + 1
                std::array<double, kKernelBins + 4> cotTab{};
                for (size_t t = 0; t < cotTab.size(); ++t) {
                    const long j = kFirst - 2 + static_cast<long>(t);
                    const double x = piOverN * (b - static_cast<double>(j));
                    cotTab[t] = std::cos(x) / std::sin(x);
                }
                const double scale = sinPiB / static_cast<double>(fftSize_);
                for (size_t i = 0; i < kKernelBins; ++i) {
                    // j = k - m, m = -2..2  ->  cotTab index i + 2 - m
                    double sum = 0.0;
                    for (size_t c = 0; c < kKernelCoeffs.size(); ++c) {
                        sum += kKernelCoeffs[c] * cotTab[i + 4 - c];
                    }
                    weight[i] = scale * sum;
                }
            }

            // Partial phase at the frame start (FR-023: phase continuity), plus the
            // e^{j pi b} of the kernel on a fractional bin (on an exact bin that
            // factor is already in the limit c_{k - b}).
            const double phaseRad = accumulatedPhases_[index] * 2.0 * std::numbers::pi
                                  + ((frac < 1e-9 || frac > 1.0 - 1e-9)
                                         ? 0.0
                                         : std::numbers::pi * frac);
            const auto re = static_cast<float>(static_cast<double>(effectiveAmp) * std::cos(phaseRad));
            const auto im = static_cast<float>(static_cast<double>(effectiveAmp) * std::sin(phaseRad));

            // Add to the half spectrum (FR-019: partials sharing bins are summed).
            // Bins below 0 or above N/2 hold the partial's negative-frequency image:
            // they fold onto bin |k| (or N - k) conjugated; DC and Nyquist are real
            // and take both images.
            const auto n = static_cast<long>(fftSize_);
            for (size_t i = 0; i < kKernelBins; ++i) {
                const float w = static_cast<float>(weight[i]);
                if (w == 0.0f) continue;
                long k = kFirst + static_cast<long>(i);
                float sign = 1.0f;  // +1: as is, -1: conjugated
                if (k < 0) {
                    k = -k;
                    sign = -1.0f;
                } else if (k > n / 2) {
                    k = n - k;
                    sign = -1.0f;
                }
                if (k < 0 || k > n / 2) continue;
                auto& bin = spectrum_[static_cast<size_t>(k)];
                if (k == 0 || k == n / 2) {
                    bin.real += 2.0f * w * re;
                } else {
                    bin.real += w * re;
                    bin.imag += sign * w * im;
                }
            }
        }
    }

    /// @brief Advance phase accumulators for next frame
    void advancePhases() noexcept {
        for (size_t p = 1; p <= numPartials_; ++p) {
            size_t index = p - 1;

            // Skip zero-amplitude partials
            if (partialAmplitudes_[index] < 1e-10f) {
                continue;
            }

            float freq = calculatePartialFrequency(p);

            // Phase increment per hop: freq * hopSize / sampleRate
            double phaseInc = static_cast<double>(freq) *
                             static_cast<double>(hopSize_) / sampleRate_;

            accumulatedPhases_[index] += phaseInc;

            // Wrap to [0, 1)
            while (accumulatedPhases_[index] >= 1.0) {
                accumulatedPhases_[index] -= 1.0;
            }
        }
    }

    /// @brief The synthesis window of the start frame (addStartFrame()).
    ///
    /// A frame holds the partials under the Blackman window b of their kernel and is multiplied
    /// by the Hann window h. At 75 % overlap the frames one, two and three hops H before the
    /// first one would add b h at t + H, t + 2 H and t + 3 H to the first three hops. The frame
    /// one hop before it covers all three hops, so it can stand in for them: it holds the
    /// partials under b(t + H), and this window turns that into the sum of the three.
    void prepareStartWindow() noexcept {
        startWindow_.assign(fftSize_ - hopSize_, 0.0f);
        const auto blackman = [this](size_t i) {
            const double x = 2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(fftSize_);
            return 0.42 - 0.5 * std::cos(x) + 0.08 * std::cos(2.0 * x);
        };
        for (size_t t = 0; t < startWindow_.size(); ++t) {
            double later = 0.0;
            for (size_t i = t + 2 * hopSize_; i < fftSize_; i += hopSize_) {
                later += blackman(i) * static_cast<double>(window_[i]);
            }
            // b falls to 0 only where the two later frames have ended
            startWindow_[t] = window_[t + hopSize_]
                            + (later > 0.0 ? static_cast<float>(later / blackman(t + hopSize_)) : 0.0f);
        }
    }

    /// @brief Add what the three frames before the first one would have left in the buffer.
    void addStartFrame() noexcept {
        // One hop back, at the pitch the first frame is about to use
        for (size_t p = 1; p <= numPartials_; ++p) {
            const size_t index = p - 1;
            if (partialAmplitudes_[index] < 1e-10f) {
                continue;  // as advancePhases()
            }
            const double perHop = static_cast<double>(calculatePartialFrequency(p))
                                * static_cast<double>(hopSize_) / sampleRate_;
            accumulatedPhases_[index] = wrapPhase(accumulatedPhases_[index] - perHop);
        }
        constructSpectrum();
        fft_.inverse(spectrum_.data(), ifftBuffer_.data());
        for (size_t t = 0; t < startWindow_.size(); ++t) {
            outputBuffer_[(outputWriteIndex_ + t) % outputBuffer_.size()] +=
                ifftBuffer_[t + hopSize_] * startWindow_[t];
        }
        advancePhases();
    }

    /// @brief Synthesize one IFFT frame with overlap-add
    void synthesizeFrame() noexcept {
        if (startsInFull_) {
            startsInFull_ = false;
            addStartFrame();
        }

        // Construct spectrum from partials
        constructSpectrum();

        // Inverse FFT
        fft_.inverse(spectrum_.data(), ifftBuffer_.data());

        // Apply Hann window and overlap-add (FR-019, FR-020)
        for (size_t i = 0; i < fftSize_; ++i) {
            float windowed = ifftBuffer_[i] * window_[i];

            // Overlap-add to output buffer
            size_t outIdx = (outputWriteIndex_ + i) % outputBuffer_.size();
            outputBuffer_[outIdx] += windowed;
        }

        // Advance write index by hop size
        outputWriteIndex_ = (outputWriteIndex_ + hopSize_) % outputBuffer_.size();
        samplesInBuffer_ += hopSize_;
        ++framesGenerated_;

        // Advance phase accumulators for next frame (FR-023)
        advancePhases();
    }

    /// @brief Sanitize output value (FR-022)
    [[nodiscard]] static float sanitizeOutput(float x) noexcept {
        // Check for NaN/Inf
        if (detail::isNaN(x) || detail::isInf(x)) {
            return 0.0f;
        }

        // Clamp to [-2, +2]
        return std::clamp(x, -2.0f, 2.0f);
    }

    // =========================================================================
    // Member Variables
    // =========================================================================

    // Configuration (set at prepare())
    double sampleRate_ = 0.0;     ///< Sample rate in Hz
    size_t fftSize_ = 0;          ///< FFT size (512, 1024, 2048, 4096)
    size_t hopSize_ = 0;          ///< Frame advance = fftSize / 4
    size_t numBins_ = 0;          ///< Number of spectrum bins = fftSize / 2 + 1
    float nyquist_ = 0.0f;        ///< Nyquist frequency = sampleRate / 2

    // Parameters (modifiable at runtime)
    float fundamental_ = 440.0f;     ///< Base frequency in Hz
    size_t numPartials_ = 1;         ///< Number of active partials [1, kMaxPartials]
    float spectralTilt_ = 0.0f;      ///< Spectral tilt in dB/octave [-24, +12]
    float inharmonicity_ = 0.0f;     ///< Inharmonicity coefficient B [0, 0.1]

    // Per-partial state (arrays of kMaxPartials)
    std::array<float, kMaxPartials> partialAmplitudes_{};     ///< User-set amplitude per partial [0, 1]
    std::array<float, kMaxPartials> partialRatios_{};         ///< Frequency ratio per partial (default = partial number)
    std::array<float, kMaxPartials> partialInitialPhases_{};  ///< Initial phase (normalized), applied at reset()
    std::array<double, kMaxPartials> accumulatedPhases_{};    ///< Running phase accumulator per partial

    // Processing resources (allocated in prepare())
    FFT fft_;                              ///< FFT processor instance
    std::vector<Complex> spectrum_;        ///< Working spectrum buffer
    std::vector<float> ifftBuffer_;        ///< Time-domain IFFT output
    std::vector<float> window_;            ///< Hann window coefficients
    std::vector<float> startWindow_;       ///< window of the start frame, three hops (prepareStartWindow())
    std::vector<float> outputBuffer_;      ///< Circular output accumulator

    // Runtime state
    size_t outputWriteIndex_ = 0;    ///< Write position in output buffer
    size_t outputReadIndex_ = 0;     ///< Read position in output buffer
    size_t samplesInBuffer_ = 0;     ///< Available output samples
    size_t framesGenerated_ = 0;     ///< Count of synthesized frames
    bool startsInFull_ = false;      ///< The next frame is the first of a note (startNote())
    bool prepared_ = false;          ///< True after prepare() called
};

} // namespace Krate::DSP

