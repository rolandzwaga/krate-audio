// ==============================================================================
// Layer 2: DSP Processor - WaveguideString
// ==============================================================================
// Digital waveguide string resonator with EKS extensions.
// Two-segment delay loop with dispersion allpass cascade, a fractional-delay
// read (linear interpolation by default; a first-order Thiran allpass when
// opted in with setLoopInterpolation), weighted one-zero loss filter (a
// one-pole designed from decay times in seconds when opted in with
// setHighFrequencyDecay), and DC blocker. Velocity wave convention for Phase 4 bow readiness.
//
// Layer 2 (processors) | Namespace: Krate::DSP
// Spec: 129-waveguide-string-resonance
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (RAII, C++20)
// - Principle IX: Layer 2 (depends on Layer 0, Layer 1)
// - Principle X: DSP Constraints (allpass interpolation in feedback loop:
//   opt-in, LoopInterpolation::Allpass; the default read is linear)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include <krate/dsp/processors/iresonator.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/biquad.h>
#include <krate/dsp/primitives/dc_blocker.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/core/xorshift32.h>
#include <krate/dsp/core/rate_reference.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <numbers>
#include <utility>
#include <vector>

// The glide read's 16-tap dot product (readGlideSinc) as one SSE2 vector where
// the target has it; a four-lane scalar loop with the same lanes elsewhere.
#if defined(__SSE2__) || defined(_M_X64) || defined(__x86_64__) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define KRATE_WAVEGUIDE_SSE2 1
#include <emmintrin.h>
#else
#define KRATE_WAVEGUIDE_SSE2 0
#endif


namespace Krate::DSP {

class WaveguideString : public IResonator {
public:
    // =========================================================================
    // Constants
    // =========================================================================
    static constexpr int kMaxDispersionSections = 4;
    static constexpr size_t kMinDelaySamples = 4;
    static constexpr float kDefaultPickPosition = 0.13f;
    static constexpr float kSoftClipThreshold = 1.0f;
    static constexpr float kEnergyFloor = 1e-20f;
    static constexpr float kDcBlockerCutoffHz = 3.5f;
    static constexpr float kMinFrequency = 20.0f;
    /// FR-014: the noteOn noise burst's one-pole lowpass cutoff (default).
    static constexpr float kDefaultBurstLowpassHz = 5000.0f;
    /// T5.49: from 88.2 kHz up the brightness loss filter matches the 44.1 kHz
    /// one-zero's per-period gain at these two frequencies (designBrightnessLoss).
    static constexpr double kBrightnessMatchLowHz = 5000.0;
    static constexpr double kBrightnessMatchHighHz = 15000.0;

    // =========================================================================
    // ScatteringJunction Interface (FR-017)
    // =========================================================================
    // Abstract interface for the interaction point between two delay segments.
    // Accepts two incoming velocity waves and produces two outgoing waves.
    // Phase 3: PluckJunction (transparent). Phase 4: BowJunction (nonlinear).
    struct ScatteringJunction {
        /// Characteristic impedance Z = sqrt(T * mu), normalised to 1.0f.
        /// Unused in Phase 3 pluck; required for Phase 4 bow reflection
        /// coefficient (Z_bow / Z_string ratio).
        float characteristicImpedance = 1.0f;

        /// Scatter two incoming velocity waves into two outgoing waves.
        /// @param vLeft  Incoming velocity wave from nut side
        /// @param vRight Incoming velocity wave from bridge side
        /// @param excitation External excitation to inject at the junction
        /// @return {vOutLeft, vOutRight} Outgoing velocity waves
        [[nodiscard]] virtual std::pair<float, float> scatter(
            float vLeft, float vRight, float excitation) const noexcept
        {
            // Default: transparent pass-through (identity scatter)
            return {vRight + excitation, vLeft + excitation};
        }

        virtual ~ScatteringJunction() = default;
    };

    // =========================================================================
    // PluckJunction (FR-018)
    // =========================================================================
    // Phase 3 concrete implementation: transparent wave pass-through with
    // additive excitation injection. Impedance-independent.
    struct PluckJunction : ScatteringJunction {
        /// Transparent scatter: waves pass through, excitation added to both.
        [[nodiscard]] std::pair<float, float> scatter(
            float vLeft, float vRight, float excitation) const noexcept override
        {
            return {vRight + excitation, vLeft + excitation};
        }
    };

    // =========================================================================
    // Lifecycle
    // =========================================================================
    WaveguideString() noexcept = default;
    ~WaveguideString() override = default;

    // Non-copyable, movable
    WaveguideString(const WaveguideString&) = delete;
    WaveguideString& operator=(const WaveguideString&) = delete;
    WaveguideString(WaveguideString&&) noexcept = default;
    WaveguideString& operator=(WaveguideString&&) noexcept = default;

    /// Prepare for processing. Allocates delay lines for 20 Hz minimum.
    void prepare(double sampleRate) noexcept override
    {
        sampleRate_ = sampleRate;
        float maxDelaySec = 1.0f / kMinFrequency;
        nutSideDelay_.prepare(sampleRate, maxDelaySec);
        bridgeSideDelay_.prepare(sampleRate, maxDelaySec);
        // Burst scratch for the longest loop the delay line holds at this
        // rate (BR-087): noteOn fills the whole loop and never allocates.
        burstScratch_.resize(bridgeSideDelay_.maxDelaySamples() + 1);
        combScratch_.resize(bridgeSideDelay_.maxDelaySamples() + 1);
        dcBlocker_.prepare(sampleRate, kDcBlockerCutoffHz);

        auto sr = static_cast<float>(sampleRate);
        frequencySmoother_.configure(20.0f, sr);
        decaySmoother_.configure(20.0f, sr);
        brightnessSmoother_.configure(20.0f, sr);
        smoothersSettled_ = false;

        controlAlpha_ = std::exp(-1.0f / (0.005f * sr));
        perceptualAlpha_ = std::exp(-1.0f / (0.030f * sr));

        // The Allpass loop's rho depends on the sample rate (see process()).
        rhoCacheValid_ = false;
        // Brightness loss filter from the 2x rates up (88.2 kHz and above,
        // rateScaledPow2; T5.49, designBrightnessLoss). At 44.1 / 48 kHz the
        // one-zero stays: at 48 kHz its decay per period is within 0.03 dB
        // of 44.1 kHz's. 1 - cos w at both match points, at this rate and at
        // the reference, as 2 sin^2(w / 2).
        brightnessRateScaled_ = (rateScaledPow2(1, sampleRate) > 1);
        const auto oneMinusCos = [](double hz, double fs) {
            const double h = std::sin(std::numbers::pi * hz / fs);
            return 2.0 * h * h;
        };
        brightnessX1_ = oneMinusCos(kBrightnessMatchLowHz, sampleRate);
        brightnessX2_ = oneMinusCos(kBrightnessMatchHighHz, sampleRate);
        brightnessRefX1_ = oneMinusCos(kBrightnessMatchLowHz, kVoicingReferenceRateHz);
        brightnessRefX2_ = oneMinusCos(kBrightnessMatchHighHz, kVoicingReferenceRateHz);
        // Allpass loop: a retune() ramps the read over 2 ms (rampAllpassTap),
        // longer than a typical 64-sample control step, so successive retunes
        // join into one continuous length trajectory.
        allpassRampSamples_ = std::max(1, static_cast<int>(std::lround(0.002 * sampleRate)));
        allpassRampRemaining_ = 0;
        // While a ramp moves, the loop is read through the windowed sinc
        // (readGlideSinc), faded in and out over 0.5 ms and held for 0.5 ms
        // after the ramp: the allpass's coefficient transient decays as
        // |a|^n with |a| <= 1/3, below 1e-11 after the 24 samples at 48 kHz.
        glideMixStep_ = 1.0f / static_cast<float>(
            std::max(1, static_cast<int>(std::lround(0.0005 * sampleRate))));
        glideHoldSamples_ = std::max(1, static_cast<int>(std::lround(0.0005 * sampleRate)));
        glideMix_ = 0.0f;
        glideHold_ = 0;
        glideSinc_ = glideSincTable().data();  // built here, off the audio thread
        // Linear read above 44.1 kHz: the allpass tap and the section matched
        // to the 44.1 kHz read (T5.59, updateMatchedRead); fitted here, off
        // the audio thread.
        readRateMatched_ = detail::flooredRateHz(sampleRate) > kVoicingReferenceRateHz;
        if (readRateMatched_)
            readMatchTable_ = readMatchTableFor(sampleRate);
        readSection_ = {};
        readSectionZ1_ = 0.0;
        readSectionZ2_ = 0.0;
        prepared_ = true;
    }

    /// Seed per-voice RNG. Call once after prepare().
    void prepareVoice(uint32_t voiceId) noexcept
    {
        rng_.seed(voiceId);
    }

    // =========================================================================
    // IResonator Interface
    // =========================================================================

    void setFrequency(float f0) noexcept override
    {
        float maxF = static_cast<float>(sampleRate_) * 0.45f;
        frequency_ = std::clamp(f0, kMinFrequency, maxF);
        // Smoother operates in log2-frequency domain (FR-033)
        frequencySmoother_.setTarget(std::log2(frequency_));
        smoothersSettled_ = false;
    }

    void setDecay(float t60) noexcept override
    {
        decayTime_ = std::clamp(t60, 0.01f, 10.0f);
        decaySmoother_.setTarget(decayTime_);
        smoothersSettled_ = false;
    }

    void setBrightness(float brightness) noexcept override
    {
        brightness_ = std::clamp(brightness, 0.0f, 1.0f);
        brightnessSmoother_.setTarget(brightness_);
        smoothersSettled_ = false;
    }

    [[nodiscard]] float process(float excitation) noexcept override
    {
        if (!prepared_ || bridgeDelayFloat_ < static_cast<float>(kMinDelaySamples))
            return 0.0f;
        return closeLoop(readLoop(0), excitation);
    }

    /// @brief out[i] = process(in[i]) for i < numSamples, bit for bit.
    ///
    /// The loop is read at least a period back, so the reads of a run of
    /// samples shorter than the loop do not depend on that run's writes:
    /// readLoop() takes every read of the run first (sample j reading
    /// j samples nearer the write head), then closeLoop() runs the junction,
    /// the loop filters and the writes in order. The two passes are each a
    /// short dependency chain per sample instead of one long one (block-rate
    /// audit T6.20: a gliding ContinuousBody Strings body at 48 kHz spent most
    /// of its sample time waiting on that chain). In-place (in == out) is
    /// allowed.
    void processBlock(const float* in, float* out, size_t numSamples) noexcept
    {
        if (!prepared_ || bridgeDelayFloat_ < static_cast<float>(kMinDelaySamples)) {
            std::fill_n(out, numSamples, 0.0f);
            return;
        }
        std::array<float, kReadAheadMax> feedback{};
        size_t done = 0;
        while (done < numSamples) {
            const size_t run = std::min(numSamples - done, readAheadLimit());
            for (size_t j = 0; j < run; ++j)
                feedback[j] = readLoop(j);
            for (size_t j = 0; j < run; ++j)
                out[done + j] = closeLoop(feedback[j], in[done + j]);
            done += run;
        }
    }

private:
    /// Longest run processBlock() reads ahead of its writes.
    static constexpr size_t kReadAheadMax = 64;

    /// How many samples readLoop() may read ahead of the writes now. Sample j
    /// of a run reads delay index - j; that is the sample process() would
    /// read after j writes while every index the reads touch is at least j,
    /// and while none of them was clamped to the line's end. The reads lie
    /// within kGlideSincHalf samples of the read delay, which moves between
    /// where it is and the ramp's target.
    [[nodiscard]] size_t readAheadLimit() const noexcept
    {
        float lo = bridgeDelayFloat_;
        float hi = bridgeDelayFloat_;
        if (loopInterpolation_ == LoopInterpolation::Allpass || readRateMatched_) {
            lo = allpassReadDelay_;
            hi = allpassReadDelay_;
            if (allpassRampRemaining_ > 0) {
                lo = std::min(lo, allpassRampTarget_);
                hi = std::max(hi, allpassRampTarget_);
            }
        }
        if (!(lo >= 0.0f) || !(hi >= 0.0f))
            return 1;
        const auto minIndex = static_cast<long>(lo) - static_cast<long>(kGlideSincHalf);
        const auto maxIndex = static_cast<long>(hi) + static_cast<long>(kGlideSincHalf) + 2;
        if (minIndex < 1 || std::cmp_greater_equal(maxIndex, bridgeSideDelay_.maxDelaySamples()))
            return 1;
        return std::min(static_cast<size_t>(minIndex) + 1, kReadAheadMax);
    }

    /// An allpass tap moved `ahead` samples nearer the write head.
    [[nodiscard]] static DelayLine::AllpassTap shiftedTap(DelayLine::AllpassTap tap, size_t ahead) noexcept
    {
        tap.index0 -= ahead;
        tap.index1 -= ahead;
        return tap;
    }

