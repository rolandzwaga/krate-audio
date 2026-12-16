// ==============================================================================
// Unit Tests: StreamingResampler (Layer 1)
// ==============================================================================
// Block-rate audit T5.60 (specs/block-rate-audit/shared-design.md section 2.24):
// 44.1 kHz <-> 48 / 88.2 / 96 / 176.4 / 192 kHz. Output count within one sample
// of the exact ratio over 10 s, passband 20 Hz to 20 kHz within 0.1 dB, images
// and aliases at least 90 dB down, reported latency = measured latency,
// partition invariance, reset == fresh and no allocation in process().
//
// The allocation case relies on the operator new/delete replacements of
// reference_latency_pad_test.cpp (the single owner in dsp_primitives_tests) and
// checks that the counter is armed before it asserts zero.
// ==============================================================================

#include <krate/dsp/primitives/streaming_resampler.h>

#include <allocation_detector.h>
#include <dsp_partition_check.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr double kPiD = 3.141592653589793;

struct RatePair {
    double fsIn;
    double fsOut;
};

/// 44.1 kHz <-> every other bar-B2 rate.
std::vector<RatePair> referencePairs() {
    std::vector<RatePair> pairs;
    for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        pairs.push_back({44100.0, fs});
        pairs.push_back({fs, 44100.0});
    }
    return pairs;
}

std::vector<float> sine(double f, double fs, std::size_t n, double amplitude = 0.5) {
    std::vector<float> x(n);
    for (std::size_t i = 0; i < n; ++i)
        x[i] = static_cast<float>(amplitude * std::sin(2.0 * kPiD * f * static_cast<double>(i) / fs));
    return x;
}

/// A deterministic broadband test signal (xorshift noise plus two tones).
std::vector<float> testSignal(std::size_t n, double fs) {
    std::vector<float> x(n);
    std::uint32_t s = 0x9E3779B9u;
    for (std::size_t i = 0; i < n; ++i) {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        const double noise = static_cast<double>(s) / 4294967296.0 - 0.5;
        const double t = static_cast<double>(i) / fs;
        x[i] = static_cast<float>(0.3 * noise + 0.3 * std::sin(2.0 * kPiD * 997.0 * t) +
                                  0.2 * std::sin(2.0 * kPiD * 15013.0 * t));
    }
    return x;
}

/// Renders the whole input in calls of `block` samples.
std::vector<float> render(StreamingResampler& r, const std::vector<float>& in, std::size_t block) {
    std::vector<float> out;
    out.reserve(r.maxOutputSamples(in.size()) + 16);
    std::vector<float> scratch(r.maxOutputSamples(block));
    for (std::size_t off = 0; off < in.size(); off += block) {
        const std::size_t n = std::min(block, in.size() - off);
        const std::size_t k = r.process(in.data() + off, n, scratch.data(), scratch.size());
        out.insert(out.end(), scratch.begin(), scratch.begin() + static_cast<std::ptrdiff_t>(k));
    }
    return out;
}

struct ToneFit {
    double amplitude = 0.0;
    double phase = 0.0;        ///< y ~ amplitude sin(w k + phase), k the absolute output index
    double residualDb = 0.0;   ///< what the tone does not explain, re the tone, in dB
};

/// Least-squares fit of a sin + b cos at f over y[begin, end).
ToneFit fitTone(const std::vector<float>& y, double f, double fs, std::size_t begin, std::size_t end) {
    const double w = 2.0 * kPiD * f / fs;
    double ss = 0.0, sc = 0.0, cc = 0.0, ys = 0.0, yc = 0.0;
    for (std::size_t k = begin; k < end; ++k) {
        const double s = std::sin(w * static_cast<double>(k));
        const double c = std::cos(w * static_cast<double>(k));
        ss += s * s;
        sc += s * c;
        cc += c * c;
        ys += static_cast<double>(y[k]) * s;
        yc += static_cast<double>(y[k]) * c;
    }
    const double det = ss * cc - sc * sc;
    const double a = (ys * cc - yc * sc) / det;
    const double b = (yc * ss - ys * sc) / det;
    double residual = 0.0;
    double tone = 0.0;
    for (std::size_t k = begin; k < end; ++k) {
        const double fit = a * std::sin(w * static_cast<double>(k)) + b * std::cos(w * static_cast<double>(k));
        residual += (static_cast<double>(y[k]) - fit) * (static_cast<double>(y[k]) - fit);
        tone += fit * fit;
    }
    ToneFit t;
    t.amplitude = std::sqrt(a * a + b * b);
    t.phase = std::atan2(b, a);
    t.residualDb = 10.0 * std::log10(std::max(residual, 1e-300) / std::max(tone, 1e-300));
    return t;
}

