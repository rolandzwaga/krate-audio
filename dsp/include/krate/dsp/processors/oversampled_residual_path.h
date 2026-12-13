// ==============================================================================
// Layer 2: DSP Processor - Profundum Phase 5 (specs/profundum-phase5-shape-character)
// ==============================================================================
// OversampledResidualPath: the 4x round trip with the notched, DC-blocked
// nonlinear residual shared by both L3 stages (plan S1 C-1, S2, S3).
//   Carries: SC-010, SC-011 (through ShapeMorph and BassCharacterStage).
//   Spec:  specs/profundum-phase5-shape-character/spec.md
//   Plan:  specs/profundum-phase5-shape-character/plan.md (S2, S3)
//   Tests: dsp/tests/unit/processors/oversampled_residual_path_test.cpp
//
// Structure (plan S2): the owner upsamples its input once, runs its branches at F·fs and
// splits their sum into a linear part `lin` and a nonlinear residual `res`. `lin` decimates
// through a flat halfband round trip; `res` decimates through a second halfband whose 2fs
// stage runs the three residual notches (configureResidualNotches, shared with HarmonicFold,
// ProfundumCore's excitation and Rectifier; above 44.1 kHz, 88.2 / 96 kHz excepted, their response
// below 16 kHz is the 44.1 kHz one, block-rate audit T5.23), then a 2 Hz DC blocker at the base rate. With
// res == 0 the output is exactly the halfband round trip.
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/biquad.h>
#include <krate/dsp/primitives/dc_blocker.h>
#include <krate/dsp/primitives/polyphase_halfband_oversampler.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace Krate::DSP {

/// One channel of the Phase 5 oversampled residual path (plan S2/S3). Heap-free, copyable, noexcept.
/// Precondition: FTZ/DAZ on (the halfband sections, notches and DC blocker are not flushed per call).
class OversampledResidualPath {
public:
    static constexpr std::size_t kMaxFactor = PolyphaseHalfbandOversampler::kMaxFactor;   // 4
    static constexpr std::array<float, 3> kNotchRatios{0.50f, 0.52f, 0.55f};             // re fs at every rate, at 2fs (C-1; the one owner)
    static constexpr std::array<float, 3> kNotchQs{1.5f, 2.0f, 1.5f};
    static constexpr float kResidualDcHz = 2.0f;                                         // (== HarmonicFold::kDcCornerHz, public, harmonic_fold.h:91)
    static constexpr double kFourTimesLimitHz = 100000.0;                                // 4x up to 100 kHz, 2x above (FR-068)
    /// The residual notch sections at the 2fs stage: the three notches, then the fourth (fitted) section.
    static constexpr std::size_t kResidualNotchSections = kNotchRatios.size() + 1;
    /// The sections in series. process() runs the fourth only where configureResidualNotches fitted it
    /// (residualNotchFitActive): elsewhere it is the identity, and skipping it leaves every sample as it was
    /// (SC-002 CPU, block-rate audit). Iterates as the four sections (reset, stateFinite, response).
    struct ResidualNotches {
        std::array<Biquad, kResidualNotchSections> sections{};
        bool fitted = false;   ///< sections.back() is a fitted section, not the identity

        [[nodiscard]] float process(float v) noexcept {
            for (std::size_t k = 0; k < kNotchRatios.size(); ++k)
                v = sections[k].process(v);
            return fitted ? sections.back().process(v) : v;
        }
        [[nodiscard]] Biquad& operator[](std::size_t k) noexcept { return sections[k]; }
        [[nodiscard]] const Biquad& operator[](std::size_t k) const noexcept { return sections[k]; }
        [[nodiscard]] auto begin() noexcept { return sections.begin(); }
        [[nodiscard]] auto end() noexcept { return sections.end(); }
        [[nodiscard]] auto begin() const noexcept { return sections.begin(); }
        [[nodiscard]] auto end() const noexcept { return sections.end(); }
    };
    /// The band over which the fourth section makes the set's response the 44.1 kHz set's.
    static constexpr double kNotchMatchLowHz = 20.0;
    static constexpr double kNotchMatchHighHz = 16000.0;

