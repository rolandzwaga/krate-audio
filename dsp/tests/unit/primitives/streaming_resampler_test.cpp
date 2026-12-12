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
#include <span>
#include <vector>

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
