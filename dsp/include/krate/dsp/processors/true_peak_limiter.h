// ==============================================================================
// Layer 2: DSP Processor - True-Peak Limiter (zero-latency)
// ==============================================================================
// A zero-latency brickwall-style peak limiter that keeps the output at or below
// a configured true-peak ceiling. Detection runs on a 4x-oversampled copy of
// the signal (inter-sample / true-peak) plus the raw sample, and the gain is
// applied to the CURRENT sample with an instantaneous attack and a smoothed
// release. No look-ahead delay, so it adds ZERO latency -- important for an
// instrument with multiple output buses (the main and aux buses stay sample-
// aligned; no host delay-compensation needed).
//
// Guarantee: because the detected peak tp >= |sample| and the gain applied to
// the sample is min(1, ceiling/tp), every output sample satisfies
// |out| <= ceiling exactly (the product is clamped to +/-ceiling so float
// rounding of ceiling/tp cannot push it one ulp over). Inter-sample (true) peaks are bounded to within the
// detector's accuracy; the -1 dBTP default ceiling leaves headroom for the
// residual inter-sample error. The trade-off vs a look-ahead limiter is the
// attack: with zero look-ahead the reduction must be in place on the sample
// that needs it, so each new rising-edge maximum leaves at exactly the ceiling
// (clipper behaviour) and the gain steps rather than ramps. The literature
// treats that instantaneous attack as the distortion case, heard as clicks
// (Giannoulis, Massberg and Reiss, "Digital Dynamic Range Compressor Design -
// A Tutorial and Analysis", JAES 60(6), 2012, sec. 1; Hamalainen, "Smoothing of
// the Control Signal without Clipped Output in Digital Peak Limiters", DAFx-02,
// 2002). The opt-in look-ahead below (setLookaheadSamples) ramps the gain
// instead, at N samples of latency.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, all buffers allocated in prepare())
// - Principle III: Modern C++ (C++20, RAII, constexpr)
// - Principle IX: Layer 2 (depends on Layer 0-1: Oversampler)
// - Principle X: DSP Constraints (denormal-safe under FTZ, bounded output)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/primitives/oversampler.h>
#include <krate/dsp/primitives/polyphase_halfband_oversampler.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>


namespace Krate::DSP {

/// @brief Zero-latency true-peak limiter (stereo-linked).
///
/// Bounds |output| <= ceiling at the 4x-oversampled (true-peak) resolution with
/// no added latency. Stereo channels share one gain so the image is not pulled
/// off-centre.
class TruePeakLimiter {
public:
    static constexpr float kDefaultCeilingDb = -1.0f;  ///< EBU R128 / streaming true-peak ceiling
    static constexpr float kDefaultReleaseMs = 80.0f;  ///< fixed one-pole release

    TruePeakLimiter() noexcept = default;

    // Non-copyable (holds oversampler filter state + buffers), movable.
    TruePeakLimiter(const TruePeakLimiter&) = delete;
    TruePeakLimiter& operator=(const TruePeakLimiter&) = delete;
    TruePeakLimiter(TruePeakLimiter&&) noexcept = default;
    TruePeakLimiter& operator=(TruePeakLimiter&&) noexcept = default;