    /// |H| (linear) at f Hz of the three RBJ notches at kNotchRatios[k] x fs, Q kNotchQs[k], run at 2fs:
    /// |H_k|^2 = (cos w - cos w0)^2 / ((cos w - cos w0)^2 + alpha^2 sin^2 w), w0 = pi x ratio at every rate.
    [[nodiscard]] static double residualNotchTripleMagnitude(double sampleRate, double f) noexcept {
        const double w = std::numbers::pi * f / sampleRate;   // 2 pi f / (2 fs)
        const double cw = std::cos(w);
        const double sw = std::sin(w);
        double mag2 = 1.0;
        for (std::size_t k = 0; k < kNotchRatios.size(); ++k) {
            const double w0 = std::numbers::pi * static_cast<double>(kNotchRatios[k]);
            const double alpha = std::sin(w0) / (2.0 * static_cast<double>(kNotchQs[k]));
            const double d = cw - std::cos(w0);
            mag2 *= (d * d) / (d * d + alpha * alpha * sw * sw);
        }
        return std::sqrt(mag2);
    }

    /// Whether residualNotchFit is a fitted section (true) or the identity (false). Ruling "T5.23 (run 7)" (user,
    /// 2026-12-08): not at 88.2 / 96 kHz, where the fitted section lifted MassDynamics' off-lattice aliasing to
    /// -73 dBFS (VoiceEngine_DynamicsAliasingGrid, bar -80). Ruling "R-T5.23 run 9" (a) (2026-12-09): not at
    /// 48 kHz either, where it lowered Fault Line's steady 12-24 kHz residual and so raised its preset-load step
    /// ratio to 2.37 (Profundum_PresetLoadUnderHeldNote, bar 2). Fitted at 176.4 / 192 kHz only (the 2x rates
    /// above kFourTimesLimitHz); BR-239 stays open at 48, 88.2 and 96 kHz.
    [[nodiscard]] static constexpr bool residualNotchFitActive(double sampleRate) noexcept {
        return sampleRate > kFourTimesLimitHz;
    }

    /// Block-rate audit T5.23 (BR-239, design 2.18, ruling "T5.23 (alias, run 3)" (b) of 2026-12-07): the fourth
    /// section. Where residualNotchFitActive is false the identity (bypassed: the set is exactly the three
    /// notches). Elsewhere the section fitSectionToReference (rate_reference.h, T5.60) solves at 2fs so that the
    /// three notches at ratio x fs (kept for their alias role) times it match the 44.1 kHz set from
    /// kNotchMatchLowHz to kNotchMatchHighHz. Control thread only (prepare); allocation-free.
    [[nodiscard]] static BiquadCoefficients residualNotchFit(double sampleRate) noexcept {
        if (!residualNotchFitActive(sampleRate))
            return BiquadCoefficients{};
        const ReferenceSectionFit s = fitSectionToReference(
            [](double f) noexcept { return residualNotchTripleMagnitude(kVoicingReferenceRateHz, f); },
            [sampleRate](double f) noexcept { return residualNotchTripleMagnitude(sampleRate, f); }, 2.0 * sampleRate,
            kNotchMatchLowHz, kNotchMatchHighHz, 2);
        return BiquadCoefficients{.b0 = static_cast<float>(s.b0),
                                  .b1 = static_cast<float>(s.b1),
                                  .b2 = static_cast<float>(s.b2),
                                  .a1 = static_cast<float>(s.a1),
                                  .a2 = static_cast<float>(s.a2)};
    }