    /// The loop read of the sample `ahead` samples after the last write
    /// (process(): 0; processBlock(): readAheadLimit()).
    [[nodiscard]] float readLoop(size_t ahead) noexcept
    {
        // --- Waveguide delay loop (FR-002, FR-004, FR-038) ---
        // Linear (default): linear interpolation is the one-zero FIR
        // (1-d) + d z^-1, whose gain falls to cos(w/2) at d = 0.5, so inside
        // the loop it damps the upper partials by a d-dependent amount on
        // every round trip, and its delay is exact only at DC (J.O. Smith,
        // Physical Audio Signal Processing, "Fractional Delay Filtering by
        // Linear Interpolation" and "Delay-Line Interpolation"). It stays the
        // default because Seraphis FR-084 / SC-014 pin the default render.
        // Allpass (opt-in): a first-order Thiran allpass through a precomputed
        // tap, unity gain at every frequency (same sources). After a retune()
        // the tap's delay ramps to the new length (see retune()); while it
        // moves, the loop is read through a windowed sinc instead
        // (readGlideSinc), crossfaded in and out.
        // Above 44.1 kHz the Linear read is the allpass read followed by the
        // section matched to the 44.1 kHz linear read (T5.59).
        float feedback = 0.0f;
        const bool matchedRead = readRateMatched_ && loopInterpolation_ == LoopInterpolation::Linear;
        if (loopInterpolation_ == LoopInterpolation::Allpass || matchedRead) {
            const bool moving = allpassRampRemaining_ > 0;
            if (moving) {
                if (--allpassRampRemaining_ == 0) {
                    allpassReadDelay_ = allpassRampTarget_;
                    bridgeAllpassTap_ = allpassRampTargetTap_;
                } else {
                    // From the target back by the steps left (not a running
                    // sum), like the coefficient below.
                    const auto stepsLeft = static_cast<float>(allpassRampRemaining_);
                    allpassReadDelay_ = allpassRampTarget_ - stepsLeft * allpassRampStep_;
                    // The tap's coefficient interpolated across the ramp
                    // (rampAllpassTap) while both ends read the same pair,
                    // instead of a tap rebuilt every sample (T5.83).
                    if (allpassRampCoeffInterp_)
                        bridgeAllpassTap_.coeff = allpassRampTargetTap_.coeff
                            - stepsLeft * allpassRampCoeffStep_;
                    else
                        bridgeAllpassTap_ = bridgeSideDelay_.makeAllpassTap(allpassReadDelay_);
                }
            }
            // The allpass runs every sample, so its state is its own output
            // history when the read hands back to it.
            feedback = bridgeSideDelay_.readAllpass(shiftedTap(bridgeAllpassTap_, ahead));
            if (moving) {
                glideHold_ = glideHoldSamples_;
                glideMix_ = std::min(1.0f, glideMix_ + glideMixStep_);
            } else if (glideHold_ > 0) {
                --glideHold_;
            } else if (glideMix_ > 0.0f) {
                glideMix_ = std::max(0.0f, glideMix_ - glideMixStep_);
            }
            if (glideMix_ > 0.0f)
                feedback += glideMix_ * (readGlideSinc(allpassReadDelay_, feedback, ahead) - feedback);
            if (matchedRead)
                feedback = processReadSection(feedback);
        } else {
            feedback = bridgeSideDelay_.readLinear(bridgeDelayFloat_ - static_cast<float>(ahead));
        }
        return feedback;
    }

    /// Junction, soft clip, loop filters and the write, from the loop read.
    [[nodiscard]] float closeLoop(float feedback, float excitation) noexcept
    {
        // Smooth parameters and recompute coefficients
        // frequencySmoother_ operates in log2-frequency domain (FR-033)
        // Once all three are within their completion threshold, process()
        // returns each target unchanged until a setter moves one, so they are
        // snapped (what that process() does) and read as targets (T6.20: a
        // ContinuousBody glide snaps them after every retune).
        float smoothedLogFreq = 0.0f;
        float smoothedDecay = 0.0f;
        float smoothedBrightness = 0.0f;
        if (smoothersSettled_) {
            smoothedLogFreq = frequencySmoother_.getTarget();
            smoothedDecay = decaySmoother_.getTarget();
            smoothedBrightness = brightnessSmoother_.getTarget();
        } else {
            smoothedLogFreq = frequencySmoother_.process();
            smoothedDecay = decaySmoother_.process();
            smoothedBrightness = brightnessSmoother_.process();
            if (frequencySmoother_.isComplete() && decaySmoother_.isComplete()
                && brightnessSmoother_.isComplete())
                snapSmoothers();
        }

        // Recompute loss filter coefficients from smoothed values.
        //
        // MEMOISED, and bit-identically so: `rho` is a pure function of
        // (smoothedLogFreq, smoothedDecay) - `std::exp2` then `std::pow` - and
        // both smoothers return the IDENTICAL float on every call once they
        // have settled (OnePoleSmoother::process snaps current_ to target_
        // inside kCompletionThreshold). A sustained string therefore paid two
        // transcendentals per sample for a constant. The cache is keyed on the
        // exact float inputs, so any movement of either smoother misses it and
        // recomputes. With setHighFrequencyDecay() the one-pole's coefficient
        // is recomputed with rho (same keys; a change of the HF target
        // invalidates the cache), so a glide or a decay change keeps it matched.
        const bool rhoStale = !rhoCacheValid_ || smoothedLogFreq != cachedLogFreq_
                            || smoothedDecay != cachedDecay_;
        if (rhoStale) {
            const float smoothedFreq = std::exp2(smoothedLogFreq);
            cachedRho_ = computeRho(smoothedFreq, smoothedDecay);
            if (hfDecayEnabled_) {
                // From 88.2 kHz up with the one-zero matched to 44.1 kHz (T9.69).
                const BrightnessLossDesign d = designHighFrequencyLoss(smoothedFreq, smoothedDecay);
                cachedBrightnessZ_ = d.z;
                cachedLossA_ = d.a;
            }
            if (loopInterpolation_ == LoopInterpolation::Allpass) {
                // With a unity-gain read, the in-loop DC blocker is the only
                // other gain in the loop: above a few times its 3.5 Hz cutoff
                // it passes 1/sqrt(R) > 1 (+0.18 neper/s at 800 Hz / 48 kHz,
                // a 4 s T60 measured 4.47 s). Divide it out at f0 so the
                // loop gain at f0 is rho, the decay the caller set.
                cachedRho_ /= computeDcBlockerMagnitude(smoothedFreq,
                                                        static_cast<float>(sampleRate_));
            }
            cachedLogFreq_ = smoothedLogFreq;
            cachedDecay_ = smoothedDecay;
            rhoCacheValid_ = true;
        }
        const float rho = cachedRho_;
        float S = smoothedBrightness * 0.5f; // map [0,1] -> [0,0.5]
        // From 88.2 kHz up the brightness acts through the filter matched to the
        // reference one-zero (T5.49), redesigned only when S moves.
        const bool brightnessMatched = brightnessRateScaled_ && !hfDecayEnabled_;
        if (brightnessMatched && (rhoStale || S != cachedBrightnessS_)) {
            const BrightnessLossDesign d = designBrightnessLoss(S);
            cachedBrightnessZ_ = d.z;
            cachedLossA_ = d.a;
            cachedBrightnessS_ = S;
        }
        const bool onePoleLoss = hfDecayEnabled_ || brightnessMatched;

        // Summing junction: feedback + excitation (FR-038 output tap point)
        float junction = feedback + excitation;

        // Soft clipper (FR-012)
        float output = softClip(junction);

        // DC blocker (FR-008, R-004, spec-130 FR-021)
        // Relocated after bow junction output, before signal re-enters delay.
        float dcOut = dcBlocker_.process(output);

        // --- Loop filters ---

        // Dispersion allpass cascade (FR-009): kMaxDispersionSections equal
        // first-order allpass sections y = a x + z, z = x - a y, in place
        // (block-rate audit T6.20). This is Biquad::process's arithmetic on the
        // coefficients configureDispersionFilters gives it (b0 = a1 = a,
        // b1 = 1, b2 = a2 = 0, so z2 stays 0): the same output bit for bit,
        // without four calls' finiteness check, path branch and second state.
        // A non-finite input resets the first section and passes 0 on, as the
        // first Biquad did.
        float x = dcOut;
        if (frozenStiffness_ > 1e-6f) {
            if (!detail::isFiniteBits(x)) {
                dispersionZ_[0] = 0.0f;
                x = 0.0f;
            }
            if (dispersionAllpass_) {
                const float a = dispersionA_;
                for (float& z : dispersionZ_) {
                    const float y = a * x + z;
                    z = detail::flushDenormal(x - a * y);
                    x = y;
                }
            }
        }

        float lossOutput = 0.0f;
        if (onePoleLoss) {
            // One-pole loss filter (setHighFrequencyDecay, T4.4 / MB-209):
            // H(z) = rho (1 + a) / (1 + a z^-1); lossState_ holds the
            // previous OUTPUT. From 88.2 kHz up the brightness (T5.49) and
            // the HF decay (T9.69) put the one-zero (1 - z) + z z^-1 in front of it.
            if (brightnessRateScaled_) {
                const float xIn = x;
                x = (1.0f - cachedBrightnessZ_) * xIn + cachedBrightnessZ_ * brightnessZState_;
                brightnessZState_ = xIn;
            }
            lossOutput = rho * (1.0f + cachedLossA_) * x - cachedLossA_ * lossState_;
        } else {
            // Loss filter: H(z) = rho * [(1-S) + S * z^-1] (FR-005, R-003)
            lossOutput = rho * ((1.0f - S) * x + S * lossState_);
            lossState_ = x;
        }

        // Energy floor clamp (FR-036)
        if (std::abs(lossOutput) < kEnergyFloor)
            lossOutput = 0.0f;
        if (onePoleLoss)
            lossState_ = lossOutput;

        // Write filtered signal into bridge-side delay (completes the loop)
        bridgeSideDelay_.write(lossOutput);

        // Update energy followers (FR-023, FR-024) at output tap
        float squared = output * output;
        controlEnergy_ = controlAlpha_ * controlEnergy_
                       + (1.0f - controlAlpha_) * squared;
        perceptualEnergy_ = perceptualAlpha_ * perceptualEnergy_
                          + (1.0f - perceptualAlpha_) * squared;

        // Store feedback velocity for Phase 4 (FR-013)
        feedbackVelocity_ = output;

        return output;
    }


public:

    [[nodiscard]] float getControlEnergy() const noexcept override
    {
        return controlEnergy_;
    }

    [[nodiscard]] float getPerceptualEnergy() const noexcept override
    {
        return perceptualEnergy_;
    }

    void silence() noexcept override
    {
        nutSideDelay_.reset();
        bridgeSideDelay_.reset();
        dcBlocker_.reset();
        dispersionZ_.fill(0.0f);
        lossState_ = 0.0f;
        brightnessZState_ = 0.0f;
        readSectionZ1_ = 0.0;
        readSectionZ2_ = 0.0;
        controlEnergy_ = 0.0f;
        perceptualEnergy_ = 0.0f;
        feedbackVelocity_ = 0.0f;
        nutDelaySamples_ = 0;
        bridgeDelaySamples_ = 0;
        bridgeDelayFloat_ = 0.0f;
    }

    [[nodiscard]] float getFeedbackVelocity() const noexcept override
    {
        return feedbackVelocity_;
    }

    // =========================================================================
    // Type-Specific Setters
    // =========================================================================

    /// Set string stiffness (inharmonicity). Frozen at note onset.
    void setStiffness(float stiffness) noexcept
    {
        stiffness_ = std::clamp(stiffness, 0.0f, 1.0f);
    }

    /// Set pick/interaction position. Frozen at note onset.
    void setPickPosition(float position) noexcept
    {
        pickPosition_ = std::clamp(position, 0.0f, 1.0f);
    }

    /// Cutoff (Hz) of the one-pole lowpass that shapes noteOn()'s noise burst
    /// (opt-in, default kDefaultBurstLowpassHz, the fixed FR-014 cutoff every
    /// pre-existing caller renders with). Clamped to [20 Hz, 0.45 fs] at
    /// noteOn(). Takes effect at the next noteOn(). (Membrum audit T4.38: a
    /// bowed string's burst follows the bow's velocity brightness.)
    void setNoiseBurstLowpass(float hz) noexcept
    {
        burstLowpassHz_ = hz;
    }

    /// Fractional-delay read of the loop.
    enum class LoopInterpolation : std::uint8_t { Linear, Allpass };

    /// @brief Choose how the loop reads its fractional delay (opt-in).
    ///
    /// Linear (default) is the read every pre-existing caller renders with;
    /// it stays bit-identical (Seraphis FR-084 / SC-014) at 44.1 kHz. Above
    /// 44.1 kHz it is realised as the allpass read followed by a section that
    /// damps each pass as the 44.1 kHz linear read does (T5.59,
    /// updateMatchedRead), at the pitch the linear read gives at that rate.
    ///
    /// Allpass reads the loop through the first-order string-tuning allpass
    /// of the Extended Karplus-Strong algorithm (J.O. Smith, Physical Audio
    /// Signal Processing, "Extended Karplus-Strong Algorithm"; Jaffe & Smith,
    /// "Extensions of the Karplus-Strong Plucked-String Algorithm", Computer
    /// Music Journal 7(2), 1983), with the fraction kept in [0.5, 1.5)
    /// (DelayLine::makeAllpassTap). Its gain is 1 at every frequency, so the
    /// loop no longer damps upper partials by an amount that depends on the
    /// loop length's fraction of a sample. noteOn() and retune() then set the
    /// loop length from the exact resonance budget retune() documents
    ///     D = period - 1 - dLoss - dDisp - dDC
    /// (every in-loop phase delay at f0, no empirical factors), and realise D
    /// with the allpass's own phase delay at f0; rho is divided by the
    /// DC blocker's gain at f0 so the loop gain at f0 is exactly rho.
    ///
    /// Meant to be called once, after prepare() and before noteOn(). Switched
    /// mid-note, the read changes at once (the allpass tap is built for the
    /// current loop length); the exact budget applies from the next noteOn()
    /// or retune().
    void setLoopInterpolation(LoopInterpolation mode) noexcept
    {
        loopInterpolation_ = mode;
        rhoCacheValid_ = false;
        if (mode == LoopInterpolation::Allpass && prepared_)
            configureAllpassTap(bridgeDelayFloat_, frequency_, static_cast<float>(sampleRate_));
        else if (readRateMatched_ && prepared_)
            updateMatchedRead(frequency_, static_cast<float>(sampleRate_), false);
    }

