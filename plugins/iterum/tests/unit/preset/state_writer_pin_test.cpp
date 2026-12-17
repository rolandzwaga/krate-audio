// ==============================================================================
// Iterum: the component-state bytes are pinned (state-path audit T4, route C)
// ==============================================================================
// Processor::getState's layout moves into one writer that the factory preset generator calls too. This case pins
// the bytes getState writes for a non-default state, so moving the writer cannot change a byte. Every normalized
// value is exact in float after denormalization (the mappings are linear, the values 0.25 / 0.5 / 0.75 / 1), so the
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

std::uint64_t fnv1a64(const std::vector<char>& bytes) {
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (const char c : bytes) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 0x100000001B3ULL;
    }
    return hash;
}

}  // namespace

TEST_CASE("Iterum component state bytes are pinned for a non-default state", "[iterum][state]") {
    Iterum::Processor proc;
    REQUIRE(proc.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 48000.0;
    setup.maxSamplesPerBlock = kBlock;
    REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc.setActive(static_cast<Steinberg::TBool>(true)) == Steinberg::kResultOk);

    Krate::Test::ParameterChanges changes;
    changes.addChange(Iterum::kModeId, 0.0);  // Granular
    changes.addChange(Iterum::kGranularGrainSizeId, 0.5);
    changes.addChange(Iterum::kGranularDensityId, 0.5);
    changes.addChange(Iterum::kGranularDelayTimeId, 0.25);
    changes.addChange(Iterum::kGranularPitchId, 0.75);
    changes.addChange(Iterum::kGranularPitchSprayId, 0.5);
    changes.addChange(Iterum::kGranularReverseProbId, 0.25);
    changes.addChange(Iterum::kGranularFreezeId, 1.0);

    std::vector<float> inL(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> inR(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outL(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlock), 0.0f);
    float* inChannels[2] = {inL.data(), inR.data()};
    float* outChannels[2] = {outL.data(), outR.data()};
    Steinberg::Vst::AudioBusBuffers in{};
    in.numChannels = 2;
    in.channelBuffers32 = inChannels;
    Steinberg::Vst::AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = outChannels;
    Steinberg::Vst::ProcessData data{};
    data.processMode = Steinberg::Vst::kRealtime;
    data.symbolicSampleSize = Steinberg::Vst::kSample32;
    data.numSamples = kBlock;
    data.numInputs = 1;
    data.inputs = &in;
    data.numOutputs = 1;
    data.outputs = &out;
    data.inputParameterChanges = &changes;
    REQUIRE(proc.process(data) == Steinberg::kResultOk);

    Steinberg::MemoryStream stream;
    REQUIRE(proc.getState(&stream) == Steinberg::kResultOk);
    const std::vector<char> bytes(stream.getData(), stream.getData() + stream.getSize());

    // Taken from getState before the writer moved (2026-11-30).
    CHECK(bytes.size() == 720u);
    CHECK(fnv1a64(bytes) == 0x9c3f9e9eb65e1c88ULL);

    proc.setActive(static_cast<Steinberg::TBool>(false));
    proc.terminate();

    // The pinned state is not the default one.
    Iterum::Processor fresh;
    REQUIRE(fresh.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::MemoryStream freshStream;
    REQUIRE(fresh.getState(&freshStream) == Steinberg::kResultOk);
    const std::vector<char> defaults(freshStream.getData(), freshStream.getData() + freshStream.getSize());
    CHECK(defaults != bytes);
    fresh.terminate();
}

}} // namespace KRATE_UNITY_ID
