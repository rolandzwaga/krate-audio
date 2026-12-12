// ==============================================================================
// Layer 1: DSP Primitive - CrossfadingDelayLine
// ==============================================================================
// Delay line with click-free delay time changes using two-tap crossfading.
//
// When delay time changes significantly, instead of moving the read position
// (which causes pitch artifacts), this class crossfades between two taps:
// one at the old delay time and one at the new delay time.
//
// This eliminates discontinuities completely because each tap reads
// continuously from its position - we just blend between the two outputs.
//
// Uses equal-power crossfade (sine/cosine curves) to maintain constant
// perceived loudness during transitions. This avoids the -3dB dip at the
// midpoint that occurs with linear crossfading.
//
// Reference: https://music.arts.uci.edu/dobrian/maxcookbook/abstraction-crossfading-between-delay-times
// Reference: https://www.dsprelated.com/freebooks/pasp/Time_Varying_Delay_Effects.html
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (RAII, value semantics, C++20)
// - Principle IX: Layer 1 (depends only on Layer 0 / standard library)
// - Principle XII: Test-First Development
// - Principle XIV: ODR Prevention (uses shared crossfade_utils.h)
// ==============================================================================

#pragma once

#include <krate/dsp/core/crossfade_utils.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/delay_line.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>

namespace Krate::DSP {

// =============================================================================
// The 44.1 kHz linear-read response at every rate (block-rate audit T9.8,
// RULE-1210-OPEN-LINEAR-READ-RESPONSE; shared-design 2.24 policy 2)
// =============================================================================
// A linear fractional read at fraction d is (1 - d) + d z^-1: |H|^2 =
// 1 - 2 q (1 - cos w), q = d (1 - d). Its high-frequency loss in Hz is largest
// at 44.1 kHz, and a delay set in ms has another fraction at every rate (375 ms
// is 16537.5 samples at 44.1 kHz, a whole number at 48 kHz), so the echoes of
// one delay were darker at 44.1 kHz than at the other rates. Above 44.1 kHz a
// read carries two sections whose magnitude, times the read's at fs, is the
// 44.1 kHz read's at the same delay in ms, up to 16 kHz:
//  - the inverse of the read at fs, (1 + p) / (1 + p z^-1), p = m / (1 - m),
//    m = min(d, 1 - d) at fs, |p| held at kMaxInversePole (the read has a zero
//    at fs / 2 for m = 0.5); exact below the hold, within 0.05 dB to 16 kHz above;
//  - the 44.1 kHz read at the same delay in ms, as heard at fs: a biquad fitted
//    (fitSectionToReference) once per rate on a grid over m at 44.1 kHz, which
//    a read interpolates.
// At and below 44.1 kHz there is no table and the read paths branch past the
// sections (bit-identical).

/// The fitted sections of one rate (control thread).
class LinearReadMatchTable {
public:
    /// One section H(z) = (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2).
    struct Section {
        double b0 = 1.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;
    };

    /// Grid points over m = min(d, 1 - d) in [0, 1/2] at 44.1 kHz.
    static constexpr int kPoints = 65;
    static constexpr double kMStep = 0.5 / static_cast<double>(kPoints - 1);
    /// The fit's corner: the block-rate bars measure up to 16 kHz.
    static constexpr double kCornerHz = 16000.0;
    /// The largest pole of the inverse read section.
    static constexpr double kMaxInversePole = 0.95;

    /// Fits the table for @p sampleRate (> 44.1 kHz).
    explicit LinearReadMatchTable(double sampleRate) noexcept
        : toReference_(kVoicingReferenceRateHz / sampleRate) {
        for (int i = 0; i < kPoints; ++i) {
            nodes_[static_cast<std::size_t>(i)] = fitNode(kMStep * static_cast<double>(i), sampleRate);
            maxDcGroupDelay_ = std::max(maxDcGroupDelay_, dcGroupDelay(nodes_[static_cast<std::size_t>(i)]));
        }
    }

    /// The largest DC group delay of the grid's sections, samples at fs (T9.75):
    /// how much earlier than its delay an aligned read can sit, give or take the
    /// interpolation between grid points.
    [[nodiscard]] double maxDcGroupDelay() const noexcept { return maxDcGroupDelay_; }

    /// The table for @p sampleRate: nullptr at and below 44.1 kHz (the read
    /// needs no section), one table per process for the standard rates, and
    /// otherwise a table built into @p own. Control thread only.
    [[nodiscard]] static const LinearReadMatchTable* forRate(double sampleRate,
                                                             std::unique_ptr<LinearReadMatchTable>& own) {
        own.reset();
        if (!detail::isFinite(sampleRate) || !(sampleRate > kVoicingReferenceRateHz))
            return nullptr;
        if (sampleRate == 48000.0)
            return &standardTable<48000>();
        if (sampleRate == 88200.0)
            return &standardTable<88200>();
        if (sampleRate == 96000.0)
            return &standardTable<96000>();
        if (sampleRate == 176400.0)
            return &standardTable<176400>();
        if (sampleRate == 192000.0)
            return &standardTable<192000>();
        own = std::make_unique<LinearReadMatchTable>(sampleRate);
        return own.get();
    }