    [[nodiscard]] LoopInterpolation getLoopInterpolation() const noexcept
    {
        return loopInterpolation_;
    }

    /// @brief Set the loop's high-frequency decay in seconds (opt-in; Membrum
    /// audit T4.4, MB-209).
    ///
    /// The default loss filter rho * ((1 - S) + S z^-1) has a fixed S
    /// (setBrightness) and acts once per period, so the decay in seconds of a
    /// partial at a fixed frequency scales with f0 and with the sample rate
    /// (J.O. Smith, CCRMA REALSIMPLE, "One-Zero String Damping Filter"): the
    /// 4 kHz partial of a 200 Hz string with S = 0.5 rang 0.445 / 0.491 /
    /// 1.443 s at 44.1 / 48 / 96 kHz. Once this is called, the loss filter is
    /// the one-pole g (1 + a) / (1 + a z^-1) (designOnePoleLossCoeff): rho at
    /// DC, as before, and a per-period gain of 10^(-3 / (f0 t60AtRefSeconds))
    /// at `refHz`, redesigned whenever f0 or the decay moves, so a partial at
    /// `refHz` decays in `t60AtRefSeconds` at every f0 and every rate. The
    /// brightness is then ignored. `refHz` is clamped to [20 Hz, 0.45 fs].
    /// Call it before noteOn(); a call while the string rings takes effect on
    /// the next sample (unsmoothed).
    void setHighFrequencyDecay(float t60AtRefSeconds, float refHz) noexcept
    {
        const float maxRef = static_cast<float>(sampleRate_) * 0.45f;
        const float ref = std::clamp(refHz, kMinFrequency, std::max(kMinFrequency, maxRef));
        if (!hfDecayEnabled_ || t60AtRefSeconds != hfT60Ref_ || ref != hfRefHz_)
            rhoCacheValid_ = false;
        hfDecayEnabled_ = true;
        hfT60Ref_ = t60AtRefSeconds;
        hfRefHz_ = ref;
    }

    /// @brief Return to the default one-zero (brightness) loss filter.
    void clearHighFrequencyDecay() noexcept
    {
        if (hfDecayEnabled_)
            rhoCacheValid_ = false;
        hfDecayEnabled_ = false;
    }

    /// @brief Coefficient `a` of the one-pole loss filter
    /// H(z) = g (1 + a) / (1 + a z^-1), g = rho = 10^(-3 / (f0 t60)), whose
    /// gain is rho at DC and rho * r at `refHz`, r = 10^(-3 / (f0 t60AtRef))
    /// / rho: the per-period gain that decays a partial at `refHz` in
    /// `t60AtRef` seconds when the filter acts once per period (J.O. Smith,
    /// Physical Audio Signal Processing, "Loop Filter Identification":
    /// |H(w_k)| = 10^(-3 / (f0 T60(f_k)))). Chaigne & Askenfelt, "Numerical
    /// simulations of piano strings I", JASA 95(2), 1994, give the damping as
    /// sigma = b1 + b3 w^2 in physical frequency, independent of the sampling
    /// grid; a decay set in seconds at a physical frequency keeps that
    /// property. The one-pole loss-filter form g (1 + a) / (1 + a z^-1)
    /// designed from the T60 at DC and at a high frequency is the one the
    /// audit attributes to Valimaki and colleagues (report MB-209); the audit
    /// did not open that paper, so it is not cited here as read.
    ///
    /// Derivation: |H|^2 / rho^2 = (1 + a)^2 / (1 + 2 a cos w + a^2) = r^2
    /// gives A a^2 + 2 B a + A = 0 with A = 1 - r^2, B = 1 - r^2 cos w,
    /// w = 2 pi refHz / sr. Its root in (-1, 0] is
    /// a = (-B + sqrt(B^2 - A^2)) / A, evaluated here as the algebraically
    /// equal -A / (B + sqrt(B^2 - A^2)), which does not cancel as r -> 1.
    /// A target at or above the DC T60 (r >= 1) asks for no extra loss and
    /// returns exactly 0 by a branch.
    [[nodiscard]] static float designOnePoleLossCoeff(float f0, float sr, float t60,
                                                      float t60AtRef, float refHz) noexcept
    {
        if (!(t60AtRef < t60))
            return 0.0f;  // r >= 1 (or a non-finite input): no extra loss
        const double f0d = std::max(static_cast<double>(f0), 1.0);
        const double t60d = std::max(static_cast<double>(t60), 0.001);
        const double refT = std::max(static_cast<double>(t60AtRef), 0.001);
        // r^2 = 10^(-6 / (f0 t60AtRef)) / 10^(-6 / (f0 t60))
        const double r2 = std::pow(10.0, -6.0 / f0d * (1.0 / refT - 1.0 / t60d));
        if (!(r2 < 1.0))
            return 0.0f;
        const double w = 2.0 * std::numbers::pi * static_cast<double>(refHz)
                       / std::max(static_cast<double>(sr), 1.0);
        const double A = 1.0 - r2;
        const double B = 1.0 - r2 * std::cos(w);
        const double den = B + std::sqrt(std::max(0.0, B * B - A * A));
        if (!(den > 0.0))
            return 0.0f;
        return static_cast<float>(std::clamp(-A / den, -0.999, 0.0));
    }

    /// The brightness loss filter from 88.2 kHz up: the one-zero
    /// (1 - z) + z z^-1 followed by the one-pole (1 + a) / (1 + a z^-1).
    struct BrightnessLossDesign {
        float z = 0.0f;
        float a = 0.0f;
    };

    /// @brief The brightness loss filter from 88.2 kHz up
    /// (T5.49, RULE-1207-WAVEGUIDE-LOOP-LEVEL).
    ///
    /// The loss filter acts once per pass of the loop, so its gain at a
    /// physical frequency is the partial's decay per period. The reference
    /// one-zero (1 - S) + S z^-1 at 44.1 kHz damps a partial at f by
    /// |(1 - S) + S e^{-j 2 pi f / 44100}| per period; the same one-zero at a
    /// higher rate damps it less (a 110 Hz pluck read +1.1 dB at 192 kHz in
    /// its first 100 ms). From 88.2 kHz up the brightness is a one-zero times a
    /// one-pole, both unity at DC, whose gain equals the reference one-zero's
    /// at kBrightnessMatchLowHz and kBrightnessMatchHighHz. With
    /// x = 1 - cos w, the one-zero's squared gain is 1 - 2 u x
    /// (u = z (1 - z) <= 1/4) and the one-pole's 1 / (1 + 2 c x)
    /// (c = -a / (1 + a)^2 >= 0), so a target squared gain T at both points
    /// is the linear system u x + c T x = (1 - T) / 2. Where its solution
    /// leaves u in [0, 1/4] or makes c negative, u is clamped and c matches
    /// the lower point alone (S near 0.5, whose reference has its zero at
    /// 22.05 kHz). Above 22.05 kHz, where the reference has no content, the
    /// filter keeps falling. S = 0 returns z = a = 0.
    [[nodiscard]] BrightnessLossDesign designBrightnessLoss(float S) const noexcept
    {
        if (!(S > 0.0f))
            return {};
        const auto s = static_cast<double>(S);
        const double g = 2.0 * s * (1.0 - s);
        // Reference one-zero, squared gain at both points.
        const double t1 = 1.0 - g * brightnessRefX1_;
        const double t2 = 1.0 - g * brightnessRefX2_;
        const double x1 = brightnessX1_;
        const double b1 = 0.5 * (1.0 - t1);
        auto [u, c] = solveTwoPointLoss(t1, t2);
        if (u < 0.0 || u > 0.25 || c < 0.0) {
            u = std::clamp(u, 0.0, 0.25);
            c = (t1 > 0.0 && x1 > 0.0) ? std::max(0.0, (b1 - u * x1) / (t1 * x1)) : 0.0;
        }
        return lossDesignFrom(u, c);
    }

    /// @brief The HF-decay loss filter at this rate (setHighFrequencyDecay;
    /// T9.69, RULE-1211-T960-STRING-HF-DECAY-192K).
    ///
    /// At 44.1 and 48 kHz it is the one-pole of designOnePoleLossCoeff
    /// (z = 0), unchanged. That one-pole's squared gain per period is
    /// 1 / (1 + 2 c (1 - cos w)): designed at each rate to meet the target at
    /// refHz, it damped the partials above refHz faster the higher the rate,
    /// because 1 - cos w keeps rising where 44.1 kHz's flattens towards its
    /// Nyquist (the 8 and 12 kHz partials of a 250 Hz string, 1 s at 4 kHz:
    /// T60 -6.3 % and -16.0 % at 192 kHz). From 88.2 kHz up it is a one-zero
    /// times a one-pole, unity at DC, whose gain equals the 44.1 kHz
    /// one-pole's at kBrightnessMatchLowHz and kBrightnessMatchHighHz (the
    /// system designBrightnessLoss solves). Matching that flattening asks for
    /// u < 0: a one-zero that lifts the top (z < 0, its zero inside the unit
    /// circle) under a steeper one-pole. The loop stays passive while
    /// u + c >= 0 (squared gain (1 - 2 u x) / (1 + 2 c x) <= 1); a solution
    /// outside that, or with u > 1/4 or c < 0, falls back to the one-pole.
    [[nodiscard]] BrightnessLossDesign designHighFrequencyLoss(float f0, float t60) const noexcept
    {
        BrightnessLossDesign d;
        d.a = designLossCoeff(f0, t60);
        if (!brightnessRateScaled_)
            return d;
        constexpr auto srRef = static_cast<float>(kVoicingReferenceRateHz);
        const auto aRef = static_cast<double>(designOnePoleLossCoeff(
            f0, srRef, t60, hfT60Ref_, std::min(hfRefHz_, srRef * 0.45f)));
        const double cRef = -aRef / ((1.0 + aRef) * (1.0 + aRef));
        const double t1 = 1.0 / (1.0 + 2.0 * cRef * brightnessRefX1_);
        const double t2 = 1.0 / (1.0 + 2.0 * cRef * brightnessRefX2_);
        const auto [u, c] = solveTwoPointLoss(t1, t2);
        if (u > 0.25 || c < 0.0 || u + c < 0.0)
            return d;
        return lossDesignFrom(u, c);
    }

    // =========================================================================
    // Note Lifecycle (called by voice engine)
    // =========================================================================

