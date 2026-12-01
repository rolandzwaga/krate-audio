// ==============================================================================
// Layer 2: DSP Processor - Partial Tracker
// ==============================================================================
// Spectral peak detection, harmonic sieve, frame-to-frame partial matching,
// and birth/death management for harmonic analysis.
//
// Spec: specs/115-innexus-m1-core-instrument/spec.md
// Covers: FR-022 (peak detection with parabolic interpolation),
//         FR-023 (harmonic sieve), FR-024 (frame-to-frame matching),
//         FR-025 (birth/death with grace period),
//         FR-026 (48-partial cap), FR-027 (hysteresis on active set),
//         FR-028 (per-partial data)
//
// Polyphonic Analysis Upgrade:
// - Hungarian algorithm for globally optimal peak-to-track matching
// - Linear prediction for frequency continuation through vibrato/bends
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, allocations only in prepare())
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 2 (depends on Layer 0 core, Layer 1 primitives)
// - Principle XV: ODR Prevention (header-only, inline)
// ==============================================================================

#pragma once

#include <krate/dsp/core/hungarian_algorithm.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/primitives/spectral_buffer.h>
#include <krate/dsp/primitives/spectral_utils.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

namespace Krate::DSP {

/// @brief Spectral partial tracker with harmonic sieve, frame-to-frame
///        matching, birth/death management, and 48-partial cap.
///
/// Uses the Hungarian algorithm for globally optimal peak-to-track matching
/// and linear prediction for frequency continuation through vibrato and bends.
///
/// Processes SpectralBuffer frames from STFT analysis alongside F0 estimates
/// from the YIN pitch detector. Outputs tracked Partial data suitable for
/// the HarmonicModelBuilder.
///
/// Usage:
/// @code
///   PartialTracker tracker;
///   tracker.prepare(4096, 44100.0);
///   // Per analysis frame:
///   tracker.processFrame(spectrum, f0Estimate, 4096, 44100.0f);
///   const auto& partials = tracker.getPartials();
///   int count = tracker.getActiveCount();
/// @endcode
class PartialTracker {
public:
    /// Maximum number of tracked partials (FR-026)
    static constexpr size_t kMaxPartials = Krate::DSP::kMaxPartials;

    /// Number of frames a disappearing partial is held before death (FR-025)
    static constexpr int kGracePeriodFrames = 4;

    /// Number of frequency history frames for linear prediction
    static constexpr int kFreqHistoryFrames = 4;

    /// Maximum matching distance as fraction of frequency (5%)
    static constexpr float kMaxMatchDistanceFraction = 0.05f;

    /// Amplitude similarity weight in cost function (0 = freq only, 1 = equal weight)
    static constexpr float kAmplitudeWeight = 0.3f;

    /// Maximum number of spectral peaks handed to the frame-to-frame matcher.
    /// MUST equal the HungarianAlgorithm capacity below -- costMatrix_ is
    /// indexed as [track * numPeaks + peak] (WI-23).
    static constexpr int kMaxTrackablePeaks = 128;

    /// Dual-window crossover, in short-window bins. Below this the long window
    /// supplies the peaks; above it the short window does. Four bins puts the
    /// crossover at ~172 Hz for 1024/44.1k, covering the near-DC region where
    /// the short window's parabolic peak estimate is too biased for the
    /// harmonic sieve (WI-12).
    static constexpr float kCrossoverBins = 4.0f;

    /// Smallest estimated stiffness that triggers a stretched-template pass.
    /// Below this the template correction is far under the sieve tolerance at
    /// every harmonic index, so skipping the second pass leaves near-harmonic
    /// sources bit-identical to the ideal-series behaviour (WI-13).
    static constexpr float kMinInharmonicity = 2e-5f;

    /// Upper bound on the estimated stiffness coefficient. Real strings sit
    /// around 1e-4..1e-3 (Fletcher & Rossing); anything larger is a bad fit,
    /// not a stiffer string.
    static constexpr float kMaxInharmonicity = 1e-2f;

    /// Highest harmonic index used to estimate stiffness. Low orders are where
    /// the rigid first-pass template is still reliable.
    static constexpr int kMaxInharmonicityEstimationOrder = 8;

    /// Minimum assigned low-order partials required to estimate stiffness.
    static constexpr int kMinInharmonicityEstimationPeaks = 3;

    /// Estimate/reassign rounds. Each round lets the template explain more
    /// harmonics, which sharpens the next estimate.
    static constexpr int kInharmonicityRefineIterations = 4;

    /// Change in B below which refinement is considered converged.
    static constexpr float kInharmonicityTolerance = 1e-6f;

    PartialTracker() noexcept = default;

    /// @brief Set the DFT amplitude normalization factor.
    ///
    /// Raw DFT magnitudes must be multiplied by 2/(N*windowCoherentGain)
    /// to yield true sinusoidal amplitudes. Call this after prepare() with
    /// the correct factor for the analysis window being used.
    ///
    /// @param scale Normalization factor (e.g. 2.0/(fftSize * 0.35875) for Blackman-Harris)
    /// @note NOT real-time safe
    void setAmplitudeScale(float scale) noexcept {
        amplitudeScale_ = scale;
    }

    /// @brief Prepare the tracker for a given FFT size and sample rate.
    /// @param fftSize FFT size used by the STFT analysis
    /// @param sampleRate Audio sample rate in Hz
    /// @note NOT real-time safe (allocates memory)
    void prepare(size_t fftSize, double sampleRate) noexcept {
        fftSize_ = fftSize;
        sampleRate_ = static_cast<float>(sampleRate);
        numBins_ = fftSize / 2 + 1;

        // Pre-allocate peak detection buffers
        peakBins_.resize(numBins_);
        peakFreqs_.resize(numBins_);
        peakAmps_.resize(numBins_);
        peakPhases_.resize(numBins_);
        peakHarmonicIndex_.resize(numBins_);
        peakMatched_.resize(numBins_);
        peakMatchedSlot_.resize(numBins_);
        peakBandwidth_.resize(numBins_);
        // Reserved here so prunePeaksToMatcherCapacity() never allocates on the
        // audio thread (it only ever resizes within this capacity).
        peakSelectIdx_.reserve(numBins_);

        reset();
    }

