// ==============================================================================
// Disrumpo: the component-state bytes are pinned (state-path audit T4, route C; T9.1)
// ==============================================================================
// Disrumpo::writeComponentState is the one writer of the component-state layout: Processor::getState and the factory
// preset generator both call it. This case pins the bytes it writes for a non-default state, so changing the writer
// cannot change a byte unnoticed. The state is built directly as a ComponentState (a fresh processor's state,
// component_state_defaults_test, with the fields below set in the state's own units), never through parameters:
// a parameter's normalized -> plain conversion can land an ulp apart under fast-math (the clang-cl proxy, T9.1), and
// from v14 the writer converts nothing, so the pinned bytes do not depend on the FP mode. The pin covers every byte
// BEFORE the 12-byte instance-ID trailer (marker + int64 ID).
// ==============================================================================

#include "plugin_ids.h"
#include "state/component_state.h"

#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr std::size_t kInstanceIdTrailerBytes = 12;

std::uint64_t fnv1a64(const std::vector<char>& bytes, std::size_t count) {
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (std::size_t i = 0; i < count; ++i) {
        hash ^= static_cast<unsigned char>(bytes[i]);
        hash *= 0x100000001B3ULL;
    }
    return hash;
}

std::vector<char> written(const Disrumpo::ComponentState& s) {
    Steinberg::MemoryStream stream;
    REQUIRE(Disrumpo::writeComponentState(s, 0, &stream) == Steinberg::kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

}  // namespace

TEST_CASE("Disrumpo component state bytes are pinned for a non-default state", "[disrumpo][state]") {
    // The edits the pin was first taken with, as parameter changes on a processor (input gain 0.25, output gain 0.75,
    // mix 0.5, band 1 gain 0.75, band 0 pan 0.25, band 2 solo, band 1 bypass), in the state's units.
    Disrumpo::ComponentState s;
    s.inputGain = 0.25f;
    s.outputGain = 0.75f;
    s.globalMix = 0.5f;
    s.bandStates[1].gainDb = 12.0f;  // -24 + 0.75 * 48 dB
    s.bandStates[0].pan = -0.5f;     // -1 + 0.25 * 2
    s.bandStates[2].solo = true;
    s.bandStates[1].bypass = true;

    const std::vector<char> bytes = written(s);
    REQUIRE(bytes.size() > kInstanceIdTrailerBytes);
    const std::size_t pinned = bytes.size() - kInstanceIdTrailerBytes;

    // Taken for v14 (one unit per field, T9.1) from this explicit state. Until T9.1 the pin was of Processor::getState
    // after the edits ran as parameter changes through one block; under the clang-cl fast-math proxy that path
    // landed some fields an ulp apart, so the pin now covers the writer alone. The layout and the size did not change.
    // Re-taken once more when Sweep Width's default became the one constant kSweepWidthDefaultNorm (2/7, was 0.286):
    // the 4 bytes of the sweep width at offset 81.
    CHECK(bytes.size() == 18564u);
    CHECK(fnv1a64(bytes, pinned) == 0xd6ab6a43a99c7ba7ULL);

    // The pinned state is not the default one.
    const std::vector<char> defaults = written(Disrumpo::ComponentState{});
    REQUIRE(defaults.size() == bytes.size());
    CHECK(fnv1a64(defaults, pinned) != fnv1a64(bytes, pinned));
}

}} // namespace KRATE_UNITY_ID
