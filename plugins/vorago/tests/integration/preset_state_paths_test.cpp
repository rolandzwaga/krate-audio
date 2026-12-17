// =============================================================================
// One state writer, one apply path (specs/state-path-audit, T8 probe)
// =============================================================================
// The shared probe on Vorago's real Controller and Processor, under a host
// component handler that does not answer IComponent (as real hosts build it),
// with every parameter at a seeded random value.
//
// NAMESPACE HAZARD (vorago_test_fixture.h): plugin types are spelled ::Vorago::.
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

TEST_CASE("Vorago_PresetStatePaths", "[vorago][presets][state][state-paths]") {
    Krate::TestSupport::PresetStatePathsHooks<::Vorago::Controller, ::Vorago::Processor> hooks;
    hooks.presetManager = [](::Vorago::Controller& c, const std::filesystem::path& user,
                             const std::filesystem::path& factory) {
        c.replacePresetManagerForTest(user, factory);
        return c.presetManagerForTest();
    };
    // Block-rate T3.6 (design 2.3): the processor delivers through BlockAutomation with real policies, so a value
    // flushed in a zero-length call is in the next getState, and a load wins over a pending host point.
    hooks.blockAutomationMoves = true;
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

}} // namespace KRATE_UNITY_ID
