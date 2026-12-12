// ==============================================================================
// Layer 1: DSP Primitive - StreamingResampler
// ==============================================================================
// Arbitrary-ratio streaming resampler: a polyphase windowed-sinc (Kaiser)
// low-pass that runs a stage at another rate, e.g. a stage whose 44.1 kHz sound
// depends on aliasing or fold-back run at 44.1 kHz inside a 192 kHz plugin
// (block-rate audit, specs/block-rate-audit/shared-design.md section 2.24).
//
// Contract:
// - prepare(fsIn, fsOut, maxBlock) sizes every buffer; process() never
//   allocates, locks or throws.
// - The ratio is exact: the rates are reduced to num / den (in mHz) and the
//   read position advances by num / den input samples per output in integer
//   arithmetic, so after n inputs exactly ceil(n fsOut / fsIn) outputs exist
//   (within one sample of the exact ratio, never drifting).
// - Passband to min(20 kHz, 0.4535 x the lower rate), stopband from the lower
//   rate minus that edge, Kaiser designed for kStopbandDb: images (up) and
//   aliases into the passband (down) are at least 90 dB down.
// - Latency::Low (opt-in at prepare(), block-rate audit T9.64): passband to
//   min(18 kHz, 0.408 x the lower rate), 100 dB Kaiser, about half the kernel.
//   A 44.1 kHz island (host -> 44.1 kHz -> host) round trip is 0.80 ms at
//   every host rate 48..192 kHz (Standard: 1.67 ms); the 90 dB bar holds for
//   the 18 kHz passband. The default (Latency::Standard) is the kernel above.
// - A reduced denominator up to kMaxExactPhases gets one coefficient row per
//   phase (every 44.1 kHz <-> 48 / 88.2 / 96 / 176.4 / 192 kHz pair); any
//   other ratio interpolates linearly between kInterpolatedPhases rows.
// - Latency: H input samples (H = the kernel's half length), reported in
//   output samples by latencySamples() (H fsOut / fsIn, generally fractional).
// - An output is produced as soon as its input window is complete, so the
//   output stream does not depend on how the input is cut into calls.
// - process(in, n, out, maxOut) returns the outputs written. maxOut must be at
//   least maxOutputSamples(n); with less, the outputs not written stay pending
//   for the next call, and input that no longer fits the history is dropped.
//
// Cost per output sample: tapsPerOutput() multiply-adds (twice that on an
// interpolated ratio). 44.1 -> 192 kHz: 74 taps x 192000 outputs per second;
// 192 -> 44.1 kHz: 318 taps x 44100 outputs per second (about 14 M MAC per
// second of 192 kHz audio either way).
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept process, allocation in prepare() only)
// - Principle III: Modern C++ (RAII, value semantics, C++20)
// - Principle IX: Layer 1 (depends on Layer 0 db_utils.h and window_functions.h)
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/window_functions.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <numeric>
#include <utility>
#include <vector>

namespace Krate::DSP {

class StreamingResampler {
public:
    /// Kaiser design attenuation (the bar is 90 dB).
    static constexpr double kStopbandDb = 105.0;
    /// The passband edge at 44.1 kHz; min(this, 0.4535 x the lower rate) elsewhere.
    static constexpr double kPassbandEdgeHz = 20000.0;
    static constexpr std::size_t kMaxExactPhases = 1024;
    static constexpr std::size_t kInterpolatedPhases = 1024;
    static constexpr double kMinRateHz = 1000.0;
    static constexpr double kMaxRateHz = 1536000.0;

    /// Low-latency Kaiser design attenuation (the bar is 90 dB).
    static constexpr double kLowLatencyStopbandDb = 100.0;
    /// The low-latency passband edge at 44.1 kHz; that fraction of the lower rate below it.
    static constexpr double kLowLatencyPassbandEdgeHz = 18000.0;

    /// The kernel prepare() designs.
    enum class Latency : std::uint8_t {
        Standard,   ///< kStopbandDb, passband to kPassbandEdgeHz (the default)
        Low         ///< kLowLatencyStopbandDb, passband to kLowLatencyPassbandEdgeHz: about half the delay
    };

