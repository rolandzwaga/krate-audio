// ==============================================================================
// Block-partition tests: CharacterProcessor saturation drive (Tape and BBD)
// ==============================================================================
// Layer 3: DSP System Tests
// Block-rate audit T2.15 (BR-122, BR-156; specs/block-rate-audit/tasks/T2.15.md).
// The tape and BBD saturation amounts glide through one-pole smoothers stepped at
// control rate. The steps must fall on one absolute cell grid (a ControlClock,
// design 2.8) shared by both channels, so a glide renders the same however the
// caller cuts the input into calls, L and R get the same drive, and the glide
// lasts the same time in seconds at every sample rate.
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

constexpr double kCpPi = 3.14159265358979323846;
constexpr std::size_t kCpEventSample = 66011;  // absolute sample of the second saturation change
constexpr double kCpBar = 1e-4;                // x peak of the 512-sample reference render
constexpr double kCpRenderSeconds = 3.0;
constexpr std::size_t kCpMaxBlock = 8192;

struct CpStereoInput {
    std::vector<float> left;
    std::vector<float> right;
};

std::vector<float> cpSine(std::size_t n, double fs, double freqHz, double amplitude) {
    std::vector<float> out(n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = static_cast<float>(amplitude * std::sin(2.0 * kCpPi * freqHz * static_cast<double>(i) / fs));
    }
    return out;
}

/// 330 Hz on L, 440 Hz on R, -12 dBFS, 3 s.
CpStereoInput cpMakeInput(double fs) {
    const auto n = static_cast<std::size_t>(kCpRenderSeconds * fs);
    return {cpSine(n, fs, 330.0, 0.25), cpSine(n, fs, 440.0, 0.25)};
}

/// Tape mode, settled on Tape (no mode crossfade), hiss off (its generators are BR-159's,
/// phase 6), saturation gliding from the 0.3 prepare() snaps to towards 1.0.
CharacterProcessor cpMakeTape(double fs) {
    CharacterProcessor c;
    c.prepare(fs, kCpMaxBlock);
    c.setMode(CharacterMode::Tape);
    c.reset();
    c.setTapeHissEnabled(false);
    c.setTapeSaturation(1.0f);
    return c;
}

/// BBD mode, settled on BBD, clock noise at its floor, saturation gliding from 0.2 towards 0.9.
CharacterProcessor cpMakeBBD(double fs) {
    CharacterProcessor c;
    c.prepare(fs, kCpMaxBlock);
    c.setMode(CharacterMode::BBD);
    c.reset();
    c.setBBDClockNoiseLevel(-96.0f);
    c.setBBDSaturation(0.9f);
    return c;
}

/// Renders samples [offset, offset + n) of both channels and returns channel `channel`
/// (0 = L, 1 = R) into `out`; the saturation change at absolute sample `eventSample`
/// is applied inside the call that holds it.
struct CpRender {
    const CpStereoInput* source = nullptr;
    bool tape = true;
    float eventAmount = 0.1f;
    int channel = 0;

    void operator()(CharacterProcessor& c, std::span<const float> /*mono*/, std::span<float> out, std::size_t offset,
                    std::size_t n) const {
        std::vector<float> l(source->left.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->left.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r(source->right.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->right.begin() + static_cast<std::ptrdiff_t>(offset + n));
        auto body = [&](std::size_t from, std::size_t len) {
            if (len > 0) c.processStereo(l.data() + from, r.data() + from, len);
        };
        if (offset <= kCpEventSample && kCpEventSample < offset + n) {
            const std::size_t before = kCpEventSample - offset;
            body(0, before);
            if (tape) {
                c.setTapeSaturation(eventAmount);
            } else {
                c.setBBDSaturation(eventAmount);
            }
            body(before, n - before);
        } else {
            body(0, n);
        }
        const auto& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

/// The 90 % settle time, in seconds after the step, of the output RMS in 10 ms windows
/// after a step of the saturation amount (a 1 kHz sine, so every window holds whole
/// cycles at every rate).
double cpSettleSeconds(bool tape, double fs) {
    CharacterProcessor c;
    c.prepare(fs, kCpMaxBlock);
    c.setMode(tape ? CharacterMode::Tape : CharacterMode::BBD);
    c.reset();
    c.setTapeHissEnabled(false);
    c.setBBDClockNoiseLevel(-96.0f);

    const auto window = static_cast<std::size_t>(std::llround(0.01 * fs));
    const auto preRoll = static_cast<std::size_t>(std::llround(0.25 * fs));
    const double glideSeconds = tape ? 6.0 : 12.0;
    const auto total = preRoll + static_cast<std::size_t>(std::llround(glideSeconds * fs));
    auto left = cpSine(total, fs, 1000.0, 0.5);
    auto right = left;

    for (std::size_t at = 0; at < total; at += 512) {
        if (at == preRoll || (at < preRoll && preRoll < at + 512)) {
            // Split the call at the step.
            const std::size_t before = preRoll - at;
            if (before > 0) c.processStereo(left.data() + at, right.data() + at, before);
            if (tape) {
                c.setTapeSaturation(1.0f);
            } else {
                c.setBBDSaturation(0.9f);
            }
            const std::size_t rest = std::min<std::size_t>(512, total - at) - before;
            c.processStereo(left.data() + preRoll, right.data() + preRoll, rest);
            continue;
        }
        c.processStereo(left.data() + at, right.data() + at, std::min<std::size_t>(512, total - at));
    }

    auto rmsAt = [&](std::size_t start) {
        double sum = 0.0;
        for (std::size_t i = start; i < start + window; ++i) sum += static_cast<double>(left[i]) * left[i];
        return std::sqrt(sum / static_cast<double>(window));
    };
    const double initial = rmsAt(preRoll - window);
    const std::size_t windows = (total - preRoll) / window;
    double finalRms = 0.0;
    for (std::size_t w = windows - 10; w < windows; ++w) finalRms += rmsAt(preRoll + w * window);
    finalRms /= 10.0;
    const double span = std::abs(finalRms - initial);
    REQUIRE(span > 0.01 * finalRms);  // the step changes the output level measurably

    std::size_t settled = 0;
    for (std::size_t w = 0; w < windows; ++w) {
        if (std::abs(rmsAt(preRoll + w * window) - finalRms) > 0.1 * span) settled = w + 1;
    }
    return static_cast<double>(settled) * 0.01;
}

}  // namespace

TEST_CASE("CharacterProcessor_TapeDriveGlideIsPartitionInvariant", "[systems][character][block-rate]") {
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        const auto source = cpMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return cpMakeTape(fs); };
            const CpRender render{&source, true, 0.1f, channel};
            Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(source.left), kCpBar);
        }
    }
}