    /// Trigger a new note. Freezes stiffness and pick position,
    /// computes delay lengths, fills excitation, resets loop state.
    void noteOn(float f0, float velocity) noexcept
    {
        if (!prepared_ || f0 < kMinFrequency)
            return;

        float sr = static_cast<float>(sampleRate_);
        float maxF = sr * 0.45f;
        f0 = std::clamp(f0, kMinFrequency, maxF);

        // Freeze parameters at onset (FR-010, FR-015)
        frozenPickPosition_ = pickPosition_;
        frozenStiffness_ = stiffness_;

        // Set frequency for smoothers (log2-domain for FR-033)
        frequency_ = f0;
        frequencySmoother_.snapTo(std::log2(f0));
        decaySmoother_.snapTo(decayTime_);
        brightnessSmoother_.snapTo(brightness_);
        smoothersSettled_ = false;

        // Compute inharmonicity coefficient B from stiffness [0,1]
        // Map stiffness 0->0, 1->0.002 (guitar/moderate string range)
        // B=0.0001 is nylon guitar, B=0.002 is steel guitar treble.
        // Piano treble (B>0.01) deferred to future phase with 6-8 sections.
        float B = frozenStiffness_ * 0.002f;

        // Step 1: Configure dispersion filters FIRST (need coefficients for phase delay)
        configureDispersionFilters(B, f0, sr);

        // Step 2: Compute loss filter coefficients (FR-005)
        float rho = computeRho(f0, decayTime_);
        float S = brightness_ * 0.5f;

        // Step 3: Compute phase delays of in-loop filters at f0, in double
        // (T6.19): the budget is ~200 samples, so a float sum keeps only
        // ~1.5e-5 of its fraction, and fast-math moved it by 2.3e-4.
        const double period = static_cast<double>(sr) / static_cast<double>(f0);

        const double dLoss = computeLoopLossPhaseDelay(f0, sr, S);
        const double dDisp = computeDispersionPhaseDelay(f0, sr);

        // Step 4: Compute the delay of the loop read.
        // LINEAR PATH ONLY (the default): the empirical factors below belong
        // to the linear read and are kept bit-identical (FR-084 / SC-014).
        // They omit the DC blocker's phase lead, which leaves the fundamental
        // up to +12 cents sharp at 80 Hz (see the comment above retune()).
        // Both loss and dispersion compensations use the same empirical 0.55
        // factor, as both are in-loop allpass-like filters whose standalone
        // phase delay overestimates the effective loop contribution with
        // linear interpolation.
        // Dispersion compensation: analytical phase delay scaled by empirical
        // factor 0.96. First-order allpass phase delay at f0 slightly
        // overestimates the effective pitch contribution in the feedback loop
        // with linear interpolation. Factor calibrated for < 5 cent accuracy
        // across stiffness range with B <= 0.002 (FR-007, analytical approach).
        // ALLPASS PATH: the exact budget (computeExactBudget), realised by the
        // allpass tap at f0 (configureAllpassTap).
        const bool allpassLoop = (loopInterpolation_ == LoopInterpolation::Allpass);
        const bool brightnessMatched = brightnessRateScaled_ && !hfDecayEnabled_;
        double D = 0.0;
        if (allpassLoop) {
            D = computeExactBudget(f0, sr, S);
        } else if (brightnessMatched) {
            // T5.49: the empirical 0.55 stays on the phase delay of the
            // one-zero with S; what the matched filter delays beyond it comes
            // out in full, so the linear loop keeps the tuning it had at
            // this rate.
            const double dOneZero = computeLossPhaseDelay(f0, sr, S);
            D = period - 1.0 - 0.55 * dOneZero - (dLoss - dOneZero) - 0.96 * dDisp;
        } else {
            D = period - 1.0 - 0.55 * dLoss - 0.96 * dDisp;
        }

        // Clamp to valid range
        float maxD = static_cast<float>(bridgeSideDelay_.maxDelaySamples());
        bridgeDelayFloat_ = static_cast<float>(
            std::clamp(D, static_cast<double>(kMinDelaySamples), static_cast<double>(maxD)));
        if (allpassLoop) {
            configureAllpassTap(bridgeDelayFloat_, f0, sr);
        } else if (readRateMatched_) {
            // T5.59: the section the 44.1 kHz read's damping asks for at f0.
            constexpr auto srRef = static_cast<float>(kVoicingReferenceRateHz);
            referenceDispersionA_ = designDispersionCoeff(B, std::min(f0, srRef * 0.45f), srRef);
            referenceReadFraction_ = referenceReadFraction(f0, S, false);
            updateMatchedRead(f0, sr, false);
            readSectionZ1_ = 0.0;
            readSectionZ2_ = 0.0;
        }

        // Store integer equivalent for excitation fill and debug
        auto bridgeN = static_cast<size_t>(std::round(bridgeDelayFloat_));
        bridgeDelaySamples_ = std::clamp(bridgeN, kMinDelaySamples,
                                         bridgeSideDelay_.maxDelaySamples());

        // Nut delay for pick position comb (used only during excitation fill)
        size_t nutLen = static_cast<size_t>(
            std::max(static_cast<float>(kMinDelaySamples),
                     std::round(frozenPickPosition_ * static_cast<float>(bridgeDelaySamples_))));
        nutDelaySamples_ = std::min(nutLen, nutSideDelay_.maxDelaySamples());

        totalLoopDelay_ = static_cast<float>(period); // by construction

        // Debug: store computed values for test verification
        debugNutDelay_ = nutDelaySamples_;
        debugBridgeDelay_ = bridgeDelaySamples_;
        debugDelta_ = bridgeDelayFloat_ - std::floor(bridgeDelayFloat_);
        debugLossDelay_ = static_cast<float>(dLoss);
        debugDcDelay_ = static_cast<float>(computeDcBlockerPhaseDelay(f0, sr));
        debugDispersionDelay_ = static_cast<float>(dDisp);
        debugIntegerBudget_ = static_cast<float>(D);

        // Store loss filter state
        lossRho_ = rho;
        lossS_ = S;
        lossState_ = 0.0f;
        brightnessZState_ = 0.0f;

        // Compute excitation gain (FR-026, FR-027, FR-028)
        // Energy normalisation ensures consistent loudness across pitch range.
        //
        // FR-027: Compensate for total loop gain at f0. Higher-frequency
        // strings have gTotal closer to 1.0 (less loss per cycle), so their
        // steady-state amplitude is naturally higher. Dividing by gTotal
        // pre-compensates the excitation level.
        //
        // FR-026: Frequency-dependent scaling. Higher-frequency strings
        // sustain at a higher steady-state amplitude relative to excitation
        // because gTotal is closer to 1. The geometric series sum of the
        // recirculating signal is 1/(1-gTotal), which is larger for higher
        // gTotal. We apply sqrt(fRef/f0) as an empirical correction that
        // attenuates high-frequency excitation and boosts low-frequency
        // excitation, calibrated to keep C2-C6 within 3 dB (SC-009).
        //
        // Empirical calibration factor: 0.55 tunes the frequency
        // compensation to achieve consistent RMS across the playable range.
        // Without it, the sqrt(fRef/f0) alone slightly over-compensates.
        constexpr float fRef = 261.6f; // middle C reference frequency
        constexpr float kFreqCalibration = 0.55f;
        float freqScale = std::pow(fRef / f0, kFreqCalibration * 0.5f);

        // Loop gain at f0 (FR-027)
        float wGain = 2.0f * std::numbers::pi_v<float> * f0 / sr;
        float lossGainAtF0 = 0.0f;
        if (hfDecayEnabled_ && !brightnessRateScaled_) {
            // One-pole: |H(w0)| = rho (1 + a) / sqrt(1 + 2 a cos w0 + a^2).
            const float a = designLossCoeff(f0, decayTime_);
            lossGainAtF0 = rho * (1.0f + a)
                / std::sqrt(std::max(1.0f + 2.0f * a * std::cos(wGain) + a * a, 1e-12f));
        } else if (hfDecayEnabled_ || brightnessMatched) {
            // T5.49 / T9.69: the one-zero with z times the one-pole with a.
            const BrightnessLossDesign d = hfDecayEnabled_ ? designHighFrequencyLoss(f0, decayTime_)
                                                           : designBrightnessLoss(S);
            const float cw = std::cos(wGain);
            lossGainAtF0 = rho * (1.0f + d.a)
                * std::sqrt((1.0f - d.z) * (1.0f - d.z) + 2.0f * d.z * (1.0f - d.z) * cw
                            + d.z * d.z)
                / std::sqrt(std::max(1.0f + 2.0f * d.a * cw + d.a * d.a, 1e-12f));
        } else {
            lossGainAtF0 = rho * std::sqrt(
                (1.0f - S) * (1.0f - S)
                + 2.0f * S * (1.0f - S) * std::cos(wGain)
                + S * S);
        }
        float gTotal = std::max(lossGainAtF0, 0.001f); // avoid div by zero
        excitationGain_ = freqScale / gTotal;

        // Reset delay lines and filter states
        nutSideDelay_.reset();
        bridgeSideDelay_.reset();
        dcBlocker_.reset();

        // Generate noise burst excitation (FR-014)
        // Fill nut-side delay with shaped noise
        float velScale = velocity * excitationGain_;

        // One-pole LP for noise shaping (FR-014)
        // Fixed cutoff ensures consistent excitation energy injection.
        // Velocity controls amplitude; spectral brightness comes from the
        // loss filter's frequency-dependent damping in the feedback loop.
        // setNoiseBurstLowpass (opt-in, T4.38) moves the cutoff; at the
        // default a branch keeps the original constant expression.
        // T5.67 (RULE-1208-WAVEGUIDE-ONSET-LEVEL): above 44.1 kHz the burst is
        // the one the 44.1 kHz string builds for this note (its loop length,
        // lowpass and comb, the same noise), resampled band-limited onto this
        // loop (writeReferenceBurst, T9.60). A burst drawn at this rate is another
        // noise, with its own low harmonics and energy above 22.05 kHz: its
        // onset level was off 44.1 kHz's by up to 0.76 dB at 110 Hz.
        const bool referenceBurst = readRateMatched_;
        const float burstSr = referenceBurst ? static_cast<float>(kVoicingReferenceRateHz) : sr;
        constexpr float lpCutoff = kDefaultBurstLowpassHz;
        float lpAlpha = 0.0f;
        if (burstLowpassHz_ == kDefaultBurstLowpassHz) {
            lpAlpha = std::exp(-2.0f * std::numbers::pi_v<float> * lpCutoff / burstSr);
        } else {
            const float cutoff = std::clamp(burstLowpassHz_, kMinFrequency, burstSr * 0.45f);
            lpAlpha = std::exp(-2.0f * std::numbers::pi_v<float> * cutoff / burstSr);
        }
        float lpState = 0.0f;

        // Generate noise into bridge delay line (single-loop design)
        // The whole loop, in scratch reserved by prepare() (BR-087).
        size_t totalNoiseSamples = bridgeDelaySamples_;
        float* excBuf = burstScratch_.data();
        const size_t loopSamples = std::min(totalNoiseSamples, burstScratch_.size());
        size_t nSamples = loopSamples;
        if (referenceBurst) {
            // The 44.1 kHz string's loop length for this note, as its noteOn
            // rounds it (never longer than this loop).
            constexpr auto srRef = static_cast<float>(kVoicingReferenceRateHz);
            const float refDispA = allpassLoop
                ? designDispersionCoeff(B, std::min(f0, srRef * 0.45f), srRef)
                : referenceDispersionA_;
            const auto refLen = static_cast<size_t>(
                std::round(referenceLoopDelay(f0, S, refDispA, allpassLoop)));
            nSamples = std::clamp(refLen, kMinDelaySamples, loopSamples);
        }

        for (size_t i = 0; i < nSamples; ++i) {
            float noise = rng_.nextFloatSigned();
            // One-pole lowpass
            lpState = lpAlpha * lpState + (1.0f - lpAlpha) * noise;
            excBuf[i] = lpState;
        }

        // Apply pick-position comb filter (FR-015)
        // H(z) = 1 - z^{-M} creates spectral nulls at harmonics that are
        // integer multiples of 1/beta. Since the excitation buffer becomes
        // periodic in the delay line, apply the comb circularly so the
        // first M samples also get filtered (they would otherwise leak
        // energy into the nulled harmonics).
        size_t M = static_cast<size_t>(std::max(1.0f,
            std::round(frozenPickPosition_ * static_cast<float>(referenceBurst ? nSamples : bridgeDelaySamples_))));
        if (M < nSamples) {
            // Make a copy so circular subtraction reads original values
            float* combBuf = combScratch_.data();
            for (size_t i = 0; i < nSamples; ++i)
                combBuf[i] = excBuf[i];
            for (size_t i = 0; i < nSamples; ++i) {
                size_t delayed = (i + nSamples - M) % nSamples;
                excBuf[i] = combBuf[i] - combBuf[delayed];
            }
        }

        // Normalize excitation buffer RMS to 1.0 before applying velocity
        // and excitation gain. This ensures consistent energy injection
        // regardless of LP cutoff (velocity-dependent brightness) and comb
        // filter interaction, giving even velocity response across pitches.
        float excRms = 0.0f;
        for (size_t i = 0; i < nSamples; ++i)
            excRms += excBuf[i] * excBuf[i];
        excRms = std::sqrt(excRms / static_cast<float>(nSamples));
        float normScale = (excRms > 1e-10f) ? (1.0f / excRms) : 1.0f;

        // Scale by velocity and excitation gain, write into bridge delay
        if (referenceBurst) {
            writeReferenceBurst(excBuf, nSamples, loopSamples, normScale * velScale);
            return;
        }
        for (size_t i = 0; i < nSamples; ++i) {
            bridgeSideDelay_.write(excBuf[i] * normScale * velScale);
        }
    }

