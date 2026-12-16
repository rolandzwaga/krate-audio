// ==============================================================================
// Gradus: the component-state bytes are pinned (state-path audit T4, route C)
// ==============================================================================
// Processor::getState's layout moves into one writer that the factory preset generator calls too. This case pins
// the bytes getState writes for a non-default state, so moving the writer cannot change a byte. Every normalized
// value is exact in float after denormalization (0, 0.25, 0.5, 0.75, 1), so the bytes do not depend on fast-math.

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

TEST_CASE("Gradus component state bytes are pinned for a non-default state", "[gradus][vst][state]") {
    Gradus::Processor proc;
    REQUIRE(proc.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 48000.0;
    setup.maxSamplesPerBlock = kBlock;
    REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc.setActive(static_cast<Steinberg::TBool>(true)) == Steinberg::kResultOk);

    Krate::Test::ParameterChanges changes;
    changes.addChange(Gradus::kArpModeId, 0.5);
    changes.addChange(Gradus::kArpGateLengthId, 0.25);
    changes.addChange(Gradus::kArpSwingId, 0.5);
    changes.addChange(Gradus::kArpSlideTimeId, 0.75);
    changes.addChange(Gradus::kArpVelocityLaneStep0Id + 3, 0.5);
    changes.addChange(Gradus::kArpPitchLaneStep0Id, 0.75);
    changes.addChange(Gradus::kArpRatchetLaneLengthId, 0.5);
    changes.addChange(Gradus::kArpFillToggleId, 1.0);
    changes.addChange(Gradus::kArpVelocityLaneSpeedId, 0.5);
    changes.addChange(Gradus::kArpPinFlagStep0Id + 2, 1.0);
    changes.addChange(Gradus::kArpMarkovCell00Id + 8, 0.25);
    changes.addChange(Gradus::kArpVelocityLaneSpeedCurveDepthId, 0.25);
    changes.addChange(Gradus::kArpSequencerNoteLaneStep0Id + 1, 0.5);

    std::vector<float> left(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> right(static_cast<size_t>(kBlock), 0.0f);
    float* channels[2] = {left.data(), right.data()};
    Steinberg::Vst::AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = channels;
    Steinberg::Vst::ProcessData data{};
    data.processMode = Steinberg::Vst::kRealtime;
    data.symbolicSampleSize = Steinberg::Vst::kSample32;
    data.numSamples = kBlock;
    data.numOutputs = 1;
    data.outputs = &out;
    data.inputParameterChanges = &changes;
    REQUIRE(proc.process(data) == Steinberg::kResultOk);

    Steinberg::MemoryStream stream;
    REQUIRE(proc.getState(&stream) == Steinberg::kResultOk);
    const std::vector<char> bytes(stream.getData(), stream.getData() + stream.getSize());

    // Taken from getState before the writer moved (2026-11-30).
    CHECK(bytes.size() == 3336u);
    CHECK(fnv1a64(bytes) == 0x2d1b1ee1be09103aULL);

    proc.setActive(static_cast<Steinberg::TBool>(false));
    proc.terminate();

    // The pinned state is not the default one.
    Gradus::Processor fresh;
    REQUIRE(fresh.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::MemoryStream freshStream;
    REQUIRE(fresh.getState(&freshStream) == Steinberg::kResultOk);
    const std::vector<char> defaults(freshStream.getData(), freshStream.getData() + freshStream.getSize());
    CHECK(defaults != bytes);
    fresh.terminate();
}

}} // namespace KRATE_UNITY_ID
