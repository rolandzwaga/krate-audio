// ==============================================================================
// Disrumpo: a saved state reloads to itself (state-path audit T4, route C, ruling A)
// ==============================================================================
// The state stores the LFO rates (sweep LFO, LFO 1, LFO 2) and the env follower release normalized; the processor
// holds them plain. The writer's plain -> norm and the reader's norm -> plain were not inverse in float, so those
// values moved by an ulp on every save and reload. A state the processor saved must come back from
// setState -> getState unchanged. Every comparison is between two outputs of the processor itself, never against a
// value computed in this test (root CLAUDE.md: no bit-equality between separately compiled computations).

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

namespace {

/// One processor, reused: setState(bytes), then getState.
std::vector<char> reload(Disrumpo::Processor& processor, const std::vector<char>& bytes) {
    std::vector<char> in(bytes);
    Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(processor.setState(&load) == Steinberg::kResultOk);
    Steinberg::MemoryStream saved;
    REQUIRE(processor.getState(&saved) == Steinberg::kResultOk);
    return {saved.getData(), saved.getData() + saved.getSize()};
}

// Offsets of every field the state stores normalized, in a state whose custom curve has 2 points (a fresh
// processor's): sweep frequency, sweep LFO rate, sweep env attack / release, LFO 1 / LFO 2 rate and phase, env
// follower attack / release, random rate, chaos speed, S&H rate / slew, pitch follower min / max / tracking,
// transient attack / decay, Rungler rate.
constexpr std::size_t kCurvePointCountOffset = 116;
constexpr std::size_t kNormalizedFieldOffsets[] = {77,  92,  104, 108, 136, 141, 149, 154, 162, 166,
                                                   175, 185, 194, 198, 202, 206, 214, 222, 226, 230};
constexpr int kSteps = 100000;  // 100 001 stored values per field, evenly across [0, 1]

void putFloat(std::vector<char>& bytes, std::size_t offset, float value) {
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

/// Stored values first..last (of kSteps), in every normalized field at once: each must reload to itself. A
/// chunk per case, so the gate spreads the 100 001 points over its workers.
void checkStoredValuesReloadToThemselves(int first, int last) {
    auto processor = std::make_unique<Disrumpo::Processor>();
    REQUIRE(processor->initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::MemoryStream freshStream;
    REQUIRE(processor->getState(&freshStream) == Steinberg::kResultOk);
    const std::vector<char> fresh(freshStream.getData(), freshStream.getData() + freshStream.getSize());
    std::int32_t pointCount = 0;
    std::memcpy(&pointCount, fresh.data() + kCurvePointCountOffset, sizeof(pointCount));
    REQUIRE(pointCount == 2);

    int unstable = 0;
    std::string firstUnstable;
    for (int i = first; i <= last; ++i) {
        const float norm = static_cast<float>(i) / static_cast<float>(kSteps);
        std::vector<char> patched(fresh);
        for (const std::size_t offset : kNormalizedFieldOffsets) {
            putFloat(patched, offset, norm);
        }
        const auto once = reload(*processor, patched);
        const auto twice = reload(*processor, once);
        if (once != twice && unstable++ == 0) {
            firstUnstable =
                "stored " + std::to_string(norm) + ": " + Krate::TestSupport::describeFirstDifference(once, twice);
        }
    }
    INFO(firstUnstable);
    CHECK(unstable == 0);
    processor->terminate();
}

}  // namespace

TEST_CASE("Disrumpo factory presets are fixed points of load and save", "[disrumpo][state]") {
    const std::filesystem::path root = std::filesystem::path(DISRUMPO_RESOURCES_DIR) / "presets";
    auto processor = std::make_unique<Disrumpo::Processor>();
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

TEST_CASE("Disrumpo stored normalized values reload to themselves (0 to 0.25)", "[disrumpo][state]") {
    checkStoredValuesReloadToThemselves(0, 25000);
}

TEST_CASE("Disrumpo stored normalized values reload to themselves (0.25 to 0.5)", "[disrumpo][state]") {
    checkStoredValuesReloadToThemselves(25001, 50000);
}

TEST_CASE("Disrumpo stored normalized values reload to themselves (0.5 to 0.75)", "[disrumpo][state]") {
    checkStoredValuesReloadToThemselves(50001, 75000);
}

TEST_CASE("Disrumpo stored normalized values reload to themselves (0.75 to 1)", "[disrumpo][state]") {
    checkStoredValuesReloadToThemselves(75001, kSteps);
}