    /// 44100 / fs: a delay in samples at fs times this is the same delay at 44.1 kHz.
    [[nodiscard]] double toReference() const noexcept { return toReference_; }

    /// The 44.1 kHz read's section for @p m44 = min(d, 1 - d) at 44.1 kHz
    /// (linear between the two nearest grid sections).
    [[nodiscard]] Section at(double m44) const noexcept {
        const double u = std::clamp(m44, 0.0, 0.5) / kMStep;
        const int i = std::min(static_cast<int>(u), kPoints - 2);
        const double t = u - static_cast<double>(i);
        const Section& lo = nodes_[static_cast<std::size_t>(i)];
        const Section& hi = nodes_[static_cast<std::size_t>(i) + 1];
        Section s;
        s.b0 = lo.b0 + t * (hi.b0 - lo.b0);
        s.b1 = lo.b1 + t * (hi.b1 - lo.b1);
        s.b2 = lo.b2 + t * (hi.b2 - lo.b2);
        s.a1 = lo.a1 + t * (hi.a1 - lo.a1);
        s.a2 = lo.a2 + t * (hi.a2 - lo.a2);
        return s;
    }

    /// The pole p of the inverse read section (1 + p) / (1 + p z^-1) for
    /// @p mFs = min(d, 1 - d) at fs: m / (1 - m), held at kMaxInversePole.
    [[nodiscard]] static double inversePole(double mFs) noexcept {
        const double m = std::clamp(mFs, 0.0, 0.5);
        return std::min(m / (1.0 - m), kMaxInversePole);
    }

    /// |H| at @p f of the inverse read section with pole @p p at @p fs.
    [[nodiscard]] static double inverseMagnitude(double p, double fs, double f) noexcept {
        const double w = 2.0 * std::numbers::pi * f / fs;
        return (1.0 + p) / std::sqrt(std::max(1.0 + p * p + 2.0 * p * std::cos(w), 1e-300));
    }

    /// |H| at @p f of a linear read with q = d (1 - d) at @p rate.
    [[nodiscard]] static double readMagnitude(double q, double rate, double f) noexcept {
        const double w = 2.0 * std::numbers::pi * f / rate;
        return std::sqrt(std::max(1.0 - 2.0 * q * (1.0 - std::cos(w)), 0.0));
    }

    /// |H| at @p f of @p s running at @p fs.
    [[nodiscard]] static double sectionMagnitude(const Section& s, double fs, double f) noexcept {
        const double w = 2.0 * std::numbers::pi * f / fs;
        const double c1 = std::cos(w);
        const double s1 = std::sin(w);
        const double c2 = std::cos(2.0 * w);
        const double s2 = std::sin(2.0 * w);
        const double nr = s.b0 + s.b1 * c1 + s.b2 * c2;
        const double ni = -(s.b1 * s1 + s.b2 * s2);
        const double dr = 1.0 + s.a1 * c1 + s.a2 * c2;
        const double di = -(s.a1 * s1 + s.a2 * s2);
        return std::sqrt((nr * nr + ni * ni) / std::max(dr * dr + di * di, 1e-300));
    }

    /// The group delay in samples of @p s at DC (T9.75): the delay at low
    /// frequencies that the section, minimum phase, adds to its read.
    [[nodiscard]] static double dcGroupDelay(const Section& s) noexcept {
        const double num = s.b0 + s.b1 + s.b2;
        const double den = 1.0 + s.a1 + s.a2;
        const double numDelay = (std::fabs(num) > 1e-12) ? (s.b1 + 2.0 * s.b2) / num : 0.0;
        const double denDelay = (std::fabs(den) > 1e-12) ? (s.a1 + 2.0 * s.a2) / den : 0.0;
        return numDelay - denDelay;
    }

private:
    template <int kRateHz>
    [[nodiscard]] static const LinearReadMatchTable& standardTable() noexcept {
        static const LinearReadMatchTable table(static_cast<double>(kRateHz));
        return table;
    }

    /// The section for one grid point: unity at DC exactly, and never above
    /// unity up to fs / 2 (the 44.1 kHz read never is), so a loop at 100 %
    /// feedback does not grow.
    [[nodiscard]] static Section fitNode(double m44, double fs) noexcept {
        const double q44 = m44 * (1.0 - m44);
        const ReferenceSectionFit fit = fitSectionToReference(
            [q44](double f) { return readMagnitude(q44, kVoicingReferenceRateHz, f); },
            [](double) { return 1.0; }, fs, 20.0, kCornerHz, 2);
        const double num = fit.b0 + fit.b1 + fit.b2;
        const double den = 1.0 + fit.a1 + fit.a2;
        double scale = (std::fabs(num) > 1e-12) ? den / num : 1.0;
        Section s{.b0 = fit.b0 * scale, .b1 = fit.b1 * scale, .b2 = fit.b2 * scale, .a1 = fit.a1, .a2 = fit.a2};
        double peak = 1.0;
        constexpr int kPeakPoints = 1024;
        for (int k = 0; k <= kPeakPoints; ++k) {
            const double f = 0.5 * fs * static_cast<double>(k) / kPeakPoints;
            peak = std::max(peak, sectionMagnitude(s, fs, f));
        }
        scale = 1.0 / peak;
        s.b0 *= scale;
        s.b1 *= scale;
        s.b2 *= scale;
        return s;
    }

