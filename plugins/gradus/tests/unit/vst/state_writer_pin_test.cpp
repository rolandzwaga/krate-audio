// ==============================================================================
// Gradus: the component-state bytes are pinned (state-path audit T4, route C)
// ==============================================================================
// Processor::getState's layout moves into one writer that the factory preset generator calls too. This case pins
// the bytes getState writes for a non-default state, so moving the writer cannot change a byte. Every normalized
// value is exact in float after denormalization (0, 0.25, 0.5, 0.75, 1), so the bytes do not depend on fast-math.

#include "parameters/arpeggiator_params.h"
#include "parameters/component_state.h"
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

// Gradus audit GRA-066: the instance's seed ends the state, behind the speed curves of the two last lanes, which a
// state without a seed writes only when one is in use.
TEST_CASE("Gradus component state: the random seed follows the late speed curves", "[gradus][vst][state]") {
    constexpr size_t kLastCurve = Gradus::kSpeedCurveLaneCount - 1;
    const auto written = [](const Gradus::ArpeggiatorParams& params) {
        Steinberg::MemoryStream stream;
        REQUIRE(Gradus::writeComponentState(params, &stream) == Steinberg::kResultOk);
        return std::vector<char>(stream.getData(), stream.getData() + stream.getSize());
    };

    for (const bool curveInUse : {false, true}) {
        for (const std::uint32_t seed : {0u, 1u, 0xFFFFFFFFu}) {
            INFO("a curve in use: " << curveInUse << ", seed " << seed);
            Gradus::ArpeggiatorParams params;
            Gradus::makeFreshArpState(params);
            params.randomSeed = seed;
            params.speedCurves[kLastCurve].enabled = curveInUse;
            std::vector<char> bytes = written(params);
            CHECK((bytes.size() == 3336u) == (!curveInUse && seed == 0));

            Gradus::ArpeggiatorParams read;
            Gradus::makeFreshArpState(read);
            Steinberg::MemoryStream stream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
            REQUIRE(Gradus::readComponentState(&stream, read));
            CHECK(read.randomSeed == seed);
            CHECK(read.speedCurves == params.speedCurves);
            CHECK(written(read) == bytes);
        }
    }
}

}} // namespace KRATE_UNITY_ID
