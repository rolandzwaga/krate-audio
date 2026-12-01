// ==============================================================================
// Gradus: process() allocates nothing (audio-thread allocation guard)
// ==============================================================================
// The plugin's real Processor through the shared probe
// (tests/test_helpers/process_allocation_probe.h): block sizes 1 / 64 / 512 and a
// varying sequence, transport and tempo changes, events and every parameter to
// min / max / default, and every factory preset, at 44.1 and 96 kHz. Every
// allocation counted inside process() on the audio thread is a failure.
// tools/lint-process-allocation-probe.js requires this case.
// ==============================================================================

// This binary's one TU with the global allocation-operator replacements the detector counts through.
#include <allocation_operator_overrides.h>

#include "controller/controller.h"
#include "processor/processor.h"
#include "test_helpers/process_allocation_probe.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Gradus_ProcessAllocatesNothing", "[gradus][rt][process-alloc]") {
    Krate::TestSupport::ProcessAllocationHooks<Gradus::Controller, Gradus::Processor> hooks;
    hooks.factoryPresetDir = GRADUS_RESOURCES_DIR "/presets";
    Krate::TestSupport::checkProcessAllocatesNothing(hooks);
}
