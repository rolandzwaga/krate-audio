// ==============================================================================
// Factory kits come back from the processor's kit-preset writer unchanged (state-path audit T4)
// ==============================================================================
// tools/membrum_preset_generator.cpp saves what the real Processor's kit-preset writer returns (kKitPresetKind with
// the kit's UI mode). Every shipped kit, loaded into the real Processor and saved as a kit preset, must come back byte
// for byte: a factory kit is a fixed point of load and save. (test_factory_kit_state_pin.cpp pins the getState bytes
// against digests; this compares the kit-preset save with the file itself.)

#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/state_codec.h"
#include "membrum_processor_rig.h"

#include "factory_preset_round_trip.h"

#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <filesystem>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using Membrum::kKitPresetKind;
namespace State = Membrum::State;

namespace {

std::filesystem::path kitPresetRoot()
{
    auto cur = std::filesystem::current_path();
    for (int i = 0; i < 8; ++i)
    {
        const auto candidate = cur / "plugins" / "membrum" / "resources" / "presets" / "Kit Presets";
        if (std::filesystem::exists(candidate))
            return candidate;
        if (!cur.has_parent_path() || cur.parent_path() == cur)
            break;
        cur = cur.parent_path();
    }
    return {};
}

constexpr int32 kBlock = 256;

/// Processor::setState(chunk), one process() block (the load is applied on the audio thread), then the kit-preset
/// save with the kit's own UI mode.
std::vector<char> kitPresetAfterLoad(const std::vector<char>& chunk, bool& loaded)
{
    Membrum::Processor proc;
    REQUIRE(proc.initialize(nullptr) == kResultOk);
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = kBlock;
    setup.sampleRate = 48000.0;
    REQUIRE(proc.setupProcessing(setup) == kResultOk);
    REQUIRE(proc.setActive(true) == kResultOk);

    std::vector<char> in(chunk);
    State::KitSnapshot asFiled;
    {
        MemoryStream peek(in.data(), static_cast<TSize>(in.size()));
        REQUIRE(State::readComponentState(&peek, asFiled) == kResultOk);
        REQUIRE(asFiled.hasSession);
    }
    MemoryStream load(in.data(), static_cast<TSize>(in.size()));
    loaded = proc.setState(&load) == kResultOk;

    std::array<float, kBlock> outL{};
    std::array<float, kBlock> outR{};
    Membrum::TestRig::OutputBuses bus(outL.data(), outR.data(), kBlock);
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kBlock;
    bus.attach(data);
    proc.process(data);

    MemoryStream out;
    REQUIRE(proc.writeSubPresetForTest(kKitPresetKind, asFiled.uiMode, &out) == kResultOk);
    std::vector<char> bytes(out.getData(), out.getData() + out.getSize());

    proc.setActive(false);
    proc.terminate();
    return bytes;
}

}  // namespace

TEST_CASE("Membrum factory kits come back from the kit-preset writer unchanged", "[preset][factory][state]")
{
    const std::filesystem::path root = kitPresetRoot();
    REQUIRE_FALSE(root.empty());
    const auto presets = Krate::TestSupport::findFactoryPresets(root);
    REQUIRE(presets.size() == 20u);

    for (const auto& file : presets)
    {
        INFO(file.lexically_relative(root).generic_string());
        const auto bytes = Krate::TestSupport::readComponentChunk(file);
        REQUIRE_FALSE(bytes.empty());

        bool loaded = false;
        const auto state = kitPresetAfterLoad(bytes, loaded);
        CHECK(loaded);
        const std::string difference = Krate::TestSupport::describeFirstDifference(bytes, state);
        CHECK(difference == "");
    }
}

}} // namespace KRATE_UNITY_ID
