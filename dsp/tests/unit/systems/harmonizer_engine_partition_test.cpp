// ==============================================================================
// Block-partition tests: HarmonizerEngine
// ==============================================================================
// Layer 3: DSP System Tests
// Block-rate audit T2.13 (BR-035, BR-176; specs/block-rate-audit/tasks/T2.13.md).
// The pitch each harmony voice renders with, the Scalic retarget and the
// completion of a Pitch Shift Mode switch must be functions of absolute time,
// never of where the caller cuts its calls: the engine's control work runs on
// a 64-sample ControlClock whose phase survives every call (design section 2.8).
// Every case renders through processWetOnly (Ruinae's path) and checks the
// left and right harmony bus and the dry-gain buffer.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/systems/harmonizer_engine.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr double kHzSampleRate = 44100.0;
constexpr std::size_t kHzMaxBlock = 8192;
constexpr double kHzBar = 1e-4;  // x peak of the 512-sample reference render
constexpr std::size_t kHzNoEvent = static_cast<std::size_t>(-1);

constexpr std::array<PitchMode, 4> kHzModes{PitchMode::Simple, PitchMode::Granular, PitchMode::PitchSync,
                                            PitchMode::PhaseVocoder};

std::string hzModeName(PitchMode m) {
    switch (m) {
        case PitchMode::Simple: return "Simple";
        case PitchMode::Granular: return "Granular";
        case PitchMode::PitchSync: return "PitchSync";
        case PitchMode::PhaseVocoder: return "PhaseVocoder";
    }
    return "?";
}

/// Which output of processWetOnly a render writes into the checked span.
enum class HzChannel : std::uint8_t { Left, Right, DryGain };

std::string hzChannelName(HzChannel c) {
    switch (c) {
        case HzChannel::Left: return "left";
        case HzChannel::Right: return "right";
        case HzChannel::DryGain: return "dryGain";
    }
    return "?";
}

constexpr std::array<HzChannel, 3> kHzChannels{HzChannel::Left, HzChannel::Right, HzChannel::DryGain};

/// The engine plus per-call scratch for the two channels and the dry gain the
/// checked span does not take (allocated here, never in the render).
struct HzRig {
    HarmonizerEngine engine;
    std::vector<float> left = std::vector<float>(kHzMaxBlock, 0.0f);
    std::vector<float> right = std::vector<float>(kHzMaxBlock, 0.0f);
    std::vector<float> dryGain = std::vector<float>(kHzMaxBlock, 0.0f);
};

using HzRigPtr = std::unique_ptr<HzRig>;

/// 196 Hz + 392 Hz (a sawtooth's first two partials), peak -12 dBFS, 1.5 s.
std::vector<float> hzTwoTone() {
    const auto n = static_cast<std::size_t>(1.5 * kHzSampleRate);
    std::vector<float> x(n);
    constexpr double kTwoPi = 6.283185307179586;
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / kHzSampleRate;
        x[i] = static_cast<float>((2.0 / 3.0) * 0.25 * std::sin(kTwoPi * 196.0 * t) +
                                  (1.0 / 3.0) * 0.25 * std::sin(kTwoPi * 392.0 * t));
    }
    return x;
}

/// A phase-continuous sine at -12 dBFS whose pitch steps from A3 (220 Hz) to
/// C4 (261.63 Hz) at absolute sample 22050; 1.5 s.
std::vector<float> hzSteppedSine() {
    const auto n = static_cast<std::size_t>(1.5 * kHzSampleRate);
    std::vector<float> x(n);
    constexpr double kTwoPi = 6.283185307179586;
    double phase = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        x[i] = static_cast<float>(0.25 * std::sin(phase));
        const double f = (i < 22050) ? 220.0 : 261.6255653;
        phase += kTwoPi * f / kHzSampleRate;
        if (phase > kTwoPi) phase -= kTwoPi;
    }
    return x;
}