    /// Designs the kernel for fsIn -> fsOut and sizes the history for calls of
    /// up to maxBlock input samples (longer calls are cut internally); resets.
    void prepare(double fsIn, double fsOut, std::size_t maxBlock, Latency latency = Latency::Standard) {
        fsIn = clampRate(fsIn);
        fsOut = clampRate(fsOut);
        const auto inMilli = static_cast<std::int64_t>(std::llround(fsIn * 1000.0));
        const auto outMilli = static_cast<std::int64_t>(std::llround(fsOut * 1000.0));
        const std::int64_t g = std::gcd(inMilli, outMilli);
        num_ = inMilli / g;
        den_ = outMilli / g;
        maxBlock_ = std::max<std::size_t>(maxBlock, 1);

        const bool low = latency == Latency::Low;
        const double stopbandDb = low ? kLowLatencyStopbandDb : kStopbandDb;
        const double fsLow = std::min(fsIn, fsOut);
        const double fPass = low ? std::min(kLowLatencyPassbandEdgeHz, kLowLatencyPassbandEdgeHz / 44100.0 * fsLow)
                                 : std::min(kPassbandEdgeHz, 0.4535 * fsLow);
        const double fStop = fsLow - fPass;
        const double cutoff = 0.5 * fsLow / fsIn;   // cycles per input sample
        constexpr double kTwoPiD = 6.283185307179586;
        const double lengthLow = (stopbandDb - 7.95) / (2.285 * kTwoPiD * (fStop - fPass) / fsLow);
        const double halfIn = 0.5 * lengthLow * fsIn / fsLow;
        half_ = std::max<std::size_t>(static_cast<std::size_t>(std::ceil(halfIn)), 1);
        taps_ = 2 * half_;

        exact_ = std::cmp_less_equal(den_, kMaxExactPhases);
        phases_ = exact_ ? static_cast<std::size_t>(den_) : kInterpolatedPhases;
        const std::size_t rows = exact_ ? phases_ : phases_ + 1;
        table_.assign(rows * taps_, 0.0f);
        const double beta = 0.1102 * (stopbandDb - 8.7);
        const double i0Beta = static_cast<double>(Window::besselI0(static_cast<float>(beta)));
        const double radius = static_cast<double>(half_);
        constexpr double kPiD = std::numbers::pi;
        std::vector<double> row(taps_);
        for (std::size_t p = 0; p < rows; ++p) {
            const double frac = static_cast<double>(p) / static_cast<double>(phases_);
            double sum = 0.0;
            for (std::size_t j = 0; j < taps_; ++j) {
                // Tap j reads the sample at offset tau from the output's position.
                const double tau = static_cast<double>(j) - static_cast<double>(half_ - 1) - frac;
                const double x = 2.0 * cutoff * tau;
                const double sinc = (x == 0.0) ? 1.0 : std::sin(kPiD * x) / (kPiD * x);
                const double u = tau / radius;
                const double win = static_cast<double>(Window::besselI0(static_cast<float>(
                                       beta * std::sqrt(std::max(1.0 - u * u, 0.0))))) /
                                   i0Beta;
                row[j] = 2.0 * cutoff * sinc * win;
                sum += row[j];
            }
            // Unity DC gain on every phase.
            const double norm = (std::fabs(sum) > 1e-12) ? 1.0 / sum : 1.0;
            for (std::size_t j = 0; j < taps_; ++j)
                table_[p * taps_ + j] = static_cast<float>(row[j] * norm);
        }

        buffer_.assign(taps_ - 1 + maxBlock_, 0.0f);
        reset();
    }

    /// Back to the freshly prepared state: the history holds 2H - 1 zeros and
    /// the read position sits on the first input sample's arrival.
    void reset() noexcept {
        std::fill(buffer_.begin(), buffer_.end(), 0.0f);
        if (taps_ == 0) {
            count_ = 0;
            return;
        }
        count_ = taps_ - 1;
        rel_ = static_cast<std::int64_t>(half_) - 1;
        frac_ = 0;
    }

    /// Consumes n input samples, writes up to maxOut outputs, returns how many.
    [[nodiscard]] std::size_t process(const float* in, std::size_t n, float* out, std::size_t maxOut) noexcept {
        if (taps_ == 0)
            return 0;
        std::size_t produced = 0;
        std::size_t consumed = 0;
        for (;;) {
            produced += produce(out + produced, maxOut - produced);
            if (consumed >= n || in == nullptr)
                break;
            compact();
            const std::size_t space = buffer_.size() - count_;
            if (space == 0)
                break;   // out of contract: maxOut below maxOutputSamples(n)
            const std::size_t take = std::min(n - consumed, space);
            std::copy(in + consumed, in + consumed + take, buffer_.begin() + static_cast<std::ptrdiff_t>(count_));
            count_ += take;
            consumed += take;
        }
        return produced;
    }

    /// The most outputs n further inputs can complete: ceil(n fsOut / fsIn) + 1.
    [[nodiscard]] std::size_t maxOutputSamples(std::size_t n) const noexcept {
        if (taps_ == 0)
            return 0;
        const auto nn = static_cast<std::uint64_t>(n);
        const auto num = static_cast<std::uint64_t>(num_);
        const auto den = static_cast<std::uint64_t>(den_);
        return static_cast<std::size_t>((nn * den + num - 1) / num + 1);
    }

