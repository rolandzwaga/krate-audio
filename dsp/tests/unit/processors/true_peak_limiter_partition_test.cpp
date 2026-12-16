// ==============================================================================
// Block-partition test: TruePeakLimiter as Membrum's main bus sets it
// ==============================================================================
// Layer 2: DSP Processor Tests
// Block-rate audit T3.13 (specs/block-rate-audit/tasks/T3.13.md, step 1 test 1).
// Membrum's post-voice stage moves from once per host block to once per slice,
// so the bus limiter is called at every event offset. Before that move the
// limiter must give the same output however its input is cut into calls: the
// 1 ms look-ahead, the interpolating true-peak detector at -1 dBTP, prepared at
// the plugin's constant cap of 8192 samples (design section 3 "Membrum" Risk).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/processors/true_peak_limiter.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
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

constexpr std::size_t kTplMaxBlock = 8192;  // Membrum's kVoicePoolMaxBlock
constexpr float kTplCeilingDb = -1.0f;

/// The limiter as Membrum::Processor::setupProcessing prepares it.
TruePeakLimiter tplMake(double sampleRate) {
    TruePeakLimiter lim;
    lim.setLookaheadSamples(static_cast<std::size_t>(std::llround(1.0e-3 * sampleRate)));
    lim.setInterpolatingDetector(true);
    lim.prepare(sampleRate, kTplMaxBlock);
    lim.setCeilingDb(kTplCeilingDb);
    return lim;
}

/// Dense decaying bursts (a struck tone plus noise, one every 37 ms, 20 ms
/// decay), the largest peaking 6 dB over the -1 dBTP ceiling. 1.5 s.
std::vector<float> tplBursts(double sampleRate) {
    const auto n = static_cast<std::size_t>(1.5 * sampleRate);
    const auto period = static_cast<std::size_t>(0.037 * sampleRate);
    std::vector<float> x(n, 0.0f);
    std::uint64_t s = 0x9E3779B97F4A7C15ull;
    constexpr double kTwoPi = 6.283185307179586;
    for (std::size_t i = 0; i < n; ++i) {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        const double noise = static_cast<double>(s >> 11) / 9007199254740992.0 * 2.0 - 1.0;
        const std::size_t k = i / period;
        const double t = static_cast<double>(i % period) / sampleRate;
        const double amp = 0.55 + 0.45 * static_cast<double>((k * 7) % 5) / 4.0;  // 0.55 .. 1.0 per burst
        const double env = std::exp(-t / 0.020);
        const double tone = std::sin(kTwoPi * (180.0 + 40.0 * static_cast<double>(k % 3)) * t);
        x[i] = static_cast<float>(amp * env * (0.7 * tone + 0.3 * noise));
    }
    // Scale the loudest sample to the ceiling + 6 dB.
    float peak = 0.0f;
    for (float v : x) peak = std::max(peak, std::abs(v));
    const float target = std::pow(10.0f, (kTplCeilingDb + 6.0f) / 20.0f);
    for (float& v : x) v *= target / peak;
    return x;
}

/// Renders [offset, offset + n): left = input, right = 0.6 x input (a panned
/// mix, so the stereo link matters); writes the channel `channel` of the output.
auto tplRender(int channel) {
    return [channel](TruePeakLimiter& lim, std::span<const float> in, std::span<float> out, std::size_t offset,
                     std::size_t n) {
        std::vector<float> l(in.begin() + static_cast<std::ptrdiff_t>(offset),
                             in.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r(l);
        for (float& v : r) v *= 0.6f;
        lim.processBlock(l.data(), r.data(), static_cast<int>(n));
        const std::vector<float>& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    };
}

}  // namespace

TEST_CASE("TruePeakLimiter_PartitionInvariant_MembrumConfig", "[processors][true-peak-limiter][partition]") {
    for (const double fs : std::array<double, 2>{44100.0, 48000.0}) {
        INFO("sample rate " << fs);
        const auto input = tplBursts(fs);

        // The input does drive the limiter: the reference render is pulled under the ceiling.
        {
            auto lim = tplMake(fs);
            std::vector<float> l(input), r(input);
            for (float& v : r) v *= 0.6f;
            for (std::size_t off = 0; off < l.size(); off += 512) {
                const auto n = std::min<std::size_t>(512, l.size() - off);
                lim.processBlock(l.data() + off, r.data() + off, static_cast<int>(n));
            }
            float inPeak = 0.0f;
            float outPeak = 0.0f;
            for (std::size_t i = 0; i < l.size(); ++i) {
                inPeak = std::max(inPeak, std::abs(input[i]));
                outPeak = std::max(outPeak, std::abs(l[i]));
            }
            INFO("input peak " << inPeak << ", output peak " << outPeak);
            REQUIRE(inPeak > 1.7f);                                   // +5 dBFS: 6 dB over the ceiling
            REQUIRE(outPeak <= std::pow(10.0f, kTplCeilingDb / 20.0f) + 1e-4f);
        }

        for (int channel = 0; channel < 2; ++channel) {
            INFO("channel " << channel);
            Krate::TestSupport::checkPartitionInvariant([fs] { return tplMake(fs); }, tplRender(channel),
                                                        std::span<const float>(input));
        }
    }
}

}} // namespace KRATE_UNITY_ID