/// The first output past the start transient (the kernel's full length).
std::size_t settledStart(const StreamingResampler& r) {
    return static_cast<std::size_t>(std::ceil(2.0 * r.latencySamples())) + 8;
}

/// The partition helper's object: the resampler and its output cursor. The
/// render writes the outputs of each call at the cursor, so the whole output
/// stream lands in output[0, size) whatever the cut (truncated at the input's length).
struct Cursored {
    StreamingResampler r;
    std::vector<float> scratch;
    std::size_t written = 0;
};

} // namespace

TEST_CASE("StreamingResampler_RatioIsExact", "[primitives][streaming_resampler]") {
    for (const auto& p : referencePairs()) {
        INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut);
        StreamingResampler r;
        r.prepare(p.fsIn, p.fsOut, 512);
        const auto total = static_cast<std::size_t>(10.0 * p.fsIn);
        const std::vector<float> in(512, 0.25f);
        std::vector<float> out(r.maxOutputSamples(512));
        std::size_t consumed = 0;
        std::size_t produced = 0;
        double worst = 0.0;
        while (consumed < total) {
            const std::size_t n = std::min<std::size_t>(512, total - consumed);
            produced += r.process(in.data(), n, out.data(), out.size());
            consumed += n;
            const double exact = static_cast<double>(consumed) * p.fsOut / p.fsIn;
            worst = std::max(worst, std::fabs(static_cast<double>(produced) - exact));
        }
        INFO("after " << consumed << " inputs: " << produced << " outputs, worst |count - exact| " << worst);
        CHECK(worst <= 1.0);
    }
}

TEST_CASE("StreamingResampler_PassbandFlatImagesRejected", "[primitives][streaming_resampler]") {
    // The reference pairs (exact phases) and one ratio each way whose reduced
    // denominator is too large for exact phases (interpolated rows).
    std::vector<RatePair> pairs = referencePairs();
    pairs.push_back({44100.0, 47999.0});
    pairs.push_back({47999.0, 44100.0});
    for (const auto& p : pairs) {
        for (const double f : {20.0, 100.0, 1000.0, 5000.0, 10000.0, 15000.0, 19000.0, 20000.0}) {
            StreamingResampler r;
            r.prepare(p.fsIn, p.fsOut, 512);
            const std::vector<float> in = sine(f, p.fsIn, static_cast<std::size_t>(0.3 * p.fsIn));
            const std::vector<float> out = render(r, in, 512);
            REQUIRE(out.size() > settledStart(r) + 1000);
            const ToneFit t = fitTone(out, f, p.fsOut, settledStart(r), out.size());
            const double gainDb = 20.0 * std::log10(t.amplitude / 0.5);
            INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut << ", " << f << " Hz: gain " << gainDb
                         << " dB, images and noise " << t.residualDb << " dB re the tone");
            CHECK(std::fabs(gainDb) <= 0.1);
            CHECK(t.residualDb <= -90.0);
        }
    }
}

