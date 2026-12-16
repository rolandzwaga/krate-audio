// ==============================================================================
// Innexus: a saved state reloads to itself (state-path audit T4, route C, step 3)
// ==============================================================================
// The state stores the residual brightness plain (-1..+1); the processor holds it normalized. setState's
// (plain + 1) / 2 and getState's norm * 2 - 1 are not inverse in float, so the value moved by an ulp on a save and
// reload. A state the processor saved must come back from setState -> getState unchanged. Every comparison is between
// two outputs of the processor itself, never against a value computed in this test (root CLAUDE.md).

#include "processor/processor.h"

#include "factory_preset_round_trip.h"

#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

/// One processor, reused: setState(bytes), then getState.
std::vector<char> reload(Innexus::Processor& processor, const std::vector<char>& bytes) {
    std::vector<char> in(bytes);
    Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(processor.setState(&load) == Steinberg::kResultOk);
    Steinberg::MemoryStream saved;
    REQUIRE(processor.getState(&saved) == Steinberg::kResultOk);
    return {saved.getData(), saved.getData() + saved.getSize()};
}

// In a state without a sample path: version, release, inharmonicity, gain, bypass, path length 0, harmonic level,
// residual level, then the brightness.
constexpr std::size_t kPathLengthOffset = 20;
constexpr std::size_t kBrightnessOffset = 32;
constexpr int kSteps = 100000;  // 100 001 stored values, evenly across [-1, +1]

void checkStoredBrightnessReloadsToItself(int first, int last) {
    auto processor = std::make_unique<Innexus::Processor>();
    REQUIRE(processor->initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::MemoryStream freshStream;
    REQUIRE(processor->getState(&freshStream) == Steinberg::kResultOk);
    const std::vector<char> fresh(freshStream.getData(), freshStream.getData() + freshStream.getSize());
    std::int32_t pathLength = -1;
    std::memcpy(&pathLength, fresh.data() + kPathLengthOffset, sizeof(pathLength));
    REQUIRE(pathLength == 0);

    int unstable = 0;
    std::string firstUnstable;
    for (int i = first; i <= last; ++i) {
        const float brightness = -1.0f + 2.0f * static_cast<float>(i) / static_cast<float>(kSteps);
        std::vector<char> patched(fresh);
        std::memcpy(patched.data() + kBrightnessOffset, &brightness, sizeof(brightness));
        const auto once = reload(*processor, patched);
        const auto twice = reload(*processor, once);
        if (once != twice && unstable++ == 0) {
            firstUnstable = "stored " + std::to_string(brightness) + ": " +
                            Krate::TestSupport::describeFirstDifference(once, twice);
        }
    }
    INFO(firstUnstable);
    CHECK(unstable == 0);
    processor->terminate();
}

}  // namespace

TEST_CASE("Innexus factory presets are fixed points of load and save", "[innexus][vst][state]") {
    const std::filesystem::path root = std::filesystem::path(INNEXUS_RESOURCES_DIR) / "presets";
    auto processor = std::make_unique<Innexus::Processor>();
    REQUIRE(processor->initialize(nullptr) == Steinberg::kResultOk);
    for (const auto& file : Krate::TestSupport::findFactoryPresets(root)) {
        INFO(file.lexically_relative(root).generic_string());
        const auto once = reload(*processor, Krate::TestSupport::readComponentChunk(file));
        const auto twice = reload(*processor, once);
        const std::string difference = Krate::TestSupport::describeFirstDifference(once, twice);
        CHECK(difference == "");
    }
    processor->terminate();
}

TEST_CASE("Innexus stored brightness reloads to itself (-1 to -0.5)", "[innexus][vst][state]") {
    checkStoredBrightnessReloadsToItself(0, 25000);
}

TEST_CASE("Innexus stored brightness reloads to itself (-0.5 to 0)", "[innexus][vst][state]") {
    checkStoredBrightnessReloadsToItself(25001, 50000);
}

TEST_CASE("Innexus stored brightness reloads to itself (0 to 0.5)", "[innexus][vst][state]") {
    checkStoredBrightnessReloadsToItself(50001, 75000);
}

TEST_CASE("Innexus stored brightness reloads to itself (0.5 to 1)", "[innexus][vst][state]") {
    checkStoredBrightnessReloadsToItself(75001, kSteps);
}

}} // namespace KRATE_UNITY_ID