    /// @brief Allocate buffers and configure for a sample rate / max block size.
    /// @note NOT real-time safe (allocates). Call before processing.
    void prepare(double sampleRate, std::size_t maxBlockSize) noexcept
    {
        sampleRate_   = static_cast<float>(sampleRate);
        maxBlockSize_ = std::max<std::size_t>(maxBlockSize, 1);

        // Zero-latency IIR oversamplers for true-peak detection.
        osL_.prepare(sampleRate, maxBlockSize_,
                     OversamplingQuality::Economy, OversamplingMode::ZeroLatency);
        osR_.prepare(sampleRate, maxBlockSize_,
                     OversamplingQuality::Economy, OversamplingMode::ZeroLatency);
        osBufL_.assign(maxBlockSize_ * 4, 0.0f);
        osBufR_.assign(maxBlockSize_ * 4, 0.0f);

        // G14-1 look-ahead (opt-in): the delay line, the required-gain window (R + 1) and the min window (R),
        // R the gain ramp: N, or N - kInterpHalfTaps with the interpolating detector (MB-241).
        // Block-rate T5.1: a look-ahead given in ms resolves here, at this rate.
        if (lookaheadMsRequested_ >= 0.0)
            lookaheadRequested_ = lookaheadSamplesForMs(lookaheadMsRequested_, sampleRate);
        if (lookaheadMsRequested_ > 0.0)
        {
            // T5.47: a time resolves to another sample count at every rate, so the windows hold the largest one
            // from the first prepare on and a re-prepare at a new rate allocates nothing (ProfundumEngine C-15).
            laDelayL_.reserve(kMaxLookaheadSamples);
            laDelayR_.reserve(kMaxLookaheadSamples);
            laReq_.reserve(kMaxLookaheadSamples + 1);
            laMin_.reserve(kMaxLookaheadSamples);
        }
        lookahead_ = lookaheadRequested_;
        interpEngaged_ = interpRequested_ && lookahead_ >= 2 * kInterpHalfTaps;
        ramp_ = interpEngaged_ ? lookahead_ - kInterpHalfTaps : lookahead_;
        laDelayL_.assign(lookahead_, 0.0f);
        laDelayR_.assign(lookahead_, 0.0f);
        laReq_.assign(ramp_ > 0 ? ramp_ + 1 : 0, 1.0f);
        laMin_.assign(ramp_, 1.0f);
        if (interpEngaged_)
            buildInterpolator();

        setCeilingDb(ceilingDb_);
        setReleaseMs(releaseMs_);
        reset();
    }

    /// @brief Clear state (no reallocation).
    void reset() noexcept
    {
        osL_.reset();
        osR_.reset();
        hbL_.reset();
        hbR_.reset();
        currentGain_ = 1.0f;
        std::fill(laDelayL_.begin(), laDelayL_.end(), 0.0f);
        std::fill(laDelayR_.begin(), laDelayR_.end(), 0.0f);
        std::fill(laReq_.begin(), laReq_.end(), 1.0f);
        std::fill(laMin_.begin(), laMin_.end(), 1.0f);
        laPos_ = 0;
        laReqPos_ = 0;
        laMinPos_ = 0;
        laMinSum_ = static_cast<double>(ramp_);
        histL_.fill(0.0f);
        histR_.fill(0.0f);
        histPos_ = 0;
        lastPhaseL_ = 0.0f;
        lastPhaseR_ = 0.0f;
        prevIntervalPeak_ = 0.0f;
    }

    /// Profundum Phase 9 T029 (append-only, off by default). When enabled, the true-peak detector
    /// interpolates each channel 4x with the polyphase halfband allpass pair
    /// (primitives/polyphase_halfband_oversampler.h, the same primitive PeriodPeakDetector::truePeak
    /// uses) instead of the IIR Oversampler, at about a fifth of the cost. The sample-level ceiling
    /// guarantee is unchanged (tp >= |sample| still holds; the product is still clamped); the
    /// inter-sample estimate differs within the detector's accuracy. Takes effect at the next sample.
    void setHalfbandDetector(bool enabled) noexcept { halfbandDetector_ = enabled; }
    [[nodiscard]] bool halfbandDetector() const noexcept { return halfbandDetector_; }

    /// Profundum Phase 9 G14-1 (append-only, off by default; user ruling 2026-10-21). A look-ahead of
    /// N samples (0 = off: the zero-latency path above, bit for bit). The audio is delayed by N samples
    /// and the gain applied to each delayed sample is the mean over the last N samples of the running
    /// minimum over the last N + 1 samples of the per-sample required gain min(1, ceiling / tp). Every
    /// term of that mean covers the delayed sample's own requirement, so |out| <= ceiling still holds
    /// sample by sample (the clamp stays), and the gain now ramps over N samples instead of stepping:
    /// the band-limited reconstruction of the output no longer overshoots the ceiling between samples
    /// (the zero-look-ahead path read +1.02 dBTP on a hot asymmetric Fold-100 note, the step being a
    /// clipper). The one-pole release still bounds how fast the gain rises. Configuration-time: takes
    /// effect at the next prepare(), which allocates the delay; clamped to [0, kMaxLookaheadSamples].
    /// Adds N samples of latency: the owner reports lookaheadSamples() to its host.
    /// The look-ahead can also be given as a time (setLookaheadMs, block-rate audit T5.1): prepare() resolves
    /// it to llround(ms x fs / 1000) samples at its rate, clamped the same way, so the look-ahead and the
    /// reported latency are the same milliseconds at every rate. Of the two setters, the last one called
    /// before prepare() wins.
    static constexpr std::size_t kMaxLookaheadSamples = 1024;
    void setLookaheadSamples(std::size_t samples) noexcept
    {
        lookaheadRequested_ = std::min(samples, kMaxLookaheadSamples);
        lookaheadMsRequested_ = -1.0;   // samples were requested: cancels a pending time
    }
    /// The look-ahead as a time, resolved at the next prepare(); a non-finite or negative ms gives 0.
    void setLookaheadMs(double ms) noexcept
    {
        lookaheadMsRequested_ = (detail::isFinite(ms) && ms > 0.0) ? ms : 0.0;
    }
    /// The samples a look-ahead of `ms` resolves to at `sampleRate`: llround(ms x fs / 1000), clamped to
    /// [0, kMaxLookaheadSamples]. prepare() uses exactly this, so an owner can report the latency of a rate
    /// before (or without) preparing at it (block-rate audit T5.47).
    [[nodiscard]] static std::size_t lookaheadSamplesForMs(double ms, double sampleRate) noexcept
    {
        const double samples = std::clamp(ms * sampleRate / 1000.0, 0.0, static_cast<double>(kMaxLookaheadSamples));
        return static_cast<std::size_t>(std::llround(samples));
    }
    /// The look-ahead engaged by the last prepare() (0 when off).
    [[nodiscard]] std::size_t lookaheadSamples() const noexcept { return lookahead_; }