TEST_CASE("StreamingResampler_AliasesRejected", "[primitives][streaming_resampler]") {
    // Down to 44.1 kHz: input above the stopband edge (24.1 kHz) would fold into
    // the 20 kHz passband. A 48 kHz input has no such content (its Nyquist is
    // 24 kHz), so the rates with room above 24.1 kHz are measured.
    for (const double fsIn : {88200.0, 96000.0, 176400.0, 192000.0}) {
        for (const double f : {24200.0, 30000.0, 40000.0, 0.45 * fsIn}) {
            StreamingResampler r;
            r.prepare(fsIn, 44100.0, 512);
            const std::vector<float> in = sine(f, fsIn, static_cast<std::size_t>(0.3 * fsIn));
            const std::vector<float> out = render(r, in, 512);
            const std::size_t begin = settledStart(r);
            REQUIRE(out.size() > begin + 1000);
            double power = 0.0;
            for (std::size_t k = begin; k < out.size(); ++k)
                power += static_cast<double>(out[k]) * static_cast<double>(out[k]);
            power /= static_cast<double>(out.size() - begin);
            const double inputPower = 0.5 * 0.5 / 2.0;
            const double levelDb = 10.0 * std::log10(std::max(power, 1e-300) / inputPower);
            INFO("fsIn " << fsIn << ", " << f << " Hz: output " << levelDb << " dB re the input tone");
            CHECK(levelDb <= -90.0);
        }
    }
}

TEST_CASE("StreamingResampler_LatencyMatchesMeasured", "[primitives][streaming_resampler]") {
    constexpr double kTone = 500.0;   // period 2 ms > twice the longest latency (0.84 ms)
    for (const auto& p : referencePairs()) {
        StreamingResampler r;
        r.prepare(p.fsIn, p.fsOut, 512);
        const std::vector<float> in = sine(kTone, p.fsIn, static_cast<std::size_t>(0.2 * p.fsIn));
        const std::vector<float> out = render(r, in, 512);
        const ToneFit t = fitTone(out, kTone, p.fsOut, settledStart(r), out.size());
        // y[k] = sin(2 pi f (k - L) / fsOut): phase = -2 pi f L / fsOut, |phase| < pi.
        const double measured = -t.phase * p.fsOut / (2.0 * kPiD * kTone);
        INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut << ": reported " << r.latencySamples()
                     << ", measured " << measured << " output samples");
        CHECK(std::fabs(measured - r.latencySamples()) <= 0.01);
    }
}

TEST_CASE("StreamingResampler_PartitionInvariant", "[primitives][streaming_resampler]") {
    for (const auto& p : referencePairs()) {
        INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut);
        const std::vector<float> input = testSignal(65536, p.fsIn);
        auto factory = [p] {
            Cursored o;
            o.r.prepare(p.fsIn, p.fsOut, 512);
            o.scratch.assign(o.r.maxOutputSamples(8192), 0.0f);
            return o;
        };
        auto renderCall = [](Cursored& o, std::span<const float> in, std::span<float> out, std::size_t offset,
                             std::size_t n) {
            const std::size_t k = o.r.process(in.data() + offset, n, o.scratch.data(), o.scratch.size());
            for (std::size_t i = 0; i < k; ++i, ++o.written)
                if (o.written < out.size())
                    out[o.written] = o.scratch[i];
        };
        // Bit-identical: the same arithmetic runs for every output whatever the cut.
        Krate::TestSupport::checkPartitionInvariant(factory, renderCall, std::span<const float>(input), 0.0);
    }
}

TEST_CASE("StreamingResampler_ResetEqualsFresh", "[primitives][streaming_resampler]") {
    for (const auto& p : referencePairs()) {
        INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut);
        const std::vector<float> input = testSignal(24000, p.fsIn);
        auto factory = [p] {
            Cursored o;
            o.r.prepare(p.fsIn, p.fsOut, 512);
            o.scratch.assign(o.r.maxOutputSamples(8192), 0.0f);
            return o;
        };
        auto useThenReset = [](Cursored& o) {
            const std::vector<float> used = testSignal(3000, 48000.0);
            (void)o.r.process(used.data(), 500, o.scratch.data(), o.scratch.size());
            (void)o.r.process(used.data() + 500, 2500, o.scratch.data(), o.scratch.size());
            o.r.reset();
        };
        auto renderCall = [](Cursored& o, std::span<const float> in, std::span<float> out, std::size_t offset,
                             std::size_t n) {
            const std::size_t k = o.r.process(in.data() + offset, n, o.scratch.data(), o.scratch.size());
            for (std::size_t i = 0; i < k; ++i, ++o.written)
                if (o.written < out.size())
                    out[o.written] = o.scratch[i];
        };
        Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, renderCall, std::span<const float>(input),
                                                  0.0);
    }
}

