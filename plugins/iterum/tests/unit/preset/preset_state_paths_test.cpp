// =============================================================================
// One state writer, one apply path (specs/state-path-audit, T8 probe)
// =============================================================================
// The shared probe on Iterum's real Controller and Processor, under a host
// component handler that does not answer IComponent (as real hosts build it):
// a browser save writes Processor::getState's bytes, a failed save leaves no
// file, and a browser load applies the preset once, exactly as a host load.
// =============================================================================

#include "controller/controller.h"
#include "processor/processor.h"

#include "test_helpers/preset_state_paths_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Iterum_PresetStatePaths", "[iterum][presets][state][state-paths]") {
    Krate::TestSupport::PresetStatePathsHooks<Iterum::Controller, Iterum::Processor> hooks;
    hooks.presetManager = [](Iterum::Controller& c, const std::filesystem::path& user,
                             const std::filesystem::path& factory) { return c.presetManagerForTest(user, factory); };
    // Iterum delivers through the shared BlockAutomation (block-rate adoption step 3, T3.26)
    hooks.blockAutomationMoves = true;
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

}} // namespace KRATE_UNITY_ID
