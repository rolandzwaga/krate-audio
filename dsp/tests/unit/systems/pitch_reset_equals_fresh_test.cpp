// ==============================================================================
// Reset-equals-fresh tests: HarmonicCloud and ContinuousBody run state
// ==============================================================================
// Layer 3: DSP System Tests
// Block-rate audit T5.62 (BR-243, BR-213; specs/block-rate-audit/tasks/T5.62.md,
// design section 2.20 "Construction-state reset rule"). prepare() and reset()
// leave an object as a never-used one is: the played pitch (HarmonicCloud's
// fundamental, ContinuousBody's note frequency) and HarmonicCloud's latched
// spectral target are run state, so after a reset the next note glides and
// cross-fades exactly as on a fresh object.
//
// Each case renders a fresh object and one that played something and was then
// reset through Krate::TestSupport::checkResetEqualsFresh (bar 1e-4 x the fresh
// render's peak), once per output channel.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/random.h>
#include <krate/dsp/systems/continuous_body.h>
#include <krate/dsp/systems/harmonic_cloud.h>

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

constexpr double kPrSampleRate = 48000.0;
constexpr std::size_t kPrSamples = 48000;  // 1 s
constexpr std::size_t kPrMaxCall = Krate::TestSupport::kPartitionReferenceBlock;
constexpr std::size_t kPrSlice = HarmonicCloud::kControlChunkSamples;  // FR-086 cadence
constexpr std::uint32_t kPrSeed = 0x5C009EEDu;
constexpr float kPrOffPitchHz = 330.0f;
constexpr float kPrDefaultPitchHz = 220.0f;  // both components' construction pitch
constexpr std::size_t kPrTargetCount = 32;

static_assert(kPrDefaultPitchHz == ContinuousBody::kDefaultNoteHz);

enum class PrChannel : std::uint8_t { Left, Right };

// -----------------------------------------------------------------------------
// HarmonicCloud rig
// -----------------------------------------------------------------------------

/// Two spectral targets: A is played before the reset, B after it.
struct PrTargets {
    std::array<float, kPrTargetCount> ratiosA{};
    std::array<float, kPrTargetCount> ampsA{};
    std::array<float, kPrTargetCount> ratiosB{};
    std::array<float, kPrTargetCount> ampsB{};
};

PrTargets prMakeTargets() {
    PrTargets t;
    for (std::size_t i = 0; i < kPrTargetCount; ++i) {
        const auto n = static_cast<float>(i + 1);
        t.ratiosA[i] = n * (1.0f + 0.004f * n);  // stretched
        t.ampsA[i] = 1.0f / std::sqrt(n);
        t.ratiosB[i] = n;
        t.ampsB[i] = 1.0f / n;
    }
    return t;
}

struct PrCloudRig {
    HarmonicCloud cloud;
    std::array<float, kPrMaxCall> left{};
    std::array<float, kPrMaxCall> right{};
};
using PrCloudPtr = std::unique_ptr<PrCloudRig>;

/// Prepared at 48 kHz, fixed seed, full richness, stereo spread 0.7 (both
/// channels carry content); the shape of HarmonicCloud_ResetReproducesSeededState.
PrCloudPtr prMakeCloud() {
    auto rig = std::make_unique<PrCloudRig>();
    rig->cloud.prepare(kPrSampleRate);
    rig->cloud.setSeed(kPrSeed);
    rig->cloud.setRichness(1.0f);
    rig->cloud.setStereoSpread(0.7f);
    return rig;
}

/// Renders [offset, offset + n) of one channel. At offset 0 it sets the pitch
/// and starts the note; with `target` it supplies that target before every
/// 64-sample slice, the way SeraphisVoice drives the cloud.
auto prCloudRender(PrChannel channel, float pitchHz, const std::array<float, kPrTargetCount>* ratios,
                   const std::array<float, kPrTargetCount>* amps) {
    return [=](PrCloudPtr& rig, std::span<const float> /*input*/, std::span<float> output,
               std::size_t offset, std::size_t n) {
        if (offset == 0) {
            rig->cloud.setFundamentalHz(pitchHz);
            rig->cloud.noteOn();
        }
        for (std::size_t done = 0; done < n;) {
            const std::size_t take = std::min(kPrSlice, n - done);
            if (ratios != nullptr) {
                rig->cloud.setSpectralTarget(ratios->data(), amps->data(), kPrTargetCount);
            }
            rig->cloud.processStereoBlock(rig->left.data() + done, rig->right.data() + done, take);
            done += take;
        }
        const float* src = (channel == PrChannel::Left) ? rig->left.data() : rig->right.data();
        std::copy(src, src + n, output.begin() + static_cast<std::ptrdiff_t>(offset));
    };
}