/// Prepared, two voices panned apart at 0 dB, dry and wet at 0 dB, every
/// smoother snapped; the intervals are set AFTER snapParameters(), so the pitch
/// glides from unison to them (the start Ruinae's first enable makes, R20).
HzRigPtr hzMake(PitchMode mode, HarmonyMode harmony, int interval0, int interval1) {
    auto rig = std::make_unique<HzRig>();
    auto& e = rig->engine;
    e.prepare(kHzSampleRate, kHzMaxBlock);
    e.setHarmonyMode(harmony);
    if (harmony == HarmonyMode::Scalic) {
        e.setKey(0);  // C
        e.setScale(ScaleType::Major);
    }
    e.setPitchShiftMode(mode);
    e.setNumVoices(2);
    e.setVoiceLevel(0, 0.0f);
    e.setVoiceLevel(1, 0.0f);
    e.setVoicePan(0, -0.5f);
    e.setVoicePan(1, 0.5f);
    e.setVoiceDetune(0, 0.0f);
    e.setVoiceDetune(1, 0.0f);
    e.setDryLevel(0.0f);
    e.setWetLevel(0.0f);
    e.snapParameters();
    e.setVoiceInterval(0, interval0);
    e.setVoiceInterval(1, interval1);
    return rig;
}

/// Renders [offset, offset + n) through processWetOnly and copies `channel`
/// into the checked span. A setter at absolute sample `eventSample` is applied
/// between the two parts of the call that holds it.
template <class Event>
void hzRender(HzRig& rig, std::span<const float> in, std::span<float> out, std::size_t offset, std::size_t n,
              HzChannel channel, std::size_t eventSample, const Event& event) {
    auto body = [&](std::size_t at, std::size_t len) {
        rig.engine.processWetOnly(in.data() + at, rig.left.data(), rig.right.data(), rig.dryGain.data(), len);
        const std::vector<float>* src = &rig.dryGain;
        if (channel == HzChannel::Left) {
            src = &rig.left;
        } else if (channel == HzChannel::Right) {
            src = &rig.right;
        }
        for (std::size_t i = 0; i < len; ++i) out[at + i] = (*src)[i];
    };
    if (eventSample != kHzNoEvent && offset <= eventSample && eventSample < offset + n) {
        const std::size_t before = eventSample - offset;
        if (before > 0) body(offset, before);
        event(rig.engine);
        body(eventSample, n - before);
    } else {
        body(offset, n);
    }
}

}  // namespace

TEST_CASE("HarmonizerEngine_PitchGlideIsPartitionInvariant", "[systems][harmonizer][block-rate]") {
    const auto input = hzTwoTone();
    constexpr std::size_t kEventSample = 24011;  // voice 1: -5 -> +4 semitones
    for (const PitchMode mode : kHzModes) {
        for (const HzChannel channel : kHzChannels) {
            INFO("mode " << hzModeName(mode) << ", channel " << hzChannelName(channel));
            auto factory = [mode] { return hzMake(mode, HarmonyMode::Chromatic, 7, -5); };
            auto render = [channel](HzRigPtr& rig, std::span<const float> in, std::span<float> out,
                                    std::size_t offset, std::size_t n) {
                hzRender(*rig, in, out, offset, n, channel, kEventSample,
                         [](HarmonizerEngine& e) { e.setVoiceInterval(1, 4); });
            };
            Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input), kHzBar);
        }
    }
}

TEST_CASE("HarmonizerEngine_ScalicRetargetIsPartitionInvariant", "[systems][harmonizer][block-rate]") {
    const auto input = hzSteppedSine();
    for (const HzChannel channel : kHzChannels) {
        INFO("channel " << hzChannelName(channel));
        // C major, a diatonic 3rd and 5th above the tracked note.
        auto factory = [] { return hzMake(PitchMode::Simple, HarmonyMode::Scalic, 2, 4); };
        auto render = [channel](HzRigPtr& rig, std::span<const float> in, std::span<float> out, std::size_t offset,
                                std::size_t n) {
            hzRender(*rig, in, out, offset, n, channel, kHzNoEvent, [](HarmonizerEngine&) {});
        };
        Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input), kHzBar);
    }
}

