// ==============================================================================
// Disrumpo: process() allocates nothing (audio-thread allocation guard)
// ==============================================================================
// The plugin's real Processor through the shared probe
// (tests/test_helpers/process_allocation_probe.h): block sizes 1 / 64 / 512 and a
// varying sequence, transport and tempo changes, events and every parameter to
// min / max / default, and every factory preset, at 44.1 and 96 kHz. Every
// allocation counted inside process() on the audio thread is a failure.
// tools/lint-process-allocation-probe.js requires this case.
// ==============================================================================

#include "controller/controller.h"
#include "dsp/distortion_adapter.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/process_allocation_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Disrumpo_ProcessAllocatesNothing", "[disrumpo][rt][process-alloc]") {
    Krate::TestSupport::ProcessAllocationHooks<Disrumpo::Controller, Disrumpo::Processor> hooks;
    hooks.factoryPresetDir = DISRUMPO_RESOURCES_DIR "/presets";
    Krate::TestSupport::checkProcessAllocatesNothing(hooks);
}

// A band's shapers are re-rated inside process() when the factor they are clocked at changes (BandProcessor::
// beginLaneSpan -> setClockFactor -> DistortionAdapter::setProcessingRate -> prepareRateDependent, D-009 / D-138).
// The probe's sweep moves Oversample Max for three blocks at a time and never shows that the factor switch
// completed, so this case drives it: Oversample Max through 8x / 1x / 4x / 2x with a band shaping, blocks enough
// for each switch's crossfade, every process() call counted, and the band's running factor observed changing.
TEST_CASE("Disrumpo: an oversampling factor switch inside process() allocates nothing",
          "[disrumpo][rt][process-alloc]") {
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    namespace D = Krate::TestSupport::ProcessAllocationDetail;

    {
        TestHelpers::ThreadScopedAllocationScope probe;
        TestHelpers::allocateObservably();
        REQUIRE(probe.getAllocationCount() > 0u);  // the detector counts in this binary
    }

    HostApplication host;
    auto proc = Steinberg::owned(new Disrumpo::Processor());
    REQUIRE(proc->initialize(&host) == kResultOk);
    constexpr int32 kBlock = 512;
    ProcessSetup setup{kRealtime, kSample32, kBlock, 48000.0};
    REQUIRE(proc->setupProcessing(setup) == kResultOk);
    REQUIRE(proc->setActive(true) == kResultOk);
    proc->setProcessing(true);

    // Every audio bus with its own buffers, as the probe builds them.
    std::vector<D::AudioBus> buses[2];
    std::vector<AudioBusBuffers> buffers[2];
    for (const BusDirection dir : {kInput, kOutput}) {
        auto& b = buses[dir == kInput ? 0 : 1];
        auto& buf = buffers[dir == kInput ? 0 : 1];
        const int32 count = proc->getBusCount(kAudio, dir);
        b.resize(static_cast<std::size_t>(count));
        buf.resize(static_cast<std::size_t>(count));
        for (int32 i = 0; i < count; ++i) {
            SpeakerArrangement arrangement = 0;
            proc->getBusArrangement(dir, i, arrangement);
            const int32 channels = SpeakerArr::getChannelCount(arrangement);
            auto& bus = b[static_cast<std::size_t>(i)];
            bus.channels.assign(static_cast<std::size_t>(channels), std::vector<float>(kBlock));
            for (auto& ch : bus.channels) bus.pointers.push_back(ch.data());
            buf[static_cast<std::size_t>(i)].numChannels = channels;
            buf[static_cast<std::size_t>(i)].channelBuffers32 = bus.pointers.data();
        }
    }
    D::Changes changes(8);
    D::Changes outChanges(64);
    D::Events events(4);
    D::Events outEvents(64);
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kBlock;
    data.numInputs = static_cast<int32>(buffers[0].size());
    data.inputs = buffers[0].empty() ? nullptr : buffers[0].data();
    data.numOutputs = static_cast<int32>(buffers[1].size());
    data.outputs = buffers[1].data();
    data.inputParameterChanges = &changes;
    data.outputParameterChanges = &outChanges;
    data.inputEvents = &events;
    data.outputEvents = &outEvents;

    std::vector<std::pair<std::string, std::size_t>> allocating;
    std::set<int> factorsSeen;
    double phase = 0.0;
    const auto run = [&](const std::string& where, int blocks) {
        for (int b = 0; b < blocks; ++b) {
            for (auto& bus : buses[0]) {
                for (auto& ch : bus.channels) {
                    for (int32 i = 0; i < kBlock; ++i) ch[static_cast<std::size_t>(i)] = static_cast<float>(0.5 * std::sin(phase + 0.05 * i));
                }
            }
            phase += 0.05 * kBlock;
            std::size_t allocations = 0;
            {
                TestHelpers::ThreadScopedAllocationScope counted;
                proc->process(data);
                allocations = counted.getAllocationCount();
            }
            changes.clear();
            outChanges.clear();
            outEvents.clear();
            if (allocations > 0) allocating.emplace_back(where + ", block " + std::to_string(b), allocations);
            factorsSeen.insert(proc->getBandProcessor(0).getActiveOversampleFactor());
        }
    };

    // Band 0, node 0 shaping with types that oversample (each re-rates every rate-dependent stage of the adapter).
    const auto typeNorm = [](Disrumpo::DistortionType t) {
        return static_cast<double>(t) / static_cast<double>(Disrumpo::kDistortionTypeCount - 1);
    };
    const auto maxNorm = [](int index) { return static_cast<double>(index) / 3.0; };  // 1x, 2x, 4x, 8x
    for (const auto type : {Disrumpo::DistortionType::Tube, Disrumpo::DistortionType::FeedbackDist,
                            Disrumpo::DistortionType::AllpassResonant, Disrumpo::DistortionType::Chaos}) {
        changes.add(Disrumpo::makeNodeParamId(0, 0, Disrumpo::NodeParamType::kNodeType), 0, typeNorm(type));
        run("type " + std::to_string(static_cast<int>(type)), 8);
        for (const int index : {3, 0, 2, 0, 1, 3}) {
            changes.add(Disrumpo::kOversampleMaxId, 0, maxNorm(index));
            run("type " + std::to_string(static_cast<int>(type)) + ", Oversample Max index " + std::to_string(index), 24);
        }
    }

    proc->setProcessing(false);
    proc->setActive(false);
    proc->terminate();

    std::ostringstream seen;
    for (const int f : factorsSeen) seen << f << ' ';
    INFO("running factors seen: " << seen.str());
    REQUIRE(factorsSeen.count(1) == 1u);  // non-vacuity: the band ran at 1x ...
    REQUIRE(factorsSeen.size() >= 3u);    // ... and at two oversampled factors
    std::ostringstream report;
    for (const auto& [where, count] : allocating) report << "\n  " << where << ": " << count << " allocation(s)";
    INFO("process() calls that allocated:" << report.str());
    CHECK(allocating.empty());
}