/// Plays `pitchHz` for 1 s (optionally under a spectral target), then reset().
auto prCloudUseThenReset(float pitchHz, const std::array<float, kPrTargetCount>* ratios,
                         const std::array<float, kPrTargetCount>* amps) {
    return [=](PrCloudPtr& rig) {
        rig->cloud.setFundamentalHz(pitchHz);
        if (ratios != nullptr) {
            rig->cloud.setSpectralTarget(ratios->data(), amps->data(), kPrTargetCount);
        }
        rig->cloud.noteOn();
        for (std::size_t done = 0; done < kPrSamples; done += kPrMaxCall) {
            rig->cloud.processStereoBlock(rig->left.data(), rig->right.data(), kPrMaxCall);
        }
        rig->cloud.reset();
    };
}

// -----------------------------------------------------------------------------
// ContinuousBody rig
// -----------------------------------------------------------------------------

struct PrBodyRig {
    ContinuousBody body;
    std::array<float, kPrMaxCall> left{};
    std::array<float, kPrMaxCall> right{};
};
using PrBodyPtr = std::unique_ptr<PrBodyRig>;

PrBodyPtr prMakeBody() {
    auto rig = std::make_unique<PrBodyRig>();
    rig->body.prepare(kPrSampleRate);
    return rig;
}

/// Excitation: a 10 ms burst of seeded noise (peak 0.5) every 250 ms.
std::vector<float> prNoiseBursts() {
    std::vector<float> x(kPrSamples, 0.0f);
    Xorshift32 rng(12345u);
    constexpr std::size_t kPeriod = 12000;  // 250 ms
    constexpr std::size_t kBurst = 480;     // 10 ms
    for (std::size_t i = 0; i < x.size(); ++i) {
        const float v = 0.5f * rng.nextFloat();
        if (i % kPeriod < kBurst) {
            x[i] = v;
        }
    }
    return x;
}

auto prBodyRender(PrChannel channel, float pitchHz) {
    return [=](PrBodyPtr& rig, std::span<const float> input, std::span<float> output, std::size_t offset,
               std::size_t n) {
        if (offset == 0) {
            rig->body.setNoteFrequencyHz(pitchHz);
        }
        const float* in = input.data() + offset;
        rig->body.processStereoBlock(in, in, rig->left.data(), rig->right.data(), n);
        const float* src = (channel == PrChannel::Left) ? rig->left.data() : rig->right.data();
        std::copy(src, src + n, output.begin() + static_cast<std::ptrdiff_t>(offset));
    };
}

auto prBodyUseThenReset(float pitchHz, std::span<const float> input) {
    return [=](PrBodyPtr& rig) {
        rig->body.setNoteFrequencyHz(pitchHz);
        for (std::size_t done = 0; done < input.size(); done += kPrMaxCall) {
            const std::size_t take = std::min(kPrMaxCall, input.size() - done);
            const float* in = input.data() + done;
            rig->body.processStereoBlock(in, in, rig->left.data(), rig->right.data(), take);
        }
        rig->body.reset();
    };
}

/// Non-vacuity: the fresh render of `channel` is not silence (a silent
/// reference would let two silent renders agree).
template <class Factory, class Render>
void prRequireAudible(Factory& factory, Render& render, std::span<const float> input) {
    auto object = factory();
    std::vector<float> out(input.size(), 0.0f);
    for (std::size_t offset = 0; offset < input.size(); offset += kPrMaxCall) {
        render(object, input, std::span<float>(out), offset, std::min(kPrMaxCall, input.size() - offset));
    }
    float peak = 0.0f;
    for (const float v : out) peak = std::max(peak, std::abs(v));
    INFO("fresh render peak " << peak);
    REQUIRE(peak > 1.0e-3f);
}

}  // namespace

