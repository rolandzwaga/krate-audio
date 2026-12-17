// ==============================================================================
// Disrumpo: a default ComponentState is a fresh processor's state (state-path audit T4, route C)
// ==============================================================================
// The processor never starts from ComponentState's initializers (setState seeds the snapshot from the live state),
// so nothing noticed when they drifted from what a fresh processor holds. Anything that builds a ComponentState from
// scratch does: the factory preset generator fills only the fields its definitions name, so every other field must
// already be the processor's default. Every byte before the 12-byte instance-ID trailer must match.

#include "state/component_state.h"
#include "processor/processor.h"

#include "factory_preset_round_trip.h"

#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr std::size_t kInstanceIdTrailerBytes = 12;

std::vector<char> withoutTrailer(Steinberg::MemoryStream& stream) {
    std::vector<char> bytes(stream.getData(), stream.getData() + stream.getSize());
    REQUIRE(bytes.size() > kInstanceIdTrailerBytes);
    bytes.resize(bytes.size() - kInstanceIdTrailerBytes);
    return bytes;
}

}  // namespace

TEST_CASE("Disrumpo default ComponentState writes what a fresh processor saves", "[disrumpo][state]") {
    Disrumpo::Processor fresh;
    REQUIRE(fresh.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::MemoryStream freshStream;
    REQUIRE(fresh.getState(&freshStream) == Steinberg::kResultOk);
    const std::vector<char> processorDefaults = withoutTrailer(freshStream);
    fresh.terminate();

    const auto defaults = std::make_unique<Disrumpo::ComponentState>();
    Steinberg::MemoryStream defaultStream;
    REQUIRE(Disrumpo::writeComponentState(*defaults, 0, &defaultStream) == Steinberg::kResultOk);
    const std::vector<char> structDefaults = withoutTrailer(defaultStream);

    const std::string difference = Krate::TestSupport::describeFirstDifference(processorDefaults, structDefaults);
    CHECK(difference == "");
}

}} // namespace KRATE_UNITY_ID