    /// @brief Reset all tracking state.
    /// @note Real-time safe
    void reset() noexcept {
        for (auto& p : partials_) {
            p = Partial{};
        }
        for (auto& p : previousPartials_) {
            p = Partial{};
        }
        activeCount_ = 0;
        previousActiveCount_ = 0;
        numPeaks_ = 0;
        for (auto& g : gracePeriodCountdown_) {
            g = 0;
        }
        for (auto& m : matched_) {
            m = false;
        }
        // Reset frequency history
        for (auto& hist : freqHistory_) {
            hist.fill(0.0f);
        }
        for (auto& len : freqHistoryLen_) {
            len = 0;
        }
    }

    /// @brief Process one spectral frame.
    /// @param spectrum The STFT magnitude/phase spectrum
    /// @param f0 Current F0 estimate from pitch detector
    /// @param fftSize FFT size
    /// @param sampleRate Sample rate in Hz
    /// @note Real-time safe (no allocations)
    void processFrame(const SpectralBuffer& spectrum,
                      const F0Estimate& f0,
                      size_t fftSize,
                      float sampleRate) noexcept {
        // Save previous state for frame-to-frame matching
        previousPartials_ = partials_;
        previousActiveCount_ = activeCount_;

        // Step 1: Peak detection (FR-022)
        detectPeaks(spectrum, fftSize, sampleRate,
                    f0.voiced ? f0.frequency : 0.0f);

        // Step 2: Harmonic sieve (FR-023) -- only if voiced
        if (f0.voiced && f0.frequency > 0.0f) {
            mapToHarmonics(f0.frequency);
        } else {
            // Unvoiced: no harmonic indices assigned
            for (int i = 0; i < numPeaks_; ++i) {
                peakHarmonicIndex_[static_cast<size_t>(i)] = 0;
            }
        }

        // Step 3: Frame-to-frame matching (FR-024) using Hungarian algorithm
        matchTracks();

        // Step 4: Birth/death management (FR-025)
        updateLifecycles(f0);

        // Step 5: Active set management with cap (FR-026) and hysteresis (FR-027)
        enforcePartialCap();

        // Step 6: Update frequency history for linear prediction
        updateFrequencyHistory();
    }

    /// @brief Process one frame using dual-resolution (long + short) STFT input.
    ///
    /// Partitions the spectrum at a crossover: everything below comes from the
    /// long window, everything above from the short one (Serra & Smith SMS
    /// multi-resolution analysis). This delivers FR-018/020/021 (dual-window
    /// analysis feeding the tracker). Intended for voiced frames whose
    /// fundamental sits in the low band; for all other content the caller
    /// should use the single-spectrum processFrame().
    ///
    /// The crossover is kCrossoverBins short-window bins rather than the short
    /// scan floor (bin 2). Near DC the short window's parabolic peak estimate is
    /// biased by more than the sieve's tight low-order tolerance, so a
    /// fundamental just ABOVE the scan floor is detected but then rejected as
    /// inharmonic -- measured at 90 Hz with 1024/44.1k (WI-12). Handing that
    /// whole band to the long window fixes the frequency estimate at its source
    /// instead of loosening harmonic assignment everywhere.
    ///
    /// @param shortSpectrum Short-window (temporal) magnitude/phase spectrum
    /// @param longSpectrum  Long-window (low-freq resolution) magnitude/phase spectrum
    /// @param shortFftSize  Short-window FFT size
    /// @param longFftSize   Long-window FFT size
    /// @param longAmpScale  DFT amplitude normalization for the long window
    ///                      (2/(longFftSize*coherentGain))
    /// @param f0 Current F0 estimate from the pitch detector
    /// @param sampleRate Sample rate in Hz
    /// @note Real-time safe (no allocations)
    void processDualFrame(const SpectralBuffer& shortSpectrum,
                          const SpectralBuffer& longSpectrum,
                          size_t shortFftSize,
                          size_t longFftSize,
                          float longAmpScale,
                          const F0Estimate& f0,
                          float sampleRate) noexcept {
        // Save previous state for frame-to-frame matching
        previousPartials_ = partials_;
        previousActiveCount_ = activeCount_;

        const float shortBinSpacing = sampleRate / static_cast<float>(shortFftSize);
        const float crossoverHz = kCrossoverBins * shortBinSpacing;

        const float f0Est = f0.voiced ? f0.frequency : 0.0f;

        // Step 1: Peak detection. The two ranges partition the spectrum at the
        // crossover, so no partial can be detected twice.
        //
        // The LOW band (long window) is appended first so the merged peak list
        // comes out frequency-ascending. That is what makes the index sort in
        // prunePeaksToMatcherCapacity() a frequency sort rather than a no-op
        // relative to merge order (PR #262 review).
        //
        // This is a clarity fix, not a behaviour fix: no downstream stage is
        // order-dependent, and a cap-pressure probe (flat-amplitude spectrum
        // with more partials than the cap) produced identical tracking under
        // both orders. Do not reorder these on the assumption that it changes
        // which partials survive -- it does not.
        numPeaks_ = 0;
        appendPeaks(longSpectrum, longFftSize, sampleRate, longAmpScale,
                    0.0f, crossoverHz, f0Est);
        appendPeaks(shortSpectrum, shortFftSize, sampleRate, amplitudeScale_,
                    crossoverHz, sampleRate * 0.5f, f0Est);
        prunePeaksToMatcherCapacity();

        // Step 2: Harmonic sieve (FR-023) -- only if voiced
        if (f0.voiced && f0.frequency > 0.0f) {
            mapToHarmonics(f0.frequency);
        } else {
            for (int i = 0; i < numPeaks_; ++i) {
                peakHarmonicIndex_[static_cast<size_t>(i)] = 0;
            }
        }

        // Steps 3-6: matching, birth/death, cap/hysteresis, history
        matchTracks();
        updateLifecycles(f0);
        enforcePartialCap();
        updateFrequencyHistory();
    }

