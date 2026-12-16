// ==============================================================================
// Block-partition tests: ShimmerDelay
// ==============================================================================
// Layer 4: DSP Effect Tests
// Block-rate audit T2.12 (BR-006, BR-123; specs/block-rate-audit/tasks/T2.12.md).
// The shimmer pitch must move in absolute time: the pitch smoother is advanced
// once per reference cell (ControlClock::referenceTime(512, fs), design 2.9)
// and the shifters run on their own absolute 64-sample grid (design 2.8), so
// the render does not depend on the caller's call lengths or on the prepared
// maximum block size.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/effects/shimmer_delay.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::size_t kShEventSample = 30011;  // absolute sample of the +12 -> +7 st change
constexpr double kShBar = 1e-4;                 // x peak of the 512-sample reference render
constexpr double kShRenderSeconds = 1.2;
constexpr double kShBurstSeconds = 0.25;

/// A stereo source: a two-tone burst (L 220 + 1320 Hz, R 330 + 990 Hz, peak
/// -12 dBFS) for kShBurstSeconds, then silence, kShRenderSeconds long.
struct ShStereoInput {
    std::vector<float> left;
    std::vector<float> right;
};

ShStereoInput shMakeInput(double fs) {
    const auto n = static_cast<std::size_t>(kShRenderSeconds * fs);
    const auto burst = static_cast<std::size_t>(kShBurstSeconds * fs);
    ShStereoInput in{std::vector<float>(n, 0.0f), std::vector<float>(n, 0.0f)};
    constexpr double kTwoPi = 6.283185307179586;
    for (std::size_t i = 0; i < burst; ++i) {
        const double t = static_cast<double>(i) / fs;
        in.left[i] = static_cast<float>(0.125 * std::sin(kTwoPi * 220.0 * t) + 0.125 * std::sin(kTwoPi * 1320.0 * t));
        in.right[i] = static_cast<float>(0.125 * std::sin(kTwoPi * 330.0 * t) + 0.125 * std::sin(kTwoPi * 990.0 * t));
    }
    return in;
}

/// ShimmerDelay is non-movable: the partition helper's objects are owned through a unique_ptr.
std::unique_ptr<ShimmerDelay> shMake(double fs, std::size_t maxBlock) {
    auto d = std::make_unique<ShimmerDelay>();
    d->prepare(fs, maxBlock, 5000.0f);
    d->setDelayTimeMs(300.0f);
    d->setFeedbackAmount(0.6f);
    d->setShimmerMix(100.0f);
    d->setDryWetMix(100.0f);
    d->setPitchSemitones(12.0f);  // after prepare
    d->snapParameters();
    return d;
}

/// Renders samples [offset, offset + n) of both channels and returns the channel
/// `channel` (0 = L, 1 = R) into `out`; the absolute-time Pitch change at
/// kShEventSample is applied inside the call that holds it.
struct ShRender {
    const ShStereoInput* source = nullptr;
    double fs = 44100.0;
    int channel = 0;

    void operator()(std::unique_ptr<ShimmerDelay>& d, std::span<const float> /*mono*/, std::span<float> out,
                    std::size_t offset, std::size_t n) const {
        const BlockContext ctx{.sampleRate = fs, .tempoBPM = 120.0};
        std::vector<float> l(source->left.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->left.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r(source->right.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->right.begin() + static_cast<std::ptrdiff_t>(offset + n));
        auto body = [&](std::size_t from, std::size_t len) {
            if (len > 0) d->process(l.data() + from, r.data() + from, len, ctx);
        };
        if (offset <= kShEventSample && kShEventSample < offset + n) {
            const std::size_t before = kShEventSample - offset;
            body(0, before);
            d->setPitchSemitones(7.0f);
            body(before, n - before);
        } else {
            body(0, n);
        }
        const auto& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

}  // namespace

TEST_CASE("ShimmerDelay_PitchGlideIsPartitionInvariant", "[effects][shimmer][block-rate]") {
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        const auto source = shMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return shMake(fs, 8192); };
            const ShRender render{&source, fs, channel};
            Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(source.left),
                                                        kShBar);
        }
    }
}

TEST_CASE("ShimmerDelay_RenderDoesNotDependOnPreparedMaximum", "[effects][shimmer][block-rate]") {
    constexpr double fs = 44100.0;
    const auto source = shMakeInput(fs);
    for (int channel = 0; channel < 2; ++channel) {
        INFO("channel " << (channel == 0 ? "L" : "R"));
        ShRender render{&source, fs, channel};
        auto max512 = shMake(fs, 512);
        auto max8192 = shMake(fs, 8192);
        const std::vector<std::size_t> calls{Krate::TestSupport::kPartitionReferenceBlock};
        const auto a = Krate::TestSupport::partition_check_detail::renderInCalls(
            max512, render, std::span<const float>(source.left), calls);
        const auto b = Krate::TestSupport::partition_check_detail::renderInCalls(
            max8192, render, std::span<const float>(source.left), calls);
        Krate::TestSupport::partition_check_detail::requireAllWithin(
            {Krate::TestSupport::partition_check_detail::compare("max>actual", a, b, kShBar)});
    }
}

TEST_CASE("ShimmerDelay_ResetEqualsFresh", "[effects][shimmer][block-rate]") {
    for (const double fs : {44100.0, 48000.0}) {
        const auto source = shMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return shMake(fs, 8192); };
            const ShRender render{&source, fs, channel};
            // Use: 1 s with a pitch glide to +5 st in 100-sample calls (the cell and
            // the shifters' grid end mid-way), then the factory's Pitch back and reset().
            auto useThenReset = [fs, &source](std::unique_ptr<ShimmerDelay>& d) {
                const BlockContext ctx{.sampleRate = fs, .tempoBPM = 120.0};
                d->setPitchSemitones(5.0f);
                std::vector<float> l = source.left;
                std::vector<float> r = source.right;
                const auto oneSecond = static_cast<std::size_t>(fs);
                for (std::size_t at = 0; at < oneSecond; at += 100) {
                    d->process(l.data() + at, r.data() + at, std::min<std::size_t>(100, oneSecond - at), ctx);
                }
                d->setPitchSemitones(12.0f);
                ShimmerDelay& delay = *d;
                delay.reset();
                // reset() returns every setting to its construction value: the factory's settings again
                delay.setDelayTimeMs(300.0f);
                delay.setFeedbackAmount(0.6f);
                delay.setShimmerMix(100.0f);
                delay.setDryWetMix(100.0f);
                delay.setPitchSemitones(12.0f);
                delay.snapParameters();
            };
            Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, render,
                                                      std::span<const float>(source.left), kShBar);
        }
    }
}

}} // namespace KRATE_UNITY_ID
