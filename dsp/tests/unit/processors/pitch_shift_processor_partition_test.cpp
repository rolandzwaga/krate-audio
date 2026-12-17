// ==============================================================================
// Block-partition tests: PitchShiftProcessor
// ==============================================================================
// Layer 2: DSP Processor Tests
// Block-rate audit T2.12 (BR-006, BR-123; specs/block-rate-audit/tasks/T2.12.md).
// The pitch ratio a shifter renders with must be a function of absolute time,
// never of where the caller cuts its calls: the 64-sample smoothing grid runs
// on a ControlClock whose phase survives every call (design section 2.8).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/processors/pitch_shift_processor.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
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

constexpr double kPsSampleRate = 44100.0;
constexpr std::size_t kPsMaxBlock = 8192;
constexpr std::size_t kPsEventSample = 20011;  // absolute sample of the -5 st / +30 ct change
constexpr double kPsBar = 1e-4;                 // x peak of the 512-sample reference render

constexpr std::array<PitchMode, 4> kPsModes{PitchMode::Simple, PitchMode::Granular, PitchMode::PitchSync,
                                            PitchMode::PhaseVocoder};

std::string psModeName(PitchMode m) {
    switch (m) {
        case PitchMode::Simple: return "Simple";
        case PitchMode::Granular: return "Granular";
        case PitchMode::PitchSync: return "PitchSync";
        case PitchMode::PhaseVocoder: return "PhaseVocoder";
    }
    return "?";
}

/// 220 Hz + 1320 Hz, peak -12 dBFS (0.125 each), 1.5 s at 44.1 kHz.
std::vector<float> psTwoTone() {
    const auto n = static_cast<std::size_t>(1.5 * kPsSampleRate);
    std::vector<float> x(n);
    constexpr double kTwoPi = 6.283185307179586;
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / kPsSampleRate;
        x[i] = static_cast<float>(0.125 * std::sin(kTwoPi * 220.0 * t) + 0.125 * std::sin(kTwoPi * 1320.0 * t));
    }
    return x;
}

PitchShiftProcessor psMake(PitchMode mode) {
    PitchShiftProcessor p;
    p.prepare(kPsSampleRate, kPsMaxBlock);
    p.setMode(mode);
    p.setSemitones(7.0f);  // after prepare: the 0 -> 7 glide of every fresh shifter
    return p;
}

/// Renders [offset, offset + n) and applies the absolute-time event at
/// kPsEventSample inside the call that holds it (split at the event).
template <class Body>
void psRenderWithEvent(PitchShiftProcessor& p, std::size_t offset, std::size_t n, const Body& body) {
    if (offset <= kPsEventSample && kPsEventSample < offset + n) {
        const std::size_t before = kPsEventSample - offset;
        if (before > 0) body(offset, before);
        p.setSemitones(-5.0f);
        p.setCents(30.0f);
        body(kPsEventSample, n - before);
    } else {
        body(offset, n);
    }
}

}  // namespace

TEST_CASE("PitchShiftProcessor_PitchGlideIsPartitionInvariant", "[processors][pitch-shift][block-rate]") {
    const auto input = psTwoTone();
    for (const PitchMode mode : kPsModes) {
        INFO("mode " << psModeName(mode));
        auto factory = [mode] { return psMake(mode); };
        auto render = [](PitchShiftProcessor& p, std::span<const float> in, std::span<float> out, std::size_t offset,
                         std::size_t n) {
            psRenderWithEvent(p, offset, n, [&](std::size_t at, std::size_t len) {
                p.process(in.data() + at, out.data() + at, len);
            });
        };
        Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input), kPsBar);
    }
}

TEST_CASE("PitchShiftProcessor_SharedPitchPathIsPartitionInvariant", "[processors][pitch-shift][block-rate]") {
    const auto input = psTwoTone();
    // A fixed shared period and confidence (220 Hz at 44.1 kHz), as HarmonizerEngine
    // would hand over from its one detector.
    constexpr float kSharedPeriod = static_cast<float>(kPsSampleRate / 220.0);
    constexpr float kSharedConfidence = 0.9f;
    auto factory = [] { return psMake(PitchMode::PitchSync); };
    auto render = [](PitchShiftProcessor& p, std::span<const float> in, std::span<float> out, std::size_t offset,
                     std::size_t n) {
        psRenderWithEvent(p, offset, n, [&](std::size_t at, std::size_t len) {
            p.processWithSharedPitch(in.data() + at, out.data() + at, len, kSharedPeriod, kSharedConfidence);
        });
    };
    Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input), kPsBar);
}

TEST_CASE("PitchShiftProcessor_ResetEqualsFresh", "[processors][pitch-shift][block-rate]") {
    const auto input = psTwoTone();
    for (const PitchMode mode : kPsModes) {
        INFO("mode " << psModeName(mode));
        auto factory = [mode] { return psMake(mode); };
        auto render = [](PitchShiftProcessor& p, std::span<const float> in, std::span<float> out, std::size_t offset,
                         std::size_t n) {
            psRenderWithEvent(p, offset, n, [&](std::size_t at, std::size_t len) {
                p.process(in.data() + at, out.data() + at, len);
            });
        };
        // Use: 1 s with a glide to -5 st in 100-sample calls (so the grid ends
        // mid-cell), then the factory's parameters back and reset().
        auto useThenReset = [&input](PitchShiftProcessor& p) {
            p.setSemitones(-5.0f);
            std::vector<float> scratch(input.size(), 0.0f);
            const auto oneSecond = static_cast<std::size_t>(kPsSampleRate);
            for (std::size_t at = 0; at < oneSecond; at += 100) {
                p.process(input.data() + at, scratch.data() + at, std::min<std::size_t>(100, oneSecond - at));
            }
            p.setSemitones(7.0f);
            p.setCents(0.0f);
            p.reset();
        };
        Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, render, std::span<const float>(input),
                                                  kPsBar);
    }
}

}} // namespace KRATE_UNITY_ID
