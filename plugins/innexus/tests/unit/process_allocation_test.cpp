// ==============================================================================
// Innexus: process() allocates nothing (audio-thread allocation guard)
// ==============================================================================
// The plugin's real Processor through the shared probe
// (tests/test_helpers/process_allocation_probe.h): block sizes 1 / 64 / 512 and a
// varying sequence, transport and tempo changes, events and every parameter to
// min / max / default, and every factory preset, at 44.1 and 96 kHz. Every
// allocation counted inside process() on the audio thread is a failure.
// tools/lint-process-allocation-probe.js requires this case.
// ==============================================================================

#include "controller/controller.h"
#include "processor/processor.h"
#include "test_helpers/process_allocation_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

TEST_CASE("Innexus_ProcessAllocatesNothing", "[innexus][rt][process-alloc]") {
    Krate::TestSupport::ProcessAllocationHooks<Innexus::Controller, Innexus::Processor> hooks;
    hooks.factoryPresetDir = INNEXUS_RESOURCES_DIR "/presets";
    Krate::TestSupport::checkProcessAllocatesNothing(hooks);
}

// The probe cannot load a sample. A sample analysis finishes on a background thread and process() takes the result
// (checkForNewAnalysis): that pickup block must not allocate either. It used to send the "DetectedADSR" message from
// process().
TEST_CASE("Innexus: process() takes a finished sample analysis without allocating", "[innexus][rt][process-alloc]") {
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    namespace D = Krate::TestSupport::ProcessAllocationDetail;

    {
        TestHelpers::ThreadScopedAllocationScope probe;
        TestHelpers::allocateObservably();
        REQUIRE(probe.getAllocationCount() > 0u);  // the detector counts in this binary
    }

    // A 1 s, 220 Hz, 16-bit mono WAV in a folder of its own (sharded runs share the temp directory).
    const auto dir = std::filesystem::temp_directory_path() / "innexus_process_alloc" /
                     std::to_string(std::random_device{}());
    std::filesystem::create_directories(dir);
    const auto wav = dir / "sine_220.wav";
    {
        constexpr std::uint32_t kRate = 44100;
        std::vector<std::int16_t> samples(kRate);
        for (std::size_t i = 0; i < samples.size(); ++i) {
            samples[i] = static_cast<std::int16_t>(
                0.6 * 32767.0 * std::sin(2.0 * 3.141592653589793 * 220.0 * static_cast<double>(i) / kRate));
        }
        const auto le32 = [](std::ofstream& o, std::uint32_t v) { o.write(reinterpret_cast<const char*>(&v), 4); };
        const auto le16 = [](std::ofstream& o, std::uint16_t v) { o.write(reinterpret_cast<const char*>(&v), 2); };
        std::ofstream o(wav, std::ios::binary);
        const auto dataBytes = static_cast<std::uint32_t>(samples.size() * 2);
        o.write("RIFF", 4);
        le32(o, 36 + dataBytes);
        o.write("WAVEfmt ", 8);
        le32(o, 16);
        le16(o, 1);          // PCM
        le16(o, 1);          // mono
        le32(o, kRate);
        le32(o, kRate * 2);  // byte rate
        le16(o, 2);          // block align
        le16(o, 16);         // bits per sample
        o.write("data", 4);
        le32(o, dataBytes);
        o.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(dataBytes));
    }

    HostApplication host;
    auto proc = Steinberg::owned(new Innexus::Processor());
    REQUIRE(proc->initialize(&host) == kResultOk);
    D::SinkConnection sink;
    proc->connect(&sink);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000.0};
    REQUIRE(proc->setupProcessing(setup) == kResultOk);
    REQUIRE(proc->setActive(true) == kResultOk);
    proc->setProcessing(true);

    std::vector<float> l(512);
    std::vector<float> r(512);
    std::array<float*, 2> outPtr{l.data(), r.data()};
    AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = outPtr.data();
    std::vector<float> scL(512);
    std::vector<float> scR(512);
    std::array<float*, 2> inPtr{scL.data(), scR.data()};
    AudioBusBuffers in{};
    in.numChannels = 2;
    in.channelBuffers32 = inPtr.data();
    D::Changes changes(4);
    D::Changes outChanges(16);
    D::Events events(4);
    D::Events outEvents(16);
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = 512;
    data.numInputs = 1;
    data.inputs = &in;
    data.numOutputs = 1;
    data.outputs = &out;
    data.inputParameterChanges = &changes;
    data.outputParameterChanges = &outChanges;
    data.inputEvents = &events;
    data.outputEvents = &outEvents;

    REQUIRE(proc->getAdsrAmount() == 0.0f);  // the analysis sets it to 1 when process() takes it
    proc->loadSample(wav.string());
    bool taken = false;
    std::size_t blocks = 0;
    std::vector<std::pair<std::size_t, std::size_t>> allocating;  // (block, allocations)
    for (int attempt = 0; attempt < 3000 && !taken; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        std::size_t allocations = 0;
        {
            TestHelpers::ThreadScopedAllocationScope counted;
            proc->process(data);
            allocations = counted.getAllocationCount();
        }
        ++blocks;
        outChanges.clear();
        outEvents.clear();
        if (allocations > 0) allocating.emplace_back(blocks, allocations);
        taken = proc->getAdsrAmount() == 1.0f;
    }
    proc->setProcessing(false);
    proc->setActive(false);
    proc->disconnect(&sink);
    proc->terminate();
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    INFO(blocks << " counted blocks");
    REQUIRE(taken);  // non-vacuity: a counted process() call took the finished analysis
    std::ostringstream report;
    for (const auto& [block, count] : allocating) report << "\n  block " << block << ": " << count << " allocation(s)";
    INFO("process() calls that allocated:" << report.str());
    CHECK(allocating.empty());
}