TEST_CASE("StreamingResampler_ProcessAllocatesNothing", "[primitives][streaming_resampler]") {
    StreamingResampler up;
    StreamingResampler down;
    StreamingResampler odd;
    up.prepare(44100.0, 192000.0, 512);
    down.prepare(192000.0, 44100.0, 512);
    odd.prepare(44100.0, 47999.0, 512);
    const std::vector<float> in = testSignal(20000, 44100.0);
    std::vector<float> out(up.maxOutputSamples(8192) + odd.maxOutputSamples(8192));

    TestHelpers::ThreadScopedAllocationScope scope;
    TestHelpers::allocateObservably();
    INFO("the detector must count in this image");
    REQUIRE(scope.getAllocationCount() > 0u);

    TestHelpers::ThreadScopedAllocationScope inner;   // restarts the counter at 0
    std::size_t produced = 0;
    for (StreamingResampler* r : {&up, &down, &odd}) {
        produced += r->process(nullptr, 0, out.data(), out.size());   // a zero-length call
        for (const std::size_t n : {std::size_t{1}, std::size_t{7}, std::size_t{512}, std::size_t{8192}})
            produced += r->process(in.data(), n, out.data(), out.size());
        r->reset();
        produced += r->process(in.data(), 333, out.data(), out.size());
    }
    CHECK(inner.getAllocationCount() == 0u);
    CHECK(produced > 0u);
}

TEST_CASE("StreamingResampler_ZeroLengthAndShortOutput", "[primitives][streaming_resampler]") {
    // A zero-length call writes nothing; outputs that do not fit maxOut stay
    // pending and arrive, in order, on the next call.
    StreamingResampler a;
    StreamingResampler b;
    a.prepare(44100.0, 96000.0, 512);
    b.prepare(44100.0, 96000.0, 512);
    const std::vector<float> in = testSignal(2048, 44100.0);
    std::vector<float> out(a.maxOutputSamples(2048));
    CHECK(a.process(in.data(), 0, out.data(), out.size()) == 0u);
    const std::vector<float> reference = render(b, in, 2048);

    std::vector<float> got;
    std::vector<float> small(100);
    for (std::size_t off = 0; off < in.size(); off += 256) {
        std::size_t k = a.process(in.data() + off, 256, small.data(), small.size());
        got.insert(got.end(), small.begin(), small.begin() + static_cast<std::ptrdiff_t>(k));
        while (k == small.size()) {   // drain what did not fit
            k = a.process(nullptr, 0, small.data(), small.size());
            got.insert(got.end(), small.begin(), small.begin() + static_cast<std::ptrdiff_t>(k));
        }
    }
    REQUIRE(got.size() == reference.size());
    CHECK(std::equal(got.begin(), got.end(), reference.begin()));
}

TEST_CASE("StreamingResampler_CpuPer192kSecond", "[.][performance][primitives][streaming_resampler]") {
    // Reports (no bar): wall time to resample one second of 192 kHz audio each way.
    for (const auto& p : {RatePair{44100.0, 192000.0}, RatePair{192000.0, 44100.0}}) {
        StreamingResampler r;
        r.prepare(p.fsIn, p.fsOut, 512);
        const std::vector<float> in = testSignal(static_cast<std::size_t>(10.0 * p.fsIn), p.fsIn);
        const auto t0 = std::chrono::steady_clock::now();
        const std::vector<float> out = render(r, in, 512);
        const auto t1 = std::chrono::steady_clock::now();
        const double seconds = std::chrono::duration<double>(t1 - t0).count() / 10.0;
        WARN("fsIn " << p.fsIn << " -> fsOut " << p.fsOut << ": " << r.tapsPerOutput() << " taps, "
                     << seconds * 1000.0 << " ms CPU per second of audio (" << out.size() << " outputs)");
        CHECK(!out.empty());
    }
}

