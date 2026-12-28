// ==============================================================================
// Membrum - the state fingerprint (specs/krate-demo-phase27 FR-065)
// ==============================================================================
// Hidden: run by name, with the path of the file to write in KRATE_STATE_FINGERPRINT_OUT (state_fingerprint_probe.h).
// ==============================================================================

#include "controller/controller.h"
#include "processor/processor.h"

#include "test_helpers/state_fingerprint_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Membrum_StateFingerprint", "[.][state-fingerprint]") {
    Krate::TestSupport::StateFingerprintHooks<::Membrum::Controller, ::Membrum::Processor> hooks;
    hooks.preset = std::filesystem::path(MEMBRUM_RESOURCES_DIR) / "presets/Kit Presets/Acoustic/Jazz Brushes.vstpreset";
    Krate::TestSupport::writeStateFingerprint(hooks);
}

}} // namespace KRATE_UNITY_ID
