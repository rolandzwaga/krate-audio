// ==============================================================================
// Disrumpo: the component-state bytes are pinned (state-path audit T4, route C)
// ==============================================================================
// Processor::getState's layout moves into one free writer (Disrumpo::writeComponentState) that the factory preset
// generator calls too. This case pins the bytes getState writes for a non-default state, so moving the writer cannot
// change a byte. The pin covers every byte BEFORE the 12-byte instance-ID trailer (marker + int64 ID): the ID is
// random per processor instance. Every normalized value is exact in float after denormalization (linear mappings,
// values 0.25 / 0.5 / 0.75 / 1), so the bytes do not depend on fast-math.

#include "plugin_ids.h"
#include "processor/processor.h"

#include <vst_param_changes.h>

#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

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

}  // namespace

TEST_CASE("Disrumpo component state bytes are pinned for a non-default state", "[disrumpo][state]") {
    Disrumpo::Processor proc;
    REQUIRE(proc.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 48000.0;
    setup.maxSamplesPerBlock = kBlock;
    REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc.setActive(static_cast<Steinberg::TBool>(true)) == Steinberg::kResultOk);

    using Disrumpo::BandParamType;
    using Disrumpo::makeBandParamId;
    Krate::Test::ParameterChanges changes;
    changes.addChange(Disrumpo::kInputGainId, 0.25);
    changes.addChange(Disrumpo::kOutputGainId, 0.75);
    changes.addChange(Disrumpo::kGlobalMixId, 0.5);
    changes.addChange(makeBandParamId(1, BandParamType::kBandGain), 0.75);
    changes.addChange(makeBandParamId(0, BandParamType::kBandPan), 0.25);
    changes.addChange(makeBandParamId(2, BandParamType::kBandSolo), 1.0);
    changes.addChange(makeBandParamId(1, BandParamType::kBandBypass), 1.0);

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
    REQUIRE(bytes.size() > kInstanceIdTrailerBytes);
    const std::size_t pinned = bytes.size() - kInstanceIdTrailerBytes;

    // Taken from getState before the writer moved (2026-11-30); re-taken once when the writer began storing
    // normalized fields as values that reload exactly (state-path audit ruling A): the 2 bytes that moved are the
    // sweep envelope release (offset 108) and the env follower release (offset 166), both still at their defaults.
    CHECK(bytes.size() == 18564u);
    CHECK(fnv1a64(bytes, pinned) == 0x9c2915c17c97d275ULL);

    proc.setActive(static_cast<Steinberg::TBool>(false));
    proc.terminate();

    // The pinned state is not the default one.
    Disrumpo::Processor fresh;
    REQUIRE(fresh.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::MemoryStream freshStream;
    REQUIRE(fresh.getState(&freshStream) == Steinberg::kResultOk);
    const std::vector<char> defaults(freshStream.getData(), freshStream.getData() + freshStream.getSize());
    REQUIRE(defaults.size() == bytes.size());
    CHECK(fnv1a64(defaults, pinned) != fnv1a64(bytes, pinned));
    fresh.terminate();
}
