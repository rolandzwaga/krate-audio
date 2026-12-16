// ==============================================================================
// Reset tests: CharacterProcessor noise generators after reset()
// ==============================================================================
// Layer 3: DSP System Tests
// Block-rate audit T6.3 (BR-159; specs/block-rate-audit/tasks/T6.3.md, design 2.20).
// The tape hiss and the BBD clock noise come from NoiseGenerators. A delay resets its
// CharacterProcessor on every setActive / setupProcessing, so a processor that has
// rendered must render after reset() what one that has not renders: the noise may
// not continue from wherever the generators' sequences had got to.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/systems/character_processor.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr double kCprSampleRate = 44100.0;
constexpr std::size_t kCprMaxBlock = 512;
constexpr double kCprPi = 3.14159265358979323846;
constexpr float kCprNoiseLevelDb = -30.0f;  // audible against the -6 dBFS sine

/// 1 s of a 440 Hz sine at -6 dBFS.
std::vector<float> cprSine() {
    const auto n = static_cast<std::size_t>(kCprSampleRate);
    std::vector<float> out(n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = static_cast<float>(0.5 * std::sin(2.0 * kCprPi * 440.0 * static_cast<double>(i) / kCprSampleRate));
    }
    return out;
}

/// Renders `n` samples of the same input on both channels.
void cprProcess(CharacterProcessor& c, const float* in, float* left, float* right, std::size_t n) {
    std::copy(in, in + n, left);
    std::copy(in, in + n, right);
    c.processStereo(left, right, n);
}

/// Settled on `mode`, its noise at kCprNoiseLevelDb. The noise level smoothers fade a
/// prepared generator in over 5 ms and reset() does not repeat that fade, so the
/// object renders 0.1 s of silence (the fade is over) and is then reset: what this
/// checks is that reset() returns the noise sequences to one state.
CharacterProcessor cprMake(CharacterMode mode) {
    CharacterProcessor c;
    c.prepare(kCprSampleRate, kCprMaxBlock);
    c.setMode(mode);
    c.reset();
    c.setTapeHissLevel(kCprNoiseLevelDb);
    c.setBBDClockNoiseLevel(kCprNoiseLevelDb);
    std::vector<float> silence(4410, 0.0f);
    std::vector<float> l(silence.size());
    std::vector<float> r(silence.size());
    for (std::size_t at = 0; at < silence.size(); at += kCprMaxBlock) {
        const std::size_t n = std::min(kCprMaxBlock, silence.size() - at);
        cprProcess(c, silence.data() + at, l.data() + at, r.data() + at, n);
    }
    c.reset();
    return c;
}

/// Renders samples [offset, offset + n) on both channels, returns channel `channel`.
struct CprRender {
    int channel = 0;
    void operator()(CharacterProcessor& c, std::span<const float> input, std::span<float> output, std::size_t offset,
                    std::size_t n) const {
        std::vector<float> l(n);
        std::vector<float> r(n);
        cprProcess(c, input.data() + offset, l.data(), r.data(), n);
        const auto& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), output.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

/// 1 s of stereo render in 512-sample calls; returns the largest |L - R|.
float cprRenderMaxLrDifference(CharacterProcessor& c, const std::vector<float>& input) {
    std::vector<float> l(input.size());
    std::vector<float> r(input.size());
    for (std::size_t at = 0; at < input.size(); at += kCprMaxBlock) {
        const std::size_t n = std::min(kCprMaxBlock, input.size() - at);
        cprProcess(c, input.data() + at, l.data() + at, r.data() + at, n);
    }
    float worst = 0.0f;
    for (std::size_t i = 0; i < input.size(); ++i) worst = std::max(worst, std::abs(l[i] - r[i]));
    return worst;
}

}  // namespace

TEST_CASE("CharacterProcessor_ResetEqualsFresh", "[character_processor][reset][block-rate]") {
    const std::vector<float> input = cprSine();

    SECTION("a processor that rendered 1 s and was reset renders what a fresh one renders") {
        for (const CharacterMode mode : {CharacterMode::Tape, CharacterMode::BBD}) {
            for (const int channel : {0, 1}) {
                INFO((mode == CharacterMode::Tape ? "Tape" : "BBD") << (channel == 0 ? ", left" : ", right"));
                Krate::TestSupport::checkResetEqualsFresh(
                    [mode] { return cprMake(mode); },
                    [&input](CharacterProcessor& c) {
                        std::vector<float> l(input.size());
                        std::vector<float> r(input.size());
                        for (std::size_t at = 0; at < input.size(); at += kCprMaxBlock) {
                            const std::size_t n = std::min(kCprMaxBlock, input.size() - at);
                            cprProcess(c, input.data() + at, l.data() + at, r.data() + at, n);
                        }
                        c.reset();
                    },
                    CprRender{channel}, std::span<const float>(input));
            }
        }
    }

    SECTION("the BBD clock noise is the same on L and R before and after reset()") {
        CharacterProcessor c = cprMake(CharacterMode::BBD);
        REQUIRE(cprRenderMaxLrDifference(c, input) == 0.0f);
        c.reset();
        REQUIRE(cprRenderMaxLrDifference(c, input) == 0.0f);
    }
}

}} // namespace KRATE_UNITY_ID
