// ==============================================================================
// Reset tests: DigitalDelay after reset() / startIncrementalReset()
// ==============================================================================
// Layer 4: User Feature Tests
// Block-rate audit T6.4 (BR-161; specs/block-rate-audit/tasks/T6.4.md, design 2.20
// and 2.21). A re-activated DigitalDelay renders what a fresh one renders: its
// reset returns the wavefold model state (the four folders, the selected model and
// the model crossfade) and the smoothers prepare() snaps to construction, so the
// owner's first parameter set starts the same model crossfade and the same glides
// on both. Before, a used delay kept its model (no crossfade) and snapped its
// folders and smoothers to the values its setters last wrote, while a fresh one
// crossfaded from the Simple model and glided from the defaults.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/effects/digital_delay.h>

#include "dsp_partition_check.h"

#include <algorithm>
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

constexpr double kDdrSampleRate = 44100.0;
constexpr std::size_t kDdrMaxBlock = 8192;
constexpr float kDdrMaxDelayMs = 10000.0f;  // what Iterum's setupProcessing passes
constexpr double kDdrSeconds = 2.5;

/// 2.5 s: two 30 ms bursts of seeded noise (amplitude 0.5) at 0.1 s and 1.4 s, the
/// bursts of the plugin block-rate probe's input.
std::vector<float> ddrInput() {
    std::vector<float> in(static_cast<std::size_t>(kDdrSeconds * kDdrSampleRate), 0.0f);
    std::uint32_t state = 0x1234567u;
    for (const double at : {0.1, 1.4}) {
        const auto start = static_cast<std::size_t>(at * kDdrSampleRate);
        const auto length = static_cast<std::size_t>(0.03 * kDdrSampleRate);
        for (std::size_t i = start; i < start + length; ++i) {
            state = state * 1664525u + 1013904223u;
            in[i] = 0.5f * (static_cast<float>(state >> 8) / 8388608.0f - 1.0f);
        }
    }
    return in;
}

/// The delay and, for Ruinae's path, a snapParameters() owed after the next parameter push.
struct DdrHarness {
    DigitalDelay delay;
    bool snapPending = false;
};

/// Clears the started reset in Ruinae's budgeted steps.
void ddrFinishIncrementalReset(DigitalDelay& d) {
    for (;;) {
        std::size_t budget = 4096;
        if (d.continueIncrementalReset(budget)) break;
    }
}

/// Construct, prepare, reset: a fresh Iterum instance (prepared, then reset by setActive).
std::unique_ptr<DdrHarness> ddrMakeIterum() {
    auto h = std::make_unique<DdrHarness>();
    h->delay.prepare(kDdrSampleRate, kDdrMaxBlock, kDdrMaxDelayMs);
    h->delay.reset();
    return h;
}

/// Construct, prepare, incremental reset, then the snap Ruinae makes when the clear is done
/// (after its next parameter push).
std::unique_ptr<DdrHarness> ddrMakeRuinae() {
    auto h = std::make_unique<DdrHarness>();
    h->delay.prepare(kDdrSampleRate, kDdrMaxBlock, kDdrMaxDelayMs);
    h->delay.startIncrementalReset();
    ddrFinishIncrementalReset(h->delay);
    h->snapPending = true;
    return h;
}

/// The probe's Digital parameter set, in Iterum's per-block setter order, every one away
/// from its construction value (model Serge, symmetry 0.6: the folders put out a DC step).
void ddrApply(DigitalDelay& d) {
    d.setTime(237.0f);
    d.setFeedback(0.55f);
    d.setEra(DigitalEra::EightiesDigital);
    d.setAge(0.3f);
    d.setModulationDepth(0.3f);
    d.setModulationRate(2.3f);
    d.setMix(0.6f);
    d.setWidth(150.0f);
    d.setWavefoldAmount(15.0f);
    d.setWavefoldModel(WavefolderModel::Serge);
    d.setWavefoldSymmetry(0.6f);
}

/// Pushes the parameters (as the owner does per block), makes an owed snap, then renders
/// samples [offset, offset + n) of the mono input on both channels and writes channel
/// `channel` (0 = L, 1 = R) into `out`.
struct DdrRender {
    int channel = 0;

    void operator()(std::unique_ptr<DdrHarness>& h, std::span<const float> in, std::span<float> out,
                    std::size_t offset, std::size_t n) const {
        ddrApply(h->delay);
        if (h->snapPending) {
            h->delay.snapParameters();
            h->snapPending = false;
        }
        std::vector<float> l(in.begin() + static_cast<std::ptrdiff_t>(offset),
                             in.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r = l;
        const BlockContext ctx{.sampleRate = kDdrSampleRate, .tempoBPM = 120.0};
        h->delay.process(l.data(), r.data(), n, ctx);
        const auto& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

/// Renders 2.5 s of the input through the delay in 512-sample calls.
void ddrUse(std::unique_ptr<DdrHarness>& h, const std::vector<float>& input, int channel) {
    DdrRender use{channel};
    (void)Krate::TestSupport::partition_check_detail::renderInCalls(
        h, use, std::span<const float>(input), {Krate::TestSupport::kPartitionReferenceBlock});
}

}  // namespace

TEST_CASE("DigitalDelay_ResetEqualsFresh_Wavefold", "[digital_delay][reset][block-rate]") {
    const auto input = ddrInput();

    SECTION("reset() after use (Iterum's activation and mode switch)") {
        for (int channel = 0; channel < 2; ++channel) {
            INFO("channel " << (channel == 0 ? "L" : "R"));
            const auto useThenReset = [&](std::unique_ptr<DdrHarness>& h) {
                ddrUse(h, input, channel);
                h->delay.reset();
            };
            Krate::TestSupport::checkResetEqualsFresh(ddrMakeIterum, useThenReset, DdrRender{channel},
                                                      std::span<const float>(input));
        }
    }

    SECTION("startIncrementalReset() + snapParameters() after use (Ruinae's delay-type clear)") {
        for (int channel = 0; channel < 2; ++channel) {
            INFO("channel " << (channel == 0 ? "L" : "R"));
            const auto useThenReset = [&](std::unique_ptr<DdrHarness>& h) {
                ddrUse(h, input, channel);
                h->delay.startIncrementalReset();
                ddrFinishIncrementalReset(h->delay);
                h->snapPending = true;
            };
            Krate::TestSupport::checkResetEqualsFresh(ddrMakeRuinae, useThenReset, DdrRender{channel},
                                                      std::span<const float>(input));
        }
    }
}

}} // namespace KRATE_UNITY_ID
