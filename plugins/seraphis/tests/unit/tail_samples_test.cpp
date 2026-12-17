// ==============================================================================
// Seraphis - the tail the processor reports (block-rate audit BR-136, T6.12)
// ==============================================================================
// Seraphis's reverb tail is by design near-infinite and the processor never asserts silence, so getTailSamples()
// reports kInfiniteTail at every rate (shared-design 2.6, tailSamplesFromSeconds). Before T6.12 the SDK default
// (kNoTail, 0) was reported.
// ==============================================================================

#include "processor/processor.h"
#include "seraphis_test_fixture.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <catch2/catch_test_macros.hpp>

#include <initializer_list>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Seraphis_TailSamples", "[seraphis][processor][tail][BR-136]") {
    for (const double rate : {44100.0, 192000.0}) {
        INFO("sample rate " << rate);
        SeraphisTest::ProcessorFixture fx;
        REQUIRE(fx.prepare(rate, 512) == Steinberg::kResultOk);
        CHECK(fx.proc->getTailSamples() == Steinberg::Vst::kInfiniteTail);
        REQUIRE(fx.proc->setActive(false) == Steinberg::kResultOk);
        REQUIRE(fx.proc->terminate() == Steinberg::kResultOk);
    }
}

}} // namespace KRATE_UNITY_ID