    /// Configures the residual notch sections run at the 2fs stage (the one owner of the notch constants:
    /// OversampledResidualPath, HarmonicFold, ProfundumCore's excitation, Rectifier): the three notches at
    /// kNotchRatios[k] x fs with kNotchQs[k] at every rate, then residualNotchFit(sampleRate).
    static void configureResidualNotches(ResidualNotches& notches, double sampleRate) noexcept {
        const auto fs = static_cast<float>(sampleRate);
        const auto twoXRate = static_cast<float>(sampleRate * 2.0);
        for (std::size_t k = 0; k < kNotchRatios.size(); ++k)
            notches[k].configure(FilterType::Notch, kNotchRatios[k] * fs, kNotchQs[k], 0.0f, twoXRate);
        notches[kNotchRatios.size()].setCoefficients(residualNotchFit(sampleRate));
        notches.fitted = residualNotchFitActive(sampleRate);
    }

    /// Block-rate audit T9.72 (lifted from ProfundumCore, T9.61): the low-frequency group delay of the halfband
    /// up -> down round trip in host samples at 4x and 2x (PolyphaseHalfband_GroupDelayRecorded; pinned by
    /// ProfundumCore_ExcitationOsDelayMatchesOversampler).
    static constexpr double kRoundTripDelay4x = 4.34389;
    static constexpr double kRoundTripDelay2x = 3.23991;
    /// T9.72: the upsampler's share of it (the phase slope over 20 .. 80 Hz of an impulse through upsample alone,
    /// pinned by OversampledResidualPath_ReferenceLagDelays), and the decimator's share (the rest).
    static constexpr double kUpDelay4x = 2.546944;
    static constexpr double kUpDelay2x = 1.869955;
    static constexpr double kDownDelay4x = kRoundTripDelay4x - kUpDelay4x;
    static constexpr double kDownDelay2x = kRoundTripDelay2x - kUpDelay2x;

    /// Block-rate audit T9.72 (T9.61's compensation, shared by ProfundumCore's excitation and HarmonicFold): a
    /// residual that leaves a zero-delay base band for the oversampled round trip lags it by a fixed count of host
    /// samples per factor, so its lag in seconds (and with it the phase at which the residual meets the base band
    /// below the split) shrinks as the rate rises, and the stage reads darker above 44.1 kHz. ReferenceLag delays
    /// the residual at the oversampled rate by the rest of the 44.1 kHz (4x) lag in seconds: integer samples + a
    /// first-order Thiran allpass, whose phase delay stays flat across the audible band there. At 44.1 kHz and
    /// below it is inactive and process() leaves the samples untouched (bit-identical). Heap-free, noexcept.
    /// Capacity: the line length, a power of two above the largest whole delay (ReferenceLag: 64, the whole round
    /// trip at 192 kHz is 31.3 oversampled samples; the path's up and down shares stay under 19).
    template <std::size_t Capacity>
    class BasicReferenceLag {
    public:
        static constexpr std::size_t kCapacity = Capacity;

        /// Control thread (prepare): the delay for this rate and factor. The state is kept; reset() clears it.
        /// delay4x / delay2x: the lag being brought to its 44.1 kHz (4x) value in seconds, in host samples at each
        /// factor (default: the whole round trip; OversampledResidualPath splits it into its up and down shares).
        void configure(double sampleRate, std::size_t factor, double delay4x = kRoundTripDelay4x,
                       double delay2x = kRoundTripDelay2x) noexcept {
            const double osDelay = factor == 2 ? delay2x : delay4x;
            const double extra =
                (delay4x * sampleRate / kVoicingReferenceRateHz - osDelay) * static_cast<double>(factor);
            // The 44.1 kHz test is explicit: d·44100/44100 - d need not round to exactly 0.
            on_ = sampleRate > kVoicingReferenceRateHz && extra > 0.0;
            whole_ = 0;
            a_ = 0.0;
            if (on_) {
                const double whole = extra < 1.5 ? 0.0 : std::floor(extra - 0.5);   // fraction in [0.5, 1.5) when whole > 0
                whole_ = std::min(static_cast<std::size_t>(whole), kCapacity - 1);
                const double d = extra - static_cast<double>(whole_);
                a_ = (1.0 - d) / (1.0 + d);
            }
        }