// The same re-rate, exhaustively at the adapter: every type, every clocked rate the band can ask for (up to the
// maximum prepare() was given) in both directions. prepare() runs prepareRateDependent at the maximum rate first,
// so every rate-dependent buffer has its largest size before any switch.
TEST_CASE("Disrumpo: DistortionAdapter::setProcessingRate allocates nothing for any type and rate",
          "[disrumpo][rt][process-alloc]") {
    constexpr double kRate = 48000.0;
    std::vector<std::string> allocating;
    std::size_t switches = 0;
    for (int t = 0; t < Disrumpo::kDistortionTypeCount; ++t) {
        auto adapter = std::make_unique<Disrumpo::DistortionAdapter>();
        adapter->prepare(kRate, 512, 8);
        adapter->setType(static_cast<Disrumpo::DistortionType>(t));
        for (const int factor : {1, 2, 4, 8, 1, 8, 2, 4, 1}) {
            std::size_t allocations = 0;
            {
                TestHelpers::ThreadScopedAllocationScope counted;
                adapter->setProcessingRate(kRate * factor);
                allocations = counted.getAllocationCount();
            }
            REQUIRE(adapter->getProcessingRate() == kRate * factor);  // the re-rate ran
            ++switches;
            if (allocations > 0) {
                allocating.push_back("type " + std::to_string(t) + " -> " + std::to_string(factor) + "x: " +
                                     std::to_string(allocations) + " allocation(s)");
            }
        }
    }
    {
        TestHelpers::ThreadScopedAllocationScope probe;
        TestHelpers::allocateObservably();
        REQUIRE(probe.getAllocationCount() > 0u);  // the detector counts in this binary
    }
    std::ostringstream report;
    for (const auto& line : allocating) report << "\n  " << line;
    INFO(switches << " rate switches; allocating:" << report.str());
    CHECK(allocating.empty());
}

}} // namespace KRATE_UNITY_ID