    /// Retune the loop to a new fundamental WITHOUT clearing state or
    /// re-exciting it (FR-080, specs/seraphis-phase4-continuous-body).
    ///
    /// Recomputes bridgeDelayFloat_ from the loop's exact resonance condition
    /// and applies noteOn()'s clamp. Deliberately does NOT touch nutSideDelay_,
    /// bridgeSideDelay_, dcBlocker_, dispersionZ_, lossState_, the energy
    /// followers, frozenStiffness_ or frozenPickPosition_ - the loop keeps
    /// ringing through the retune.
    ///
    /// The frozen dispersion cascade is NOT reconfigured (FR-081): re-designing
    /// those biquads mid-ring would change the meaning of their state and click.
    ///
    /// Inert unless called (FR-084): no existing member changes behaviour.
    ///
    /// DELAY BUDGET - why this is NOT noteOn()'s expression (FR-080 amended).
    /// -------------------------------------------------------------------
    /// A feedback loop resonates where the summed phase delay of every element
    /// equals the period, so the exact budget is
    ///     D = period - 1 - dLoss - dDisp - dDC
    /// with each term evaluated at f0. noteOn() instead uses the empirical
    ///     D = period - 1 - 0.55*dLoss - 0.96*dDisp        (:321)
    /// which omits the DC blocker entirely and scales the two filter terms.
    /// Those factors were calibrated at note onset, where the cascade is
    /// re-designed for f0 every time, and against a multi-period
    /// autocorrelation pitch readout. Neither premise survives a retune:
    ///   - the cascade is frozen (FR-081), so its phase delay stays near its
    ///     design value (~14.2 samples here) while a matched cascade would
    ///     range 7.7..27.7 samples over +/-12 semitones. The unmodelled 4 % of
    ///     dDisp therefore no longer tracks the pitch it was tuned against;
    ///   - the omitted DC-blocker phase delay grows as 1/f^2 (-0.14 samples at
    ///     440 Hz, -2.21 at 110 Hz), so it is negligible at the calibration
    ///     pitch and dominant an octave down.
    /// Measured with SC-009's FFT first-partial estimator, retuning +/-12
    /// semitones from noteOn(220) at 48 kHz with the Strings material settings
    /// (stiffness 0.15, brightness 0.30, decay 8 s, pick 0.22):
    ///     target Hz | noteOn's expression | exact budget
    ///        110.00 |       +5.26 cents   |   -1.50 cents
    ///        155.56 |       +1.89         |   -0.47
    ///        220.00 |       -0.88         |   -0.32
    ///        311.13 |       -4.06         |   +0.25
    ///        440.00 |       -8.18         |   +0.17
    /// i.e. noteOn()'s expression cannot meet SC-009c's +/-5 cents through a
    /// frozen cascade, and the exact budget meets it with 3 cents to spare. The
    /// same comparison holds at 44.1/96 kHz and across the stiffness and
    /// brightness ranges (worst case 8.2 -> 1.5 cents at 48 kHz, 15.5 -> 1.5 at
    /// stiffness 1.0). noteOn() itself is left exactly as it was: FR-084 and
    /// SC-014 require every pre-existing path to be bit-identical, so the two
    /// entry points differ by 0.56 cents at the same pitch, in the retune's
    /// favour. (With the opt-in LoopInterpolation::Allpass, noteOn() uses
    /// this exact budget too: computeExactBudget.)
    void retune(float f0) noexcept
    {
        if (!prepared_ || f0 < kMinFrequency)
            return;

        const float sr = static_cast<float>(sampleRate_);
        // Same clamp as setFrequency()
        f0 = std::clamp(f0, kMinFrequency, sr * 0.45f);

        // Stored brightness, mapped exactly as noteOn() maps it.
        const float S = brightness_ * 0.5f;
        // Frozen cascade, evaluated at the NEW f0 (FR-081), inside the budget.
        const double D = computeExactBudget(f0, sr, S);

        const bool wasRinging = bridgeDelayFloat_ >= static_cast<float>(kMinDelaySamples);
        const float maxD = static_cast<float>(bridgeSideDelay_.maxDelaySamples());
        bridgeDelayFloat_ = static_cast<float>(
            std::clamp(D, static_cast<double>(kMinDelaySamples), static_cast<double>(maxD)));
        // Allpass loop: move the tap to the new length, ramped while the loop
        // rings (rampAllpassTap). The delay line's allpass state is kept (the
        // loop keeps ringing). While the ramp moves, process() reads the loop
        // through the windowed sinc (readGlideSinc): a moving allpass read
        // leaves a transient on every sample and jumps the content near
        // Nyquist, which a loop with little high-frequency loss recirculates.
        if (loopInterpolation_ == LoopInterpolation::Allpass) {
            if (wasRinging)
                rampAllpassTap(bridgeDelayFloat_, f0, sr);
            else
                configureAllpassTap(bridgeDelayFloat_, f0, sr);
        } else if (readRateMatched_) {
            // Linear read above 44.1 kHz (T5.59): the section for the 44.1 kHz
            // exact budget at the new f0, and the allpass tap ramped (with the
            // glide sinc) exactly as the Allpass read's.
            referenceReadFraction_ = referenceReadFraction(f0, S, true);
            updateMatchedRead(f0, sr, wasRinging);
        }

        const auto bridgeN = static_cast<size_t>(std::round(bridgeDelayFloat_));
        bridgeDelaySamples_ = std::clamp(bridgeN, kMinDelaySamples,
                                         bridgeSideDelay_.maxDelaySamples());

        frequency_ = f0;
        // FR-083: setTarget, not snapTo - noteOn() snaps, a glide must not.
        frequencySmoother_.setTarget(std::log2(f0));
        smoothersSettled_ = false;
    }

    /// @brief Snap the three parameter smoothers to their targets.
    ///
    /// For callers that already smooth on their own control grid. `retune()`
    /// (FR-080) sets `bridgeDelayFloat_` - the PITCH - immediately and only
    /// re-targets `frequencySmoother_`, which feeds nothing but the loop-loss
    /// gain `rho`; so snapping here steps a decay gain, never a delay length.
    /// Leaving the smoothers running instead costs two transcendentals per
    /// sample for the whole of a glide (see the memoisation note in
    /// `process()`), which is a large fraction of a per-voice CPU budget.
    void snapSmoothers() noexcept
    {
        frequencySmoother_.snapToTarget();
        decaySmoother_.snapToTarget();
        brightnessSmoother_.snapToTarget();
        smoothersSettled_ = true;
    }

    /// @return true if prepare() has been called
    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }

    /// @brief Bytes of heap held - the two delay lines of the waveguide.
    ///
    /// Every other member is a filter, a smoother or a scalar, so this IS the
    /// string's total.
    [[nodiscard]] size_t getAllocatedBytes() const noexcept {
        return nutSideDelay_.getAllocatedBytes() + bridgeSideDelay_.getAllocatedBytes();
    }

    // Debug accessors (TEST ONLY -- will be removed after tuning calibration)
    size_t debugNutDelay_ = 0;
    size_t debugBridgeDelay_ = 0;
    float debugDelta_ = 0.0f;
    float debugLossDelay_ = 0.0f;
    float debugDcDelay_ = 0.0f;
    float debugDispersionDelay_ = 0.0f;
    float debugIntegerBudget_ = 0.0f;

private:
    // =========================================================================
    // Internal helpers
    // =========================================================================

    /// Soft clipper (FR-012)
    [[nodiscard]] static float softClip(float x) noexcept
    {
        if (std::abs(x) < kSoftClipThreshold)
            return x;
        return kSoftClipThreshold * std::tanh(x / kSoftClipThreshold);
    }

    /// Compute frequency-independent loss per round trip (FR-005)
    [[nodiscard]] static float computeRho(float f0, float t60) noexcept
    {
        // rho = 10^(-3 / (T60 * f0))
        float exponent = -3.0f / (std::max(t60, 0.001f) * std::max(f0, 1.0f));
        return std::pow(10.0f, exponent);
    }

    /// The loop's exact resonance budget at f0 (FR-080 amended; the long
    /// comment above retune() derives and measures it): the delay-line read
    /// must supply the period minus the write/read sample and minus the phase
    /// delay at f0 of every other in-loop element (loss filter, dispersion
    /// cascade, DC blocker; the DC blocker's is a signed lead).
    [[nodiscard]] double computeExactBudget(float f0, float sr, float S) const noexcept
    {
        // In double (T6.19): the budget is ~200 samples, so a float sum keeps
        // only ~1.5e-5 of its fraction.
        const double period = static_cast<double>(sr) / static_cast<double>(f0);
        const double dLoss = computeLoopLossPhaseDelay(f0, sr, S);
        const double dDisp = computeDispersionPhaseDelay(f0, sr);
        // Signed: negative (phase lead) at every audio frequency.
        const double dDC = computeDcBlockerPhaseDelay(f0, sr);
        return period - 1.0 - dLoss - dDisp - dDC;
    }

    /// The allpass tap delay that realises a loop-read delay of `D` samples
    /// AT f0. The tap is z^-index0 (a + z^-1) / (1 + a z^-1)
    /// (DelayLine::makeAllpassTap), whose delay is exactly D at DC but whose
    /// phase delay at f0 is index0 + computeThiranPhaseDelay(a, w0). One
    /// correction step moves the tap to D minus that error; what remains is
    /// the error's own change across the step, second order in it (measured
    /// through WaveguideString_AllpassLoop_TuningWithin2Cents: every grid
    /// point lands within 0.1 cent of f0 once the estimator's own bias is
    /// taken out).
    [[nodiscard]] float computeAllpassReadDelay(float D, float f0, float sr) const noexcept
    {
        const float w0 = 2.0f * std::numbers::pi_v<float> * f0 / sr;
        const auto tap = bridgeSideDelay_.makeAllpassTap(D);
        const float realised = static_cast<float>(tap.index0)
                             + computeThiranPhaseDelay(tap.coeff, w0);
        return D - (realised - D);
    }

    /// Set the allpass read to loop-read delay `D` at f0 at once (note onset).
    void configureAllpassTap(float D, float f0, float sr) noexcept
    {
        allpassReadDelay_ = computeAllpassReadDelay(D, f0, sr);
        allpassRampTarget_ = allpassReadDelay_;
        allpassRampStep_ = 0.0f;
        allpassRampRemaining_ = 0;
        glideMix_ = 0.0f;
        glideHold_ = 0;
        bridgeAllpassTap_ = bridgeSideDelay_.makeAllpassTap(allpassReadDelay_);
    }

    /// Ramp the allpass read to loop-read delay `D` at f0 over
    /// allpassRampSamples_ samples (retune()), starting from where the read
    /// is now. A retune that stepped the read would jump the read pointer by
    /// the change of length (11 samples per 64-sample step on an 800 -> 100 Hz
    /// glide over 120 ms): a discontinuity of about 0.15 of the amplitude,
    /// which the loop then recirculates once per period. Ramped, the length
    /// moves continuously and only the read speed changes. While it moves,
    /// process() reads the loop through readGlideSinc.
    void rampAllpassTap(float D, float f0, float sr) noexcept
    {
        allpassRampTarget_ = computeAllpassReadDelay(D, f0, sr);
        allpassRampRemaining_ = allpassRampSamples_;
        allpassRampStep_ = (allpassRampTarget_ - allpassReadDelay_)
                         / static_cast<float>(allpassRampSamples_);
        // The tap the ramp ends on, designed once; while it reads the same
        // pair as the tap in use, process() moves the coefficient linearly to
        // it (|a| <= 1/3 at both ends, so every step between stays a stable
        // allpass and the ramp still ends on the exact tap).
        allpassRampTargetTap_ = bridgeSideDelay_.makeAllpassTap(allpassRampTarget_);
        allpassRampCoeffInterp_ = allpassRampTargetTap_.index0 == bridgeAllpassTap_.index0
                               && allpassRampTargetTap_.index1 == bridgeAllpassTap_.index1;
        allpassRampCoeffStep_ = (allpassRampTargetTap_.coeff - bridgeAllpassTap_.coeff)
                              / static_cast<float>(allpassRampSamples_);
    }

    // Windowed-sinc read for a moving loop length (Membrum audit T4.3,
    // MB-210). A first-order allpass is a fractional delay only well below
    // Nyquist: its phase delay at Nyquist is a whole sample for every
    // coefficient (H(-1) = -1), so while the read moves, the content near
    // Nyquist jumps by a sample at every crossing of the tap's fraction, and
    // the coefficient's own movement leaves a transient on every sample
    // (Valimaki, Laakso & Mackenzie, "Elimination of transients in
    // time-varying allpass fractional delay filters with application to
    // digital waveguide modeling", ICMC 1995). A loop that keeps its upper
    // partials (brightness 0) recirculates each of those errors: an
    // 800 -> 100 Hz glide struck by an exciter with energy near Nyquist read
    // 59 ClickDetector detections in 400 ms, against 0 for the same loop and
    // length trajectory read through a band-limited (windowed-sinc)
    // interpolator. The sinc is a time-invariant FIR at every fraction (no
    // state, so a moving delay leaves no transient) and flat to near Nyquist
    // (J.O. Smith, Physical Audio Signal Processing, "Bandlimited
    // Interpolation"), unlike a low-order Lagrange read, whose gain at high
    // frequencies swings with the fraction. It costs 16 multiply-adds a
    // sample and runs only while a retune ramp moves (plus the 0.5 ms hold
    // and fade); a still loop is read by the allpass alone.
    static constexpr int kGlideSincHalf = 8;                     // taps per side
    static constexpr int kGlideSincTaps = 2 * kGlideSincHalf;    // 16
    static constexpr int kGlideSincPhases = 256;                 // rows over one sample
    static constexpr double kGlideSincKaiserBeta = 8.0;

    using GlideSincTable = std::array<float, static_cast<size_t>(kGlideSincPhases + 1)
                                                 * static_cast<size_t>(kGlideSincTaps)>;

    /// Row p (fraction p / kGlideSincPhases), tap m: the Kaiser-windowed sinc
    /// h(fraction - (m - kGlideSincHalf + 1)), cutoff at Nyquist, each row
    /// normalised to unit gain at DC (the loop gain at DC stays exactly that
    /// of the allpass). A row is stored oldest tap first, tap m at
    /// kGlideSincTaps - 1 - m, the order DelayLine::readRun hands the samples
    /// in (T5.80). Built once, on the first prepare().
    [[nodiscard]] static const GlideSincTable& glideSincTable() noexcept
    {
        static const GlideSincTable table = [] {
            GlideSincTable t{};
            const auto besselI0 = [](double x) {
                double sum = 1.0;
                double term = 1.0;
                for (int k = 1; k < 40; ++k) {
                    const double q = x / (2.0 * static_cast<double>(k));
                    term *= q * q;
                    sum += term;
                }
                return sum;
            };
            const double i0Beta = besselI0(kGlideSincKaiserBeta);
            for (int p = 0; p <= kGlideSincPhases; ++p) {
                const double frac = static_cast<double>(p) / static_cast<double>(kGlideSincPhases);
                double rowSum = 0.0;
                std::array<double, kGlideSincTaps> row{};
                for (int m = 0; m < kGlideSincTaps; ++m) {
                    const double x = frac - static_cast<double>(m - kGlideSincHalf + 1);
                    const double r = x / static_cast<double>(kGlideSincHalf);
                    double h = 0.0;
                    if (std::abs(r) < 1.0) {
                        const double sinc = (std::abs(x) < 1e-12)
                            ? 1.0
                            : std::sin(std::numbers::pi * x) / (std::numbers::pi * x);
                        const double w = besselI0(kGlideSincKaiserBeta
                                                  * std::sqrt(std::max(0.0, 1.0 - r * r)))
                                       / i0Beta;
                        h = sinc * w;
                    }
                    row[static_cast<size_t>(m)] = h;
                    rowSum += h;
                }
                for (int m = 0; m < kGlideSincTaps; ++m)
                    t[static_cast<size_t>(p) * static_cast<size_t>(kGlideSincTaps)
                      + static_cast<size_t>(kGlideSincTaps - 1 - m)] =
                        static_cast<float>(row[static_cast<size_t>(m)] / rowSum);
            }
            return t;
        }();
        return table;
    }