        void reset() noexcept {
            line_.fill(0.0f);
            pos_ = 0;
            apX1_ = 0.0;
            apY1_ = 0.0;
        }

        [[nodiscard]] bool active() const noexcept { return on_; }

        /// In place on n oversampled residual samples; a no-op while inactive.
        /// The allpass state lives in locals for the loop (buf may alias the members, which would make every
        /// sample store and reload it on the recursion's critical path). With no whole-sample delay (every lag
        /// at 48 kHz) the line would hand back the sample just written, so it is skipped: the output is the
        /// same, and the line is not read while whole_ == 0 (every owner resets after configure()).
        void process(float* buf, std::size_t n) noexcept {
            if (!on_)
                return;
            double x1 = apX1_;   // recursive state is double (dsp/CLAUDE.md); samples stay float
            double y1 = apY1_;
            const double a = a_;
            if (whole_ == 0) {
                for (std::size_t i = 0; i < n; ++i) {
                    const double x = static_cast<double>(buf[i]);
                    const double y = a * (x - y1) + x1;
                    x1 = x;
                    y1 = y;
                    buf[i] = static_cast<float>(y);
                }
            } else {
                constexpr std::size_t kMask = kCapacity - 1;
                std::size_t pos = pos_;
                for (std::size_t i = 0; i < n; ++i) {
                    line_[pos] = buf[i];
                    const double delayed = static_cast<double>(line_[(pos + kCapacity - whole_) & kMask]);
                    pos = (pos + 1) & kMask;
                    const double y = a * (delayed - y1) + x1;
                    x1 = delayed;
                    y1 = y;
                    buf[i] = static_cast<float>(y);
                }
                pos_ = pos;
            }
            apX1_ = x1;
            apY1_ = y1;
        }

        /// The allpass state (apX1 is the delay line's last output).
        [[nodiscard]] bool stateFinite() const noexcept { return detail::isFinite(apX1_) && detail::isFinite(apY1_); }

    private:
        static_assert((kCapacity & (kCapacity - 1)) == 0, "power of two (mask)");
        std::array<float, kCapacity> line_{};
        std::size_t pos_ = 0;
        double apX1_ = 0.0;   // the Thiran allpass's previous input and output
        double apY1_ = 0.0;
        std::size_t whole_ = 0;
        double a_ = 0.0;
        bool on_ = false;
    };
    using ReferenceLag = BasicReferenceLag<64>;
    using ShareLag = BasicReferenceLag<32>;   // the path's up and down shares (referenceLag)

    /// Factor (4x up to kFourTimesLimitHz, 2x above), notches at 2fs, DC blocker at fs; resets.
    void prepare(double sampleRate, bool referenceLag = false) noexcept {
        const std::size_t factor = (sampleRate <= kFourTimesLimitHz) ? std::size_t{4} : std::size_t{2};
        up_.setFactor(factor);
        downLin_.setFactor(factor);
        downRes_.setFactor(factor);
        configureResidualNotches(notch_, sampleRate);
        // DC blocker at its defined kResidualDcHz at every rate.
        dc_.prepare(sampleRate, kResidualDcHz);
        // Block-rate audit T9.72, referenceLag (opt-in; off: exactly the halfband round trip): the oversampled
        // samples sit at their 44.1 kHz time after the input in seconds (an owner's pitch-synchronous grid, Crush's
        // hold points, reads the waveform at the same phase), and the output lags the input by the 44.1 kHz round
        // trip in seconds (a zero-delay path summed with it, the Anchor, meets it at the same phase). 44.1 kHz and
        // below: inactive, bit-identical.
        if (referenceLag) {
            upLag_.configure(sampleRate, factor, kUpDelay4x, kUpDelay2x);
            downLinLag_.configure(sampleRate, factor, kDownDelay4x, kDownDelay2x);
            downResLag_.configure(sampleRate, factor, kDownDelay4x, kDownDelay2x);
        } else {
            upLag_ = ShareLag{};
            downLinLag_ = ShareLag{};
            downResLag_ = ShareLag{};
        }
        reset();
    }