    std::array<Section, static_cast<std::size_t>(kPoints)> nodes_{};
    double toReference_ = 1.0;
    double maxDcGroupDelay_ = 0.0;
};

/// The matching section of one read tap: its coefficients and its state.
/// Without a table (at and below 44.1 kHz) the owner does not call process().
class LinearReadMatch {
public:
    /// Use @p table (nullptr: none); clears the state. Control thread.
    void setTable(const LinearReadMatchTable* table) noexcept {
        table_ = table;
        section_ = {};
        inverseGain_ = 1.0;
        inversePole_ = 0.0;
        referenceOffset_ = 0.0;
        key_ = kNoKey;
        previous_ = kNoKey;
        readDelay_ = 0.0f;
        sweepLead_ = 0.0f;
        if (table_ != nullptr) {
            const double p = LinearReadMatchTable::inversePole(kSweepM);
            sweepLead_ = static_cast<float>(LinearReadMatchTable::dcGroupDelay(table_->at(kSweepM)) - p / (1.0 + p));
        }
        reset();
    }

    /// Samples (at fs) by which this read is shorter than the delay the
    /// 44.1 kHz render reads: a latency the owner compensates above 44.1 kHz
    /// only (FlexibleFeedbackNetwork's resampled processor). 0 after setTable().
    void setReferenceOffsetSamples(float samples) noexcept {
        referenceOffset_ = static_cast<double>(samples);
        key_ = kNoKey;
    }

    [[nodiscard]] bool isActive() const noexcept { return table_ != nullptr; }

    /// Clear the section's state.
    void reset() noexcept {
        z1_ = 0.0;
        x1_ = 0.0;
        x2_ = 0.0;
        y1_ = 0.0;
        y2_ = 0.0;
    }

    /// The sections for a read at @p delaySamples (at fs), called once per
    /// sample read: the 44.1 kHz read's response at the same delay in ms, or,
    /// while the delay moves by more than kMovingSamples a call (a glide, a
    /// crossfade's incoming tap tracking its target), the sweep average: the
    /// fraction then sweeps at both rates, and a section chosen per sample
    /// would swing with it. Nothing to do when the delay is unchanged.
    KRATE_DETAIL_FORCEINLINE void setDelaySamples(float delaySamples) noexcept {
        if (table_ == nullptr)
            return;
        const float clamped = std::max(delaySamples, 0.0f);
        const bool moving = previous_ >= 0.0f && std::fabs(clamped - previous_) > kMovingSamples;
        previous_ = clamped;
        if (moving) {
            setSweepAverage();
            return;
        }
        if (clamped == key_)
            return;
        key_ = clamped;
        const auto dFs = static_cast<double>(clamped - std::floor(clamped));  // readLinear's fraction
        const double at44 = (static_cast<double>(clamped) + referenceOffset_) * table_->toReference();
        const double d44 = at44 - std::floor(at44);
        choose(std::min(d44, 1.0 - d44), std::min(dFs, 1.0 - dFs));
    }

    /// setDelaySamples() for an owner that reads the tap where this returns
    /// (samples at fs; T9.75). The sections are minimum phase: read at the
    /// delay itself, the inverse section takes the read's fraction away and
    /// the 44.1 kHz section adds the 44.1 kHz fraction back (about
    /// m44 x fs / 44100 samples), so the echo landed up to 2 samples late at
    /// 176.4 kHz. The returned read lands the read and its sections on
    /// @p delaySamples at low frequencies: a moving tap reads the sweep
    /// sections' group delay earlier; a still one reads where
    /// read - h(read) = delay - g (g the 44.1 kHz section's group delay, h the
    /// inverse section's), with the inverse chosen for that read's fraction.
    /// Use this or setDelaySamples() on one match, never both.
    [[nodiscard]] KRATE_DETAIL_FORCEINLINE float setAlignedDelaySamples(float delaySamples) noexcept {
        const float clamped = std::max(delaySamples, 0.0f);
        if (table_ == nullptr)
            return clamped;
        const bool moving = previous_ >= 0.0f && std::fabs(clamped - previous_) > kMovingSamples;
        previous_ = clamped;
        if (moving) {
            setSweepAverage();
            return std::max(clamped - sweepLead_, 0.0f);
        }
        if (clamped != key_) {
            key_ = clamped;
            chooseAligned(clamped);
        }
        return readDelay_;
    }