    /// The loop read at delay `d` through the windowed sinc (rows linearly
    /// interpolated), `ahead` samples after the last write (readLoop). Returns `fallback` (the allpass read) when the 16 taps
    /// do not fit inside the delay line (a loop shorter than about 8 samples).
    [[nodiscard]] float readGlideSinc(float d, float fallback, size_t ahead) const noexcept
    {
        // floor(d) by truncation (d is a loop length, never negative; a
        // negative d reads the fallback either way): std::floor is a library
        // call on the SSE2 baseline, every sample of a glide (T5.83).
        const auto i0 = static_cast<long>(d);
        const auto i0f = static_cast<float>(i0);
        if (glideSinc_ == nullptr || i0 < kGlideSincHalf - 1
            || i0 + kGlideSincHalf > static_cast<long>(bridgeSideDelay_.maxDelaySamples()))
            return fallback;
        const float pos = (d - i0f) * static_cast<float>(kGlideSincPhases);
        const int p = std::min(static_cast<int>(pos), kGlideSincPhases - 1);
        const float u = pos - static_cast<float>(p);
        const float* row0 = glideSinc_ + static_cast<size_t>(p) * static_cast<size_t>(kGlideSincTaps);
        const float* row1 = row0 + kGlideSincTaps;
        // The taps read delays i0 - (kGlideSincHalf - 1) (>= 0, checked
        // above) to i0 + kGlideSincHalf, fetched as one run, oldest first
        // like the rows, and summed in four lanes (tap k into lane k % 4), on
        // SSE2 as one vector (T5.80: a read() per tap and one running sum made
        // this read most of a gliding sample's cost at 48 kHz, about 8 ns).
        const auto first = static_cast<size_t>(i0 - (kGlideSincHalf - 1)) - ahead;
        std::array<float, kGlideSincTaps> x{};
        bridgeSideDelay_.readRun(first, x);
        std::array<float, 4> acc{};
#if KRATE_WAVEGUIDE_SSE2
        const __m128 uu = _mm_set1_ps(u);
        // Each lane sums its four products as a tree, (p0 + p1) + (p2 + p3),
        // not a running sum: half the dependent adds (T5.83).
        // One product per group of four taps; a lambda, not std::array<__m128, 4>, whose template argument drops
        // __m128's alignment attribute (GCC -Wignored-attributes).
        const auto product = [&](std::ptrdiff_t k) noexcept {
            const __m128 r0 = _mm_loadu_ps(row0 + 4 * k);
            const __m128 h = _mm_add_ps(r0, _mm_mul_ps(uu, _mm_sub_ps(_mm_loadu_ps(row1 + 4 * k), r0)));
            return _mm_mul_ps(h, _mm_loadu_ps(x.data() + 4 * k));
        };
        _mm_storeu_ps(acc.data(), _mm_add_ps(_mm_add_ps(product(0), product(1)), _mm_add_ps(product(2), product(3))));
#else
        std::array<float, kGlideSincTaps> prod{};
        for (size_t t = 0; t < static_cast<size_t>(kGlideSincTaps); ++t)
            prod[t] = (row0[t] + u * (row1[t] - row0[t])) * x[t];
        for (size_t l = 0; l < 4; ++l)
            acc[l] = (prod[l] + prod[4 + l]) + (prod[8 + l] + prod[12 + l]);
#endif
        return (acc[0] + acc[1]) + (acc[2] + acc[3]);
    }

    /// noteOn()'s reference burst (T5.67): `burst` holds one period of the
    /// 44.1 kHz burst (`refLen` samples); write it into the loop as `loopLen`
    /// samples, read periodically through the windowed sinc of the glide
    /// read (glideSincTable, rows linearly interpolated, the period wrapped
    /// circularly), times `gain`. T9.60 (RULE-1211-T925-WAVEGUIDE-BURST-
    /// RESAMPLE): the linear read of T5.67 is a lowpass (about -1.5 dB at
    /// 10 kHz, -4 dB at 16 kHz), so every rate above 44.1 kHz carried a
    /// darker burst than 44.1 kHz's (burst-stage centroid -6 to -12 %); the
    /// band-limited read keeps 44.1 kHz's burst spectrum up to 16 kHz.
    void writeReferenceBurst(const float* burst, size_t refLen, size_t loopLen, float gain) noexcept
    {
        const double step = static_cast<double>(refLen) / static_cast<double>(loopLen);
        for (size_t j = 0; j < loopLen; ++j) {
            const double pos = static_cast<double>(j) * step;
            const auto i0 = static_cast<size_t>(pos);
            const double phase = (pos - static_cast<double>(i0)) * static_cast<double>(kGlideSincPhases);
            const int p = std::min(static_cast<int>(phase), kGlideSincPhases - 1);
            const auto u = static_cast<float>(phase - static_cast<double>(p));
            const float* row0 = glideSinc_ + static_cast<size_t>(p) * static_cast<size_t>(kGlideSincTaps);
            const float* row1 = row0 + kGlideSincTaps;
            // Row tap t weighs burst[i0 + kGlideSincHalf - t] (the row is
            // stored oldest first, the sample kGlideSincHalf ahead of i0 at
            // tap 0), taken modulo the period.
            size_t idx = (i0 + static_cast<size_t>(kGlideSincHalf)) % refLen;
            float acc = 0.0f;
            for (size_t t = 0; t < static_cast<size_t>(kGlideSincTaps); ++t) {
                acc += (row0[t] + u * (row1[t] - row0[t])) * burst[idx];
                idx = (idx == 0) ? refLen - 1 : idx - 1;
            }
            bridgeSideDelay_.write(acc * gain);
        }
    }

    // Matched linear read above 44.1 kHz (T5.59, RULE-1207-WAVEGUIDE-READ-
    // DAMPING; design 2.24). The default linear read damps every pass of the
    // loop by |(1 - d) + d e^-jw|, d the fraction of the loop length, and d is
    // a different number at every rate (45 Hz: 0 at 44.1 kHz, 0.67 at 48 kHz),
    // so the decay per period moved with the rate. Above 44.1 kHz the loop is
    // read instead through the lossless allpass tap (with the retune ramp and
    // the glide sinc of the Allpass read) followed by one biquad whose
    // magnitude is the 44.1 kHz read's for the fraction the 44.1 kHz string
    // would have at this f0 (fitSectionToReference, order 2, 20 Hz..16 kHz).
    // The fits depend only on that fraction and the rate: prepare() takes a
    // table of them over d in [0, 0.5] (|H| is the same for d and 1 - d), and
    // a note or a retune interpolates it. The tap realises the linear read's
    // own phase delay at f0 minus the section's, so the pitch at this rate
    // stays where the linear read put it.
    struct ReadMatchSection {
        float b0 = 1.0f;
        float b1 = 0.0f;
        float b2 = 0.0f;
        float a1 = 0.0f;
        float a2 = 0.0f;
    };
    /// The section in use: the table's float coefficients, interpolated in
    /// float and held in double, so the per-sample section converts none
    /// (T5.80).
    struct ReadSectionInUse {
        double b0 = 1.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;
    };
    static constexpr int kReadMatchPoints = 65;  // d = 0, 1/128, ..., 0.5
    using ReadMatchTable = std::array<ReadMatchSection, kReadMatchPoints>;

    /// The fitted sections at rate `fs` (about 2 ms a fit: control thread).
    [[nodiscard]] static ReadMatchTable buildReadMatchTable(double fs) noexcept
    {
        ReadMatchTable table{};
        for (int i = 0; i < kReadMatchPoints; ++i) {
            const double d = 0.5 * static_cast<double>(i) / static_cast<double>(kReadMatchPoints - 1);
            const auto target = [d](double f) {
                const double w = 2.0 * std::numbers::pi * f / kVoicingReferenceRateHz;
                const double re = (1.0 - d) + d * std::cos(w);
                const double im = d * std::sin(w);
                return std::sqrt(re * re + im * im);
            };
            const auto current = [](double) { return 1.0; };
            const ReferenceSectionFit s = fitSectionToReference(target, current, fs, 20.0, 16000.0, 2);
            table[static_cast<size_t>(i)] = {.b0 = static_cast<float>(s.b0), .b1 = static_cast<float>(s.b1),
                                             .b2 = static_cast<float>(s.b2), .a1 = static_cast<float>(s.a1),
                                             .a2 = static_cast<float>(s.a2)};
        }
        return table;
    }

    /// One table per standard rate for the whole process, built by the first
    /// prepare() at that rate.
    template <int kRateHz>
    [[nodiscard]] static const ReadMatchTable& standardReadMatchTable() noexcept
    {
        static const ReadMatchTable table = buildReadMatchTable(static_cast<double>(kRateHz));
        return table;
    }

    [[nodiscard]] static ReadMatchTable readMatchTableFor(double fs) noexcept
    {
        fs = detail::flooredRateHz(fs);
        if (fs == 48000.0)
            return standardReadMatchTable<48000>();
        if (fs == 88200.0)
            return standardReadMatchTable<88200>();
        if (fs == 96000.0)
            return standardReadMatchTable<96000>();
        if (fs == 176400.0)
            return standardReadMatchTable<176400>();
        if (fs == 192000.0)
            return standardReadMatchTable<192000>();
        return buildReadMatchTable(fs);
    }

    /// The fraction of the loop-read length the 44.1 kHz string uses for f0:
    /// noteOn()'s linear expression, or retune()'s exact budget, evaluated at
    /// 44.1 kHz with the 44.1 kHz dispersion design of the note.
    [[nodiscard]] float referenceReadFraction(float f0, float S, bool exactBudget) const noexcept
    {
        // In double (T6.19): D is ~200 samples, so a float D keeps only
        // ~1.5e-5 of its fraction, and fast-math's reciprocals moved that
        // fraction by 3.4e-4 (the matched section's b0 with it).
        const double D = referenceLoopDelay(f0, S, referenceDispersionA_, exactBudget);
        return static_cast<float>(D - std::floor(D));
    }

    /// The loop-read length (samples) of the 44.1 kHz string for f0, with
    /// the 44.1 kHz dispersion coefficient `dispersionA` (referenceReadFraction,
    /// and noteOn()'s reference burst, T5.67). Evaluated in double (T6.19):
    /// called per noteOn() / retune(), never per sample.
    [[nodiscard]] double referenceLoopDelay(float f0, float S, float dispersionA, bool exactBudget) const noexcept
    {
        constexpr auto srF = static_cast<float>(kVoicingReferenceRateHz);
        constexpr double sr = kVoicingReferenceRateHz;
        const float fF = std::clamp(f0, kMinFrequency, srF * 0.45f);
        const auto f = static_cast<double>(fF);
        const double period = sr / f;
        // The phase delays of computeLossPhaseDelay, computeThiranPhaseDelay
        // and computeDcBlockerPhaseDelay at f, from one sin / cos of w, each
        // filter's arg N - arg D as one atan2 of N conj(D) (T5.83: a retune
        // above 44.1 kHz evaluates this every control step). f >= kMinFrequency,
        // so w is far above those helpers' DC branches.
        const double w = 2.0 * std::numbers::pi * f / sr;
        const double sinW = std::sin(w);
        const double cosW = std::cos(w);
        double dLoss = 0.0;
        if (hfDecayEnabled_) {
            dLoss = computeOnePolePhaseDelay(fF, srF, designOnePoleLossCoeff(fF, srF, decayTime_, hfT60Ref_,
                                                                             std::min(hfRefHz_, srF * 0.45f)));
        } else if (S >= 1e-10f) {
            const auto s = static_cast<double>(S);
            dLoss = std::max(-std::atan2(-s * sinW, (1.0 - s) + s * cosW) / w, 0.0);
        }
        double dDisp = 0.0;
        if (dispersionA != 0.0f) {
            // (a + e^-jw) / (1 + a e^-jw)
            const auto a = static_cast<double>(dispersionA);
            const double nRe = a + cosW;
            const double dRe = 1.0 + a * cosW;
            const double dIm = -a * sinW;
            const double phase = std::atan2(-sinW * dRe - nRe * dIm, nRe * dRe - sinW * dIm);
            dDisp = static_cast<double>(kMaxDispersionSections) * (-phase / w);
        }
        double D = period - 1.0 - 0.55 * dLoss - 0.96 * dDisp;
        if (exactBudget) {
            // (1 - e^-jw) / (1 - R e^-jw), R as DCBlocker::prepare() sets it.
            const double R = std::clamp(
                std::exp(-2.0 * std::numbers::pi * static_cast<double>(kDcBlockerCutoffHz) / sr), 0.9, 0.9999);
            const double nRe = 1.0 - cosW;
            const double dRe = 1.0 - R * cosW;
            const double dIm = R * sinW;
            const double phase = std::atan2(sinW * dRe - nRe * dIm, nRe * dRe + sinW * dIm);
            D = period - 1.0 - dLoss - dDisp + phase / w;
        }
        D = std::max(D, static_cast<double>(kMinDelaySamples));
        return D;
    }

