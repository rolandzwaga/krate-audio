// =============================================================================
// One state writer, one apply path (specs/state-path-audit, T8 probe)
// =============================================================================
// The shared probe on Profundum's real Controller and Processor, under a host
// component handler that does not answer IComponent (as real hosts build it),
// with every parameter at a seeded random value.
// =============================================================================

#include "controller/controller.h"
#include "processor/processor.h"

#include "test_helpers/preset_state_paths_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

TEST_CASE("Profundum_PresetStatePaths", "[profundum][browser][state-paths]") {
    Krate::TestSupport::PresetStatePathsHooks<::Profundum::Controller, ::Profundum::Processor> hooks;
    hooks.presetManager = [](::Profundum::Controller& c, const std::filesystem::path& user,
                             const std::filesystem::path& factory) {
        c.replacePresetManagerForTest(user, factory);
        return c.presetManagerForTest();
    };
    Krate::TestSupport::checkPresetStatePaths(hooks);
}