    /// Zero every section's state; the factor and coefficients are kept.
    void reset() noexcept {
        up_.reset();
        downLin_.reset();
        downRes_.reset();
        for (auto& n : notch_)
            n.reset();
        dc_.reset();
        dcIn_ = 0.0f;
        dcOut_ = 0.0f;
        linBase_ = 0.0f;
        upLag_.reset();
        downLinLag_.reset();
        downResLag_.reset();
    }

    [[nodiscard]] std::size_t factor() const noexcept { return up_.factor(); }

    /// The residual DC blocker's last input (the decimated, notched residual at the base rate).
    [[nodiscard]] float dcInput() const noexcept { return dcIn_; }

    /// Prime the residual DC blocker to a known residual mean so it starts settled: its state becomes
    /// (x1 = last input, y1 = last input - mean), so the next output is x - mean up to (1 - R)·(x1 - mean).
    /// BassCharacterStage calls it at the end of a branch pre-roll (FR-026, FR-054).
    void primeDc(float mean) noexcept {
        dc_.setState(dcIn_, dcIn_ - mean);
        dcOut_ = dcIn_ - mean;
    }

    /// Writes factor() samples at the oversampled rate.
    void upsample(float x, float* u) noexcept {
        up_.upsample(x, u);
        upLag_.process(u, up_.factor());   // T9.72 (prepare)
    }

    /// lin, res: factor() samples each. Returns D(lin) + DC(D_notch(res)).
    [[nodiscard]] float downsample(const float* lin, const float* res) noexcept {
        std::array<float, kMaxFactor> linLagged{};   // T9.72: the decimator's share of the 44.1 kHz lag (prepare)
        std::array<float, kMaxFactor> resLagged{};
        if (downLinLag_.active()) {
            const std::size_t factor = up_.factor();
            std::copy_n(lin, factor, linLagged.data());
            std::copy_n(res, factor, resLagged.data());
            downLinLag_.process(linLagged.data(), factor);
            downResLag_.process(resLagged.data(), factor);
            lin = linLagged.data();
            res = resLagged.data();
        }
        const float linBase = downLin_.downsample(lin);
        linBase_ = linBase;
        const float resBase = downRes_.downsample(res, [this](float v) noexcept { return notch_.process(v); });
        dcIn_ = resBase;
        dcOut_ = dc_.process(resBase);
        return linBase + dcOut_;
    }

    /// D(lin) of the last downsample() call (Profundum Phase 9 T029, append-only): a caller that needs
    /// the linear decimation on its own (ShapeMorph's HOLLOW tap) reads it here instead of running a
    /// second, identical decimator on the same sequence.
    [[nodiscard]] float lastLinearBase() const noexcept { return linBase_; }

    /// True when every piece of recurrent state is finite.
    [[nodiscard]] bool stateFinite() const noexcept {
        if (!up_.stateFinite() || !downLin_.stateFinite() || !downRes_.stateFinite())
            return false;
        for (const auto& n : notch_) {
            if (!detail::isFinite(n.getZ1()) || !detail::isFinite(n.getZ2()))
                return false;
        }
        if (!upLag_.stateFinite() || !downLinLag_.stateFinite() || !downResLag_.stateFinite())
            return false;
        return detail::isFinite(dcIn_) && detail::isFinite(dcOut_);
    }

private:
    PolyphaseHalfbandOversampler up_, downLin_, downRes_;  // up_ upsamples only; down* decimate only
    ShareLag upLag_, downLinLag_, downResLag_;              // T9.72: the 44.1 kHz lag in seconds (prepare)
    ResidualNotches notch_{};
    DCBlocker dc_;
    float dcIn_ = 0.0f, dcOut_ = 0.0f;                     // mirrors for stateFinite (harmonic_fold.h:312-313 pattern)
    float linBase_ = 0.0f;                                 // D(lin) of the last call (lastLinearBase)
};

}  // namespace Krate::DSP
