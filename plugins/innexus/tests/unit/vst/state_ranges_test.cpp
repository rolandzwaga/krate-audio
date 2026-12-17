// ==============================================================================
// Innexus parameter ranges, one copy (state-path audit T4, route C, step a)
// ==============================================================================
// The processor's modulator rates, evolution speed, modulator partial range and resonance decay now go through
// parameters/state_ranges.h, which the factory preset generator uses the other way round. These cases pin each
// function to the expression the processor used inline, at float-exact points, and pin the inverse pairs.

#include "parameters/state_ranges.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Innexus rate and speed ranges map as the processor did", "[innexus][params]") {
    constexpr std::array<float, 5> kNorm = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
    for (const float n : kNorm) {
        INFO("normalized " << n);
        CHECK(Innexus::kModRateHzRange.toPlain(n) == 0.01f + n * (20.0f - 0.01f));
        CHECK(Innexus::kEvolutionSpeedHzRange.toPlain(n) == 0.01f + n * (10.0f - 0.01f));
    }
    CHECK(Innexus::kModRateHzRange.toNorm(0.01f) == 0.0f);
    CHECK(Innexus::kModRateHzRange.toNorm(20.0f) == 1.0f);
    CHECK(Innexus::kEvolutionSpeedHzRange.toNorm(10.0f) == 1.0f);
}

TEST_CASE("Innexus modulator partial range maps as the processor did", "[innexus][params]") {
    for (int partial = 1; partial <= 96; ++partial) {
        INFO("partial " << partial);
        const float n = Innexus::kModPartialRange.toNorm(partial);
        CHECK(Innexus::kModPartialRange.toPartial(n) == partial);
        CHECK(Innexus::kModPartialRange.toPartial(n) == 1 + static_cast<int>(std::round(n * 95.0f)));
    }
}

TEST_CASE("Innexus resonance decay maps as the processor did", "[innexus][params]") {
    constexpr std::array<float, 5> kNorm = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
    for (const float n : kNorm) {
        INFO("normalized " << n);
        CHECK(Innexus::kResonanceDecayRange.toSeconds(n) == 0.01f * std::pow(500.0f, n));
    }
}

}} // namespace KRATE_UNITY_ID