    /// Membrum audit T2.23 (MB-241, append-only, off by default; look-ahead only). The IIR detector
    /// (Economy, minimum phase) under-reads the inter-sample peak of a dense transient: on Membrum's
    /// 16-pad downbeat the gain was set by the raw sample (2.1925) where the band-limited peak is 2.2066,
    /// so that sample left at exactly the ceiling and the output's true peak read up to -0.88 dBTP against
    /// the -1 dBTP ceiling. When enabled, the true peak is read instead by a linear-phase windowed-sinc
    /// interpolator (2 x kInterpHalfTaps taps, Kaiser beta kInterpKaiserBeta, unity DC gain per phase)
    /// evaluated at kInterpPhases phases per sample interval, the largest phase refined by a parabola
    /// through its neighbours (Smith, "Spectral Audio Signal Processing", 2011, "Quadratic Interpolation of
    /// Spectral Peaks", applied to the time-domain samples), with the raw samples folded in so tp >= |sample|
    /// still holds. The interpolator needs kInterpHalfTaps samples after the interval it reads; that delay
    /// comes out of the look-ahead, so the latency stays N and the gain ramps over N - kInterpHalfTaps
    /// samples, every term of its mean still covering the delayed sample's own requirement (the bound is
    /// exact as before). Engages at the next prepare() when N >= 2 x kInterpHalfTaps (otherwise the IIR
    /// detector runs as before). Profundum, Seraphis and Vorago never call it and stay bit-identical.
    static constexpr std::size_t kInterpHalfTaps = 8;
    static constexpr std::size_t kInterpPhases = 8;
    static constexpr double kInterpKaiserBeta = 7.0;
    void setInterpolatingDetector(bool enabled) noexcept { interpRequested_ = enabled; }
    /// True when the last prepare() engaged the interpolating detector.
    [[nodiscard]] bool interpolatingDetector() const noexcept { return interpEngaged_; }

    void setCeilingDb(float db) noexcept
    {
        ceilingDb_  = db;
        ceilingLin_ = std::pow(10.0f, db * 0.05f);
    }

    void setReleaseMs(float ms) noexcept
    {
        releaseMs_ = std::max(ms, 0.1f);
        const float tau = releaseMs_ * 0.001f * sampleRate_;
        releaseCoeff_ = (tau > 0.0f) ? (1.0f - std::exp(-1.0f / tau)) : 1.0f;
    }

    [[nodiscard]] float getCeilingLinear() const noexcept { return ceilingLin_; }