    /// The sections for a modulated read, whose fraction sweeps [0, 1) at both
    /// rates: the 44.1 kHz response averaged over the sweep. The mean of |H|^2
    /// over a uniform fraction is 1 - (1/3)(1 - cos w), the read at
    /// d (1 - d) = 1/6 (m = 0.2113) at both rates.
    void setSweepAverage() noexcept {
        if (table_ == nullptr || key_ == kSweepKey)
            return;
        key_ = kSweepKey;
        choose(kSweepM, kSweepM);
    }

    /// One sample through the sections (inverse read, then the 44.1 kHz
    /// read's biquad in direct form I; double).
    [[nodiscard]] KRATE_DETAIL_FORCEINLINE float process(float x) noexcept {
        const double in = inverseGain_ * static_cast<double>(x) - inversePole_ * z1_;
        z1_ = in;
        const double y = section_.b0 * in + section_.b1 * x1_ + section_.b2 * x2_ - section_.a1 * y1_ -
                         section_.a2 * y2_;
        x2_ = x1_;
        x1_ = in;
        y2_ = y1_;
        y1_ = y;
        return static_cast<float>(y);
    }

private:
    static constexpr float kNoKey = -1.0f;     ///< no section chosen yet
    static constexpr float kSweepKey = -2.0f;  ///< the sweep-average sections
    static constexpr double kSweepM = 0.21132486540518713;  // (1 - sqrt(1/3)) / 2
    /// A delay that moves by more than this per call is moving (0.1 % of a
    /// sample: the fraction then crosses [0, 1) in under 1000 samples).
    static constexpr float kMovingSamples = 1e-3f;

    void choose(double m44, double mFs) noexcept {
        section_ = table_->at(m44);
        inversePole_ = LinearReadMatchTable::inversePole(mFs);
        inverseGain_ = 1.0 + inversePole_;
    }

    /// The inverse section's largest group-delay cut p / (1 + p) (its pole held at kMaxInversePole).
    static constexpr double kInverseHold =
        LinearReadMatchTable::kMaxInversePole / (1.0 + LinearReadMatchTable::kMaxInversePole);

    /// The sections and the read of a still tap at @p delay (see
    /// setAlignedDelaySamples()). The inverse section's group delay is
    /// -h(f), h(f) = min(f, 1 - f, kInverseHold) for the read's fraction f, so
    /// read - h(read) is flat over f in [0, kInverseHold], rises by
    /// 1 - 2 kInverseHold over the hold and by 2 df above it: every target has
    /// one read with f >= kInverseHold.
    void chooseAligned(float delay) noexcept {
        const double at44 = (static_cast<double>(delay) + referenceOffset_) * table_->toReference();
        const double d44 = at44 - std::floor(at44);
        section_ = table_->at(std::min(d44, 1.0 - d44));
        const double target = static_cast<double>(delay) - LinearReadMatchTable::dcGroupDelay(section_);
        const double whole = std::floor(target);
        const double t = target - whole;
        const double f = (t <= 1.0 - 2.0 * kInverseHold) ? t + kInverseHold : 0.5 * (1.0 + t);
        readDelay_ = static_cast<float>(std::max(whole + f, 0.0));
        const auto dFs = static_cast<double>(readDelay_ - std::floor(readDelay_));  // readLinear's fraction
        inversePole_ = LinearReadMatchTable::inversePole(std::min(dFs, 1.0 - dFs));
        inverseGain_ = 1.0 + inversePole_;
    }

    const LinearReadMatchTable* table_ = nullptr;
    LinearReadMatchTable::Section section_{};
    double inverseGain_ = 1.0;
    double inversePole_ = 0.0;
    double referenceOffset_ = 0.0;
    float key_ = kNoKey;
    float previous_ = kNoKey;  ///< the delay of the previous setDelaySamples() call
    double z1_ = 0.0;
    double x1_ = 0.0;
    double x2_ = 0.0;
    double y1_ = 0.0;
    double y2_ = 0.0;
    float readDelay_ = 0.0f;   ///< a still tap's aligned read (setAlignedDelaySamples(), T9.75)
    float sweepLead_ = 0.0f;   ///< the sweep sections' group delay at DC, samples (T9.75)
};

/// @brief Delay line with click-free delay time changes using two-tap crossfading.
///
/// When the delay time changes by more than a threshold, this class initiates
/// a crossfade between the old delay position (tap A) and the new position (tap B).
/// The threshold is 2.2676 ms (100 samples at the 44.1 kHz reference) at every rate.
/// This eliminates the pitch artifacts and discontinuities that occur when
/// simply smoothing the read position.
///
/// @par How It Works
/// - Two virtual "taps" read from the same underlying delay buffer
/// - One tap (active) is at full volume, the other (inactive) is at zero
/// - When delay time changes, the inactive tap jumps to the new position
/// - A crossfade ramps down the old tap while ramping up the new tap
/// - After crossfade completes, the roles swap and we're ready for the next change
///
/// @par When to Use
/// Use this instead of plain DelayLine when:
/// - User can change delay time via UI knob/automation
/// - Large delay time jumps are possible (e.g., tempo sync changes)
/// - Click-free operation is required
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety (noexcept, no allocations in process)
/// - Principle IX: Layer 1 (wraps DelayLine primitive)
class CrossfadingDelayLine {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    /// Default crossfade time in milliseconds
    static constexpr float kDefaultCrossfadeTimeMs = 20.0f;

