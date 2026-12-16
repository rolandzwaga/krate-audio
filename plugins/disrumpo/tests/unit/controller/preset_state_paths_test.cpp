// =============================================================================
// One state writer, one apply path (specs/state-path-audit, T8 probe)
// =============================================================================
// The shared probe on Disrumpo's real Controller and Processor, under a host
// component handler that does not answer IComponent, with every parameter at a
// seeded random value. The instance ID at the end of the state names the
// processor, not the patch: a host load adopts it, a browser load keeps its
// own, so the browser-vs-host comparison blanks it.
// =============================================================================

#include "controller/controller.h"
#include "processor/processor.h"

#include "test_helpers/preset_state_paths_probe.h"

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

namespace {

/// Zeroes the instance ID: the stream's last 8 bytes, after the "KRAT" marker (Processor::getState).
void blankInstanceId(std::string& state) {
    constexpr std::int32_t kInstanceIdMarker = 0x4B524154;
    constexpr std::size_t kTrailerBytes = 12;  // int32 marker + int64 ID
    if (state.size() < kTrailerBytes) {
        return;
    }
    std::int32_t marker = 0;
    std::memcpy(&marker, state.data() + state.size() - kTrailerBytes, sizeof marker);
    if (marker == kInstanceIdMarker) {
        std::memset(state.data() + state.size() - 8, 0, 8);
    }
}

}  // namespace

TEST_CASE("Disrumpo_PresetStatePaths", "[disrumpo][presets][state][state-paths]") {
    Krate::TestSupport::PresetStatePathsHooks<Disrumpo::Controller, Disrumpo::Processor> hooks;
    hooks.presetManager = [](Disrumpo::Controller& c, const std::filesystem::path& user,
                             const std::filesystem::path& factory) { return c.presetManagerForTest(user, factory); };
    hooks.normalizeStateForCompare = blankInstanceId;
    // A pending curve value is in getState and a later setState drops it (block-rate T3.29, design 2.3)
    hooks.blockAutomationMoves = true;
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

}} // namespace KRATE_UNITY_ID