    /// @brief Get the current tracked partials array.
    /// @return Reference to the fixed-size partial array
    [[nodiscard]] const std::array<Partial, kMaxPartials>& getPartials() const noexcept {
        return partials_;
    }

    /// @brief Get the number of currently active (tracked) partials.
    /// @return Active partial count [0, kMaxPartials]
    [[nodiscard]] int getActiveCount() const noexcept {
        return activeCount_;
    }

private:
    // =========================================================================
    // Peak Detection (FR-022)
    // =========================================================================

    /// Find local maxima in the magnitude spectrum and apply parabolic
    /// interpolation for sub-bin frequency precision.
    void detectPeaks(const SpectralBuffer& spectrum,
                     size_t fftSize,
                     float sampleRate,
                     float f0Estimate = 0.0f) noexcept {
        numPeaks_ = 0;
        appendPeaks(spectrum, fftSize, sampleRate, amplitudeScale_,
                    0.0f, sampleRate * 0.5f, f0Estimate);
        prunePeaksToMatcherCapacity();
    }

    /// Reduce the peak list to the frame-to-frame matcher's capacity, keeping
    /// the strongest peaks (WI-23).
    ///
    /// matchTracks() indexes costMatrix_ as [track * numPeaks_ + peak] into a
    /// fixed kMaxTrackablePeaks^2 array, and HungarianAlgorithm refuses to
    /// solve at all once a dimension exceeds its capacity. numPeaks_ is bounded
    /// only by the bin count (2048 for a 4096-point FFT), so a dense spectrum
    /// would otherwise write past the end of costMatrix_ AND lose all partial
    /// identity. Capping here is the natural policy: only kMaxPartials (96)
    /// partials can survive enforcePartialCap(), which already selects by
    /// amplitude, so the discarded peaks could never have been tracked.
    void prunePeaksToMatcherCapacity() noexcept {
        if (numPeaks_ <= kMaxTrackablePeaks) return;

        // Select the kMaxTrackablePeaks strongest peaks by amplitude.
        // rt-alloc-ok: peakSelectIdx_ reserved to numBins_ in prepare(); numPeaks_ <= numBins_
        peakSelectIdx_.resize(static_cast<size_t>(numPeaks_));
        for (int i = 0; i < numPeaks_; ++i) {
            peakSelectIdx_[static_cast<size_t>(i)] = i;
        }
        const auto keep = static_cast<size_t>(kMaxTrackablePeaks);
        std::nth_element(peakSelectIdx_.begin(),
                         peakSelectIdx_.begin() + static_cast<std::ptrdiff_t>(keep),
                         peakSelectIdx_.end(),
                         [this](int a, int b) noexcept {
                             return peakAmps_[static_cast<size_t>(a)] >
                                    peakAmps_[static_cast<size_t>(b)];
                         });
        peakSelectIdx_.resize(keep);  // rt-alloc-ok: shrinks; reserved to numBins_ in prepare()

        // Sorting the selected INDICES restores the order the peaks were
        // appended in. Callers append low band before high (see
        // processDualFrame), so that order is frequency-ascending.
        //
        // Nothing downstream currently requires it -- the sieve, conflict
        // resolution and the Hungarian match are all order-independent, and
        // this whole function is skipped when numPeaks_ fits the matcher, so no
        // stage could rely on it anyway. It is kept because it makes the peak
        // list's meaning stable, and because birth priority in
        // updateLifecycles() follows list order.
        std::sort(peakSelectIdx_.begin(), peakSelectIdx_.end());

        // Compact in place. Destination index is always <= source index, so a
        // forward pass cannot clobber a not-yet-read entry.
        //
        // peakMatched_ / peakMatchedSlot_ are intentionally NOT carried across:
        // matchTracks() clears peakMatched_ for every peak before use, and
        // peakMatchedSlot_ is only ever read behind a peakMatched_ check, so
        // both are fully rewritten each frame.
        for (size_t dst = 0; dst < keep; ++dst) {
            const auto src = static_cast<size_t>(peakSelectIdx_[dst]);
            if (src == dst) continue;
            peakBins_[dst] = peakBins_[src];
            peakFreqs_[dst] = peakFreqs_[src];
            peakAmps_[dst] = peakAmps_[src];
            peakPhases_[dst] = peakPhases_[src];
            peakBandwidth_[dst] = peakBandwidth_[src];
            peakHarmonicIndex_[dst] = peakHarmonicIndex_[src];
        }
        numPeaks_ = kMaxTrackablePeaks;
    }

