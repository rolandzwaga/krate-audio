// ==============================================================================
// Block-partition tests: Reverb (Dattorro plate)
// ==============================================================================
// Layer 4: DSP Effect Tests
// Block-rate audit T2.14 (BR-036; specs/block-rate-audit/tasks/T2.14.md).
// The plate reverb holds its smoothed parameters for 16-sample sub-blocks. The
// sub-blocks must lie on an absolute grid (a ControlClock, design 2.8) that
// survives every call, so a parameter ramp renders the same however the caller
// cuts the input into calls; only prepare() and reset() rewind the grid.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/effects/reverb.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::size_t kRvRampEventSample = 17011;    // absolute sample of the second setParams
constexpr std::size_t kRvFreezeEventSample = 20011;  // absolute sample of freeze on
constexpr double kRvBar = 1e-4;                       // x peak of the 512-sample reference render
constexpr double kRvRenderSeconds = 1.5;

/// A stereo source: pink noise bursts (150 ms on, 250 ms off), peak -12 dBFS,
/// L and R from different seeds.
struct RvStereoInput {
    std::vector<float> left;
    std::vector<float> right;
};

std::vector<float> rvPinkBursts(std::size_t n, double fs, std::uint32_t seed) {
    std::vector<float> out(n, 0.0f);
    std::uint32_t state = seed;
    double b0 = 0.0;
    double b1 = 0.0;
    double b2 = 0.0;
    const auto period = static_cast<std::size_t>(0.4 * fs);
    const auto onLength = static_cast<std::size_t>(0.15 * fs);
    double peak = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        const double white = static_cast<double>(state) / 2147483647.5 - 1.0;
        b0 = 0.99765 * b0 + white * 0.0990460;
        b1 = 0.96300 * b1 + white * 0.2965164;
        b2 = 0.57000 * b2 + white * 1.0526913;
        const double pink = b0 + b1 + b2 + white * 0.1848;
        const double gated = (i % period) < onLength ? pink : 0.0;
        out[i] = static_cast<float>(gated);
        peak = std::max(peak, std::abs(gated));
    }
    if (peak > 0.0) {
        const double scale = 0.25 / peak;  // -12 dBFS
        for (auto& x : out) x = static_cast<float>(static_cast<double>(x) * scale);
    }
    return out;
}

RvStereoInput rvMakeInput(double fs) {
    const auto n = static_cast<std::size_t>(kRvRenderSeconds * fs);
    return {rvPinkBursts(n, fs, 0x12345678u), rvPinkBursts(n, fs, 0x9E3779B9u)};
}

/// All parameters away from the values prepare() snaps to, so every smoother ramps at the start.
ReverbParams rvStartParams() {
    ReverbParams p;
    p.roomSize = 0.8f;
    p.damping = 0.3f;
    p.mix = 1.0f;
    p.width = 0.4f;
    p.preDelayMs = 40.0f;
    p.diffusion = 0.9f;
    p.modDepth = 0.6f;
    return p;
}

/// The second setParams of the ramp case.
ReverbParams rvRampParams() {
    ReverbParams p = rvStartParams();
    p.roomSize = 0.3f;
    p.mix = 0.4f;
    p.preDelayMs = 5.0f;
    p.damping = 0.8f;
    return p;
}

ReverbParams rvFreezeParams() {
    ReverbParams p = rvStartParams();
    p.freeze = true;
    return p;
}

Reverb rvMake(double fs) {
    Reverb r;
    r.prepare(fs);
    r.setParams(rvStartParams());
    return r;
}

/// Renders samples [offset, offset + n) of both channels and returns the channel
/// `channel` (0 = L, 1 = R) into `out`; the setParams event at absolute sample
/// `eventSample` is applied inside the call that holds it.
struct RvRender {
    const RvStereoInput* source = nullptr;
    std::size_t eventSample = 0;
    ReverbParams eventParams;
    int channel = 0;

    void operator()(Reverb& reverb, std::span<const float> /*mono*/, std::span<float> out, std::size_t offset,
                    std::size_t n) const {
        std::vector<float> l(source->left.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->left.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r(source->right.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->right.begin() + static_cast<std::ptrdiff_t>(offset + n));
        auto body = [&](std::size_t from, std::size_t len) {
            if (len > 0) reverb.processBlock(l.data() + from, r.data() + from, len);
        };
        if (offset <= eventSample && eventSample < offset + n) {
            const std::size_t before = eventSample - offset;
            body(0, before);
            reverb.setParams(eventParams);
            body(before, n - before);
        } else {
            body(0, n);
        }
        const auto& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

}  // namespace

TEST_CASE("Reverb_ParameterRampIsPartitionInvariant", "[effects][reverb][block-rate]") {
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        const auto source = rvMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return rvMake(fs); };
            const RvRender render{&source, kRvRampEventSample, rvRampParams(), channel};
            Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(source.left),
                                                        kRvBar);
        }
    }
}

TEST_CASE("Reverb_FreezeEngageIsPartitionInvariant", "[effects][reverb][block-rate]") {
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        const auto source = rvMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return rvMake(fs); };
            const RvRender render{&source, kRvFreezeEventSample, rvFreezeParams(), channel};
            Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(source.left),
                                                        kRvBar);
        }
    }
}

TEST_CASE("Reverb_ResetEqualsFresh", "[effects][reverb][block-rate]") {
    for (const double fs : {44100.0, 48000.0}) {
        const auto source = rvMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return rvMake(fs); };
            const RvRender render{&source, kRvRampEventSample, rvRampParams(), channel};
            // Use: 2 s in 100-sample calls (the 16-sample grid ends mid-way): ramps to
            // other settings, then back to the defaults prepare() snaps to, settled for
            // 1 s; then the factory's settings (smoothers at the defaults, targets the
            // factory's, as a fresh object) and reset().
            auto useThenReset = [fs, &source](Reverb& reverb) {
                ReverbParams other = rvRampParams();
                other.roomSize = 0.95f;
                other.width = 1.0f;
                other.diffusion = 0.2f;
                other.modDepth = 0.1f;
                reverb.setParams(other);
                const auto oneSecond = static_cast<std::size_t>(fs);
                std::vector<float> l(source.left.begin(),
                                     source.left.begin() + static_cast<std::ptrdiff_t>(oneSecond));
                std::vector<float> r(source.right.begin(),
                                     source.right.begin() + static_cast<std::ptrdiff_t>(oneSecond));
                for (int pass = 0; pass < 2; ++pass) {
                    if (pass == 1) reverb.setParams(ReverbParams{});
                    std::vector<float> pl = l;
                    std::vector<float> pr = r;
                    for (std::size_t at = 0; at < oneSecond; at += 100) {
                        reverb.processBlock(pl.data() + at, pr.data() + at,
                                            std::min<std::size_t>(100, oneSecond - at));
                    }
                }
                reverb.setParams(rvStartParams());
                reverb.reset();
            };
            Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, render,
                                                      std::span<const float>(source.left), kRvBar);
        }
    }
}

}} // namespace KRATE_UNITY_ID
