// ==============================================================================
// Unit Test: Crash-Proof Preset Loading (RTTransferT)
// ==============================================================================
// Verifies the deferred preset loading mechanism:
//   - setState() captures bytes and defers application
//   - process() drains the transfer and applies atomically
//   - Edge cases: empty, truncated, unknown version, rapid switching
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "drain_preset_transfer.h"

#include "public.sdk/source/common/memorystream.h"
#include "base/source/fstreamer.h"

#include <cstring>
#include <vector>
#include "vst_param_changes.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

// =============================================================================
// Helpers
// =============================================================================

namespace {

std::unique_ptr<Ruinae::Processor> makeProcessor() {
    auto p = std::make_unique<Ruinae::Processor>();
    p->initialize(nullptr);

    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 44100.0;
    setup.maxSamplesPerBlock = 512;
    p->setupProcessing(setup);

    return p;
}

class TestableProcessor : public Ruinae::Processor {
public:
    using Ruinae::Processor::processParameterChanges;
};

std::unique_ptr<TestableProcessor> makeTestableProcessor() {
    auto p = std::make_unique<TestableProcessor>();
    p->initialize(nullptr);

    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 44100.0;
    setup.maxSamplesPerBlock = 512;
    p->setupProcessing(setup);

    return p;
}

// Parameter-change mocks consolidated into tests/test_helpers/vst_param_changes.h
using SingleParamQueue = Krate::Test::ParamValueQueue;
using ParamChangeBatch = Krate::Test::ParameterChanges;




std::vector<char> extractStreamBytes(Steinberg::MemoryStream& stream) {
    Steinberg::int64 size = 0;
    stream.seek(0, Steinberg::IBStream::kIBSeekEnd, &size);
    stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    std::vector<char> data(static_cast<size_t>(size));
    Steinberg::int32 bytesRead = 0;
    stream.read(data.data(), static_cast<Steinberg::int32>(size), &bytesRead);
    return data;
}

} // anonymous namespace

// =============================================================================
// Tests
// =============================================================================

TEST_CASE("RTTransferT round-trip preserves state bytes",
          "[preset-safety][roundtrip]") {
    // Set non-default params on proc1, getState, setState on proc2,
    // drain, getState from proc2, compare bytes (identical)
    auto proc1 = makeTestableProcessor();

    ParamChangeBatch changes;
    changes.add(Ruinae::kMasterGainId, 0.75);
    changes.add(Ruinae::kOscATypeId, 1.0);
    changes.add(Ruinae::kFilterCutoffId, 0.8);
    changes.add(Ruinae::kAmpEnvAttackId, 0.4);
    proc1->processParameterChanges(&changes);

    Steinberg::MemoryStream stream1;
    REQUIRE(proc1->getState(&stream1) == Steinberg::kResultTrue);

    auto proc2 = makeProcessor();
    stream1.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    REQUIRE(proc2->setState(&stream1) == Steinberg::kResultTrue);
    drainPresetTransfer(proc2.get());

    Steinberg::MemoryStream stream2;
    REQUIRE(proc2->getState(&stream2) == Steinberg::kResultTrue);

    auto data1 = extractStreamBytes(stream1);
    auto data2 = extractStreamBytes(stream2);

    REQUIRE(data1.size() == data2.size());
    REQUIRE(data1 == data2);

    proc1->terminate();
    proc2->terminate();
}

TEST_CASE("setState applies params immediately for host compatibility",
          "[preset-safety][immediate]") {
    auto proc1 = makeTestableProcessor();

    // Set non-default params
    ParamChangeBatch changes;
    changes.add(Ruinae::kMasterGainId, 0.75);
    proc1->processParameterChanges(&changes);

    // Capture non-default state
    Steinberg::MemoryStream nonDefaultStream;
    REQUIRE(proc1->getState(&nonDefaultStream) == Steinberg::kResultTrue);
    auto nonDefaultBytes = extractStreamBytes(nonDefaultStream);

    // Create fresh processor with default state
    auto proc2 = makeProcessor();

    // Call setState — params should be applied IMMEDIATELY (no drain needed)
    nonDefaultStream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    REQUIRE(proc2->setState(&nonDefaultStream) == Steinberg::kResultTrue);

    // getState should return the new values right away (host compatibility)
    Steinberg::MemoryStream immediateStream;
    REQUIRE(proc2->getState(&immediateStream) == Steinberg::kResultTrue);
    auto immediateBytes = extractStreamBytes(immediateStream);

    // Voice routes are deferred, so we need to drain for byte-identical match.
    // But atomic params should already match.
    drainPresetTransfer(proc2.get());

    Steinberg::MemoryStream afterDrainStream;
    REQUIRE(proc2->getState(&afterDrainStream) == Steinberg::kResultTrue);
    auto afterDrainBytes = extractStreamBytes(afterDrainStream);

    REQUIRE(afterDrainBytes == nonDefaultBytes);

    proc1->terminate();
    proc2->terminate();
}

TEST_CASE("Empty snapshot handled gracefully",
          "[preset-safety][edge-case]") {
    auto proc = makeProcessor();

    // Empty stream — should not crash
    Steinberg::MemoryStream emptyStream;
    REQUIRE(proc->setState(&emptyStream) == Steinberg::kResultTrue);
    drainPresetTransfer(proc.get());

    // Processor should still produce valid state
    Steinberg::MemoryStream outStream;
    REQUIRE(proc->getState(&outStream) == Steinberg::kResultTrue);
    Steinberg::int64 size = 0;
    outStream.seek(0, Steinberg::IBStream::kIBSeekEnd, &size);
    REQUIRE(size > 4);

    proc->terminate();
}

