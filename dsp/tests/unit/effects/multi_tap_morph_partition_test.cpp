// ==============================================================================
// Block-partition tests: MultiTapDelay pattern morph
// ==============================================================================
// Layer 4: DSP Effect Tests
// Block-rate audit T2.16 (BR-007; specs/block-rate-audit/tasks/T2.16.md).
// A pattern morph used to be advanced through the whole host block at the
// block's start and held as the tap target for that block, so the taps moved
// in steps of the host's block size. The morph now advances once per reference
// cell (ControlClock::referenceTime(512, fs), design 2.9): the render does not
// depend on how the caller cuts its calls, and the morph takes the same time
// in ms at every rate.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/effects/multi_tap_delay.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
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

constexpr std::size_t kMtpSecondMorphSample = 61011;  // absolute sample of the second morph request
constexpr double kMtpBar = 1e-4;                       // x peak of the 512-sample reference render
constexpr double kMtpRenderSeconds = 3.0;
constexpr double kMtpTempoBpm = 120.0;

/// Stereo pink noise (Paul Kellet's economy filter over xorshift white noise),
/// each channel scaled to a -12 dBFS peak, kMtpRenderSeconds long.
struct MtpStereoInput {
    std::vector<float> left;
    std::vector<float> right;
};

std::vector<float> mtpPinkNoise(std::size_t n, std::uint64_t seed) {
    std::vector<float> out(n, 0.0f);
    std::uint64_t rng = seed;
    double b0 = 0.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double peak = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        const double white = static_cast<double>(rng >> 11) * (2.0 / 9007199254740992.0) - 1.0;
        b0 = 0.99765 * b0 + white * 0.0990460;
        b1 = 0.96300 * b1 + white * 0.2965164;
        b2 = 0.57000 * b2 + white * 1.0526913;
        const double pink = b0 + b1 + b2 + white * 0.1848;
        out[i] = static_cast<float>(pink);
        peak = std::max(peak, std::abs(pink));
    }
    const double scale = (peak > 0.0) ? std::pow(10.0, -12.0 / 20.0) / peak : 0.0;
    for (auto& x : out) x = static_cast<float>(static_cast<double>(x) * scale);
    return out;
}

MtpStereoInput mtpMakeInput(double fs) {
    const auto n = static_cast<std::size_t>(kMtpRenderSeconds * fs);
    return {mtpPinkNoise(n, 0x9E3779B97F4A7C15ull), mtpPinkNoise(n, 0xD1B54A32D192ED03ull)};
}

/// 4 taps of a rhythmic pattern, feedback 0.4, mix 0.6. With `customTarget`,
/// the Custom pattern's ratios, levels and length are stored first (the morph
/// target of MorphIntoCustom).
std::unique_ptr<MultiTapDelay> mtpMake(double fs, bool customTarget) {
    auto d = std::make_unique<MultiTapDelay>();
    d->prepare(fs, 8192, 5000.0f);
    d->setTempo(static_cast<float>(kMtpTempoBpm));
    d->loadTimingPattern(TimingPattern::QuarterNote, 4);
    d->setFeedbackAmount(0.4f);
    d->setDryWetMix(60.0f);
    if (customTarget) {
        constexpr std::array<float, 4> ratios{0.1f, 0.3f, 0.55f, 0.8f};
        constexpr std::array<float, 4> levels{1.0f, 0.8f, 0.6f, 0.4f};
        for (std::size_t i = 0; i < 4; ++i) {
            d->setCustomTimeRatio(i, ratios[i]);
            d->setCustomLevelRatio(i, levels[i]);
        }
        d->setCustomLength(CustomLength::N1);
    }
    d->snapParameters();
    return d;
}

/// One morph request at an absolute sample.
struct MtpMorphEvent {
    std::size_t sample = 0;
    TimingPattern pattern = TimingPattern::QuarterNote;
    float morphTimeMs = 500.0f;
};

/// Renders samples [offset, offset + n) of both channels and returns the channel
/// `channel` (0 = L, 1 = R) into `out`; each morph request is made inside the
/// call that holds its sample, between the samples before and after it.
struct MtpRender {
    const MtpStereoInput* source = nullptr;
    double fs = 44100.0;
    int channel = 0;
    std::vector<MtpMorphEvent> morphs;