    /// Minimum crossfade time (prevents clicks from too-fast fades)
    static constexpr float kMinCrossfadeTimeMs = 5.0f;

    /// Maximum crossfade time
    static constexpr float kMaxCrossfadeTimeMs = 100.0f;

    /// The crossfade threshold in samples AT 44.1 kHz; the line uses
    /// thresholdSamplesFor(fs), the same time (2.2676 ms) at every rate (BR-116).
    /// A target that drifts less than the threshold from the live tap is not applied.
    static constexpr float kCrossfadeThresholdSamplesAt44k1 = 100.0f;

    /// @brief The crossfade threshold in samples at @p sampleRate: 100 at 44.1 kHz
    /// (by a branch), exactly 100 x fs / 44100 elsewhere. Rounded to whole samples
    /// (109 at 48 kHz) a modulated delay crossfaded at other moments than at
    /// 44.1 kHz, and the loop's peak moved with them (T9.75).
    [[nodiscard]] static float thresholdSamplesFor(double sampleRate) noexcept {
        const double fs = detail::flooredRateHz(sampleRate);
        if (fs == kVoicingReferenceRateHz)
            return kCrossfadeThresholdSamplesAt44k1;
        return static_cast<float>(static_cast<double>(kCrossfadeThresholdSamplesAt44k1) * fs / kVoicingReferenceRateHz);
    }

    // =========================================================================
    // Construction / Destruction
    // =========================================================================

    CrossfadingDelayLine() noexcept = default;
    ~CrossfadingDelayLine() = default;

    // Non-copyable, movable
    CrossfadingDelayLine(const CrossfadingDelayLine&) = delete;
    CrossfadingDelayLine& operator=(const CrossfadingDelayLine&) = delete;
    CrossfadingDelayLine(CrossfadingDelayLine&&) noexcept = default;
    CrossfadingDelayLine& operator=(CrossfadingDelayLine&&) noexcept = default;

    // =========================================================================
    // Lifecycle Methods
    // =========================================================================

    /// @brief Prepare the delay line for processing.
    /// @param sampleRate Sample rate in Hz
    /// @param maxDelaySeconds Maximum delay time in seconds
    void prepare(double sampleRate, float maxDelaySeconds) noexcept {
        sampleRate_ = sampleRate;
        thresholdSamples_ = thresholdSamplesFor(sampleRate);

        // Single delay buffer shared by both taps
        delayLine_.prepare(sampleRate, maxDelaySeconds);

        // Initialize both taps to same position
        tapADelaySamples_ = 0.0f;
        tapBDelaySamples_ = 0.0f;
        targetDelaySamples_ = 0.0f;

        // Tap A starts active (gain = 1.0), tap B inactive (gain = 0.0)
        tapAGain_ = 1.0f;
        tapBGain_ = 0.0f;
        activeIsTapA_ = true;
        crossfading_ = false;
        crossfadePosition_ = 0.0f;
        refreshActiveTap();  // after delayLine_.prepare: the clamp reads its maximum

        // The 44.1 kHz read response above 44.1 kHz (T9.8): none at and below it.
        const LinearReadMatchTable* readMatchTable = LinearReadMatchTable::forRate(sampleRate, ownReadMatchTable_);
        readMatchA_.setTable(readMatchTable);
        readMatchB_.setTable(readMatchTable);
        readMatchOn_ = readMatchTable != nullptr;
        // An aligned read sits up to the sections' group delay before its tap (T9.75).
        readLeadBound_ = readMatchOn_ ? static_cast<float>(std::ceil(readMatchTable->maxDcGroupDelay())) + 1.0f : 0.0f;

        // Calculate crossfade increment per sample
        setCrossfadeTime(kDefaultCrossfadeTimeMs);
    }

    /// @brief Reset all state to silence.
    void reset() noexcept {
        delayLine_.reset();
        resetTaps();
    }

    /// @brief Start a reset() whose buffer clear is left to
    /// continueIncrementalReset() (see DelayLine::startIncrementalReset).
    void startIncrementalReset() noexcept {
        delayLine_.startIncrementalReset();
        resetTaps();
    }

    /// @brief Clear up to @p budget more samples (deducted from it).
    /// @return true once the started reset is complete.
    bool continueIncrementalReset(std::size_t& budget) noexcept {
        return delayLine_.continueIncrementalReset(budget);
    }