    /// @brief Process a stereo block in place. L/R are limited with a linked,
    /// zero-latency gain. Output appears at the same sample index as input.
    /// Blocks larger than the prepared maxBlockSize are processed in chunks so
    /// the oversampling scratch buffers can never overflow (S1).
    void processBlock(float* left, float* right, int numSamples) noexcept
    {
        if (numSamples <= 0)
            return;
        const int maxChunk = static_cast<int>(maxBlockSize_);
        int offset = 0;
        int remaining = numSamples;
        while (remaining > 0)
        {
            const int chunk = remaining < maxChunk ? remaining : maxChunk;
            processChunk(left + offset, right + offset, chunk);
            offset    += chunk;
            remaining -= chunk;
        }
    }

private:
    void processChunk(float* left, float* right, int numSamples) noexcept
    {
        const auto n = static_cast<std::size_t>(numSamples);

        // 4x oversample each channel for true-peak detection (zero added latency).
        // T029: with the halfband detector the interpolation runs per sample below.
        if (!halfbandDetector_ && !interpEngaged_)
        {
            osL_.upsample(left,  osBufL_.data(), n, 0);
            osR_.upsample(right, osBufR_.data(), n, 0);
        }

        for (std::size_t i = 0; i < n; ++i)
        {
            const float inL = left[i];
            const float inR = right[i];

            // True-peak = max |.| across this sample's 4 oversampled phases,
            // linked across L/R. Fold in the raw samples so tp >= |sample|
            // always holds, making the sample-level ceiling guarantee exact.
            // (The bus input is already finite -- the per-voice hardClip bounds
            // every voice to [-1, 1] and the coupling return is limited -- so no
            // NaN/Inf sanitisation is needed here; it would also be unreliable
            // under -ffast-math, where the compiler assumes finite values.)
            // MB-241: the interpolating detector reads the true peak of the
            // sample kInterpHalfTaps back instead (its raw sample folded in).
            float tp = interpEngaged_ ? interpolatedPeak(inL, inR)
                                      : std::max(std::fabs(inL), std::fabs(inR));
            if (interpEngaged_)
            {
                // tp is complete: the interpolator folds in the raw samples.
            }
            else if (halfbandDetector_)
            {
                std::array<float, PolyphaseHalfbandOversampler::kMaxFactor> hb{};
                hbL_.upsample(inL, hb.data());
                for (const float v : hb)
                    tp = std::max(tp, std::fabs(v));
                hbR_.upsample(inR, hb.data());
                for (const float v : hb)
                    tp = std::max(tp, std::fabs(v));
            }
            else
            {
                for (std::size_t k = 0; k < 4; ++k)
                {
                    tp = std::max(tp, std::fabs(osBufL_[i * 4 + k]));
                    tp = std::max(tp, std::fabs(osBufR_[i * 4 + k]));
                }
            }

            const float required = (tp > ceilingLin_ && tp > 0.0f)
                                       ? (ceilingLin_ / tp)
                                       : 1.0f;

            if (lookahead_ > 0)
            {
                // G14-1: running minimum of the required gain over the last R + 1 samples (this one
                // included), then its mean over the last R samples; the gain follows that mean down and
                // releases upward through the one-pole. Applied to the sample delayed by N. R = N, or
                // N - kInterpHalfTaps with the interpolating detector, whose requirement is that of the
                // sample kInterpHalfTaps back: every term of the mean still covers the delayed sample.
                const float g = lookaheadGain(required);
                const float dl = laDelayL_[laPos_];
                const float dr = laDelayR_[laPos_];
                laDelayL_[laPos_] = inL;
                laDelayR_[laPos_] = inR;
                laPos_ = (laPos_ + 1 == lookahead_) ? 0 : laPos_ + 1;
                left[i]  = std::clamp(dl * g, -ceilingLin_, ceilingLin_);
                right[i] = std::clamp(dr * g, -ceilingLin_, ceilingLin_);
                continue;
            }

            // Instantaneous attack (no look-ahead -> the reduction must be in
            // place on THIS sample to avoid overshoot), one-pole release upward.
            if (required < currentGain_)
                currentGain_ = required;
            else
                currentGain_ += (required - currentGain_) * releaseCoeff_;

            // Clamp: ceilingLin_ / tp * |sample| can round one ulp above the ceiling in
            // float; the clamp keeps the |out| <= ceiling guarantee exact. It is a no-op
            // whenever the gain is 1 (then |sample| <= tp <= ceiling).
            left[i]  = std::clamp(inL * currentGain_, -ceilingLin_, ceilingLin_);
            right[i] = std::clamp(inR * currentGain_, -ceilingLin_, ceilingLin_);
        }
    }