    /// Append spectral peaks whose interpolated frequency lies in
    /// [minFreq, maxFreq) to the current peak list WITHOUT resetting numPeaks_.
    /// Stored amplitudes are scaled by ampScale so peaks from spectra with
    /// different FFT sizes (e.g. long vs short analysis window) can be merged,
    /// each with its own DFT normalization (WI-1 dual-window merge).
    void appendPeaks(const SpectralBuffer& spectrum,
                     size_t fftSize,
                     float sampleRate,
                     float ampScale,
                     float minFreq,
                     float maxFreq,
                     float f0Estimate) noexcept {
        const size_t numBins = fftSize / 2 + 1;
        const float binSpacing = sampleRate / static_cast<float>(fftSize);

        // Minimum magnitude threshold to reject noise floor.
        // Kept low (-120 dB) so the tracker can follow partials all the way
        // to silence during fade-outs. Noise rejection is handled downstream
        // in HarmonicModelBuilder via relative amplitude gating.
        constexpr float kMinMagnitude = 1e-6f;

        // Scan for local maxima (bins 1..numBins-2 to have neighbors)
        for (size_t b = 2; b < numBins - 2; ++b) {
            const float mag = spectrum.getMagnitude(b);
            if (mag < kMinMagnitude) continue;

            const float magLeft = spectrum.getMagnitude(b - 1);
            const float magRight = spectrum.getMagnitude(b + 1);

            // Local maximum: higher than both neighbors
            if (mag > magLeft && mag > magRight) {
                // Parabolic interpolation for sub-bin precision
                const float interpolatedBin = parabolicInterpolation(
                    magLeft, mag, magRight, static_cast<float>(b));

                const float freq = interpolatedBin * binSpacing;
                if (freq < minFreq || freq >= maxFreq) continue;
                const float phase = spectrum.getPhase(b);

                // Compute interpolated amplitude
                // Use the parabolic peak amplitude estimate
                const float denom = magLeft - 2.0f * mag + magRight;
                float peakAmp = mag;
                if (denom != 0.0f) {
                    const float delta =
                        0.5f * (magLeft - magRight) / denom;
                    peakAmp = mag - 0.25f * (magLeft - magRight) * delta;
                }

                // Estimate bandwidth via simplified spectral residue method
                // (inspired by Loris/SMS residue bandwidth association).
                // For each peak, compare the peak's energy to the total energy
                // in a surrounding region. A pure tone concentrates energy in
                // the main lobe (~3 bins for Hann window); noise spreads it.
                // bandwidth = noiseEnergy / totalRegionEnergy
                //
                // IMPORTANT: The region width must not overlap adjacent harmonics.
                // For a voice at 220 Hz with 1024 FFT at 44.1kHz, harmonics are
                // only ~5 bins apart. The region half-width is clamped to at most
                // half the distance to the nearest other detected peak.
                float bw = 0.0f;
                if (mag > 1e-10f) {
                    // Main lobe energy: peak bin and immediate neighbors
                    // For a Hann-windowed sinusoid, ~99% of energy is in ±2 bins
                    float peakEnergy = mag * mag + magLeft * magLeft
                        + magRight * magRight;
                    if (b >= 2) {
                        float m2 = spectrum.getMagnitude(b - 2);
                        peakEnergy += m2 * m2;
                    }
                    if (b + 2 < numBins) {
                        float m2 = spectrum.getMagnitude(b + 2);
                        peakEnergy += m2 * m2;
                    }

                    // Wider region: use ±regionHalf bins, but limit to half the
                    // harmonic spacing to avoid counting adjacent harmonics as noise.
                    // Default to ±6 bins, but shrink for closely-spaced harmonics.
                    int regionHalf = 6;
                    if (f0Estimate > 0.0f) {
                        float harmonicSpacingBins = f0Estimate / binSpacing;
                        // Half the spacing, minus the main lobe width (2 bins)
                        int maxRegion = std::max(3,
                            static_cast<int>(harmonicSpacingBins * 0.5f) - 2);
                        regionHalf = std::min(regionHalf, maxRegion);
                    }

                    float regionEnergy = 0.0f;
                    const int lo = std::max(1, static_cast<int>(b) - regionHalf);
                    const int hi = std::min(static_cast<int>(numBins) - 1,
                                            static_cast<int>(b) + regionHalf);
                    for (int k = lo; k <= hi; ++k) {
                        float m = spectrum.getMagnitude(static_cast<size_t>(k));
                        regionEnergy += m * m;
                    }

                    float noiseEnergy = std::max(0.0f, regionEnergy - peakEnergy);
                    bw = (regionEnergy > 1e-20f)
                        ? noiseEnergy / regionEnergy
                        : 0.0f;
                    bw = std::clamp(bw, 0.0f, 1.0f);
                }

                const auto idx = static_cast<size_t>(numPeaks_);
                peakBins_[idx] = interpolatedBin;
                peakFreqs_[idx] = freq;
                peakAmps_[idx] = peakAmp * ampScale;
                peakPhases_[idx] = phase;
                peakBandwidth_[idx] = bw;
                peakHarmonicIndex_[idx] = 0; // Will be assigned in sieve
                peakMatched_[idx] = false;
                ++numPeaks_;

                // Safety: don't overflow buffers
                if (numPeaks_ >= static_cast<int>(numBins_) - 1) break;
            }
        }
    }

    // =========================================================================
    // Harmonic Sieve (FR-023)
    // =========================================================================

    /// Expected frequency of harmonic n for a string of inharmonicity B.
    /// Fletcher (1964): f_n = n*f0*sqrt(1 + B*n^2). B = 0 gives the ideal
    /// harmonic series.
    [[nodiscard]] static float harmonicTemplate(int n, float f0, float B) noexcept {
        const float fn = static_cast<float>(n);
        if (B <= 0.0f) return fn * f0;
        return fn * f0 * std::sqrt(1.0f + B * fn * fn);
    }