    /// Interpolate the table at the 44.1 kHz fraction (referenceReadFraction_)
    /// and set the allpass tap so that tap and section together delay f0 by
    /// what the linear read at bridgeDelayFloat_ delays it; ramped when
    /// `ramp` (a retune of a ringing loop).
    void updateMatchedRead(float f0, float sr, bool ramp) noexcept
    {
        const float d = std::min(referenceReadFraction_, 1.0f - referenceReadFraction_);
        const float pos = std::clamp(d, 0.0f, 0.5f) * 2.0f * static_cast<float>(kReadMatchPoints - 1);
        const int i = std::min(static_cast<int>(pos), kReadMatchPoints - 2);
        const float u = pos - static_cast<float>(i);
        const ReadMatchSection& lo = readMatchTable_[static_cast<size_t>(i)];
        const ReadMatchSection& hi = readMatchTable_[static_cast<size_t>(i) + 1];
        readSection_ = {.b0 = lo.b0 + u * (hi.b0 - lo.b0), .b1 = lo.b1 + u * (hi.b1 - lo.b1), .b2 = lo.b2 + u * (hi.b2 - lo.b2),
                        .a1 = lo.a1 + u * (hi.a1 - lo.a1), .a2 = lo.a2 + u * (hi.a2 - lo.a2)};

        const double w = 2.0 * std::numbers::pi * static_cast<double>(f0) / static_cast<double>(sr);
        const double whole = std::floor(static_cast<double>(bridgeDelayFloat_));
        const double frac = static_cast<double>(bridgeDelayFloat_) - whole;
        const double c1 = std::cos(w);
        const double s1 = std::sin(w);
        // cos 2w and sin 2w by the double-angle identities (T5.80: a retune
        // per control step paid two more transcendentals for them).
        const double c2 = 2.0 * c1 * c1 - 1.0;
        const double s2 = 2.0 * s1 * c1;
        // Phase delay at f0 of the linear read (1 - frac) + frac z^-1 ...
        const double linear = whole + std::atan2(frac * s1, (1.0 - frac) + frac * c1) / w;
        // ... and of the section, arg N - arg D = arg(N conj(D)), which lies in
        // one turn already (one atan2 instead of two and a wrap).
        const double nRe = readSection_.b0 + readSection_.b1 * c1 + readSection_.b2 * c2;
        const double nIm = -(readSection_.b1 * s1 + readSection_.b2 * s2);
        const double dRe = 1.0 + readSection_.a1 * c1 + readSection_.a2 * c2;
        const double dIm = -(readSection_.a1 * s1 + readSection_.a2 * s2);
        const double phase = std::atan2(nIm * dRe - nRe * dIm, nRe * dRe + nIm * dIm);
        const auto tapDelay = static_cast<float>(std::max(linear + phase / w,
                                                          static_cast<double>(kMinDelaySamples)));
        if (ramp)
            rampAllpassTap(tapDelay, f0, sr);
        else
            configureAllpassTap(tapDelay, f0, sr);
    }

    /// The matched read's section, transposed direct form II.
    [[nodiscard]] float processReadSection(float x) noexcept
    {
        const double xd = static_cast<double>(x);
        const double y = readSection_.b0 * xd + readSectionZ1_;
        readSectionZ1_ = readSection_.b1 * xd - readSection_.a1 * y + readSectionZ2_;
        readSectionZ2_ = readSection_.b2 * xd - readSection_.a2 * y;
        return static_cast<float>(y);
    }

    /// |H(e^{jw})| of the in-loop DC blocker H(z) = (1 - z^-1) / (1 - R z^-1)
    /// at f0, with the R DCBlocker::prepare() computes (float, then clamped):
    /// |H|^2 = 4 sin^2(w/2) / ((1 - R)^2 + 4 R sin^2(w/2)).
    /// Evaluated in double in the sin^2 form: 1 - cos(w) in float loses about
    /// 0.4 % at 80 Hz / 96 kHz, which is a 0.2 % gain error on every pass of
    /// the loop. Called only when rho is recomputed.
    [[nodiscard]] static float computeDcBlockerMagnitude(float f0, float sr) noexcept
    {
        float Rf = std::exp(-2.0f * std::numbers::pi_v<float> * kDcBlockerCutoffHz / sr);
        Rf = std::clamp(Rf, 0.9f, 0.9999f);
        const auto R = static_cast<double>(Rf);
        const double s = std::sin(std::numbers::pi * static_cast<double>(f0)
                                  / static_cast<double>(sr));
        const double s2 = s * s;
        const double num = 4.0 * s2;
        const double den = (1.0 - R) * (1.0 - R) + 4.0 * R * s2;
        if (!(num > 0.0) || !(den > 0.0))
            return 1.0f;
        return static_cast<float>(std::sqrt(num / den));
    }

    /// Compute loss filter phase delay at f0 (FR-007)
    /// H(z) = rho * [(1-S) + S*z^{-1}]
    /// Phase depends only on S, not rho (rho is real).
    [[nodiscard]] static double computeLossPhaseDelay(
        float f0, float sr, float S) noexcept
    {
        // In double (T6.19), as the rest of the loop budget.
        if (S < 1e-10f) return 0.0; // Pure gain, no phase delay
        const double w0 = 2.0 * std::numbers::pi * static_cast<double>(f0) / static_cast<double>(sr);
        const auto s = static_cast<double>(S);
        if (w0 < 1e-10) return s; // At DC: phase delay = S samples
        const double sinW = std::sin(w0);
        const double cosW = std::cos(w0);
        // H(e^{jw}) / rho = (1-S) + S*e^{-jw} = (1-S+S*cos(w)) - j*S*sin(w)
        // phase = atan2(-S*sin(w), (1-S) + S*cos(w))
        const double phase = std::atan2(-s * sinW, (1.0 - s) + s * cosW);
        // Phase delay = -phase / w (in samples)
        return std::max(-phase / w0, 0.0);
    }

    /// One-pole loss coefficient for `f0` and DC T60 `t60` at this string's
    /// sample rate and HF target (setHighFrequencyDecay).
    [[nodiscard]] float designLossCoeff(float f0, float t60) const noexcept
    {
        const float sr = static_cast<float>(sampleRate_);
        return designOnePoleLossCoeff(f0, sr, t60, hfT60Ref_,
                                      std::min(hfRefHz_, sr * 0.45f));
    }

    /// The one-zero / one-pole pair {u, c} whose squared gain
    /// (1 - 2 u x) / (1 + 2 c x) is t1 at kBrightnessMatchLowHz and t2 at
    /// kBrightnessMatchHighHz at this rate (x = 1 - cos w): the linear system
    /// u x + c t x = (1 - t) / 2. A singular system returns {0, -1}.
    [[nodiscard]] std::pair<double, double> solveTwoPointLoss(double t1, double t2) const noexcept
    {
        const double x1 = brightnessX1_;
        const double x2 = brightnessX2_;
        const double b1 = 0.5 * (1.0 - t1);
        const double b2 = 0.5 * (1.0 - t2);
        const double det = x1 * x2 * (t2 - t1);
        double u = 0.0;
        double c = -1.0;
        if (det != 0.0) {
            u = (b1 * t2 * x2 - t1 * x1 * b2) / det;
            c = (x1 * b2 - x2 * b1) / det;
        }
        return {u, c};
    }

    /// z = (1 - sqrt(1 - 4u)) / 2 and the root of c a^2 + (2c + 1) a + c
    /// in (-1, 0], both in their non-cancelling forms.
    [[nodiscard]] static BrightnessLossDesign lossDesignFrom(double u, double c) noexcept
    {
        BrightnessLossDesign d;
        d.z = static_cast<float>(2.0 * u / (1.0 + std::sqrt(std::max(0.0, 1.0 - 4.0 * u))));
        d.a = static_cast<float>(std::clamp(
            -2.0 * c / (std::sqrt(4.0 * c + 1.0) + 2.0 * c + 1.0), -0.999, 0.0));
        return d;
    }

    /// Phase delay at f0, in samples, of the loss filter in use: the one-pole
    /// rho (1 + a) / (1 + a z^-1) when setHighFrequencyDecay() is set
    /// (designed for f0 and the stored decay), else the one-zero
    /// (computeLossPhaseDelay, unchanged).
    [[nodiscard]] double computeLoopLossPhaseDelay(float f0, float sr, float S) const noexcept
    {
        if (!hfDecayEnabled_ && brightnessRateScaled_) {  // T5.49: the matched one-zero and one-pole
            const BrightnessLossDesign d = designBrightnessLoss(S);
            return computeLossPhaseDelay(f0, sr, d.z) + computeOnePolePhaseDelay(f0, sr, d.a);
        }
        if (brightnessRateScaled_) {
            // T9.69: the HF decay's one-zero, z <= 0 (a phase lead,
            // computeLossPhaseDelay would floor it at 0), and its one-pole.
            const BrightnessLossDesign d = designHighFrequencyLoss(f0, decayTime_);
            const double w0 = 2.0 * std::numbers::pi * static_cast<double>(f0) / static_cast<double>(sr);
            const auto z = static_cast<double>(d.z);
            const double dZero = (w0 < 1e-10)
                ? z
                : -std::atan2(-z * std::sin(w0), (1.0 - z) + z * std::cos(w0)) / w0;
            return dZero + computeOnePolePhaseDelay(f0, sr, d.a);
        }
        if (!hfDecayEnabled_)
            return computeLossPhaseDelay(f0, sr, S);
        return computeOnePolePhaseDelay(f0, sr, designLossCoeff(f0, decayTime_));
    }

    /// Phase delay at f0 of H(z) = g (1 + a) / (1 + a z^-1):
    /// arg H = -arg(1 + a e^{-jw}) = atan2(a sin w, 1 + a cos w), so the phase
    /// delay is -atan2(a sin w0, 1 + a cos w0) / w0, positive for a < 0
    /// (-a / (1 + a) samples at DC).
    [[nodiscard]] static double computeOnePolePhaseDelay(float f0, float sr, float a) noexcept
    {
        // In double (T6.19), as the rest of the loop budget.
        if (a == 0.0f) return 0.0;
        const auto ad = static_cast<double>(a);
        const double w0 = 2.0 * std::numbers::pi * static_cast<double>(f0) / static_cast<double>(sr);
        if (w0 < 1e-10) return -ad / (1.0 + ad);
        return -std::atan2(ad * std::sin(w0), 1.0 + ad * std::cos(w0)) / w0;
    }

    /// Compute DC blocker phase delay at f0
    /// H(z) = (1 - z^{-1}) / (1 - R*z^{-1})
    /// Returns signed phase delay (negative = phase lead at audio frequencies)
    /// IMPORTANT: Uses the same R clamping as DCBlocker::prepare() to match
    /// the actual filter behavior in the process loop.
    [[nodiscard]] static double computeDcBlockerPhaseDelay(
        float f0, float sr) noexcept
    {
        float Rf = std::exp(-2.0f * std::numbers::pi_v<float> * kDcBlockerCutoffHz / sr);
        // DCBlocker::prepare() clamps R to [0.9, 0.9999] -- match that here
        Rf = std::clamp(Rf, 0.9f, 0.9999f);
        // The phase in double (T6.19), as the rest of the loop budget.
        const auto R = static_cast<double>(Rf);
        const double w0 = 2.0 * std::numbers::pi * static_cast<double>(f0) / static_cast<double>(sr);
        if (w0 < 1e-10) return 0.0;
        const double sinW = std::sin(w0);
        const double cosW = std::cos(w0);
        // Num = 1 - e^{-jw} = (1-cos(w)) + j*sin(w)
        const double numPhase = std::atan2(sinW, 1.0 - cosW);
        // Den = 1 - R*e^{-jw} = (1-R*cos(w)) + j*R*sin(w)
        const double denPhase = std::atan2(R * sinW, 1.0 - R * cosW);
        // Phase of H = numPhase - denPhase
        // Phase delay = -phase / w0
        const double phase = numPhase - denPhase;
        return -phase / w0;
    }

    /// Compute DC blocker group delay at f0
    /// H(z) = (1-z^{-1})/(1-R*z^{-1})
    /// GD = 0.5 + R*(R-cos(w))/(1+R^2-2*R*cos(w))
    [[nodiscard]] static float computeDcBlockerGroupDelay(
        float f0, float sr) noexcept
    {
        float R = std::exp(-2.0f * std::numbers::pi_v<float> * kDcBlockerCutoffHz / sr);
        float w0 = 2.0f * std::numbers::pi_v<float> * f0 / sr;
        float cosW = std::cos(w0);
        float R2 = R * R;
        float denom = 1.0f + R2 - 2.0f * R * cosW;
        if (denom < 1e-10f) return 0.5f;
        float gdDen = R * (R - cosW) / denom;
        float gd = 0.5f + gdDen;
        return std::max(gd, 0.0f);
    }