    /// G14-1 look-ahead gain for one input step: `required` enters the running-minimum window
    /// (R + 1), the minimum enters the mean (R); the gain follows the mean down at once and up
    /// through the one-pole release, never above the mean.
    float lookaheadGain(float required) noexcept
    {
        laReq_[laReqPos_] = required;
        laReqPos_ = (laReqPos_ + 1 == laReq_.size()) ? 0 : laReqPos_ + 1;
        float m = 1.0f;
        for (const float v : laReq_)
            m = std::min(m, v);
        laMinSum_ += static_cast<double>(m) - static_cast<double>(laMin_[laMinPos_]);
        laMin_[laMinPos_] = m;
        laMinPos_ = (laMinPos_ + 1 == ramp_) ? 0 : laMinPos_ + 1;
        const float avg = static_cast<float>(laMinSum_ / static_cast<double>(ramp_));
        if (avg < currentGain_)
            currentGain_ = avg;
        else
            currentGain_ += (avg - currentGain_) * releaseCoeff_;
        currentGain_ = std::min(currentGain_, avg);
        return currentGain_;
    }

    // --- MB-241 interpolating detector --------------------------------------------------------
    static constexpr std::size_t kInterpTaps = 2 * kInterpHalfTaps;
    static constexpr std::size_t kInterpInner = kInterpPhases - 1;   // phases strictly inside an interval

    /// Kaiser-windowed sinc taps for the phases p / kInterpPhases, p = 1 .. kInterpPhases - 1, of the
    /// interval [j, j + 1], over the samples j - kInterpHalfTaps + 1 .. j + kInterpHalfTaps; each phase
    /// normalised to unity DC gain. Also the largest per-phase sum of |tap| (the gate's bound).
    void buildInterpolator() noexcept
    {
        constexpr double pi = std::numbers::pi;
        auto besselI0 = [](double x) {
            double sum = 1.0;
            double term = 1.0;
            for (int k = 1; k < 32; ++k)
            {
                const double h = x / (2.0 * static_cast<double>(k));
                term *= h * h;
                sum += term;
            }
            return sum;
        };
        const double half = static_cast<double>(kInterpHalfTaps);
        const double i0Beta = besselI0(kInterpKaiserBeta);
        interpAbsSumMax_ = 1.0f;
        for (std::size_t p = 1; p <= kInterpInner; ++p)
        {
            const double frac = static_cast<double>(p) / static_cast<double>(kInterpPhases);
            std::array<double, kInterpTaps> h{};
            double sum = 0.0;
            for (std::size_t t = 0; t < kInterpTaps; ++t)
            {
                // Distance from tap t (sample j - H + 1 + t) to the read point j + frac.
                const double u = (half - 1.0 - static_cast<double>(t)) + frac;
                const double r = u / half;
                const double w = besselI0(kInterpKaiserBeta * std::sqrt(std::max(0.0, 1.0 - r * r))) / i0Beta;
                const double s = std::sin(pi * u) / (pi * u);   // u is never 0 for an inner phase
                h[t] = s * w;
                sum += h[t];
            }
            double absSum = 0.0;
            for (std::size_t t = 0; t < kInterpTaps; ++t)
            {
                const double v = h[t] / sum;
                interpTaps_[(p - 1) * kInterpTaps + t] = static_cast<float>(v);
                absSum += std::fabs(v);
            }
            interpAbsSumMax_ = std::max(interpAbsSumMax_, static_cast<float>(absSum));
        }
    }

    /// Push one stereo input sample and return the true-peak estimate of the sample kInterpHalfTaps
    /// back (j): the largest of |x_j| and the band-limited peaks of the intervals [j - 1, j] and
    /// [j, j + 1], linked across L/R.
    float interpolatedPeak(float inL, float inR) noexcept
    {
        histL_[histPos_] = inL;
        histL_[histPos_ + kInterpTaps] = inL;
        histR_[histPos_] = inR;
        histR_[histPos_ + kInterpTaps] = inR;
        histPos_ = (histPos_ + 1 == kInterpTaps) ? 0 : histPos_ + 1;
        // The window, oldest first, is hist[histPos_ .. histPos_ + kInterpTaps - 1]: x_j sits at
        // offset kInterpHalfTaps - 1 and x_{j+1} at kInterpHalfTaps.
        const float pL = intervalPeak(&histL_[histPos_], lastPhaseL_);
        const float pR = intervalPeak(&histR_[histPos_], lastPhaseR_);
        const float interval = std::max(pL, pR);
        const float tp = std::max(interval, prevIntervalPeak_);
        prevIntervalPeak_ = interval;
        return tp;
    }