TEST_CASE("HarmonizerEngine_ModeSwitchIsPartitionInvariant", "[systems][harmonizer][block-rate]") {
    const auto input = hzTwoTone();
    constexpr std::size_t kEventSample = 20011;  // Simple -> Granular while sounding
    for (const HzChannel channel : kHzChannels) {
        INFO("channel " << hzChannelName(channel));
        auto factory = [] { return hzMake(PitchMode::Simple, HarmonyMode::Chromatic, 7, -5); };
        auto render = [channel](HzRigPtr& rig, std::span<const float> in, std::span<float> out, std::size_t offset,
                                std::size_t n) {
            hzRender(*rig, in, out, offset, n, channel, kEventSample,
                     [](HarmonizerEngine& e) { e.setPitchShiftMode(PitchMode::Granular); });
        };
        Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input), kHzBar);
    }
}

// Ruinae audit 2, T2.13: a voice added while the engine runs fades its input in from the next cell on.
TEST_CASE("HarmonizerEngine_AddedVoiceIsPartitionInvariant", "[systems][harmonizer][block-rate]") {
    const auto input = hzTwoTone();
    constexpr std::size_t kEventSample = 24011;  // voices 1 -> 2
    for (const PitchMode mode : kHzModes) {
        INFO("mode " << hzModeName(mode));
        auto factory = [mode] {
            auto rig = hzMake(mode, HarmonyMode::Chromatic, 7, -5);
            rig->engine.setNumVoices(1);
            return rig;
        };
        auto render = [](HzRigPtr& rig, std::span<const float> in, std::span<float> out, std::size_t offset,
                         std::size_t n) {
            hzRender(*rig, in, out, offset, n, HzChannel::Right, kEventSample,
                     [](HarmonizerEngine& e) { e.setNumVoices(2); });
        };
        Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input), kHzBar);
    }
}

TEST_CASE("HarmonizerEngine_ResetEqualsFresh", "[systems][harmonizer][block-rate]") {
    const auto input = hzTwoTone();
    for (const PitchMode mode : kHzModes) {
        for (const HzChannel channel : kHzChannels) {
            INFO("mode " << hzModeName(mode) << ", channel " << hzChannelName(channel));
            auto factory = [mode] { return hzMake(mode, HarmonyMode::Chromatic, 7, -5); };
            auto render = [channel](HzRigPtr& rig, std::span<const float> in, std::span<float> out,
                                    std::size_t offset, std::size_t n) {
                hzRender(*rig, in, out, offset, n, channel, kHzNoEvent, [](HarmonizerEngine&) {});
            };
            // Use: 1 s at other intervals in 100-sample calls (so the cell clock
            // ends mid-cell), then 0.1 s at unison (the pitch smoothers settle on
            // the fresh object's start value, which reset() snaps them to), the
            // factory's intervals back, and reset().
            auto useThenReset = [&input](HzRigPtr& rig) {
                auto& e = rig->engine;
                e.setVoiceInterval(0, 3);
                e.setVoiceInterval(1, 9);
                const auto use = [&](std::size_t from, std::size_t to) {
                    for (std::size_t at = from; at < to; at += 100) {
                        const std::size_t len = std::min<std::size_t>(100, to - at);
                        e.processWetOnly(input.data() + at, rig->left.data(), rig->right.data(),
                                         rig->dryGain.data(), len);
                    }
                };
                const auto oneSecond = static_cast<std::size_t>(kHzSampleRate);
                use(0, oneSecond);
                e.setVoiceInterval(0, 0);
                e.setVoiceInterval(1, 0);
                use(oneSecond, oneSecond + 4410);
                e.setVoiceInterval(0, 7);
                e.setVoiceInterval(1, -5);
                e.reset();
            };
            Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, render, std::span<const float>(input),
                                                      kHzBar);
        }
    }
}

}} // namespace KRATE_UNITY_ID