    /// Map detected peaks onto a harmonic template with tolerance that scales
    /// as sqrt(n) per harmonic index.
    ///
    /// Runs twice for stiff sources (WI-13). A real string is not perfectly
    /// harmonic: stiffness stretches its partials as f_n = n*f0*sqrt(1+B*n^2)
    /// (Fletcher 1964), and the deviation grows roughly as n^3. Against a rigid
    /// n*f0 template a stiff string's upper partials fall outside any usable
    /// tolerance -- at f0=220, B=1e-3 the n=14 deviation is ~288 Hz while half
    /// the harmonic spacing, the widest a window may ever be without admitting
    /// the neighbouring harmonic, is only 110 Hz. Widening cannot fix this; the
    /// template has to stretch.
    ///
    /// So: assign against the ideal series, estimate B from the confidently
    /// assigned low-order partials (where the rigid template is still valid),
    /// and if the source is measurably stiff, reassign against the stretched
    /// template. Near-harmonic sources estimate B below kMinInharmonicity and
    /// skip the second pass entirely, leaving their assignment bit-identical.
    void mapToHarmonics(float f0) noexcept {
        float B = 0.0f;
        assignHarmonics(f0, 0.0f);
        // Resolve before estimating: several peaks (a true partial and the
        // window's leakage sidelobes around it) can claim the same harmonic,
        // and the sidelobes sit nearer the ideal n*f0 than the stretched
        // partial does. Left in, they drag the stiffness fit toward zero.
        resolveHarmonicConflicts(f0, 0.0f);

        // Refine: each estimate widens the set of harmonics the template
        // explains, which in turn sharpens the next estimate. Against the
        // ideal series only the lowest orders are assigned correctly for a
        // stiff source -- deviation overtakes tolerance around n=7 at
        // B=1e-3 -- so a single pass systematically underestimates B.
        for (int iter = 0; iter < kInharmonicityRefineIterations; ++iter) {
            const float newB = estimateInharmonicity(f0);
            if (newB <= kMinInharmonicity && B <= kMinInharmonicity) {
                break; // harmonic source: leave the ideal-series assignment
            }
            const bool converged = std::abs(newB - B) < kInharmonicityTolerance;
            B = newB;
            assignHarmonics(f0, B);
            resolveHarmonicConflicts(f0, B);
            if (converged) break;
        }
    }

    /// Assign each peak to its closest harmonic under the given template.
    void assignHarmonics(float f0, float B) noexcept {
        constexpr float kBaseToleranceFactor = 0.06f;

        const float nyquist = sampleRate_ * 0.5f;

        for (int p = 0; p < numPeaks_; ++p) {
            const auto pidx = static_cast<size_t>(p);
            const float peakFreq = peakFreqs_[pidx];
            float bestError = std::numeric_limits<float>::max();
            int bestHarmonic = 0;

            for (int n = 1; std::cmp_less_equal(n, kMaxPartials); ++n) {
                const float harmonicFreq = harmonicTemplate(n, f0, B);
                if (harmonicFreq >= nyquist) break;

                const float tolerance =
                    kBaseToleranceFactor * std::sqrt(static_cast<float>(n)) * f0;
                const float error = std::abs(peakFreq - harmonicFreq);

                if (error < tolerance && error < bestError) {
                    bestError = error;
                    bestHarmonic = n;
                }
            }

            peakHarmonicIndex_[pidx] = bestHarmonic;
        }
    }

    /// Estimate the stiffness coefficient B from already-assigned low-order
    /// partials.
    ///
    /// Rearranging Fletcher's relation gives (f_n / (n*f0))^2 - 1 = B * n^2,
    /// i.e. a line through the origin in n^2, so B is a one-parameter least
    /// squares fit.
    ///
    /// Points are weighted by peak amplitude. When the current template does
    /// not yet reach a harmonic, the peak that claims that index is a window
    /// leakage sidelobe sitting near the ideal n*f0 -- it would contribute
    /// y ~= 0 at the largest available n^2 and pull the fit hard toward zero.
    /// Sidelobes are orders of magnitude weaker than the partial they surround
    /// (~-92 dB for Blackman-Harris), so amplitude weighting all but removes
    /// them without needing to know in advance which orders are trustworthy.
    [[nodiscard]] float estimateInharmonicity(float f0) const noexcept {
        float sumWXY = 0.0f;
        float sumWXX = 0.0f;
        int count = 0;

        for (int p = 0; p < numPeaks_; ++p) {
            const auto pidx = static_cast<size_t>(p);
            const int n = peakHarmonicIndex_[pidx];
            // n=1 carries no stiffness information (the n^2 term vanishes).
            if (n < 2 || n > kMaxInharmonicityEstimationOrder) continue;

            const float fn = static_cast<float>(n);
            const float ratio = peakFreqs_[pidx] / (fn * f0);
            const float y = ratio * ratio - 1.0f; // = B * n^2
            const float x = fn * fn;
            const float w = peakAmps_[pidx];

            sumWXY += w * x * y;
            sumWXX += w * x * x;
            ++count;
        }

        if (count < kMinInharmonicityEstimationPeaks || sumWXX <= 0.0f) {
            return 0.0f;
        }
        return std::clamp(sumWXY / sumWXX, 0.0f, kMaxInharmonicity);
    }

    /// If two peaks claim the same harmonic, keep the one closer to the
    /// template frequency.
    void resolveHarmonicConflicts(float f0, float B) noexcept {
        for (int i = 0; i < numPeaks_; ++i) {
            if (peakHarmonicIndex_[static_cast<size_t>(i)] == 0) continue;
            for (int j = i + 1; j < numPeaks_; ++j) {
                if (peakHarmonicIndex_[static_cast<size_t>(j)] ==
                    peakHarmonicIndex_[static_cast<size_t>(i)]) {
                    const float harmonicFreq = harmonicTemplate(
                        peakHarmonicIndex_[static_cast<size_t>(i)], f0, B);
                    const float errI =
                        std::abs(peakFreqs_[static_cast<size_t>(i)] -
                                 harmonicFreq);
                    const float errJ =
                        std::abs(peakFreqs_[static_cast<size_t>(j)] -
                                 harmonicFreq);
                    if (errI <= errJ) {
                        peakHarmonicIndex_[static_cast<size_t>(j)] = 0;
                    } else {
                        peakHarmonicIndex_[static_cast<size_t>(i)] = 0;
                        break; // i is now unassigned, move on
                    }
                }
            }
        }
    }

    // =========================================================================
    // Linear Prediction
    // =========================================================================

