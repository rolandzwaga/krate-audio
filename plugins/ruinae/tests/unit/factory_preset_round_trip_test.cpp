// ==============================================================================
// Factory presets come back from Processor::getState unchanged (state-path audit F4, fix plan T4.1)
// ==============================================================================
// tools/ruinae_preset_generator.cpp saves what Processor::getState returns. Every shipped preset, loaded into the
// real Processor, must come back from getState byte for byte: a factory preset is a fixed point of load and save.

#include "processor/processor.h"

#include "factory_preset_round_trip.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Ruinae factory presets come back from getState unchanged", "[ruinae][vst][state][preset]") {
    const std::filesystem::path root = std::filesystem::path(RUINAE_RESOURCES_DIR) / "presets";
    const auto presets = Krate::TestSupport::findFactoryPresets(root);
    REQUIRE(presets.size() == 168u);

    for (const auto& file : presets) {
        INFO(file.lexically_relative(root).generic_string());
        const auto bytes = Krate::TestSupport::readComponentChunk(file);
        REQUIRE_FALSE(bytes.empty());

        bool loaded = false;
        const auto state = Krate::TestSupport::roundTripThroughProcessor<Ruinae::Processor>(bytes, loaded);
        CHECK(loaded);
        const std::string difference = Krate::TestSupport::describeFirstDifference(bytes, state);
        CHECK(difference == "");
    }
}

}} // namespace KRATE_UNITY_ID
