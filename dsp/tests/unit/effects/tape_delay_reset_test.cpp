// ==============================================================================
// Reset tests: TapeDelay after prepare() / reset()
// ==============================================================================
// Layer 4: User Feature Tests
// Block-rate audit T6.21 (RULE-1210-TAPE-DELAY-MIX-GLIDE; specs/block-rate-audit/
// tasks/T6.21.md, design 2.20 and 2.21). A re-prepared or re-activated TapeDelay
// renders what a fresh one renders: prepare() and reset() return every member a
// setter writes (mix, feedback, motor, wear, saturation, age, splice, heads, and
// the CharacterProcessor's tape settings) to its construction value, so the
// owner's first parameter set glides from there on both. Before, a used delay
// snapped its mix and feedback smoothers to the values its setters last wrote
// and a fresh one glided from the defaults, which scaled the tape hiss differently.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/effects/tape_delay.h>

#include "dsp_partition_check.h"

#include <algorithm>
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

constexpr float kTdrMaxDelayMs = 2000.0f;  // what Iterum's setupProcessing passes

/// 2 s at fs: a 30 ms burst of seeded noise (amplitude 0.5) from 50 ms, then silence.
std::vector<float> tdrInput(double fs) {
    std::vector<float> in(static_cast<std::size_t>(2.0 * fs), 0.0f);
    const auto start = static_cast<std::size_t>(0.05 * fs);
    const auto length = static_cast<std::size_t>(0.03 * fs);
    std::uint32_t state = 0x1234567u;
    for (std::size_t i = start; i < start + length; ++i) {
        state = state * 1664525u + 1013904223u;
        in[i] = 0.5f * (static_cast<float>(state >> 8) / 8388608.0f - 1.0f);
    }
    return in;
}

/// Construct, prepare, reset: the host order Iterum uses.
std::unique_ptr<TapeDelay> tdrMake(double fs, std::size_t maxBlock) {
    auto d = std::make_unique<TapeDelay>();
    d->prepare(fs, maxBlock, kTdrMaxDelayMs);
    (*d).reset();
    return d;
}

/// Iterum's Tape setters, in its order, every one away from its construction value
/// (mix 0.5 and feedback 0.5 are the defaults: the glides from them must show).
void tdrApply(TapeDelay& d) {
    d.setMotorSpeed(300.0f);
    d.setMotorInertia(250.0f);
    d.setWear(0.4f);
    d.setSaturation(0.6f);
    d.setAge(0.3f);
    d.setSpliceEnabled(true);
    d.setSpliceIntensity(0.4f);
    d.setFeedback(0.6f);
    d.setMix(0.8f);
    d.setHeadEnabled(0, true);
    d.setHeadEnabled(1, true);
    d.setHeadEnabled(2, false);
    d.setHeadLevel(0, -3.0f);
    d.setHeadLevel(1, -6.0f);
    d.setHeadLevel(2, 0.0f);
    d.setHeadPan(0, -50.0f);
    d.setHeadPan(1, 50.0f);
    d.setHeadPan(2, 0.0f);
}

/// Sets the parameters (as Iterum does once per cell), then renders samples
/// [offset, offset + n) of the mono input on both channels in process() calls of
/// at most maxBlock samples, and writes channel `channel` (0 = L, 1 = R) into `out`.
struct TdrRender {
    std::size_t maxBlock = 512;
    int channel = 0;

    void operator()(std::unique_ptr<TapeDelay>& d, std::span<const float> in, std::span<float> out,
                    std::size_t offset, std::size_t n) const {
        tdrApply(*d);
        std::vector<float> l(in.begin() + static_cast<std::ptrdiff_t>(offset),
                             in.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r = l;
        for (std::size_t at = 0; at < n; at += maxBlock) {
            d->process(l.data() + at, r.data() + at, std::min(maxBlock, n - at));
        }
        const auto& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

/// A delay used for 1.5 s at useFs / useBlock, then (re-)prepared at fs / block when
/// `reprepare`, and reset, against a fresh delay prepared at fs / block.
void tdrCheck(double useFs, std::size_t useBlock, double fs, std::size_t block, bool reprepare) {
    const auto input = tdrInput(fs);
    const auto useInput = tdrInput(useFs);
    for (int channel = 0; channel < 2; ++channel) {
        INFO("channel " << (channel == 0 ? "L" : "R"));
        const auto factory = [fs, block] { return tdrMake(fs, block); };
        const auto useThenReset = [&](std::unique_ptr<TapeDelay>& d) {
            if (reprepare) {
                d->prepare(useFs, useBlock, kTdrMaxDelayMs);
                (*d).reset();
            }
            TdrRender use{useBlock, channel};
            const std::span<const float> used(useInput.data(), static_cast<std::size_t>(1.5 * useFs));
            (void)Krate::TestSupport::partition_check_detail::renderInCalls(
                d, use, used, {Krate::TestSupport::kPartitionReferenceBlock});
            if (reprepare) {
                d->prepare(fs, block, kTdrMaxDelayMs);
            }
            (*d).reset();
        };
        Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, TdrRender{block, channel},
                                                  std::span<const float>(input));
    }
}

}  // namespace

TEST_CASE("TapeDelay: prepare and reset after use render like a fresh delay (RULE-1210)",
          "[effects][tape-delay][reconfigure][reset][block-rate]") {
    SECTION("re-activation: reset() after use at 44.1 kHz / 512") {
        tdrCheck(44100.0, 512, 44100.0, 512, false);
    }
    SECTION("re-activation: reset() after use at 96 kHz / 64") {
        tdrCheck(96000.0, 64, 96000.0, 64, false);
    }
    SECTION("re-configuration: 44.1 kHz / 512 -> 96 kHz / 64") {
        tdrCheck(44100.0, 512, 96000.0, 64, true);
    }
    SECTION("re-configuration: 96 kHz / 64 -> 44.1 kHz / 512") {
        tdrCheck(96000.0, 64, 44100.0, 512, true);
    }
}

}} // namespace KRATE_UNITY_ID