    /// Predict the next frequency for a partial using linear extrapolation
    /// from its frequency history.
    /// @param partialIndex Index into the current partials array
    /// @return Predicted frequency (or last known frequency if history too short)
    [[nodiscard]] float predictFrequency(int partialIndex) const noexcept {
        const auto idx = static_cast<size_t>(partialIndex);
        const int len = freqHistoryLen_[idx];

        if (len < 2) {
            // Not enough history: use last known frequency
            return previousPartials_[idx].frequency;
        }

        // Linear extrapolation from the last two frequencies
        // history is stored newest-first: [0] = most recent, [1] = previous, etc.
        const float f0 = freqHistory_[idx][0]; // most recent
        const float f1 = freqHistory_[idx][1]; // one frame back
        float predicted = 2.0f * f0 - f1; // linear extrapolation

        // If we have 3+ frames, use weighted linear regression for robustness
        if (len >= 3) {
            const float f2 = freqHistory_[idx][2];
            // Second-order check: if curvature is consistent, trust extrapolation
            // Otherwise average the two predictions
            float pred2 = 3.0f * f0 - 3.0f * f1 + f2; // quadratic extrapolation
            // Blend: prefer linear for smoothness
            predicted = 0.7f * predicted + 0.3f * pred2;
        }

        // Sanity: predicted frequency must be positive
        return std::max(predicted, 1.0f);
    }

    /// Update frequency history for all active partials.
    void updateFrequencyHistory() noexcept {
        // For each active partial, push its current frequency into history
        for (int i = 0; i < activeCount_; ++i) {
            const auto idx = static_cast<size_t>(i);
            const float freq = partials_[idx].frequency;

            // Shift history right (newest at index 0)
            for (int h = kFreqHistoryFrames - 1; h > 0; --h) {
                freqHistory_[idx][static_cast<size_t>(h)] =
                    freqHistory_[idx][static_cast<size_t>(h - 1)];
            }
            freqHistory_[idx][0] = freq;

            // Update history length
            if (freqHistoryLen_[idx] < kFreqHistoryFrames) {
                ++freqHistoryLen_[idx];
            }
        }

        // Clear history for inactive slots
        for (size_t i = static_cast<size_t>(activeCount_); i < kMaxPartials; ++i) {
            freqHistoryLen_[i] = 0;
        }
    }

    // =========================================================================
    // Frame-to-Frame Matching (FR-024) — Hungarian Algorithm
    // =========================================================================

    /// Match current peaks to previous partials using the Hungarian algorithm
    /// for globally optimal assignment. Uses predicted frequencies from linear
    /// extrapolation as the reference for cost computation.
    void matchTracks() noexcept {
        // Reset match flags
        for (int i = 0; i < numPeaks_; ++i) {
            peakMatched_[static_cast<size_t>(i)] = false;
        }
        for (size_t i = 0; i < kMaxPartials; ++i) {
            matched_[i] = false;
        }

        if (previousActiveCount_ == 0 || numPeaks_ == 0) {
            return;
        }

        const int rows = previousActiveCount_; // previous tracks
        const int cols = numPeaks_;             // current peaks

        // Build cost matrix: cost[track * cols + peak]
        // Use predicted frequency for better tracking through vibrato/bends
        for (int t = 0; t < rows; ++t) {
            const auto& prevPartial = previousPartials_[static_cast<size_t>(t)];
            if (prevPartial.frequency <= 0.0f) {
                // Dead partial: set all costs to infinity
                for (int p = 0; p < cols; ++p) {
                    costMatrix_[static_cast<size_t>(t) * static_cast<size_t>(cols) + static_cast<size_t>(p)] = kForbiddenCost;
                }
                continue;
            }

            // Use linear prediction for expected frequency
            float refFreq = predictFrequency(t);
            float maxDist = prevPartial.frequency * kMaxMatchDistanceFraction;

            for (int p = 0; p < cols; ++p) {
                const float peakFreq = peakFreqs_[static_cast<size_t>(p)];
                const float freqDist = std::abs(peakFreq - refFreq);

                if (freqDist > maxDist) {
                    // Too far: forbidden assignment
                    costMatrix_[static_cast<size_t>(t) * static_cast<size_t>(cols) + static_cast<size_t>(p)] = kForbiddenCost;
                } else {
                    // Cost = normalized frequency distance + amplitude similarity penalty
                    float normalizedFreqDist = freqDist / maxDist;

                    // Amplitude similarity (optional weighting)
                    float ampDist = 0.0f;
                    if (prevPartial.amplitude > 1e-10f) {
                        float ampRatio = peakAmps_[static_cast<size_t>(p)] /
                                         prevPartial.amplitude;
                        // Penalize large amplitude changes
                        ampDist = std::abs(1.0f - ampRatio);
                        ampDist = std::min(ampDist, 1.0f); // cap at 1.0
                    }

                    costMatrix_[static_cast<size_t>(t) * static_cast<size_t>(cols) + static_cast<size_t>(p)] =
                        (1.0f - kAmplitudeWeight) * normalizedFreqDist +
                        kAmplitudeWeight * ampDist;
                }
            }
        }

        // Solve with Hungarian algorithm
        hungarian_.solve(costMatrix_.data(), rows, cols);

        // Extract assignments, rejecting forbidden matches
        for (int t = 0; t < rows; ++t) {
            int assignedPeak = hungarian_.getRowAssignment(t);
            if (assignedPeak >= 0 && assignedPeak < cols) {
                float cost = costMatrix_[static_cast<size_t>(t) * static_cast<size_t>(cols) + static_cast<size_t>(assignedPeak)];
                if (cost < kForbiddenCost * 0.5f) {
                    // Valid assignment
                    peakMatched_[static_cast<size_t>(assignedPeak)] = true;
                    matched_[static_cast<size_t>(t)] = true;
                    peakMatchedSlot_[static_cast<size_t>(assignedPeak)] = t;
                }
            }
        }
    }

    // =========================================================================
    // Birth/Death Management (FR-025)
    // =========================================================================

