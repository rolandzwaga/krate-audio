// ==============================================================================
// Reset tests: NoiseGenerator::reset restores one fixed state
// ==============================================================================
// Layer 2: DSP Processor Tests
// Block-rate audit T6.3 (BR-159; specs/block-rate-audit/tasks/T6.3.md, design 2.20).
// reset() (and so prepare()) must leave the generator as a never-used one is: an
// un-seeded generator's next sequence may not depend on what it rendered before,
// so a re-prepared or re-activated instance renders what a fresh one renders.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/processors/noise_generator.h>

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

constexpr float kNgrSampleRate = 44100.0f;
constexpr std::size_t kNgrMaxBlock = 512;
constexpr double kNgrPi = 3.14159265358979323846;

/// The noise types the plugins use (CharacterProcessor's tape hiss and BBD clock
/// noise, PatternFreezeMode's and TapeMachine's colours, Vorago's organism).
constexpr std::array<NoiseType, 5> kNgrTypes = {NoiseType::TapeHiss, NoiseType::RadioStatic, NoiseType::White,
                                                NoiseType::Pink, NoiseType::VinylCrackle};

const char* ngrTypeName(NoiseType type) {
    switch (type) {
        case NoiseType::TapeHiss: return "TapeHiss";
        case NoiseType::RadioStatic: return "RadioStatic";
        case NoiseType::White: return "White";
        case NoiseType::Pink: return "Pink";
        case NoiseType::VinylCrackle: return "VinylCrackle";
        default: return "other";
    }
}

/// 1 s of a 440 Hz sine at -6 dBFS: the sidechain the signal-dependent types follow.
std::vector<float> ngrSine() {
    const auto n = static_cast<std::size_t>(kNgrSampleRate);
    std::vector<float> out(n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = static_cast<float>(0.5 * std::sin(2.0 * kNgrPi * 440.0 * static_cast<double>(i) /
                                                   static_cast<double>(kNgrSampleRate)));
    }
    return out;
}

/// One type enabled at -6 dB, its level smoother snapped: a 5 ms fade-in that a
/// generator which has rendered does not repeat after reset() is not what this checks.
NoiseGenerator ngrMake(NoiseType type) {
    NoiseGenerator gen;
    gen.prepare(kNgrSampleRate, kNgrMaxBlock);
    gen.setNoiseEnabled(type, true);
    gen.setNoiseLevel(type, -6.0f);
    gen.snapLevelSmoothers();
    return gen;
}

void ngrRender(NoiseGenerator& gen, std::span<const float> input, std::span<float> output, std::size_t offset,
               std::size_t n) {
    gen.process(input.data() + offset, output.data() + offset, n);
}

std::vector<float> ngrRenderWhole(NoiseGenerator& gen, const std::vector<float>& input) {
    std::vector<float> out(input.size(), 0.0f);
    for (std::size_t at = 0; at < input.size(); at += kNgrMaxBlock) {
        ngrRender(gen, input, out, at, std::min(kNgrMaxBlock, input.size() - at));
    }
    return out;
}

float ngrMaxAbsDifference(const std::vector<float>& a, const std::vector<float>& b) {
    float worst = 0.0f;
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        worst = std::max(worst, std::abs(a[i] - b[i]));
    }
    return worst;
}

float ngrPeak(const std::vector<float>& x) {
    float peak = 0.0f;
    for (const float v : x) peak = std::max(peak, std::abs(v));
    return peak;
}

}  // namespace

TEST_CASE("NoiseGenerator_ResetEqualsFresh", "[noise_generator][reset][block-rate]") {
    const std::vector<float> input = ngrSine();
    for (const NoiseType type : kNgrTypes) {
        INFO("noise type " << ngrTypeName(type));
        Krate::TestSupport::checkResetEqualsFresh(
            [type] { return ngrMake(type); },
            [&input](NoiseGenerator& gen) {
                (void)ngrRenderWhole(gen, input);  // 1 s of use
                gen.reset();
            },
            ngrRender, std::span<const float>(input));
    }
}

TEST_CASE("NoiseGenerator_ResetIsIdempotent", "[noise_generator][reset][block-rate]") {
    const std::vector<float> input = ngrSine();
    for (const bool seeded : {false, true}) {
        for (const NoiseType type : kNgrTypes) {
            INFO((seeded ? "seeded, " : "un-seeded, ") << "noise type " << ngrTypeName(type));
            auto configure = [type, seeded](NoiseGenerator& gen, int extraResets) {
                gen.prepare(kNgrSampleRate, kNgrMaxBlock);
                if (seeded) gen.setSeed(0xC0FFEEu);
                for (int i = 0; i < extraResets; ++i) gen.reset();
                gen.setNoiseEnabled(type, true);
                gen.setNoiseLevel(type, -6.0f);
            };
            NoiseGenerator once;
            NoiseGenerator thrice;
            configure(once, 0);
            configure(thrice, 2);
            const std::vector<float> a = ngrRenderWhole(once, input);
            const std::vector<float> b = ngrRenderWhole(thrice, input);
            REQUIRE(ngrPeak(a) > 0.0f);
            REQUIRE(ngrMaxAbsDifference(a, b) == 0.0f);
        }
    }
}

}} // namespace KRATE_UNITY_ID
