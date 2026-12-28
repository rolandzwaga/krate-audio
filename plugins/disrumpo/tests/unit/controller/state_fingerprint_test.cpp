// ==============================================================================
// Disrumpo - the state fingerprint (specs/krate-demo-phase27 FR-065)
// ==============================================================================
// Hidden: run by name, with the path of the file to write in KRATE_STATE_FINGERPRINT_OUT (state_fingerprint_probe.h).
// ==============================================================================

#include "controller/controller.h"
#include "processor/processor.h"
#include "state/component_state.h"

#include "test_helpers/state_fingerprint_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Disrumpo_StateFingerprint", "[.][state-fingerprint]") {
    Krate::TestSupport::StateFingerprintHooks<::Disrumpo::Controller, ::Disrumpo::Processor> hooks;
    hooks.preset = std::filesystem::path(DISRUMPO_RESOURCES_DIR) / "presets/Bass/Dirty_Sub.vstpreset";
    hooks.normalizeProcessorState = [](std::string& state) {
        Krate::TestSupport::blankInstanceIdTrailer(state, ::Disrumpo::kInstanceIdMarker);
    };
    Krate::TestSupport::writeStateFingerprint(hooks);
}

}} // namespace KRATE_UNITY_ID