    /// The input samples still to pass to process() before k more outputs exist (0 for k = 0, and 0 when outputs
    /// that are complete but were not written yet already make k): a consumer that must act on the input sample
    /// that completes an output (a frame grid counted in output samples) cuts its input there. A function of the
    /// inputs consumed, never of how they were cut into calls.
    [[nodiscard]] std::size_t inputSamplesForOutputs(std::size_t k) const noexcept {
        if (taps_ == 0 || k == 0)
            return 0;
        // The k-th next output reads up to rel + floor((frac + (k - 1) num) / den) + H; it is complete once the
        // history holds one sample past that (produce()).
        const auto steps = (static_cast<std::uint64_t>(frac_) +
                            static_cast<std::uint64_t>(k - 1) * static_cast<std::uint64_t>(num_)) /
                           static_cast<std::uint64_t>(den_);
        const std::int64_t needed = rel_ + static_cast<std::int64_t>(steps) + static_cast<std::int64_t>(half_) + 1 -
                                    static_cast<std::int64_t>(count_);
        return needed > 0 ? static_cast<std::size_t>(needed) : 0;
    }

    /// Latency in output samples: H input samples x fsOut / fsIn. Both kernels are
    /// symmetric (linear phase), so this is the group delay at every frequency.
    [[nodiscard]] double latencySamples() const noexcept {
        if (taps_ == 0)
            return 0.0;
        return static_cast<double>(half_) * static_cast<double>(den_) / static_cast<double>(num_);
    }

    /// Multiply-adds per output sample (one coefficient row; two on an interpolated ratio).
    [[nodiscard]] std::size_t tapsPerOutput() const noexcept { return taps_; }

    [[nodiscard]] bool isPrepared() const noexcept { return taps_ != 0; }

private:
    [[nodiscard]] static double clampRate(double fs) noexcept {
        if (!detail::isFinite(fs))
            return 44100.0;
        return std::clamp(fs, kMinRateHz, kMaxRateHz);
    }

    [[nodiscard]] static float dot(const float* x, const float* c, std::size_t n) noexcept {
        float s0 = 0.0f;
        float s1 = 0.0f;
        float s2 = 0.0f;
        float s3 = 0.0f;
        std::size_t j = 0;
        for (; j + 4 <= n; j += 4) {
            s0 += x[j] * c[j];
            s1 += x[j + 1] * c[j + 1];
            s2 += x[j + 2] * c[j + 2];
            s3 += x[j + 3] * c[j + 3];
        }
        for (; j < n; ++j)
            s0 += x[j] * c[j];
        return (s0 + s1) + (s2 + s3);
    }

    /// Writes every output whose input window is complete, up to room.
    [[nodiscard]] std::size_t produce(float* out, std::size_t room) noexcept {
        std::size_t k = 0;
        const auto half = static_cast<std::int64_t>(half_);
        while (k < room && rel_ + half < static_cast<std::int64_t>(count_)) {
            const float* x = buffer_.data() + (rel_ - half + 1);
            if (exact_) {
                out[k] = dot(x, table_.data() + static_cast<std::size_t>(frac_) * taps_, taps_);
            } else {
                const double pos = static_cast<double>(frac_) * static_cast<double>(phases_) /
                                   static_cast<double>(den_);
                const auto p0 = std::min(static_cast<std::size_t>(pos), phases_ - 1);
                const auto a = static_cast<float>(pos - static_cast<double>(p0));
                const float y0 = dot(x, table_.data() + p0 * taps_, taps_);
                const float y1 = dot(x, table_.data() + (p0 + 1) * taps_, taps_);
                out[k] = y0 + a * (y1 - y0);
            }
            ++k;
            frac_ += num_;
            rel_ += frac_ / den_;
            frac_ %= den_;
        }
        return k;
    }

    /// Drops the history no pending output reads (everything before rel - H + 1).
    void compact() noexcept {
        const std::int64_t first = rel_ - static_cast<std::int64_t>(half_) + 1;
        const auto drop = static_cast<std::size_t>(std::clamp<std::int64_t>(first, 0, static_cast<std::int64_t>(count_)));
        if (drop == 0)
            return;
        std::copy(buffer_.begin() + static_cast<std::ptrdiff_t>(drop),
                  buffer_.begin() + static_cast<std::ptrdiff_t>(count_), buffer_.begin());
        count_ -= drop;
        rel_ -= static_cast<std::int64_t>(drop);
    }

    std::vector<float> table_;
    std::vector<float> buffer_;
    std::int64_t num_ = 1;
    std::int64_t den_ = 1;
    std::int64_t rel_ = 0;
    std::int64_t frac_ = 0;
    std::size_t half_ = 0;
    std::size_t taps_ = 0;
    std::size_t phases_ = 1;
    std::size_t count_ = 0;
    std::size_t maxBlock_ = 1;
    bool exact_ = true;
};

} // namespace Krate::DSP