    // =========================================================================
    // Configuration
    // =========================================================================

    /// @brief Set the crossfade duration.
    /// @param timeMs Crossfade time in milliseconds [5, 100]
    void setCrossfadeTime(float timeMs) noexcept {
        crossfadeTimeMs_ = std::clamp(timeMs, kMinCrossfadeTimeMs, kMaxCrossfadeTimeMs);

        // Calculate per-sample increment for crossfade position (uses shared utility)
        crossfadeIncrement_ = crossfadeIncrement(crossfadeTimeMs_, sampleRate_);
    }

    /// @brief Set the target delay time in samples.
    /// @param delaySamples Target delay in samples
    /// @note If change is large enough, triggers a crossfade
    ///
    /// The crossfade is triggered when the target delay drifts far enough from
    /// the active tap position (where we're currently reading). This handles both:
    /// - Sudden jumps: detected immediately
    /// - Gradual smoothed changes: detected when cumulative drift exceeds threshold
    ///
    /// Key insight: The ACTIVE tap stays fixed at the last crossfade position,
    /// while the INACTIVE tap tracks the current target. This prevents pitch
    /// artifacts from moving the read position. When drift exceeds threshold,
    /// we crossfade to the inactive tap (which is already at the target).
    void setDelaySamples(float delaySamples) noexcept {
        const float clampedDelay = std::max(0.0f, delaySamples);
        targetDelaySamples_ = clampedDelay;

        // Always update the INACTIVE tap to track the current target
        // (This tap is at 0 gain, so updating it has no audible effect)
        if (activeIsTapA_) {
            tapBDelaySamples_ = clampedDelay;
        } else {
            tapADelaySamples_ = clampedDelay;
        }

        if (crossfading_) {
            // Already crossfading - just keep updating inactive tap (done above)
            return;
        }

        // Check if target has drifted far from the ACTIVE tap position
        // This detects both sudden jumps AND gradual smoothed changes
        const float activePosition = activeIsTapA_ ? tapADelaySamples_ : tapBDelaySamples_;
        const float driftFromActive = std::abs(clampedDelay - activePosition);

        if (driftFromActive >= thresholdSamples_) {
            // Large drift - initiate crossfade to the inactive tap
            // The inactive tap is already at the target (updated above)
            crossfading_ = true;
            crossfadePosition_ = 0.0f;  // Start equal-power crossfade from beginning
        }
        // For small changes: active tap stays put (no pitch artifacts),
        // inactive tap silently tracks the target for when crossfade happens
    }

    /// @brief Samples (at the prepared rate) by which the taps read shorter
    /// than the delay the 44.1 kHz render reads, for their 44.1 kHz read
    /// response (T9.8): a latency compensated above 44.1 kHz only. 0 after prepare().
    void setReadMatchReferenceOffsetSamples(float samples) noexcept {
        readMatchA_.setReferenceOffsetSamples(samples);
        readMatchB_.setReferenceOffsetSamples(samples);
    }

    /// @brief Set delay time in milliseconds.
    /// @param delayMs Delay time in milliseconds
    void setDelayMs(float delayMs) noexcept {
        setDelaySamples(delayMs * 0.001f * static_cast<float>(sampleRate_));
    }

    /// @brief Snap to a delay position immediately without crossfading.
    /// @param delaySamples Target delay in samples
    /// @note Use this during initialization or after reset to avoid crossfade transient.
    void snapToDelaySamples(float delaySamples) noexcept {
        const float clampedDelay = std::max(0.0f, delaySamples);
        targetDelaySamples_ = clampedDelay;
        tapADelaySamples_ = clampedDelay;
        tapBDelaySamples_ = clampedDelay;
        // Land on the same steady state reset() leaves (tap A live at 1.0f,
        // tap B at 0.0f). Before 2026-09-13 a snap taken MID-crossfade kept the
        // interrupted equal-power gains (e.g. 0.707 / 0.707) forever, so the
        // line sat at a fixed gain of ~1.41 until the next crossfade completed;
        // with the taps co-located that is the only observable difference.
        tapAGain_ = 1.0f;
        tapBGain_ = 0.0f;
        activeIsTapA_ = true;
        crossfading_ = false;
        crossfadePosition_ = 0.0f;
        refreshActiveTap();
    }

