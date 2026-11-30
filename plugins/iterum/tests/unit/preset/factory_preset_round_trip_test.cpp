// ==============================================================================
// Factory presets come back from Processor::getState unchanged (state-path audit F4, fix plan T4.1)
// ==============================================================================
// tools/preset_generator.cpp writes the component state by hand. Every shipped preset, loaded into the real
// Processor, must come back from getState byte for byte, so the generator cannot drift from the processor's format.

#include "processor/processor.h"

#include "factory_preset_round_trip.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

TEST_CASE("Iterum factory presets come back from getState unchanged", "[iterum][state][preset]") {
    const std::filesystem::path root = std::filesystem::path(ITERUM_RESOURCES_DIR) / "presets";
    const auto presets = Krate::TestSupport::findFactoryPresets(root);
    REQUIRE(presets.size() == 101u);

    for (const auto& file : presets) {
        INFO(file.lexically_relative(root).generic_string());
        const auto bytes = Krate::TestSupport::readComponentChunk(file);
        REQUIRE_FALSE(bytes.empty());

        bool loaded = false;
        const auto state = Krate::TestSupport::roundTripThroughProcessor<Iterum::Processor>(bytes, loaded);
        CHECK(loaded);
        const std::string difference = Krate::TestSupport::describeFirstDifference(bytes, state);
        CHECK(difference == "");
    }
}