TEST_CASE("StreamingResampler_InputSamplesForOutputs", "[primitives][streaming_resampler]") {
    // Block-rate T9.47: inputSamplesForOutputs(k) names the input sample that
    // completes the k-th next output: one input fewer leaves fewer than k
    // outputs, that many make at least k, at every rate pair and from any
    // position of the stream, however the input before it was cut.
    for (const auto& p : referencePairs()) {
        StreamingResampler r;
        r.prepare(p.fsIn, p.fsOut, 512);
        const std::vector<float> in = testSignal(static_cast<std::size_t>(0.5 * p.fsIn), p.fsIn);
        std::vector<float> out(r.maxOutputSamples(512));
        CHECK(r.inputSamplesForOutputs(0) == 0u);

        const std::array<std::size_t, 6> ks{1, 2, 7, 512, 1, 300};
        const std::array<std::size_t, 4> cuts{1, 37, 512, 129};
        std::size_t pos = 0;
        std::size_t step = 0;
        bool exact = true;
        bool neverZero = true;
        while (true) {
            const std::size_t k = ks[step % ks.size()];
            const std::size_t q = r.inputSamplesForOutputs(k);
            if (pos + q > in.size())
                break;
            neverZero = neverZero && q > 0;   // every complete output was written
            // q - 1 inputs, cut into calls, then the last one
            std::size_t produced = 0;
            std::size_t fed = 0;
            std::size_t c = step;
            while (fed + 1 < q) {
                const std::size_t n = std::min(cuts[c++ % cuts.size()], q - 1 - fed);
                produced += r.process(in.data() + pos + fed, n, out.data(), out.size());
                fed += n;
            }
            const bool shortBefore = produced < k;
            produced += r.process(in.data() + pos + fed, q - fed, out.data(), out.size());
            exact = exact && shortBefore && produced >= k;
            pos += q;
            ++step;
        }
        INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut << ": " << step << " queries over " << pos << " inputs");
        CHECK(step > 10u);
        CHECK(neverZero);
        CHECK(exact);
    }
}

// ==============================================================================
// Block-rate T9.64: the opt-in low-latency kernel (Latency::Low) for a 44.1 kHz
// island inside the host rate (Iterum Digital's era stage, T9.42). Bars: round
// trip host -> 44.1 kHz -> host below 0.9 ms at every host rate (the 1 ms
// minimum delay with -10 % modulation), passband 20 Hz to 18 kHz within 0.1 dB,
// images and aliases into it at least 90 dB down, reported latency = measured,
// partition invariance, reset == fresh, no allocation. The default kernel stays
// today's (T5.60) kernel.
// ==============================================================================

