// ==============================================================================
// Layer 0: Core Utility Tests - NoiseColor
// ==============================================================================
// NoiseColor is NoiseOscillator's parameter type; it lives in a neutral core
// header, not in the Pattern Freeze types (specs/membrum-audit, MB-108, T6.5).
// This TU includes only core/noise_color.h.
// ==============================================================================

#include <krate/dsp/core/noise_color.h>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

TEST_CASE("NoiseColor lives in core/noise_color.h with eight colours", "[core][noise_color]") {
    static_assert(Krate::DSP::kNoiseColorCount == 8);

    REQUIRE(static_cast<int>(NoiseColor::White) == 0);
    REQUIRE(static_cast<int>(NoiseColor::Pink) == 1);
    REQUIRE(static_cast<int>(NoiseColor::Brown) == 2);
    REQUIRE(static_cast<int>(NoiseColor::Blue) == 3);
    REQUIRE(static_cast<int>(NoiseColor::Violet) == 4);
    REQUIRE(static_cast<int>(NoiseColor::Grey) == 5);
    REQUIRE(static_cast<int>(NoiseColor::Velvet) == 6);
    REQUIRE(static_cast<int>(NoiseColor::RadioStatic) == 7);

    REQUIRE(kDefaultNoiseColor == NoiseColor::Pink);

    REQUIRE(std::string(getNoiseColorName(NoiseColor::White)) == "White");
    REQUIRE(std::string(getNoiseColorName(NoiseColor::Pink)) == "Pink");
    REQUIRE(std::string(getNoiseColorName(NoiseColor::Brown)) == "Brown");
    REQUIRE(std::string(getNoiseColorName(NoiseColor::Blue)) == "Blue");
    REQUIRE(std::string(getNoiseColorName(NoiseColor::Violet)) == "Violet");
    REQUIRE(std::string(getNoiseColorName(NoiseColor::Grey)) == "Grey");
    REQUIRE(std::string(getNoiseColorName(NoiseColor::Velvet)) == "Velvet");
    REQUIRE(std::string(getNoiseColorName(NoiseColor::RadioStatic)) == "Radio");
    REQUIRE(std::string(getNoiseColorName(static_cast<NoiseColor>(std::uint8_t{8}))) == "Unknown");
}

}} // namespace KRATE_UNITY_ID