    /// Update partial lifecycles: continue matched tracks, start new births,
    /// manage grace period for deaths.
    void updateLifecycles(const F0Estimate& f0) noexcept {
        // Build new partial array
        std::array<Partial, kMaxPartials> newPartials{};
        std::array<int, kMaxPartials> newGrace{};
        // Temporary storage for frequency history transfer
        std::array<std::array<float, kFreqHistoryFrames>, kMaxPartials> newFreqHist{};
        std::array<int, kMaxPartials> newFreqHistLen{};
        int newCount = 0;

        // 1. Continue matched partials (update from peaks)
        for (int p = 0; p < numPeaks_ && std::cmp_less(newCount, kMaxPartials); ++p) {
            const auto pidx = static_cast<size_t>(p);
            if (!peakMatched_[pidx]) continue;

            const int prevSlot = peakMatchedSlot_[pidx];
            const auto& prev = previousPartials_[static_cast<size_t>(prevSlot)];
            auto& np = newPartials[static_cast<size_t>(newCount)];

            np.frequency = peakFreqs_[pidx];
            np.amplitude = peakAmps_[pidx];
            np.phase = peakPhases_[pidx];
            np.bandwidth = peakBandwidth_[pidx];
            np.harmonicIndex = peakHarmonicIndex_[pidx] != 0
                                   ? peakHarmonicIndex_[pidx]
                                   : prev.harmonicIndex;
            np.age = prev.age + 1;

            // Update stability: increase if matched continuously
            np.stability = std::min(1.0f, prev.stability + 0.1f);

            // Compute relative frequency and inharmonic deviation (FR-028)
            if (f0.voiced && f0.frequency > 0.0f) {
                np.relativeFrequency = np.frequency / f0.frequency;
                np.inharmonicDeviation =
                    np.relativeFrequency -
                    static_cast<float>(np.harmonicIndex);
            } else {
                np.relativeFrequency =
                    np.frequency > 0.0f ? np.frequency : 0.0f;
                np.inharmonicDeviation = 0.0f;
            }

            // Transfer frequency history from the matched previous slot
            newFreqHist[static_cast<size_t>(newCount)] =
                freqHistory_[static_cast<size_t>(prevSlot)];
            newFreqHistLen[static_cast<size_t>(newCount)] =
                freqHistoryLen_[static_cast<size_t>(prevSlot)];

            newGrace[static_cast<size_t>(newCount)] = 0; // Reset grace
            ++newCount;
        }

        // 2. Handle unmatched previous partials (grace period / death)
        for (int prev = 0; prev < previousActiveCount_ &&
                           std::cmp_less(newCount, kMaxPartials);
             ++prev) {
            if (matched_[static_cast<size_t>(prev)]) continue;

            const auto& prevPartial = previousPartials_[static_cast<size_t>(prev)];
            if (prevPartial.frequency <= 0.0f) continue;

            const int prevGrace = gracePeriodCountdown_[static_cast<size_t>(prev)];

            if (prevGrace < kGracePeriodFrames) {
                // Still in grace period: hold the partial with decaying amplitude
                auto& np = newPartials[static_cast<size_t>(newCount)];
                np = prevPartial;
                np.amplitude *= 0.7f; // Fade during grace period
                np.stability = std::max(0.0f, prevPartial.stability - 0.15f);
                np.age = prevPartial.age + 1;

                // Transfer frequency history
                newFreqHist[static_cast<size_t>(newCount)] =
                    freqHistory_[static_cast<size_t>(prev)];
                newFreqHistLen[static_cast<size_t>(newCount)] =
                    freqHistoryLen_[static_cast<size_t>(prev)];

                newGrace[static_cast<size_t>(newCount)] = prevGrace + 1;
                ++newCount;
            }
            // else: grace period expired, partial dies
        }

        // 3. Birth new (unmatched) peaks
        for (int p = 0; p < numPeaks_ && std::cmp_less(newCount, kMaxPartials); ++p) {
            const auto pidx = static_cast<size_t>(p);
            if (peakMatched_[pidx]) continue;

            // Filter: only birth peaks with valid harmonic index (if voiced)
            // or any peak (if unvoiced)
            if (f0.voiced && peakHarmonicIndex_[pidx] == 0) continue;

            auto& np = newPartials[static_cast<size_t>(newCount)];
            np.frequency = peakFreqs_[pidx];
            np.amplitude = peakAmps_[pidx] * 0.1f; // Fade in from low amplitude
            np.phase = peakPhases_[pidx];
            np.bandwidth = peakBandwidth_[pidx];
            np.harmonicIndex = peakHarmonicIndex_[pidx];
            np.age = 0;
            np.stability = 0.3f; // Initial stability

            if (f0.voiced && f0.frequency > 0.0f) {
                np.relativeFrequency = np.frequency / f0.frequency;
                np.inharmonicDeviation =
                    np.relativeFrequency -
                    static_cast<float>(np.harmonicIndex);
            } else {
                np.relativeFrequency =
                    np.frequency > 0.0f ? np.frequency : 0.0f;
                np.inharmonicDeviation = 0.0f;
            }

            // New partials have no frequency history
            newFreqHist[static_cast<size_t>(newCount)].fill(0.0f);
            newFreqHistLen[static_cast<size_t>(newCount)] = 0;

            newGrace[static_cast<size_t>(newCount)] = 0;
            ++newCount;
        }

        // Copy results
        partials_ = newPartials;
        gracePeriodCountdown_ = newGrace;
        freqHistory_ = newFreqHist;
        freqHistoryLen_ = newFreqHistLen;
        activeCount_ = newCount;
    }

    // =========================================================================
    // Active Set Management (FR-026, FR-027)
    // =========================================================================