namespace {

constexpr auto kLow = StreamingResampler::Latency::Low;

/// Every pair a consumer prepares today: 44.1 kHz <-> the host rates (Shimmer,
/// Innexus) and 48 kHz -> the host rates (Membrum's click burst).
std::vector<RatePair> consumerPairs() {
    std::vector<RatePair> pairs = referencePairs();
    for (const double fs : {44100.0, 88200.0, 96000.0, 176400.0, 192000.0})
        pairs.push_back({48000.0, fs});
    return pairs;
}

/// Today's (T5.60) kernel, frozen here as the reference: a 105 dB Kaiser
/// windowed sinc, passband min(20 kHz, 0.4535 x the lower rate), H input samples
/// of half length, one unity-DC row per phase, evaluated in double. Returns H.
std::size_t referenceRender(double fsIn, double fsOut, const std::vector<float>& in, std::vector<double>& out) {
    const auto inMilli = static_cast<std::int64_t>(std::llround(fsIn * 1000.0));
    const auto outMilli = static_cast<std::int64_t>(std::llround(fsOut * 1000.0));
    const std::int64_t g = std::gcd(inMilli, outMilli);
    const std::int64_t num = inMilli / g;
    const std::int64_t den = outMilli / g;
    const double fsLow = std::min(fsIn, fsOut);
    const double fPass = std::min(20000.0, 0.4535 * fsLow);
    const double fStop = fsLow - fPass;
    const double cutoff = 0.5 * fsLow / fsIn;
    const double lengthLow = (105.0 - 7.95) / (2.285 * 2.0 * kPiD * (fStop - fPass) / fsLow);
    const auto half = std::max<std::size_t>(static_cast<std::size_t>(std::ceil(0.5 * lengthLow * fsIn / fsLow)), 1);
    const std::size_t taps = 2 * half;
    const double beta = 0.1102 * (105.0 - 8.7);
    const double i0Beta = static_cast<double>(Window::besselI0(static_cast<float>(beta)));
    std::vector<double> rows(static_cast<std::size_t>(den) * taps);
    for (std::int64_t p = 0; p < den; ++p) {
        double sum = 0.0;
        double* row = rows.data() + static_cast<std::size_t>(p) * taps;
        for (std::size_t j = 0; j < taps; ++j) {
            const double tau = static_cast<double>(j) - static_cast<double>(half - 1) -
                               static_cast<double>(p) / static_cast<double>(den);
            const double x = 2.0 * cutoff * tau;
            const double sinc = (x == 0.0) ? 1.0 : std::sin(kPiD * x) / (kPiD * x);
            const double u = tau / static_cast<double>(half);
            const double win = static_cast<double>(Window::besselI0(
                                   static_cast<float>(beta * std::sqrt(std::max(1.0 - u * u, 0.0))))) /
                               i0Beta;
            row[j] = 2.0 * cutoff * sinc * win;
            sum += row[j];
        }
        for (std::size_t j = 0; j < taps; ++j)
            row[j] /= sum;
    }
    // Output k sits at input position k num / den, latency H: its last tap reads
    // input floor(k num / den), the first 2H - 1 before it (zeros before the start).
    out.clear();
    for (std::int64_t k = 0;; ++k) {
        const std::int64_t q = (k * num) / den;
        if (std::cmp_greater_equal(q, in.size()))
            break;
        const double* row = rows.data() + static_cast<std::size_t>((k * num) % den) * taps;
        double y = 0.0;
        for (std::size_t j = 0; j < taps; ++j) {
            const std::int64_t i = q + static_cast<std::int64_t>(j) - static_cast<std::int64_t>(taps - 1);
            if (i >= 0)
                y += row[j] * static_cast<double>(in[static_cast<std::size_t>(i)]);
        }
        out.push_back(y);
    }
    return half;
}

/// Latency in output samples measured from a tone's phase (|latency| below half its period).
double measuredLatency(const std::vector<float>& out, double tone, double fsOut, std::size_t begin) {
    const ToneFit t = fitTone(out, tone, fsOut, begin, out.size());
    return -t.phase * fsOut / (2.0 * kPiD * tone);
}

} // namespace

TEST_CASE("StreamingResampler_DefaultModeKeepsTodaysKernel", "[primitives][streaming_resampler]") {
    // The default and Latency::Standard both run today's kernel: the same taps,
    // the same latency and today's output (within float accumulation, far below
    // what any change of the design moves).
    for (const auto& p : consumerPairs()) {
        const std::vector<float> in = testSignal(static_cast<std::size_t>(0.05 * p.fsIn), p.fsIn);
        std::vector<double> reference;
        const std::size_t half = referenceRender(p.fsIn, p.fsOut, in, reference);
        StreamingResampler byDefault;
        StreamingResampler standard;
        byDefault.prepare(p.fsIn, p.fsOut, 512);
        standard.prepare(p.fsIn, p.fsOut, 512, StreamingResampler::Latency::Standard);
        const std::vector<float> a = render(byDefault, in, 512);
        const std::vector<float> b = render(standard, in, 512);
        REQUIRE(a.size() == reference.size());
        REQUIRE(b.size() == reference.size());
        double worst = 0.0;
        for (std::size_t k = 0; k < a.size(); ++k)
            worst = std::max({worst, std::fabs(static_cast<double>(a[k]) - reference[k]),
                              std::fabs(static_cast<double>(b[k]) - reference[k])});
        INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut << ": H " << half << ", taps " << byDefault.tapsPerOutput()
                     << ", latency " << byDefault.latencySamples() << ", worst |output - today's kernel| " << worst);
        CHECK(byDefault.tapsPerOutput() == 2 * half);
        CHECK(standard.tapsPerOutput() == 2 * half);
        CHECK(std::fabs(byDefault.latencySamples() - static_cast<double>(half) * p.fsOut / p.fsIn) <= 1e-9);
        CHECK(std::fabs(standard.latencySamples() - byDefault.latencySamples()) <= 1e-12);
        CHECK(worst <= 1e-5);
    }
}