    void operator()(std::unique_ptr<MultiTapDelay>& d, std::span<const float> /*mono*/, std::span<float> out,
                    std::size_t offset, std::size_t n) const {
        const BlockContext ctx{.sampleRate = fs, .tempoBPM = kMtpTempoBpm, .isPlaying = true};
        std::vector<float> l(source->left.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->left.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r(source->right.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->right.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::size_t done = 0;
        for (const auto& m : morphs) {
            if (m.sample < offset || m.sample >= offset + n) continue;
            const std::size_t at = m.sample - offset;
            if (at > done) {
                d->process(l.data() + done, r.data() + done, at - done, ctx);
                done = at;
            }
            d->morphToPattern(m.pattern, m.morphTimeMs);
        }
        if (n > done) d->process(l.data() + done, r.data() + done, n - done, ctx);
        const auto& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

const std::vector<MtpMorphEvent> kMtpTwoMorphs{
    {0, TimingPattern::DottedEighth, 500.0f},
    {kMtpSecondMorphSample, TimingPattern::TripletQuarter, 2000.0f},
};

const std::vector<MtpMorphEvent> kMtpMorphToCustom{
    {0, TimingPattern::Custom, 500.0f},
};

/// Samples from the morph request to the first sample after which isMorphing()
/// reads false, rendered in 1-sample calls of silence.
std::size_t mtpMorphDurationSamples(double fs, float morphTimeMs) {
    auto d = mtpMake(fs, false);
    const BlockContext ctx{.sampleRate = fs, .tempoBPM = kMtpTempoBpm, .isPlaying = true};
    d->morphToPattern(TimingPattern::DottedEighth, morphTimeMs);
    const auto limit = static_cast<std::size_t>(5.0 * fs);
    float l = 0.0f;
    float r = 0.0f;
    std::size_t samples = 0;
    while (d->isMorphing() && samples < limit) {
        l = 0.0f;
        r = 0.0f;
        d->process(&l, &r, 1, ctx);
        ++samples;
    }
    return samples;
}

}  // namespace

TEST_CASE("MultiTapDelay_PatternMorphIsPartitionInvariant", "[effects][multitap][block-rate]") {
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        const auto source = mtpMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return mtpMake(fs, false); };
            const MtpRender render{&source, fs, channel, kMtpTwoMorphs};
            Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(source.left),
                                                        kMtpBar);
        }
    }
}

TEST_CASE("MultiTapDelay_MorphIntoCustomIsPartitionInvariant", "[effects][multitap][block-rate]") {
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        const auto source = mtpMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return mtpMake(fs, true); };
            const MtpRender render{&source, fs, channel, kMtpMorphToCustom};
            Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(source.left),
                                                        kMtpBar);
        }
    }
}

TEST_CASE("MultiTapDelay_MorphDurationIsRateIndependent", "[effects][multitap][block-rate]") {
    for (const float morphTimeMs : {50.0f, 500.0f, 2000.0f}) {
        const double refMs = 1000.0 * static_cast<double>(mtpMorphDurationSamples(44100.0, morphTimeMs)) / 44100.0;
        const double tolMs = std::max(0.02 * refMs, 1.0);
        for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
            const double ms = 1000.0 * static_cast<double>(mtpMorphDurationSamples(fs, morphTimeMs)) / fs;
            INFO("morph " << morphTimeMs << " ms, fs " << fs << ": " << ms << " ms vs " << refMs
                          << " ms at 44.1 kHz (tolerance " << tolMs << " ms)");
            CHECK(refMs < 5000.0);
            CHECK(std::abs(ms - refMs) <= tolMs);
        }
    }
}

TEST_CASE("MultiTapDelay_ResetEqualsFresh", "[effects][multitap][block-rate]") {
    for (const double fs : {44100.0, 48000.0}) {
        const auto source = mtpMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return mtpMake(fs, false); };
            const MtpRender render{&source, fs, channel, kMtpTwoMorphs};
            // Use: 2 s in 100-sample calls with a 2000 ms morph running (the
            // reference cell ends mid-way), then the factory's pattern back and reset().
            auto useThenReset = [fs, &source](std::unique_ptr<MultiTapDelay>& d) {
                const BlockContext ctx{.sampleRate = fs, .tempoBPM = kMtpTempoBpm, .isPlaying = true};
                d->morphToPattern(TimingPattern::WholeNote, 2000.0f);
                std::vector<float> l = source.left;
                std::vector<float> r = source.right;
                const auto twoSeconds = static_cast<std::size_t>(2.0 * fs);
                for (std::size_t at = 0; at < twoSeconds; at += 100) {
                    d->process(l.data() + at, r.data() + at, std::min<std::size_t>(100, twoSeconds - at), ctx);
                }
                d->loadTimingPattern(TimingPattern::QuarterNote, 4);
                MultiTapDelay& delay = *d;
                delay.reset();
            };
            Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, render,
                                                      std::span<const float>(source.left), kMtpBar);
        }
    }
}

}} // namespace KRATE_UNITY_ID
