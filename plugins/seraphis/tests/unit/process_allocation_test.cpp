// ==============================================================================
// Seraphis: process() allocates nothing (audio-thread allocation guard)
// ==============================================================================
// The plugin's real Processor through the shared probe
// (tests/test_helpers/process_allocation_probe.h): block sizes 1 / 64 / 512 and a
// varying sequence, transport and tempo changes, events and every parameter to
// min / max / default, and every factory preset, at 44.1 and 96 kHz. Every
// allocation counted inside process() on the audio thread is a failure.
// tools/lint-process-allocation-probe.js requires this case.
// ==============================================================================

#include "controller/controller.h"
#include "processor/processor.h"
#include "test_helpers/process_allocation_probe.h"

#include <catch2/catch_test_macros.hpp>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Seraphis_ProcessAllocatesNothing", "[seraphis][rt][process-alloc]") {
    Krate::TestSupport::ProcessAllocationHooks<Seraphis::Controller, Seraphis::Processor> hooks;
    hooks.factoryPresetDir = SERAPHIS_RESOURCES_DIR "/presets";
    Krate::TestSupport::checkProcessAllocatesNothing(hooks);
}

}} // namespace KRATE_UNITY_ID