// =============================================================================
// HarmonicCloud: the fundamental is run state
// =============================================================================
TEST_CASE("HarmonicCloud_ResetRestoresTheFreshPitch", "[harmonic_cloud][reset][block-rate]") {
    const std::vector<float> silence(kPrSamples, 0.0f);  // the cloud has no input
    const std::span<const float> input(silence);

    // 220 Hz, run first, is the CONTROL: the construction pitch, where the leak
    // is invisible; it passes before and after the fix.
    // 330 Hz: a fresh cloud cross-fades 3 ms from silence (a jump from its 220 Hz
    // construction pitch); a reset cloud that kept 330 Hz takes the same call as
    // "no change" and starts without the crossfade.
    for (const float pitch : {kPrDefaultPitchHz, kPrOffPitchHz}) {
        for (const PrChannel ch : {PrChannel::Left, PrChannel::Right}) {
            INFO("pitch " << pitch << " Hz, channel " << (ch == PrChannel::Left ? "L" : "R"));
            auto render = prCloudRender(ch, pitch, nullptr, nullptr);
            prRequireAudible(prMakeCloud, render, input);
            Krate::TestSupport::checkResetEqualsFresh(prMakeCloud, prCloudUseThenReset(pitch, nullptr, nullptr),
                                                      render, input);
        }
    }
}

// =============================================================================
// HarmonicCloud: the latched spectral target is run state (run-7 ruling)
// =============================================================================
// targetRatio_ / targetAmp_ / committedRatio_ / committedAmp_ / targetCount_ /
// hasTarget_ survived reset() and prepare(): reset()'s recompute ran under the
// old target, its normalizer snapped to the old spectrum's gain, and the next
// setSpectralTarget compared against the old committed values. Both sections
// play the construction pitch so only the target state is measured.
TEST_CASE("HarmonicCloud_ResetClearsTheLatchedSpectralTarget", "[harmonic_cloud][reset][block-rate]") {
    const std::vector<float> silence(kPrSamples, 0.0f);
    const std::span<const float> input(silence);
    const PrTargets targets = prMakeTargets();

    SECTION("no target after the reset: the cloud renders its parametric law") {
        for (const PrChannel ch : {PrChannel::Left, PrChannel::Right}) {
            INFO("channel " << (ch == PrChannel::Left ? "L" : "R"));
            auto render = prCloudRender(ch, kPrDefaultPitchHz, nullptr, nullptr);
            prRequireAudible(prMakeCloud, render, input);
            Krate::TestSupport::checkResetEqualsFresh(
                prMakeCloud, prCloudUseThenReset(kPrDefaultPitchHz, &targets.ratiosA, &targets.ampsA), render,
                input);
        }
    }

    SECTION("another target supplied every slice after the reset (SeraphisVoice's drive)") {
        for (const PrChannel ch : {PrChannel::Left, PrChannel::Right}) {
            INFO("channel " << (ch == PrChannel::Left ? "L" : "R"));
            auto render = prCloudRender(ch, kPrDefaultPitchHz, &targets.ratiosB, &targets.ampsB);
            prRequireAudible(prMakeCloud, render, input);
            Krate::TestSupport::checkResetEqualsFresh(
                prMakeCloud, prCloudUseThenReset(kPrDefaultPitchHz, &targets.ratiosA, &targets.ampsA), render,
                input);
        }
    }
}

// =============================================================================
// ContinuousBody: the note frequency is run state
// =============================================================================
TEST_CASE("ContinuousBody_ResetRestoresTheFreshPitch", "[continuous_body][reset][block-rate]") {
    const std::vector<float> excitation = prNoiseBursts();
    const std::span<const float> input(excitation);

    // 220 Hz, run first, is the CONTROL (the construction pitch, where the leak
    // is invisible); it passes before and after the fix. 330 Hz: a fresh body
    // glides 20 ms up from its 220 Hz construction pitch; a reset body that kept
    // 330 Hz starts there.
    for (const float pitch : {kPrDefaultPitchHz, kPrOffPitchHz}) {
        for (const PrChannel ch : {PrChannel::Left, PrChannel::Right}) {
            INFO("pitch " << pitch << " Hz, channel " << (ch == PrChannel::Left ? "L" : "R"));
            auto render = prBodyRender(ch, pitch);
            prRequireAudible(prMakeBody, render, input);
            Krate::TestSupport::checkResetEqualsFresh(prMakeBody, prBodyUseThenReset(pitch, input), render, input);
        }
    }
}

}} // namespace KRATE_UNITY_ID