TEST_CASE("StreamingResampler_LowLatencyIslandRoundTripUnder0p9ms", "[primitives][streaming_resampler]") {
    // host -> 44.1 kHz -> host through two Latency::Low resamplers: the reported
    // round trip (down latency at 44.1 kHz plus up latency at the host rate) is
    // below 0.9 ms and equals the one measured from a tone through the cascade.
    constexpr double kTone = 250.0;   // period 4 ms: the phase reads any latency below 2 ms
    for (const double host : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        StreamingResampler down;
        StreamingResampler up;
        down.prepare(host, 44100.0, 512, kLow);
        up.prepare(44100.0, host, down.maxOutputSamples(512), kLow);
        const double reportedMs = 1000.0 * (down.latencySamples() / 44100.0 + up.latencySamples() / host);

        const std::vector<float> in = sine(kTone, host, static_cast<std::size_t>(0.2 * host));
        const std::vector<float> mid = render(down, in, 512);
        const std::vector<float> out = render(up, mid, 512);
        const double measuredMs =
            1000.0 * measuredLatency(out, kTone, host, 2 * settledStart(down) + 2 * settledStart(up)) / host;
        INFO("host " << host << ": down " << down.latencySamples() << " samples at 44.1 kHz (" << down.tapsPerOutput()
                     << " taps), up " << up.latencySamples() << " samples at the host rate (" << up.tapsPerOutput()
                     << " taps), round trip reported " << reportedMs << " ms, measured " << measuredMs << " ms");
        CHECK(reportedMs < 0.9);
        CHECK(std::fabs(measuredMs - reportedMs) * host / 1000.0 <= 0.02);
    }
}

TEST_CASE("StreamingResampler_LowLatencyLatencyMatchesMeasured", "[primitives][streaming_resampler]") {
    // Both kernels are symmetric (linear phase): the reported latency is the group delay.
    constexpr double kTone = 500.0;
    for (const auto& p : referencePairs()) {
        StreamingResampler r;
        r.prepare(p.fsIn, p.fsOut, 512, kLow);
        const std::vector<float> in = sine(kTone, p.fsIn, static_cast<std::size_t>(0.2 * p.fsIn));
        const std::vector<float> out = render(r, in, 512);
        const double measured = measuredLatency(out, kTone, p.fsOut, settledStart(r));
        INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut << ": reported " << r.latencySamples() << ", measured "
                     << measured << " output samples");
        CHECK(std::fabs(measured - r.latencySamples()) <= 0.01);
    }
}

TEST_CASE("StreamingResampler_LowLatencyPassbandFlatImagesRejected", "[primitives][streaming_resampler]") {
    for (const auto& p : referencePairs()) {
        for (const double f : {20.0, 100.0, 1000.0, 5000.0, 10000.0, 15000.0, 16000.0, 17000.0, 18000.0}) {
            StreamingResampler r;
            r.prepare(p.fsIn, p.fsOut, 512, kLow);
            const std::vector<float> in = sine(f, p.fsIn, static_cast<std::size_t>(0.3 * p.fsIn));
            const std::vector<float> out = render(r, in, 512);
            REQUIRE(out.size() > settledStart(r) + 1000);
            const ToneFit t = fitTone(out, f, p.fsOut, settledStart(r), out.size());
            const double gainDb = 20.0 * std::log10(t.amplitude / 0.5);
            INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut << ", " << f << " Hz: gain " << gainDb
                         << " dB, images and noise " << t.residualDb << " dB re the tone");
            CHECK(std::fabs(gainDb) <= 0.1);
            CHECK(t.residualDb <= -90.0);
        }
    }
}