TEST_CASE("CharacterProcessor_BBDSaturationGlideIsPartitionInvariant", "[systems][character][block-rate]") {
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        const auto source = cpMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return cpMakeBBD(fs); };
            const CpRender render{&source, false, 0.1f, channel};
            Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(source.left), kCpBar);
        }
    }
}

TEST_CASE("CharacterProcessor_TapeChannelsGetTheSameDrive", "[systems][character][block-rate]") {
    auto c = cpMakeTape(44100.0);
    const auto n = static_cast<std::size_t>(2.0 * 44100.0);
    auto left = cpSine(n, 44100.0, 440.0, 0.5);
    auto right = left;
    for (std::size_t at = 0; at < n; at += 512) {
        c.processStereo(left.data() + at, right.data() + at, std::min<std::size_t>(512, n - at));
    }
    float worst = 0.0f;
    std::size_t worstAt = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const float d = std::abs(left[i] - right[i]);
        if (d > worst) {
            worst = d;
            worstAt = i;
        }
    }
    INFO("largest |L - R| " << worst << " at sample " << worstAt);
    CHECK(worst < 1e-6f);
}

TEST_CASE("CharacterProcessor_DriveGlideTimeIsRateIndependent", "[systems][character][block-rate]") {
    for (const bool tape : {true, false}) {
        const double reference = cpSettleSeconds(tape, 44100.0);
        INFO((tape ? "Tape" : "BBD") << ": 90 % settle at 44.1 kHz " << reference << " s");
        REQUIRE(reference > 0.1);
        const double tolerance = std::max(0.02 * reference, 0.001);
        for (const double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
            const double t = cpSettleSeconds(tape, fs);
            INFO("fs " << fs << ": 90 % settle " << t << " s");
            CHECK(std::abs(t - reference) <= tolerance);
        }
    }
}

TEST_CASE("CharacterProcessor_ResetEqualsFresh", "[systems][character][block-rate]") {
    for (const double fs : {44100.0, 48000.0}) {
        const auto source = cpMakeInput(fs);
        for (int channel = 0; channel < 2; ++channel) {
            INFO("fs " << fs << " channel " << (channel == 0 ? "L" : "R"));
            auto factory = [fs] { return cpMakeTape(fs); };
            const CpRender render{&source, true, 0.1f, channel};
            // Use: 1 s in 100-sample calls (the drive cell ends mid-way) gliding to 0.8,
            // then back to the 0.3 prepare() snaps to, run until the smoother lands on
            // it; then the factory's target (smoother at the default, target 1.0, as a
            // fresh object) and reset().
            auto useThenReset = [fs, &source](CharacterProcessor& c) {
                const auto oneSecond = static_cast<std::size_t>(fs);
                auto run = [&](float amount, int seconds) {
                    c.setTapeSaturation(amount);
                    for (int s = 0; s < seconds; ++s) {
                        std::vector<float> l(source.left.begin(),
                                             source.left.begin() + static_cast<std::ptrdiff_t>(oneSecond));
                        std::vector<float> r(source.right.begin(),
                                             source.right.begin() + static_cast<std::ptrdiff_t>(oneSecond));
                        for (std::size_t at = 0; at < oneSecond; at += 100) {
                            c.processStereo(l.data() + at, r.data() + at, std::min<std::size_t>(100, oneSecond - at));
                        }
                    }
                };
                run(0.8f, 1);
                run(CharacterProcessor::kDefaultTapeSaturation, 20);
                c.setTapeSaturation(1.0f);
                c.reset();
            };
            Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, render,
                                                      std::span<const float>(source.left), kCpBar);
        }
    }
}

}} // namespace KRATE_UNITY_ID