    /// @brief Snap to a delay position immediately without crossfading.
    /// @param delayMs Target delay in milliseconds
    void snapToDelayMs(float delayMs) noexcept {
        snapToDelaySamples(delayMs * 0.001f * static_cast<float>(sampleRate_));
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// @brief Write a sample to the delay line.
    /// @param sample Input sample
    void write(float sample) noexcept {
        delayLine_.write(sample);
    }

    /// @brief Add to a sample already written (see DelayLine::addToRecent)
    void addToRecent(size_t delaySamples, float value) noexcept {
        delayLine_.addToRecent(delaySamples, value);
    }

    /// @brief Read from the delay line with crossfading.
    /// @return Crossfaded output from both taps
    ///
    /// Uses equal-power crossfade (sine/cosine curves) to maintain constant
    /// perceived loudness during the transition. This eliminates the -3dB dip
    /// that occurs with linear crossfading at the midpoint.
    [[nodiscard]] KRATE_DETAIL_FORCEINLINE float read() noexcept {
        // Outside a crossfade exactly one tap is live at gain 1.0f and the other
        // sits at 0.0f (reset, snap and every completion assign the literals), so
        // the idle tap's interpolated read is pure cost. Reading only the live
        // tap is value-identical except for the sign of an exact zero (x * 1.0f
        // + y * 0.0f can turn -0.0f into +0.0f); no tolerance-based criterion in
        // this repo observes that. Measured 2026-09-13 (Vorago Phase 5 stage
        // probe): six lines cost 62 091 ns per 512-block at 48 kHz, about half
        // of it in the idle read.
        //
        // The live tap does not move outside a crossfade (setDelaySamples only
        // retargets the idle one), so its clamp / floor / index split is cached
        // in activeTap_ wherever the live position or its identity changes.
        // makeLinearTap + readLinear(tap) is readLinear(float)'s arithmetic
        // split in two, so the result is bit-identical.
        //
        // Above 44.1 kHz each tap's read goes through its LinearReadMatch
        // section (T9.8): the 44.1 kHz read's response at the tap's delay in
        // ms. The section follows its tap's position, so the live tap's is set
        // once and the incoming tap's follows it through a crossfade, and the
        // incoming tap's section starts from silence, as its gain does.
        if (!crossfading_) {
            if (readMatchOn_) {
                return matchedLiveRead();
            }
            return delayLine_.readLinear(activeTap_);
        }

        // Read from both taps
        float tapAOutput = delayLine_.readLinear(tapADelaySamples_);
        float tapBOutput = delayLine_.readLinear(tapBDelaySamples_);
        if (readMatchOn_) {
            matchCrossfadeReads(tapAOutput, tapBOutput);
        }

        // Mix based on current gains
        float output = tapAOutput * tapAGain_ + tapBOutput * tapBGain_;

        // Update crossfade if in progress
        if (crossfading_) {
            // Advance crossfade position
            crossfadePosition_ += crossfadeIncrement_;

            // Calculate equal-power gains from position
            float fadeOut;
            float fadeIn;
            equalPowerGains(crossfadePosition_, fadeOut, fadeIn);

            if (activeIsTapA_) {
                // Fading from A (out) to B (in)
                tapAGain_ = fadeOut;
                tapBGain_ = fadeIn;

                if (crossfadePosition_ >= 1.0f) {
                    // Crossfade complete - B is now active
                    tapAGain_ = 0.0f;
                    tapBGain_ = 1.0f;
                    activeIsTapA_ = false;
                    crossfading_ = false;
                    crossfadePosition_ = 0.0f;

                    // Sync the inactive tap (A) to current target for next crossfade
                    tapADelaySamples_ = targetDelaySamples_;
                    refreshActiveTap();
                }
            } else {
                // Fading from B (out) to A (in)
                tapBGain_ = fadeOut;
                tapAGain_ = fadeIn;

                if (crossfadePosition_ >= 1.0f) {
                    // Crossfade complete - A is now active
                    tapBGain_ = 0.0f;
                    tapAGain_ = 1.0f;
                    activeIsTapA_ = true;
                    crossfading_ = false;
                    crossfadePosition_ = 0.0f;

                    // Sync the inactive tap (B) to current target for next crossfade
                    tapBDelaySamples_ = targetDelaySamples_;
                    refreshActiveTap();
                }
            }
        }

        return output;
    }

    /// @brief Process a single sample (write + read).
    /// @param input Input sample
    /// @return Delayed and crossfaded output
    [[nodiscard]] KRATE_DETAIL_FORCEINLINE float process(float input) noexcept {
        write(input);
        return read();
    }

    // =========================================================================
    // Query
    // =========================================================================

    /// @brief Check if a crossfade is currently in progress.
    [[nodiscard]] bool isCrossfading() const noexcept {
        return crossfading_;
    }

    /// @brief Get current effective delay in samples.
    /// @brief Shortest delay either tap reads at, or will once it reaches its target
    /// (above 44.1 kHz less the most an aligned read sits before its tap, T9.75)
    [[nodiscard]] float getShortestDelaySamples() const noexcept {
        const float shortest = std::min({tapADelaySamples_, tapBDelaySamples_, targetDelaySamples_});
        return readMatchOn_ ? std::max(shortest - readLeadBound_, 0.0f) : shortest;
    }

    [[nodiscard]] float getCurrentDelaySamples() const noexcept {
        // Weighted average based on tap gains
        return tapADelaySamples_ * tapAGain_ + tapBDelaySamples_ * tapBGain_;
    }

    /// @brief The crossfade threshold in samples at the prepared rate.
    [[nodiscard]] float getCrossfadeThresholdSamples() const noexcept {
        return thresholdSamples_;
    }

    /// @brief Get maximum delay in samples.
    [[nodiscard]] size_t maxDelaySamples() const noexcept {
        return delayLine_.maxDelaySamples();
    }

private:
    /// The non-buffer part of reset(): taps back on the target, no crossfade.
    void resetTaps() noexcept {
        tapADelaySamples_ = targetDelaySamples_;
        tapBDelaySamples_ = targetDelaySamples_;
        tapAGain_ = 1.0f;
        tapBGain_ = 0.0f;
        activeIsTapA_ = true;
        crossfading_ = false;
        crossfadePosition_ = 0.0f;
        refreshActiveTap();
        readMatchA_.reset();
        readMatchB_.reset();
    }

    /// The live tap's read through its section (above 44.1 kHz only, T9.8),
    /// read where the section lands it on the tap's delay (T9.75).
    [[nodiscard]] KRATE_DETAIL_FORCEINLINE float matchedLiveRead() noexcept {
        LinearReadMatch& match = activeIsTapA_ ? readMatchA_ : readMatchB_;
        const float readDelay = match.setAlignedDelaySamples(activeIsTapA_ ? tapADelaySamples_ : tapBDelaySamples_);
        if (readDelay != activeTapReadDelay_) {
            activeTap_ = delayLine_.makeLinearTap(readDelay);
            activeTapReadDelay_ = readDelay;
        }
        return match.process(delayLine_.readLinear(activeTap_));
    }

    /// Both taps' reads through their sections during a crossfade (above
    /// 44.1 kHz only, T9.8), each read where its section lands it on the
    /// tap's delay (T9.75), replacing the plain reads; the incoming tap's
    /// starts from silence. (read() keeps its plain reads ahead of this, the
    /// 44.1 kHz shape: rearranged, the 44.1 kHz crossfade moved by an ulp.)
    KRATE_DETAIL_FORCEINLINE void matchCrossfadeReads(float& tapAOutput, float& tapBOutput) noexcept {
        if (crossfadePosition_ == 0.0f) {
            (activeIsTapA_ ? readMatchB_ : readMatchA_).reset();
        }
        const float readA = readMatchA_.setAlignedDelaySamples(tapADelaySamples_);
        const float readB = readMatchB_.setAlignedDelaySamples(tapBDelaySamples_);
        tapAOutput = readMatchA_.process(delayLine_.readLinear(readA));
        tapBOutput = readMatchB_.process(delayLine_.readLinear(readB));
    }

    /// Re-derive activeTap_ from the live tap's position. Every write to
    /// activeIsTapA_, to the live tap's position, or to the buffer's maximum
    /// delay (prepare) is followed by a call.
    void refreshActiveTap() noexcept {
        activeTapReadDelay_ = activeIsTapA_ ? tapADelaySamples_ : tapBDelaySamples_;
        activeTap_ = delayLine_.makeLinearTap(activeTapReadDelay_);
    }

    DelayLine delayLine_;               ///< Underlying delay buffer
    DelayLine::LinearTap activeTap_{};  ///< The live tap's split, valid outside a crossfade

    // Tap positions (in samples)
    float tapADelaySamples_ = 0.0f;     ///< Tap A read position
    float tapBDelaySamples_ = 0.0f;     ///< Tap B read position
    float targetDelaySamples_ = 0.0f;   ///< Target delay position

    // Tap gains for crossfading
    float tapAGain_ = 1.0f;             ///< Tap A output gain [0, 1]
    float tapBGain_ = 0.0f;             ///< Tap B output gain [0, 1]

    // Crossfade state
    bool activeIsTapA_ = true;          ///< Which tap is currently primary
    bool crossfading_ = false;          ///< Crossfade in progress
    float crossfadePosition_ = 0.0f;    ///< Crossfade progress [0.0 = start, 1.0 = complete]
    float crossfadeIncrement_ = 0.01f;  ///< Per-sample position increment
    float crossfadeTimeMs_ = kDefaultCrossfadeTimeMs;
    float thresholdSamples_ = kCrossfadeThresholdSamplesAt44k1;  ///< thresholdSamplesFor(sampleRate_)

    double sampleRate_ = 44100.0;

    // The 44.1 kHz read response above 44.1 kHz (T9.8): one section per tap,
    // the table they share (owned only at a non-standard rate), and whether
    // there is one at all (false at and below 44.1 kHz).
    std::unique_ptr<LinearReadMatchTable> ownReadMatchTable_;
    LinearReadMatch readMatchA_;
    LinearReadMatch readMatchB_;
    bool readMatchOn_ = false;
    float activeTapReadDelay_ = 0.0f;  ///< The delay activeTap_ reads (the aligned read above 44.1 kHz, T9.75)
    float readLeadBound_ = 0.0f;  ///< the most an aligned read sits before its tap, samples (T9.75)
};

} // namespace Krate::DSP