TEST_CASE("StreamingResampler_LowLatencyAliasesRejected", "[primitives][streaming_resampler]") {
    // Down to 44.1 kHz: input from 44.1 - 18 = 26.1 kHz up folds into the 18 kHz passband.
    for (const double fsIn : {88200.0, 96000.0, 176400.0, 192000.0}) {
        for (const double f : {26200.0, 30000.0, 40000.0, 0.45 * fsIn}) {
            StreamingResampler r;
            r.prepare(fsIn, 44100.0, 512, kLow);
            const std::vector<float> in = sine(f, fsIn, static_cast<std::size_t>(0.3 * fsIn));
            const std::vector<float> out = render(r, in, 512);
            const std::size_t begin = settledStart(r);
            REQUIRE(out.size() > begin + 1000);
            double power = 0.0;
            for (std::size_t k = begin; k < out.size(); ++k)
                power += static_cast<double>(out[k]) * static_cast<double>(out[k]);
            power /= static_cast<double>(out.size() - begin);
            const double levelDb = 10.0 * std::log10(std::max(power, 1e-300) / (0.5 * 0.5 / 2.0));
            INFO("fsIn " << fsIn << ", " << f << " Hz: output " << levelDb << " dB re the input tone");
            CHECK(levelDb <= -90.0);
        }
    }
}

TEST_CASE("StreamingResampler_LowLatencyPartitionInvariantResetEqualsFresh", "[primitives][streaming_resampler]") {
    auto renderCall = [](Cursored& o, std::span<const float> in, std::span<float> out, std::size_t offset,
                         std::size_t n) {
        const std::size_t k = o.r.process(in.data() + offset, n, o.scratch.data(), o.scratch.size());
        for (std::size_t i = 0; i < k; ++i, ++o.written)
            if (o.written < out.size())
                out[o.written] = o.scratch[i];
    };
    for (const auto& p : referencePairs()) {
        INFO("fsIn " << p.fsIn << " -> fsOut " << p.fsOut);
        auto factory = [p] {
            Cursored o;
            o.r.prepare(p.fsIn, p.fsOut, 512, kLow);
            o.scratch.assign(o.r.maxOutputSamples(8192), 0.0f);
            return o;
        };
        const std::vector<float> input = testSignal(65536, p.fsIn);
        Krate::TestSupport::checkPartitionInvariant(factory, renderCall, std::span<const float>(input), 0.0);
        auto useThenReset = [](Cursored& o) {
            const std::vector<float> used = testSignal(3000, 48000.0);
            (void)o.r.process(used.data(), 500, o.scratch.data(), o.scratch.size());
            (void)o.r.process(used.data() + 500, 2500, o.scratch.data(), o.scratch.size());
            o.r.reset();
        };
        const std::vector<float> shortInput = testSignal(24000, p.fsIn);
        Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, renderCall,
                                                  std::span<const float>(shortInput), 0.0);
    }
}

TEST_CASE("StreamingResampler_LowLatencyProcessAllocatesNothing", "[primitives][streaming_resampler]") {
    StreamingResampler up;
    StreamingResampler down;
    up.prepare(44100.0, 192000.0, 512, kLow);
    down.prepare(192000.0, 44100.0, 512, kLow);
    const std::vector<float> in = testSignal(20000, 44100.0);
    std::vector<float> out(up.maxOutputSamples(8192));

    TestHelpers::ThreadScopedAllocationScope scope;
    TestHelpers::allocateObservably();
    INFO("the detector must count in this image");
    REQUIRE(scope.getAllocationCount() > 0u);

    TestHelpers::ThreadScopedAllocationScope inner;   // restarts the counter at 0
    std::size_t produced = 0;
    for (StreamingResampler* r : {&up, &down}) {
        produced += r->process(nullptr, 0, out.data(), out.size());
        for (const std::size_t n : {std::size_t{1}, std::size_t{7}, std::size_t{512}, std::size_t{8192}})
            produced += r->process(in.data(), n, out.data(), out.size());
        r->reset();
        produced += r->process(in.data(), 333, out.data(), out.size());
    }
    CHECK(inner.getAllocationCount() == 0u);
    CHECK(produced > 0u);
}

}} // namespace KRATE_UNITY_ID