namespace {

/// Records the processor's messages (as a connected controller would receive them).
class RecordingConnection final : public Steinberg::Vst::IConnectionPoint {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint* /*other*/) override {
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API disconnect(Steinberg::Vst::IConnectionPoint* /*other*/) override {
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        if (message != nullptr && std::string(message->getMessageID()) == "RecalledADSR") {
            ++recalled;
            if (auto* attrs = message->getAttributes()) attrs->getFloat("attackMs", attackMs);
        }
        return Steinberg::kResultOk;
    }
    int recalled = 0;
    double attackMs = 0.0;
};

}  // namespace

// A memory-slot recall restores the slot's ADSR values in process(); the controller's knobs follow through a
// "RecalledADSR" message, which process() no longer sends (it allocated 13 times on the audio thread). It is sent
// from the message thread: the processor's timer, or notify() / setActive() where there is no timer.
TEST_CASE("Innexus: a memory recall's ADSR message leaves process() and arrives from the message thread",
          "[innexus][rt][process-alloc]") {
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    namespace D = Krate::TestSupport::ProcessAllocationDetail;

    HostApplication host;
    auto proc = Steinberg::owned(new Innexus::Processor());
    REQUIRE(proc->initialize(&host) == kResultOk);
#if !defined(__linux__)
    // Windows and macOS create the 50 ms timer in a bare test; Linux has no run loop here (CLAUDE.md), so the
    // timer's existence is only checked where it can exist.
    CHECK(proc->hasMessageTimerForTest());
#endif
    RecordingConnection controller;
    proc->connect(&controller);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000.0};
    REQUIRE(proc->setupProcessing(setup) == kResultOk);
    REQUIRE(proc->setActive(true) == kResultOk);
    proc->setProcessing(true);

    std::vector<float> l(512);
    std::vector<float> r(512);
    std::array<float*, 2> outPtr{l.data(), r.data()};
    AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = outPtr.data();
    D::Changes changes(8);
    D::Changes outChanges(16);
    D::Events events(4);
    D::Events outEvents(16);
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = 512;
    data.numOutputs = 1;
    data.outputs = &out;
    data.inputParameterChanges = &changes;
    data.outputParameterChanges = &outChanges;
    data.inputEvents = &events;
    data.outputEvents = &outEvents;
    const auto block = [&] {
        REQUIRE(proc->process(data) == kResultOk);
        changes.clear();
        outChanges.clear();
        outEvents.clear();
    };

    // Capture slot 1 with Attack at 0.5 normalized, then move Attack away and recall.
    changes.add(Innexus::kMemorySlotId, 0, 0.0);
    changes.add(Innexus::kAdsrAttackId, 0, 0.5);
    block();
    const float captured = proc->getAdsrAttackMs();
    changes.add(Innexus::kMemoryCaptureId, 0, 1.0);
    block();
    changes.add(Innexus::kMemoryCaptureId, 0, 0.0);
    changes.add(Innexus::kAdsrAttackId, 0, 0.9);
    block();
    REQUIRE(proc->getAdsrAttackMs() != captured);  // teeth: the recall has something to restore
    changes.add(Innexus::kMemoryRecallId, 0, 1.0);
    block();
    REQUIRE(proc->getAdsrAttackMs() == captured);  // the recall ran in process()
    CHECK(controller.recalled == 0);                // and sent nothing from it

    proc->flushControllerMessagesForTest();         // what the timer does on the message thread
    CHECK(controller.recalled == 1);
    CHECK(controller.attackMs == static_cast<double>(captured));
    proc->flushControllerMessagesForTest();
    CHECK(controller.recalled == 1);                // taken once

    proc->setProcessing(false);
    proc->setActive(false);
    proc->disconnect(&controller);
    proc->terminate();
}
