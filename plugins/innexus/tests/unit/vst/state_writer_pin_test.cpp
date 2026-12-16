// ==============================================================================
// Innexus: the component-state bytes are pinned (state-path audit T4, route C)
// ==============================================================================
// Processor::getState's layout moves into one free writer (Innexus::writeComponentState) fed by captureState, and the
// factory preset generator calls the same writer. This case pins the bytes getState writes for a non-default state,
// so the move cannot change a byte. The pin covers every byte BEFORE the 12-byte instance-ID trailer (the ID is per
// instance). Every value is stored normalized as given and written exactly (x2, x2-1 of 0.25 / 0.5 / 0.75), so the
// bytes do not depend on fast-math.

#include "plugin_ids.h"
#include "processor/processor.h"

#include <vst_param_changes.h>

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

constexpr Steinberg::int32 kBlock = 256;
constexpr std::size_t kInstanceIdTrailerBytes = 12;

std::uint64_t fnv1a64(const std::vector<char>& bytes, std::size_t count) {
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (std::size_t i = 0; i < count; ++i) {
        hash ^= static_cast<unsigned char>(bytes[i]);
        hash *= 0x100000001B3ULL;
    }
    return hash;
}

std::vector<char> stateOf(Innexus::Processor& proc) {
    Steinberg::MemoryStream stream;
    REQUIRE(proc.getState(&stream) == Steinberg::kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

}  // namespace

TEST_CASE("Innexus component state bytes are pinned for a non-default state", "[innexus][vst][state]") {
    Innexus::Processor proc;
    REQUIRE(proc.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 48000.0;
    setup.maxSamplesPerBlock = kBlock;
    REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc.setActive(static_cast<Steinberg::TBool>(true)) == Steinberg::kResultOk);

    Krate::Test::ParameterChanges changes;
    changes.addChange(Innexus::kHarmonicLevelId, 0.75);
    changes.addChange(Innexus::kResidualLevelId, 0.25);
    changes.addChange(Innexus::kResidualBrightnessId, 0.25);
    changes.addChange(Innexus::kMorphPositionId, 0.5);
    changes.addChange(Innexus::kStereoSpreadId, 0.5);
    changes.addChange(Innexus::kMod1DepthId, 0.25);
    changes.addChange(Innexus::kWarmthId, 0.5);
    changes.addChange(Innexus::kCouplingId, 0.75);
    changes.addChange(Innexus::kBodyMixId, 0.75);

    std::vector<float> outL(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlock), 0.0f);
    float* outChannels[2] = {outL.data(), outR.data()};
    Steinberg::Vst::AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = outChannels;
    Steinberg::Vst::ProcessData data{};
    data.processMode = Steinberg::Vst::kRealtime;
    data.symbolicSampleSize = Steinberg::Vst::kSample32;
    data.numSamples = kBlock;
    data.numOutputs = 1;
    data.outputs = &out;
    data.inputParameterChanges = &changes;
    REQUIRE(proc.process(data) == Steinberg::kResultOk);

    const std::vector<char> bytes = stateOf(proc);
    REQUIRE(bytes.size() > kInstanceIdTrailerBytes);
    const std::size_t pinned = bytes.size() - kInstanceIdTrailerBytes;

    // Taken from getState after the T9.8 format step (2026-12-01): version 3, the M2 levels normalized (0.75 /
    // 0.25 / 0.25 where version 2 wrote 1.5 / 0.5 / -0.5); the size is unchanged.
    // Block-rate T6.17 (BR-059, ruling R23 (b)): version 4 has version 3's layout, so the same bytes with the
    // version word read as 3 still hash to the T9.8 pin.
    CHECK(bytes.size() == 677u);
    CHECK(static_cast<unsigned char>(bytes[0]) == 4u);
    std::vector<char> asVersion3 = bytes;
    asVersion3[0] = 3;
    CHECK(fnv1a64(asVersion3, pinned) == 0x7a216af7762ff95dULL);

    proc.setActive(static_cast<Steinberg::TBool>(false));
    proc.terminate();

    // The pinned state is not the default one.
    Innexus::Processor fresh;
    REQUIRE(fresh.initialize(nullptr) == Steinberg::kResultOk);
    const std::vector<char> defaults = stateOf(fresh);
    REQUIRE(defaults.size() == bytes.size());
    CHECK(fnv1a64(defaults, pinned) != fnv1a64(bytes, pinned));
    fresh.terminate();
}

}} // namespace KRATE_UNITY_ID
