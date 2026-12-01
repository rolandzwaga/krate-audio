// ==============================================================================
// Disrumpo: process() allocates nothing (audio-thread allocation guard)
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

TEST_CASE("Disrumpo_ProcessAllocatesNothing", "[disrumpo][rt][process-alloc]") {
    Krate::TestSupport::ProcessAllocationHooks<Disrumpo::Controller, Disrumpo::Processor> hooks;
    hooks.factoryPresetDir = DISRUMPO_RESOURCES_DIR "/presets";
    Krate::TestSupport::checkProcessAllocatesNothing(hooks);
}