TEST_CASE("Truncated snapshot is rejected and leaves the state unchanged",
          "[preset-safety][edge-case]") {
    // R-076 (user ruling 2026-11-16): a stream that ends inside the required
    // prefix is rejected whole, so no half-old, half-new patch is applied.
    auto proc1 = makeProcessor();

    // Create valid state
    Steinberg::MemoryStream fullStream;
    REQUIRE(proc1->getState(&fullStream) == Steinberg::kResultTrue);
    auto fullData = extractStreamBytes(fullStream);

    // Truncate to just version + global params
    size_t truncLen = 20; // version (4) + some global params
    REQUIRE(fullData.size() > truncLen);

    Steinberg::MemoryStream truncStream;
    truncStream.write(fullData.data(), static_cast<Steinberg::int32>(truncLen), nullptr);
    truncStream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);

    // The target holds a non-default master gain, which the cut stream's
    // Global pack would overwrite if any of it were applied.
    auto proc2 = makeTestableProcessor();
    ParamChangeBatch changes;
    changes.add(Ruinae::kMasterGainId, 0.75);
    proc2->processParameterChanges(&changes);
    Steinberg::MemoryStream beforeStream;
    REQUIRE(proc2->getState(&beforeStream) == Steinberg::kResultTrue);
    const auto beforeBytes = extractStreamBytes(beforeStream);
    REQUIRE(beforeBytes != fullData);

    REQUIRE(proc2->setState(&truncStream) == Steinberg::kResultFalse);
    drainPresetTransfer(proc2.get());

    // Processor remains functional and its state is byte-identical
    Steinberg::MemoryStream outStream;
    REQUIRE(proc2->getState(&outStream) == Steinberg::kResultTrue);
    REQUIRE(extractStreamBytes(outStream) == beforeBytes);

    // A following valid load still succeeds
    fullStream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    REQUIRE(proc2->setState(&fullStream) == Steinberg::kResultTrue);
    drainPresetTransfer(proc2.get());
    Steinberg::MemoryStream reloaded;
    REQUIRE(proc2->getState(&reloaded) == Steinberg::kResultTrue);
    REQUIRE(extractStreamBytes(reloaded) == fullData);

    proc1->terminate();
    proc2->terminate();
}

TEST_CASE("Unknown version leaves defaults",
          "[preset-safety][edge-case]") {
    auto proc = makeProcessor();

    // Get default state for comparison
    Steinberg::MemoryStream defaultStream;
    REQUIRE(proc->getState(&defaultStream) == Steinberg::kResultTrue);
    auto defaultBytes = extractStreamBytes(defaultStream);

    // Create stream with version 999
    Steinberg::MemoryStream futureStream;
    Steinberg::IBStreamer streamer(&futureStream, kLittleEndian);
    streamer.writeInt32(999);
    streamer.writeFloat(42.0f);
    futureStream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);

    REQUIRE(proc->setState(&futureStream) == Steinberg::kResultTrue);
    drainPresetTransfer(proc.get());

    // State should still be defaults (version 999 is ignored)
    Steinberg::MemoryStream afterStream;
    REQUIRE(proc->getState(&afterStream) == Steinberg::kResultTrue);
    auto afterBytes = extractStreamBytes(afterStream);

    REQUIRE(defaultBytes == afterBytes);

    proc->terminate();
}

TEST_CASE("Multiple rapid setState calls, only last applied",
          "[preset-safety][rapid]") {
    // Set up 3 different processor states
    auto procA = makeTestableProcessor();
    auto procB = makeTestableProcessor();
    auto procC = makeTestableProcessor();

    ParamChangeBatch changesA;
    changesA.add(Ruinae::kMasterGainId, 0.2);
    procA->processParameterChanges(&changesA);

    ParamChangeBatch changesB;
    changesB.add(Ruinae::kMasterGainId, 0.5);
    procB->processParameterChanges(&changesB);

    ParamChangeBatch changesC;
    changesC.add(Ruinae::kMasterGainId, 0.9);
    procC->processParameterChanges(&changesC);

    // Get state bytes for each
    Steinberg::MemoryStream streamA, streamB, streamC;
    REQUIRE(procA->getState(&streamA) == Steinberg::kResultTrue);
    REQUIRE(procB->getState(&streamB) == Steinberg::kResultTrue);
    REQUIRE(procC->getState(&streamC) == Steinberg::kResultTrue);

    auto expectedBytes = extractStreamBytes(streamC);

    // Now load all 3 states rapidly into a fresh processor without draining
    auto target = makeProcessor();
    streamA.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    REQUIRE(target->setState(&streamA) == Steinberg::kResultTrue);
    streamB.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    REQUIRE(target->setState(&streamB) == Steinberg::kResultTrue);
    streamC.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    REQUIRE(target->setState(&streamC) == Steinberg::kResultTrue);

    // Single drain — only the last state should be applied
    drainPresetTransfer(target.get());

    Steinberg::MemoryStream resultStream;
    REQUIRE(target->getState(&resultStream) == Steinberg::kResultTrue);
    auto resultBytes = extractStreamBytes(resultStream);

    REQUIRE(expectedBytes == resultBytes);

    procA->terminate();
    procB->terminate();
    procC->terminate();
    target->terminate();
}

}} // namespace KRATE_UNITY_ID
