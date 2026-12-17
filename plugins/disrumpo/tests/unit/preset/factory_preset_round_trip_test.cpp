// ==============================================================================
// Factory presets come back from Processor::getState unchanged (state-path audit F4, fix plan T4.1)
// ==============================================================================
// tools/disrumpo_preset_generator.cpp saves what Processor::getState returns, minus the 12-byte instance-ID
// trailer (a factory preset names no instance). Every shipped preset, loaded into the real Processor, must come back
// from getState byte for byte with that trailer cut the same way: a factory preset is a fixed point of load and save.

#include "state/component_state.h"
#include "processor/processor.h"

#include "factory_preset_round_trip.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Disrumpo factory presets come back from getState unchanged", "[disrumpo][state][preset]") {
    const std::filesystem::path root = std::filesystem::path(DISRUMPO_RESOURCES_DIR) / "presets";
    const auto presets = Krate::TestSupport::findFactoryPresets(root);
    REQUIRE(presets.size() == 120u);

    constexpr std::size_t kInstanceIdTrailerBytes = 12;
    for (const auto& file : presets) {
        INFO(file.lexically_relative(root).generic_string());
        const auto bytes = Krate::TestSupport::readComponentChunk(file);
        REQUIRE_FALSE(bytes.empty());

        bool loaded = false;
        auto state = Krate::TestSupport::roundTripThroughProcessor<Disrumpo::Processor>(bytes, loaded);
        CHECK(loaded);
        REQUIRE(state.size() > kInstanceIdTrailerBytes);
        std::int32_t marker = 0;
        std::memcpy(&marker, state.data() + state.size() - kInstanceIdTrailerBytes, sizeof(marker));
        REQUIRE(marker == Disrumpo::kInstanceIdMarker);
        state.resize(state.size() - kInstanceIdTrailerBytes);
        const std::string difference = Krate::TestSupport::describeFirstDifference(bytes, state);
        CHECK(difference == "");
    }
}

}} // namespace KRATE_UNITY_ID