    /// Compute phase delay of 1st-order Thiran allpass at angular frequency w
    /// H(z) = (eta + z^{-1}) / (1 + eta * z^{-1})
    [[nodiscard]] static float computeThiranPhaseDelay(
        float eta, float w) noexcept
    {
        if (w < 1e-10f) {
            // At DC: phase delay = (1 - eta) / (1 + eta) = Delta
            return (1.0f - eta) / (1.0f + eta);
        }
        float cosW = std::cos(w);
        float sinW = std::sin(w);
        // H(e^{jw}) = (eta + e^{-jw}) / (1 + eta*e^{-jw})
        // Num = eta + cos(w) - j*sin(w)
        // Den = 1 + eta*cos(w) - j*eta*sin(w)
        float numPhase = std::atan2(-sinW, eta + cosW);
        float denPhase = std::atan2(-eta * sinW, 1.0f + eta * cosW);
        float phase = numPhase - denPhase;
        // Phase delay = -phase / w
        return -phase / w;
    }

    /// Compute phase delay of a 2nd-order allpass biquad at frequency f0.
    /// H(z) = (a2 + a1*z^-1 + z^-2) / (1 + a1*z^-1 + a2*z^-2)
    /// Returns phase delay in samples.
    [[nodiscard]] static float computeAllpassBiquadPhaseDelay(
        const BiquadCoefficients& c, float f0, float sr) noexcept
    {
        float w = 2.0f * std::numbers::pi_v<float> * f0 / sr;
        if (w < 1e-10f) return 0.0f;
        float c1 = std::cos(w);
        float c2 = std::cos(2.0f * w);
        float s1 = std::sin(w);
        float s2 = std::sin(2.0f * w);
        // For an allpass biquad with normalized a0=1:
        // Numerator coefficients: {b0=a2, b1=a1, b2=1}
        // Denominator coefficients: {1, a1, a2}
        // But the Biquad class stores coefficients after normalization:
        // b0, b1, b2 and a1, a2 (a0=1 implicit, feedback coeffs)
        // For an allpass, b0=a2, b1=a1, b2=1 in the transfer function sense
        // H(z) = (b0 + b1*z^-1 + b2*z^-2) / (1 + a1*z^-1 + a2*z^-2)
        float reN = c.b0 + c.b1 * c1 + c.b2 * c2;
        float imN = -c.b1 * s1 - c.b2 * s2;
        float phaseN = std::atan2(imN, reN);
        float reD = 1.0f + c.a1 * c1 + c.a2 * c2;
        float imD = -c.a1 * s1 - c.a2 * s2;
        float phaseD = std::atan2(imD, reD);
        return -(phaseN - phaseD) / w;
    }

    /// Compute total dispersion phase delay at f0 from first-order allpass sections.
    /// H(z) = (a + z^-1)/(1 + a*z^-1), stored as biquad with b0=a, b1=1, b2=0.
    /// Phase delay = -phi(w)/w where phi is the phase angle of H(e^{jw}).
    [[nodiscard]] double computeDispersionPhaseDelay(float f0, float sr) const noexcept
    {
        // In double (T6.19), as the rest of the loop budget.
        const double w = 2.0 * std::numbers::pi * static_cast<double>(f0) / static_cast<double>(sr);
        if (w < 1e-10) return 0.0;

        const double sinW = std::sin(w);
        const double cosW = std::cos(w);
        double total = 0.0;

        // No section designed yet: the cascade is the identity.
        if (!dispersionAllpass_)
            return total;

        // Every section has the same coefficient, so one section's phase
        // delay, summed once per section (the same sum, in the same order, as
        // evaluating each section: T6.20).
        const auto a = static_cast<double>(dispersionA_);
        // Phase of H(e^{jw}) = atan2(-sin(w), a+cos(w))
        //                     - atan2(-a*sin(w), 1+a*cos(w))
        const double phN = std::atan2(-sinW, a + cosW);
        const double phD = std::atan2(-a * sinW, 1.0 + a * cosW);
        const double phase = phN - phD;
        // Phase delay in samples
        const double sectionDelay = -phase / w;
        for (int i = 0; i < kMaxDispersionSections; ++i)
            total += sectionDelay;
        return total;
    }

    /// Configure dispersion allpass filters (Abel-Valimaki-Smith method, R-001)
    ///
    /// Designs 4 second-order allpass sections whose combined phase response
    /// approximates the frequency-dependent phase shift due to string
    /// stiffness per Fletcher's formula.
    ///
    /// Each section uses a direct allpass biquad:
    /// H(z) = (r^2 - 2*r*cos(theta)*z^-1 + z^-2)
    ///      / (1 - 2*r*cos(theta)*z^-1 + r^2*z^-2)
    ///
    /// Sections are placed at high harmonics with moderate pole radii so that:
    /// - Phase delay at f0 is minimal (preserving pitch accuracy)
    /// - Phase delay increases with frequency (stretching upper partials)
    void configureDispersionFilters(float B, float f0, float sr) noexcept
    {
        const float aBest = designDispersionCoeff(B, f0, sr);
        if (aBest == 0.0f) {
            // The state is cleared and the sections keep the coefficient they
            // had (the identity before any design), as the Biquads did.
            dispersionZ_.fill(0.0f);
            return;
        }

        // A new coefficient keeps the sections' state, as setCoefficients did.
        dispersionA_ = aBest;
        dispersionAllpass_ = true;
    }

    /// The first-order dispersion coefficient configureDispersionFilters()
    /// gives every section for (B, f0, sr); 0 for none (the sections reset).
    [[nodiscard]] static float designDispersionCoeff(float B, float f0, float sr) noexcept
    {
        if (B < 1e-7f)
            return 0.0f;

        // First-order allpass design for string dispersion.
        // H(z) = (a + z^-1) / (1 + a*z^-1), stored in biquad as:
        //   b0=a, b1=1, b2=0, a1=a, a2=0
        //
        // Coefficient a < 0 creates group delay decreasing with frequency,
        // which after pitch compensation stretches upper partials.
        //
        // Design: binary search for coefficient a that produces the target
        // group delay differential between f0 and harmonic 4*f0.
        //
        // In double (T6.19): in float the group-delay difference cancels, and
        // fast-math moved the coefficient by 7.5e-6, the loop budget (four
        // sections) by 2.6e-4 samples. Per noteOn(), never per sample.

        const auto b = static_cast<double>(B);
        const double period = static_cast<double>(sr) / static_cast<double>(f0);
        const double w0 = 2.0 * std::numbers::pi * static_cast<double>(f0) / static_cast<double>(sr);
        constexpr int kRefHarm = 4;
        const double nW0 = static_cast<double>(kRefHarm) * w0;
        const double cosW0 = std::cos(w0);
        const double cosNW0 = std::cos(nW0);

        // Target differential delay from Fletcher's formula
        const double delta1 = 1.0 - 1.0 / std::sqrt(1.0 + b);
        const double deltaN = 1.0 - 1.0 / std::sqrt(
            1.0 + b * static_cast<double>(kRefHarm * kRefHarm));
        const double targetDiff = period * (deltaN - delta1)
            / static_cast<double>(kMaxDispersionSections);

        if (targetDiff < 0.001)
            return 0.0f;

        // Binary search for a in [-0.8, -0.001]; a target beyond reach leaves
        // lo at the maximum.
        double lo = -0.8;
        double hi = -0.001;
        for (int iter = 0; iter < 40; ++iter) {
            const double mid = (lo + hi) * 0.5;
            const double a2 = mid * mid;
            const double gd0 = (1.0 - a2) / (1.0 + a2 + 2.0 * mid * cosW0);
            const double gdN = (1.0 - a2) / (1.0 + a2 + 2.0 * mid * cosNW0);
            const double diff = gd0 - gdN;
            if (diff < targetDiff)
                hi = mid;
            else
                lo = mid;
        }
        return static_cast<float>((lo + hi) * 0.5);
    }

    // =========================================================================
    // Member variables (matching contract)
    // =========================================================================

    // Delay segments (FR-002)
    DelayLine nutSideDelay_;
    DelayLine bridgeSideDelay_;
    // noteOn's noise burst and its comb copy, sized in prepare() (BR-087)
    std::vector<float> burstScratch_;
    std::vector<float> combScratch_;

    // Loop filters
    float lossState_ = 0.0f;
    float lossRho_ = 0.999f;
    float lossS_ = 0.25f;
    // Dispersion cascade (FR-009, configureDispersionFilters): every section
    // is the first-order allpass (a + z^-1) / (1 + a z^-1) with the same a.
    float dispersionA_ = 0.0f;
    bool dispersionAllpass_ = false;  // false: no section designed yet (identity)
    std::array<float, kMaxDispersionSections> dispersionZ_{};  // each section's state
    DCBlocker dcBlocker_;

    // Fractional delay is handled in process() by DelayLine::readLinear()
    // (default) or, with LoopInterpolation::Allpass, by DelayLine::readAllpass()
    // through this precomputed tap (see the comment at the bridge delay read).
    DelayLine::AllpassTap bridgeAllpassTap_{};
    float allpassReadDelay_ = 0.0f;   // delay the tap realises now
    float allpassRampTarget_ = 0.0f;  // delay a retune() ramp moves to
    float allpassRampStep_ = 0.0f;    // per-sample increment of that ramp
    int allpassRampRemaining_ = 0;    // samples left in the ramp
    DelayLine::AllpassTap allpassRampTargetTap_{};  // the tap the ramp ends on
    float allpassRampCoeffStep_ = 0.0f;  // per-sample coefficient step (T5.83)
    bool allpassRampCoeffInterp_ = false; // both ends read the same pair
    int allpassRampSamples_ = 96;     // retune ramp length, 2 ms (prepare())
    // Windowed-sinc read of a moving loop (readGlideSinc, T4.3 / MB-210).
    const float* glideSinc_ = nullptr; // glideSincTable() (prepare())
    float glideMix_ = 0.0f;            // weight of the sinc read, 0..1
    float glideMixStep_ = 1.0f / 24.0f; // per-sample fade step, 0.5 ms (prepare())
    int glideHold_ = 0;                // samples left before the fade-out
    int glideHoldSamples_ = 24;        // hold after a ramp, 0.5 ms (prepare())
    // Matched linear read above 44.1 kHz (T5.59, updateMatchedRead).
    bool readRateMatched_ = false;          // set in prepare(): rate above 44.1 kHz
    ReadMatchTable readMatchTable_{};       // the fits at this rate (prepare())
    ReadSectionInUse readSection_{};        // the section in use
    double readSectionZ1_ = 0.0;            // its state (double: recursive per-sample state)
    double readSectionZ2_ = 0.0;
    float referenceReadFraction_ = 0.0f;    // the 44.1 kHz read's fraction for this note
    float referenceDispersionA_ = 0.0f;     // the 44.1 kHz dispersion design of this note

    // Smoothers
    OnePoleSmoother frequencySmoother_;
    OnePoleSmoother decaySmoother_;
    OnePoleSmoother brightnessSmoother_;
    bool smoothersSettled_ = false;  // all three at target (process(), snapSmoothers)

    // Memoised loop-loss gain - see process(). Purely a cache; it holds no
    // state the model depends on and is never serialised.
    float cachedLogFreq_ = 0.0f;
    float cachedDecay_ = 0.0f;
    float cachedRho_ = 0.0f;
    float cachedLossA_ = 0.0f;  // one-pole coefficient (setHighFrequencyDecay or T5.49)
    bool rhoCacheValid_ = false;

    // Brightness loss filter from 88.2 kHz up (T5.49, designBrightnessLoss).
    bool brightnessRateScaled_ = false;  // set in prepare()
    double brightnessX1_ = 0.0;     // 1 - cos w at kBrightnessMatchLowHz, this rate
    double brightnessX2_ = 0.0;     // 1 - cos w at kBrightnessMatchHighHz, this rate
    double brightnessRefX1_ = 0.0;  // the same at 44.1 kHz
    double brightnessRefX2_ = 0.0;
    float cachedBrightnessS_ = 0.0f;  // S the filter was designed for
    float cachedBrightnessZ_ = 0.0f;  // its one-zero coefficient
    float brightnessZState_ = 0.0f;   // its one-zero's previous input

    // Opt-in one-pole loss filter (setHighFrequencyDecay, T4.4 / MB-209).
    bool hfDecayEnabled_ = false;
    float hfT60Ref_ = 1.0f;     // T60 at hfRefHz_, seconds
    float hfRefHz_ = 4000.0f;   // reference frequency, clamped to 0.45 fs

    // Energy followers (FR-023)
    float controlEnergy_ = 0.0f;
    float perceptualEnergy_ = 0.0f;
    float controlAlpha_ = 0.0f;
    float perceptualAlpha_ = 0.0f;

    // Frozen parameters
    float pickPosition_ = kDefaultPickPosition;
    float stiffness_ = 0.0f;
    float frozenPickPosition_ = kDefaultPickPosition;
    float frozenStiffness_ = 0.0f;
    float burstLowpassHz_ = kDefaultBurstLowpassHz;  // setNoiseBurstLowpass (T4.38)

    // Delay lengths (computed at note onset)
    size_t nutDelaySamples_ = 0;
    size_t bridgeDelaySamples_ = 0;  // integer approx (for excitation fill)
    float bridgeDelayFloat_ = 0.0f;  // fractional loop-read delay (both reads)
    float totalLoopDelay_ = 0.0f;

    // Excitation
    XorShift32 rng_;
    float excitationGain_ = 1.0f;

    // Velocity wave state (FR-013)
    float feedbackVelocity_ = 0.0f;

    // Runtime
    double sampleRate_ = 44100.0;
    float frequency_ = 440.0f;
    float decayTime_ = 0.5f;
    float brightness_ = 0.5f;
    bool prepared_ = false;
    LoopInterpolation loopInterpolation_ = LoopInterpolation::Linear;
};

} // namespace Krate::DSP