    /// Enforce the 48-partial cap. Rank by energy * stability, with
    /// hysteresis to prevent rapid replacement.
    void enforcePartialCap() noexcept {
        if (std::cmp_less_equal(activeCount_, kMaxPartials)) return;

        // Compute ranking score for each partial
        struct RankedPartial {
            int index;
            float score;
        };

        // Use a simple fixed-size array (no allocation)
        std::array<RankedPartial, kMaxPartials * 2> ranked{};
        const int count = std::min(activeCount_,
                                   static_cast<int>(kMaxPartials * 2));

        for (int i = 0; i < count; ++i) {
            const auto& p = partials_[static_cast<size_t>(i)];
            // Score: energy (amplitude^2) * stability
            // Hysteresis bonus: established partials (age > 4) get a bonus
            float score = p.amplitude * p.amplitude * p.stability;
            if (p.age > kGracePeriodFrames) {
                score *= 1.5f; // Hysteresis bonus (FR-027)
            }
            ranked[static_cast<size_t>(i)] = {.index = i, .score = score};
        }

        // Sort by score descending (simple selection sort -- small N)
        for (int i = 0; i < count - 1; ++i) {
            int maxIdx = i;
            for (int j = i + 1; j < count; ++j) {
                if (ranked[static_cast<size_t>(j)].score >
                    ranked[static_cast<size_t>(maxIdx)].score) {
                    maxIdx = j;
                } else if (ranked[static_cast<size_t>(j)].score ==
                           ranked[static_cast<size_t>(maxIdx)].score) {
                    // Tie-break by lower harmonic index
                    const int idxJ = ranked[static_cast<size_t>(j)].index;
                    const int idxMax =
                        ranked[static_cast<size_t>(maxIdx)].index;
                    if (partials_[static_cast<size_t>(idxJ)].harmonicIndex <
                        partials_[static_cast<size_t>(idxMax)].harmonicIndex) {
                        maxIdx = j;
                    }
                }
            }
            if (maxIdx != i) {
                std::swap(ranked[static_cast<size_t>(i)],
                          ranked[static_cast<size_t>(maxIdx)]);
            }
        }

        // Keep only the top kMaxPartials
        std::array<Partial, kMaxPartials> trimmed{};
        std::array<int, kMaxPartials> trimmedGrace{};
        std::array<std::array<float, kFreqHistoryFrames>, kMaxPartials> trimmedFreqHist{};
        std::array<int, kMaxPartials> trimmedFreqHistLen{};
        const int keepCount = std::min(count, static_cast<int>(kMaxPartials));

        for (int i = 0; i < keepCount; ++i) {
            const int origIdx = ranked[static_cast<size_t>(i)].index;
            trimmed[static_cast<size_t>(i)] =
                partials_[static_cast<size_t>(origIdx)];
            trimmedGrace[static_cast<size_t>(i)] =
                gracePeriodCountdown_[static_cast<size_t>(origIdx)];
            trimmedFreqHist[static_cast<size_t>(i)] =
                freqHistory_[static_cast<size_t>(origIdx)];
            trimmedFreqHistLen[static_cast<size_t>(i)] =
                freqHistoryLen_[static_cast<size_t>(origIdx)];
        }

        partials_ = trimmed;
        gracePeriodCountdown_ = trimmedGrace;
        freqHistory_ = trimmedFreqHist;
        freqHistoryLen_ = trimmedFreqHistLen;
        activeCount_ = keepCount;
    }

    // =========================================================================
    // Data Members
    // =========================================================================

    /// Cost value for forbidden assignments in the Hungarian algorithm
    static constexpr float kForbiddenCost = 1e6f;

    /// Current tracked partials
    std::array<Partial, kMaxPartials> partials_{};

    /// Previous frame's tracked partials (for matching)
    std::array<Partial, kMaxPartials> previousPartials_{};

    /// Grace period countdown per partial slot
    std::array<int, kMaxPartials> gracePeriodCountdown_{};

    /// Whether each previous partial was matched this frame
    std::array<bool, kMaxPartials> matched_{};

    /// Per-partial frequency history for linear prediction (newest first)
    std::array<std::array<float, kFreqHistoryFrames>, kMaxPartials> freqHistory_{};

    /// Number of valid history entries per partial
    std::array<int, kMaxPartials> freqHistoryLen_{};

    /// Current active partial count
    int activeCount_ = 0;

    /// Previous frame's active count
    int previousActiveCount_ = 0;

    // Peak detection working buffers (pre-allocated in prepare())
    std::vector<float> peakBins_;
    std::vector<float> peakFreqs_;
    std::vector<float> peakAmps_;
    std::vector<float> peakPhases_;
    std::vector<int> peakHarmonicIndex_;
    std::vector<bool> peakMatched_;
    std::vector<int> peakMatchedSlot_{};
    std::vector<float> peakBandwidth_;

    /// Number of detected peaks this frame
    int numPeaks_ = 0;

    /// FFT size
    size_t fftSize_ = 0;

    /// DFT amplitude normalization factor (default 1.0 = no normalization)
    float amplitudeScale_ = 1.0f;

    /// Sample rate
    float sampleRate_ = 44100.0f;

    /// Number of spectral bins (fftSize/2 + 1)
    size_t numBins_ = 0;


    /// Scratch index list used by prunePeaksToMatcherCapacity()
    std::vector<int> peakSelectIdx_;

    /// Cost matrix for the Hungarian algorithm, indexed [track * numPeaks + peak].
    /// Rows are bounded by kMaxPartials (96) and columns by kMaxTrackablePeaks,
    /// which prunePeaksToMatcherCapacity() enforces before matchTracks() runs.
    std::array<float, static_cast<size_t>(kMaxTrackablePeaks)
                          * static_cast<size_t>(kMaxTrackablePeaks)> costMatrix_{};

    /// Hungarian algorithm solver
    HungarianAlgorithm<static_cast<size_t>(kMaxTrackablePeaks)> hungarian_;
};

} // namespace Krate::DSP