    /// The peak of |x| over [j - 1 / (2 kInterpPhases), j + 1) for one channel: x_j and the inner
    /// phases of [j, j + 1], the largest refined by a parabola through its neighbours (the left
    /// neighbour of x_j is the last inner phase of [j - 1, j], carried in `lastPhase`). A window whose
    /// band-limited values cannot reach the ceiling (max |x| x the largest tap |sum| <= ceiling) skips
    /// all but the last phase: the limiter does not act there whatever the exact value.
    float intervalPeak(const float* w, float& lastPhase) const noexcept
    {
        const float xj  = w[kInterpHalfTaps - 1];
        const float xj1 = w[kInterpHalfTaps];
        float windowMax = 0.0f;
        for (std::size_t t = 0; t < kInterpTaps; ++t)
            windowMax = std::max(windowMax, std::fabs(w[t]));

        auto phase = [&](std::size_t p) {   // p = 1 .. kInterpInner
            const float* h = &interpTaps_[(p - 1) * kInterpTaps];
            float acc = 0.0f;
            for (std::size_t t = 0; t < kInterpTaps; ++t)
                acc += h[t] * w[t];
            return std::fabs(acc);
        };

        const float left = lastPhase;
        if (windowMax * interpAbsSumMax_ <= ceilingLin_)
        {
            lastPhase = phase(kInterpInner);
            return std::fabs(xj);
        }
        // z[0] = |x(j - 1/P)|, z[1] = |x_j|, z[2 .. P] = inner phases, z[P + 1] = |x_{j+1}|.
        std::array<float, kInterpPhases + 2> z{};
        z[0] = left;
        z[1] = std::fabs(xj);
        for (std::size_t p = 1; p <= kInterpInner; ++p)
            z[p + 1] = phase(p);
        z[kInterpPhases + 1] = std::fabs(xj1);
        lastPhase = z[kInterpPhases];

        std::size_t k = 1;
        for (std::size_t q = 2; q <= kInterpPhases; ++q)
            if (z[q] > z[k])
                k = q;
        const float a = z[k - 1];
        const float b = z[k];
        const float c = z[k + 1];
        // Refine only a local maximum: then the vertex lies within half a phase step of b and
        // exceeds b by at most |a - c| / 8. A larger neighbour means the peak lies in the adjacent
        // interval, whose own read refines it.
        if (b < a || b < c)
            return b;
        const float denom = a - 2.0f * b + c;   // <= -|a - c|
        if (denom < 0.0f)
            return b - 0.125f * (a - c) * (a - c) / denom;
        return b;
    }

    float sampleRate_   = 44100.0f;
    std::size_t maxBlockSize_ = 512;

    float ceilingDb_  = kDefaultCeilingDb;
    float ceilingLin_ = 0.8912509f;
    float releaseMs_  = kDefaultReleaseMs;
    float releaseCoeff_ = 0.0f;

    Oversampler<4, 1> osL_;
    Oversampler<4, 1> osR_;
    std::vector<float> osBufL_;
    std::vector<float> osBufR_;
    PolyphaseHalfbandOversampler hbL_;   // T029 opt-in detector (4x, heap-free)
    PolyphaseHalfbandOversampler hbR_;
    bool halfbandDetector_ = false;

    // G14-1 opt-in look-ahead (all sized at prepare(); empty when off)
    std::size_t lookaheadRequested_ = 0;
    double lookaheadMsRequested_ = -1.0;       // T5.1: a pending time in ms; negative = samples were requested
    std::size_t lookahead_ = 0;
    std::vector<float> laDelayL_, laDelayR_;   // the N-sample audio delay
    std::vector<float> laReq_;                 // required gain, last N + 1 samples
    std::vector<float> laMin_;                 // running minimum, last N samples
    std::size_t laPos_ = 0, laReqPos_ = 0, laMinPos_ = 0;
    double laMinSum_ = 0.0;
    std::size_t ramp_ = 0;                     // gain ramp R: N, or N - kInterpHalfTaps (MB-241)

    // MB-241 opt-in interpolating detector (fixed size, no allocation)
    bool interpRequested_ = false;
    bool interpEngaged_ = false;
    std::array<float, kInterpInner * kInterpTaps> interpTaps_{};
    float interpAbsSumMax_ = 1.0f;
    std::array<float, 2 * kInterpTaps> histL_{}, histR_{};   // last kInterpTaps inputs, stored twice
    std::size_t histPos_ = 0;
    float lastPhaseL_ = 0.0f, lastPhaseR_ = 0.0f;   // last inner phase of the previous interval
    float prevIntervalPeak_ = 0.0f;                 // the previous interval's peak, L/R linked

    float currentGain_ = 1.0f;
};

} // namespace Krate::DSP

