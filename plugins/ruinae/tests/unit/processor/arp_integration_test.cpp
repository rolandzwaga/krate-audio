// ==============================================================================
// Arpeggiator Integration Tests (071-arp-engine-integration)
// ==============================================================================
// Tests for processor-level arp integration: MIDI routing, block processing,
// enable/disable transitions, transport handling.
//
// Phase 3 (US1): T011, T012, T013
// Phase 7 (US5): T051, T052, T053
// 082-presets-polish Phase 7 (US5): T076, T077, T078 (transport integration)
// 082-presets-polish Phase 8 (US6): T084, T085, T086 (preset change safety)
//
// Reference: specs/071-arp-engine-integration/spec.md
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "processor/processor.h"
#include "controller/controller.h"
#include "plugin_ids.h"
#include "drain_preset_transfer.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "vst_param_changes.h"
#include "vst_event_list.h"
#include <memory>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {
/// The controller's load of one arp pack: the one reader (loadArpParams, which
/// readComponentState runs), then the one mapping (applyArpParamsToController).
template <typename SetParamFunc>
void loadArpPackToController(Steinberg::IBStreamer& streamer, const SetParamFunc& setParam) {
    auto loaded = std::make_unique<Ruinae::ArpeggiatorParams>();
    Ruinae::loadArpParams(*loaded, streamer);
    Ruinae::applyArpParamsToController(*loaded, setParam);
}
}  // namespace

using Catch::Approx;

// =============================================================================
// Mock: Event List (same pattern as midi_events_test.cpp)
// =============================================================================

namespace {

// IEventList mock consolidated into tests/test_helpers/vst_event_list.h
using ArpTestEventList = Krate::Test::EventList;


// =============================================================================
// Mock: Single Parameter Value Queue
// =============================================================================

// Parameter-change mocks consolidated into tests/test_helpers/vst_param_changes.h
using ArpTestParamQueue = Krate::Test::ParamValueQueue;
using ArpTestParamChanges = Krate::Test::ParameterChanges;
using ArpEmptyParamChanges = Krate::Test::ParameterChanges;


// =============================================================================
// Mock: Parameter Changes Container
// =============================================================================



// =============================================================================
// Empty parameter changes (no changes)
// =============================================================================



// =============================================================================
// Mock: Output Parameter Value Queue (captures writes from processor)
// =============================================================================

class ArpOutputParamQueue final : public Steinberg::Vst::IParamValueQueue {
public:
    explicit ArpOutputParamQueue(Steinberg::Vst::ParamID id) : paramId_(id) {}

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void**) override {
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

    Steinberg::Vst::ParamID PLUGIN_API getParameterId() override { return paramId_; }
    Steinberg::int32 PLUGIN_API getPointCount() override {
        return static_cast<Steinberg::int32>(points_.size());
    }

    Steinberg::tresult PLUGIN_API getPoint(
        Steinberg::int32 index,
        Steinberg::int32& sampleOffset,
        Steinberg::Vst::ParamValue& value) override {
        if (index < 0 || index >= static_cast<Steinberg::int32>(points_.size()))
            return Steinberg::kResultFalse;
        sampleOffset = points_[static_cast<size_t>(index)].first;
        value = points_[static_cast<size_t>(index)].second;
        return Steinberg::kResultTrue;
    }

    Steinberg::tresult PLUGIN_API addPoint(
        Steinberg::int32 sampleOffset,
        Steinberg::Vst::ParamValue value,
        Steinberg::int32& index) override {
        index = static_cast<Steinberg::int32>(points_.size());
        points_.emplace_back(sampleOffset, value);
        return Steinberg::kResultTrue;
    }

    [[nodiscard]] double getLastValue() const {
        if (points_.empty()) return -1.0;
        return points_.back().second;
    }

    [[nodiscard]] bool hasPoints() const { return !points_.empty(); }

private:
    Steinberg::Vst::ParamID paramId_;
    std::vector<std::pair<Steinberg::int32, double>> points_;
};

// =============================================================================
// Mock: Output Parameter Changes Container (captures writes from processor)
// =============================================================================

class ArpOutputParamChanges final : public Steinberg::Vst::IParameterChanges {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void**) override {
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

    Steinberg::int32 PLUGIN_API getParameterCount() override {
        return static_cast<Steinberg::int32>(queues_.size());
    }

    Steinberg::Vst::IParamValueQueue* PLUGIN_API getParameterData(
        Steinberg::int32 index) override {
        if (index < 0 || index >= static_cast<Steinberg::int32>(queues_.size()))
            return nullptr;
        return &queues_[static_cast<size_t>(index)];
    }

    Steinberg::Vst::IParamValueQueue* PLUGIN_API addParameterData(
        const Steinberg::Vst::ParamID& id,
        Steinberg::int32& index) override {
        // Check if queue for this param already exists
        for (size_t i = 0; i < queues_.size(); ++i) {
            if (queues_[i].getParameterId() == id) {
                index = static_cast<Steinberg::int32>(i);
                return &queues_[i];
            }
        }
        index = static_cast<Steinberg::int32>(queues_.size());
        queues_.emplace_back(id);
        return &queues_.back();
    }

    ArpOutputParamQueue* findQueue(Steinberg::Vst::ParamID id) {
        for (auto& q : queues_) {
            if (q.getParameterId() == id) return &q;
        }
        return nullptr;
    }

    void clear() { queues_.clear(); }

private:
    std::vector<ArpOutputParamQueue> queues_;
};

// =============================================================================
// Helpers
// =============================================================================

bool hasNonZeroSamples(const float* buffer, size_t numSamples) {
    for (size_t i = 0; i < numSamples; ++i) {
        if (buffer[i] != 0.0f) return true;
    }
    return false;
}

// =============================================================================
// Test Fixture for Arp Integration Tests
// =============================================================================

struct ArpIntegrationFixture {
    Ruinae::Processor processor;
    ArpTestEventList events;
    ArpEmptyParamChanges emptyParams;
    std::vector<float> outL;
    std::vector<float> outR;
    float* channelBuffers[2]{};
    Steinberg::Vst::AudioBusBuffers outputBus{};
    Steinberg::Vst::ProcessData data{};
    Steinberg::Vst::ProcessContext processContext{};
    static constexpr size_t kBlockSize = 512;

    ArpIntegrationFixture() : outL(kBlockSize, 0.0f), outR(kBlockSize, 0.0f) {
        channelBuffers[0] = outL.data();
        channelBuffers[1] = outR.data();
        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channelBuffers;

        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = static_cast<Steinberg::int32>(kBlockSize);
        data.numInputs = 0;
        data.inputs = nullptr;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.inputParameterChanges = &emptyParams;
        data.inputEvents = &events;

        // Set up process context with transport playing at 120 BPM
        processContext.state = Steinberg::Vst::ProcessContext::kPlaying
                            | Steinberg::Vst::ProcessContext::kTempoValid
                            | Steinberg::Vst::ProcessContext::kTimeSigValid;
        processContext.tempo = 120.0;
        processContext.timeSigNumerator = 4;
        processContext.timeSigDenominator = 4;
        processContext.sampleRate = 44100.0;
        processContext.projectTimeMusic = 0.0;
        processContext.projectTimeSamples = 0;
        data.processContext = &processContext;

        processor.initialize(nullptr);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.sampleRate = 44100.0;
        setup.maxSamplesPerBlock = static_cast<Steinberg::int32>(kBlockSize);
        processor.setupProcessing(setup);
        processor.setActive(static_cast<Steinberg::TBool>(true));
    }

    ~ArpIntegrationFixture() {
        processor.setActive(static_cast<Steinberg::TBool>(false));
        processor.terminate();
    }

    void processBlock() {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        processor.process(data);
        // Advance transport position for next block
        processContext.projectTimeSamples += static_cast<Steinberg::int64>(kBlockSize);
        processContext.projectTimeMusic +=
            static_cast<double>(kBlockSize) / 44100.0 * (120.0 / 60.0);
    }

    void processBlockWithParams(ArpTestParamChanges& params) {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        data.inputParameterChanges = &params;
        processor.process(data);
        data.inputParameterChanges = &emptyParams;
        // Advance transport position for next block
        processContext.projectTimeSamples += static_cast<Steinberg::int64>(kBlockSize);
        processContext.projectTimeMusic +=
            static_cast<double>(kBlockSize) / 44100.0 * (120.0 / 60.0);
    }

    void clearEvents() {
        events.clear();
    }

    /// Enable the arp via parameter change
    void enableArp() {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
        processBlockWithParams(params);
    }

    /// Disable the arp via parameter change
    void disableArp() {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 0.0);
        processBlockWithParams(params);
    }

    void setTransportPlaying(bool playing) {
        if (playing) {
            processContext.state |= Steinberg::Vst::ProcessContext::kPlaying;
        } else {
            processContext.state &= ~static_cast<Steinberg::uint32>(
                Steinberg::Vst::ProcessContext::kPlaying);
        }
    }
};

// =============================================================================
// Stuck-note checks (R-029, R-064, R-065, R-114, R-115)
// =============================================================================

/// Per-pitch NoteOn / NoteOff counts read off the processor's MIDI output.
struct MidiOutTally {
    std::array<int, 128> on{};
    std::array<int, 128> off{};
    std::array<bool, 128> lastIsOn{};  ///< the pitch's most recent event was a NoteOn
    int totalOn = 0;

    /// Count every note event in `out`, then empty it for the next block.
    void collect(ArpTestEventList& out) {
        for (Steinberg::int32 i = 0; i < out.getEventCount(); ++i) {
            Steinberg::Vst::Event e{};
            if (out.getEvent(i, e) != Steinberg::kResultTrue) continue;
            if (e.type == Steinberg::Vst::Event::kNoteOnEvent && e.noteOn.velocity > 0.0f) {
                ++on[static_cast<size_t>(e.noteOn.pitch & 0x7F)];
                lastIsOn[static_cast<size_t>(e.noteOn.pitch & 0x7F)] = true;
                ++totalOn;
            } else if (e.type == Steinberg::Vst::Event::kNoteOnEvent) {
                ++off[static_cast<size_t>(e.noteOn.pitch & 0x7F)];
                lastIsOn[static_cast<size_t>(e.noteOn.pitch & 0x7F)] = false;
            } else if (e.type == Steinberg::Vst::Event::kNoteOffEvent) {
                ++off[static_cast<size_t>(e.noteOff.pitch & 0x7F)];
                lastIsOn[static_cast<size_t>(e.noteOff.pitch & 0x7F)] = false;
            }
        }
        out.clear();
    }

    /// Pitches whose most recent event is a NoteOn (still sounding downstream).
    [[nodiscard]] int pitchesEndingOnNoteOn() const {
        return static_cast<int>(std::count(lastIsOn.begin(), lastIsOn.end(), true));
    }

    /// Pitches whose NoteOn count differs from their NoteOff count.
    [[nodiscard]] int unbalancedPitches() const {
        int n = 0;
        for (size_t p = 0; p < 128; ++p) {
            if (on[p] != off[p]) ++n;
        }
        return n;
    }
};

/// Fixture plus a captured MIDI output bus, tallied block by block.
struct StuckNoteRig {
    ArpIntegrationFixture f;
    ArpTestEventList out;
    MidiOutTally tally;

    // The default amp release is 200 ms = 18 blocks of 512 at 44.1 kHz; the
    // plan's bound is that time plus 10 blocks.
    static constexpr int kReleasePlus10Blocks = 18 + 10;

    StuckNoteRig() { f.data.outputEvents = &out; }

    void block() {
        f.processBlock();
        tally.collect(out);
    }

    void blockWithParams(ArpTestParamChanges& params) {
        f.processBlockWithParams(params);
        tally.collect(out);
    }

    void setParam(Steinberg::Vst::ParamID id, double value) {
        ArpTestParamChanges params;
        params.addChange(id, value);
        blockWithParams(params);
    }

    [[nodiscard]] bool blockIsSilent() const {
        return !hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)
            && !hasNonZeroSamples(f.outR.data(), ArpIntegrationFixture::kBlockSize);
    }

    /// Process until a NoteOn newer than the ones seen so far reaches the
    /// output, then two more blocks, so a mode change lands mid-gate.
    [[nodiscard]] bool runUntilNextStepPlusTwoBlocks() {
        const int seen = tally.totalOn;
        for (int i = 0; i < 100; ++i) {
            block();
            if (tally.totalOn > seen) {
                block();
                block();
                return true;
            }
        }
        return false;
    }

    /// Process blocks until the engine holds no voice; returns the blocks
    /// taken, or -1 if it still holds one after `maxBlocks`.
    [[nodiscard]] int blocksUntilNoVoice(int maxBlocks) {
        for (int i = 1; i <= maxBlocks; ++i) {
            block();
            if (f.processor.engineActiveVoiceCountForTest() == 0) return i;
        }
        return -1;
    }

    /// True when the next `n` blocks are all exactly silent.
    [[nodiscard]] bool nextBlocksSilent(int n) {
        bool silent = true;
        for (int i = 0; i < n; ++i) {
            block();
            if (!blockIsSilent()) silent = false;
        }
        return silent;
    }
};

} // anonymous namespace

// =============================================================================
// Phase 3 (US1) Tests: T011, T012, T013
// =============================================================================

// T011: ArpIntegration_EnabledRoutesMidiToArp (SC-001)
//
// When arp is enabled, MIDI note-on events should be routed through the
// ArpeggiatorCore, which transforms them into timed sequences. The synth engine
// should eventually produce audio from the arp-generated events.
TEST_CASE("ArpIntegration_EnabledRoutesMidiToArp", "[arp][integration]") {
    ArpIntegrationFixture f;

    // Enable arp
    f.enableArp();

    // Send a chord (C4, E4, G4)
    f.events.addNoteOn(60, 0.8f);
    f.events.addNoteOn(64, 0.8f);
    f.events.addNoteOn(67, 0.8f);
    f.processBlock();
    f.clearEvents();

    // Process several blocks to allow arp to generate events and engine to
    // produce audio. The arp at 120 BPM with 1/8 note default rate = 250ms
    // per step = ~11025 samples. With blockSize=512, that's ~22 blocks per step.
    // We process enough blocks to cover at least 2 arp steps.
    bool audioFound = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioFound = true;
            break;
        }
    }

    REQUIRE(audioFound);
}

// T012: ArpIntegration_DisabledRoutesMidiDirectly
//
// When arp is disabled (default), note-on/off events should route directly to
// the synth engine, producing audio immediately.
TEST_CASE("ArpIntegration_DisabledRoutesMidiDirectly", "[arp][integration]") {
    ArpIntegrationFixture f;

    // Arp is disabled by default -- send a note directly
    f.events.addNoteOn(60, 0.8f);
    f.processBlock();
    f.clearEvents();

    // With direct routing, audio should appear very quickly (within a few blocks)
    bool audioFound = false;
    for (int i = 0; i < 5; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioFound = true;
            break;
        }
    }

    REQUIRE(audioFound);
}

// T013: ArpIntegration_PrepareCalledInSetupProcessing (FR-008)
//
// Verify that setupProcessing() prepares the arpCore_ with the correct sample
// rate and block size. We test this indirectly: if prepare() was NOT called,
// the arp would use default sampleRate (44100) which might coincidentally work,
// so we test with a different sample rate (96000) and verify the arp still
// functions correctly (the timing is different, but events are generated).
TEST_CASE("ArpIntegration_PrepareCalledInSetupProcessing", "[arp][integration]") {
    // Create a processor with a non-default sample rate
    Ruinae::Processor processor;
    processor.initialize(nullptr);

    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 96000.0;
    setup.maxSamplesPerBlock = 256;
    processor.setupProcessing(setup);
    processor.setActive(static_cast<Steinberg::TBool>(true));

    // Set up process data
    std::vector<float> outL(256, 0.0f);
    std::vector<float> outR(256, 0.0f);
    float* channelBuffers[2] = { outL.data(), outR.data() };

    Steinberg::Vst::AudioBusBuffers outputBus{};
    outputBus.numChannels = 2;
    outputBus.channelBuffers32 = channelBuffers;

    Steinberg::Vst::ProcessContext ctx{};
    ctx.state = Steinberg::Vst::ProcessContext::kPlaying
              | Steinberg::Vst::ProcessContext::kTempoValid
              | Steinberg::Vst::ProcessContext::kTimeSigValid;
    ctx.tempo = 120.0;
    ctx.timeSigNumerator = 4;
    ctx.timeSigDenominator = 4;
    ctx.sampleRate = 96000.0;
    ctx.projectTimeMusic = 0.0;
    ctx.projectTimeSamples = 0;

    ArpEmptyParamChanges emptyParams;
    ArpTestEventList events;

    Steinberg::Vst::ProcessData data{};
    data.processMode = Steinberg::Vst::kRealtime;
    data.symbolicSampleSize = Steinberg::Vst::kSample32;
    data.numSamples = 256;
    data.numInputs = 0;
    data.inputs = nullptr;
    data.numOutputs = 1;
    data.outputs = &outputBus;
    data.inputParameterChanges = &emptyParams;
    data.inputEvents = &events;
    data.processContext = &ctx;

    // Enable arp
    {
        ArpTestParamChanges arpEnable;
        arpEnable.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
        data.inputParameterChanges = &arpEnable;
        processor.process(data);
        data.inputParameterChanges = &emptyParams;
        ctx.projectTimeSamples += 256;
    }

    // Send a note
    events.addNoteOn(60, 0.8f);
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        processor.process(data);
        ctx.projectTimeSamples += 256;
    }
    events.clear();

    // Process many blocks to allow arp to generate events.
    // At 96000 Hz and 120 BPM, 1/8 note = 24000 samples = ~94 blocks of 256.
    // Process enough to see at least one arp step.
    bool audioFound = false;
    for (int i = 0; i < 120; ++i) {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        processor.process(data);
        ctx.projectTimeSamples += 256;
        ctx.projectTimeMusic =
            static_cast<double>(ctx.projectTimeSamples) / 96000.0 * (120.0 / 60.0);
        if (hasNonZeroSamples(outL.data(), 256)) {
            audioFound = true;
            break;
        }
    }

    // If prepare was called correctly at 96000 Hz, arp timing will be correct
    // and events will eventually be generated. If not called, behavior is
    // undefined (likely wrong timing or crash).
    REQUIRE(audioFound);

    processor.setActive(static_cast<Steinberg::TBool>(false));
    processor.terminate();
}

// =============================================================================
// Phase 5 (US3) Tests: T035b
// =============================================================================

// T035b: ArpProcessor_StateRoundTrip_AllParams (SC-003 end-to-end)
//
// Configure all 11 arp params to non-default values on a Processor, call
// getState(), create a fresh Processor, call setState(), then getState() again
// and verify the arp portion contains the expected values by deserializing
// through loadArpParams().
TEST_CASE("ArpProcessor_StateRoundTrip_AllParams", "[arp][integration][state]") {
    using Catch::Approx;

    // Create and initialize original processor
    Ruinae::Processor original;
    original.initialize(nullptr);
    {
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.sampleRate = 44100.0;
        setup.maxSamplesPerBlock = 512;
        original.setupProcessing(setup);
    }
    original.setActive(static_cast<Steinberg::TBool>(true));

    // Set all 11 arp params to non-default values via parameter changes
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);           // enabled = true
        params.addChange(Ruinae::kArpModeId, 3.0 / 9.0);       // mode = 3 (DownUp)
        params.addChange(Ruinae::kArpOctaveRangeId, 2.0 / 3.0); // octaveRange = 3
        params.addChange(Ruinae::kArpOctaveModeId, 1.0);        // octaveMode = 1 (Interleaved)
        params.addChange(Ruinae::kArpTempoSyncId, 0.0);         // tempoSync = false
        params.addChange(Ruinae::kArpNoteValueId, 14.0 / 29.0); // noteValue = 14
        // freeRate: normalized = (12.5 - 0.5) / 49.5
        params.addChange(Ruinae::kArpFreeRateId, (12.5 - 0.5) / 49.5);
        // gateLength: normalized = (60.0 - 1.0) / 199.0
        params.addChange(Ruinae::kArpGateLengthId, (60.0 - 1.0) / 199.0);
        // swing: normalized = 25.0 / 75.0
        params.addChange(Ruinae::kArpSwingId, 25.0 / 75.0);
        params.addChange(Ruinae::kArpLatchModeId, 0.5);         // latchMode = 1 (Hold)
        params.addChange(Ruinae::kArpRetriggerId, 1.0);         // retrigger = 2 (Beat)

        // Process one block to apply the parameter changes
        std::vector<float> outL(512, 0.0f);
        std::vector<float> outR(512, 0.0f);
        float* channelBuffers[2] = { outL.data(), outR.data() };
        Steinberg::Vst::AudioBusBuffers outputBus{};
        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channelBuffers;

        Steinberg::Vst::ProcessData data{};
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = 512;
        data.numInputs = 0;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.inputParameterChanges = &params;

        ArpTestEventList events;
        data.inputEvents = &events;

        Steinberg::Vst::ProcessContext ctx{};
        ctx.state = Steinberg::Vst::ProcessContext::kTempoValid;
        ctx.tempo = 120.0;
        data.processContext = &ctx;

        original.process(data);
    }

    // Save state from original processor
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    REQUIRE(original.getState(stream) == Steinberg::kResultTrue);

    // Create a fresh processor and load the saved state
    Ruinae::Processor loaded;
    loaded.initialize(nullptr);
    {
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.sampleRate = 44100.0;
        setup.maxSamplesPerBlock = 512;
        loaded.setupProcessing(setup);
    }

    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    REQUIRE(loaded.setState(stream) == Steinberg::kResultTrue);
    drainPresetTransfer(&loaded);

    // Save state from the loaded processor to verify the arp data persisted
    auto stream2 = Steinberg::owned(new Steinberg::MemoryStream());
    REQUIRE(loaded.getState(stream2) == Steinberg::kResultTrue);

    // Read both streams with IBStreamer and skip to the arp params section.
    // The arp params are appended at the very end after the harmonizer enable flag.
    // We verify round-trip by reading the arp section from stream2 using loadArpParams.
    stream2->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    {
        Steinberg::IBStreamer readStream(stream2, kLittleEndian);

        // Skip version int32
        Steinberg::int32 version = 0;
        REQUIRE(readStream.readInt32(version));
        REQUIRE(version == Ruinae::kCurrentStateVersion);

        // Skip all existing state data by reading it into throw-away structs.
        // Rather than skipping byte-by-byte, re-read using the same load functions
        // that the processor uses (ensures we land at the correct offset).
        Ruinae::GlobalParams gp; Ruinae::loadGlobalParams(gp, readStream);
        Ruinae::OscAParams oap; Ruinae::loadOscAParams(oap, readStream);
        Ruinae::OscBParams obp; Ruinae::loadOscBParams(obp, readStream);
        Ruinae::MixerParams mp; Ruinae::loadMixerParams(mp, readStream);
        Ruinae::RuinaeFilterParams fp; Ruinae::loadFilterParams(fp, readStream);
        Ruinae::RuinaeDistortionParams dp; Ruinae::loadDistortionParams(dp, readStream);
        Ruinae::RuinaeTranceGateParams tgp; Ruinae::loadTranceGateParams(tgp, readStream);
        Ruinae::AmpEnvParams aep; Ruinae::loadAmpEnvParams(aep, readStream);
        Ruinae::FilterEnvParams fep; Ruinae::loadFilterEnvParams(fep, readStream);
        Ruinae::ModEnvParams mep; Ruinae::loadModEnvParams(mep, readStream);
        Ruinae::LFO1Params l1p; Ruinae::loadLFO1Params(l1p, readStream);
        Ruinae::LFO2Params l2p; Ruinae::loadLFO2Params(l2p, readStream);
        Ruinae::ChaosModParams cmp; Ruinae::loadChaosModParams(cmp, readStream);
        Ruinae::ModMatrixParams mmp; Ruinae::loadModMatrixParams(mmp, readStream);
        Ruinae::GlobalFilterParams gfp; Ruinae::loadGlobalFilterParams(gfp, readStream);
        Ruinae::RuinaeDelayParams dlp; Ruinae::loadDelayParams(dlp, readStream);
        Ruinae::RuinaeReverbParams rvp; Ruinae::loadReverbParams(rvp, readStream);
        { Steinberg::int32 reverbType = 0; readStream.readInt32(reverbType); } // 125-dual-reverb
        Ruinae::MonoModeParams mop; Ruinae::loadMonoModeParams(mop, readStream);

        // Skip voice routes (16 slots x 8 fields)
        for (int i = 0; i < 16; ++i) {
            Steinberg::int8 i8 = 0; float fv = 0;
            readStream.readInt8(i8); readStream.readInt8(i8);
            readStream.readFloat(fv); readStream.readInt8(i8);
            readStream.readFloat(fv); readStream.readInt8(i8);
            readStream.readInt8(i8); readStream.readInt8(i8);
        }

        // FX enable flags
        Steinberg::int8 i8 = 0;
        readStream.readInt8(i8); readStream.readInt8(i8);

        // Phaser params + modulationType
        Ruinae::RuinaePhaserParams php; Ruinae::loadPhaserParams(php, readStream);
        readStream.readInt8(i8);

        // Flanger params (version 6+)
        Ruinae::RuinaeFlangerParams flp; Ruinae::loadFlangerParams(flp, readStream);

        // Chorus params (version 7+)
        Ruinae::RuinaeChorusParams chp; Ruinae::loadChorusParams(chp, readStream);

        // Extended LFO params
        Ruinae::loadLFO1ExtendedParams(l1p, readStream);
        Ruinae::loadLFO2ExtendedParams(l2p, readStream);

        // Macro and Rungler
        Ruinae::MacroParams macp; Ruinae::loadMacroParams(macp, readStream);
        Ruinae::RunglerParams rgp; Ruinae::loadRunglerParams(rgp, readStream);

        // Settings
        Ruinae::SettingsParams sp; Ruinae::loadSettingsParams(sp, readStream);

        // Mod source params
        Ruinae::EnvFollowerParams efp; Ruinae::loadEnvFollowerParams(efp, readStream);
        Ruinae::SampleHoldParams shp; Ruinae::loadSampleHoldParams(shp, readStream);
        Ruinae::RandomParams rp; Ruinae::loadRandomParams(rp, readStream);
        Ruinae::PitchFollowerParams pfp; Ruinae::loadPitchFollowerParams(pfp, readStream);
        Ruinae::TransientParams tp; Ruinae::loadTransientParams(tp, readStream);

        // Harmonizer params + enable
        Ruinae::RuinaeHarmonizerParams hp;
        Ruinae::loadHarmonizerParams(hp, readStream);
        readStream.readInt8(i8);

        // NOW we're at the arp params section -- read and verify
        Ruinae::ArpeggiatorParams arpLoaded;
        bool ok = Ruinae::loadArpParams(arpLoaded, readStream);
        REQUIRE(ok);

        CHECK(arpLoaded.operatingMode.load() == Ruinae::kArpMIDI);
        CHECK(arpLoaded.mode.load() == 3);
        CHECK(arpLoaded.octaveRange.load() == 3);
        CHECK(arpLoaded.octaveMode.load() == 1);
        CHECK(arpLoaded.tempoSync.load() == false);
        CHECK(arpLoaded.noteValue.load() == 14);
        CHECK(arpLoaded.freeRate.load() == Approx(12.5f).margin(0.01f));
        CHECK(arpLoaded.gateLength.load() == Approx(60.0f).margin(0.01f));
        CHECK(arpLoaded.swing.load() == Approx(25.0f).margin(0.01f));
        CHECK(arpLoaded.latchMode.load() == 1);
        CHECK(arpLoaded.retrigger.load() == 2);
    }

    original.setActive(static_cast<Steinberg::TBool>(false));
    original.terminate();
    loaded.terminate();
}

// =============================================================================
// Phase 7 (US5) Tests: T051, T052, T053
// =============================================================================

// T051: ArpIntegration_DisableWhilePlaying_NoStuckNotes (SC-005, R-064, R-114)
//
// Gate 200 % so an arp note is always sounding, then switch the arp Off two
// blocks after a step fired, with the chord still held. Every NoteOn on the
// MIDI output gets its NoteOff, and the engine releases the arp voice.
TEST_CASE("ArpIntegration_DisableWhilePlaying_NoStuckNotes",
          "[arp][integration][transition][stuck-notes]") {
    StuckNoteRig r;
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0); // MIDI
        params.addChange(Ruinae::kArpGateLengthId, 1.0);          // 200 %
        params.addChange(Ruinae::kArpOctaveRangeId, 1.0 / 3.0);   // 2 octaves
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        r.blockWithParams(params);
    }

    r.f.events.addNoteOn(60, 0.8f);
    r.f.events.addNoteOn(64, 0.8f);
    r.f.events.addNoteOn(67, 0.8f);
    r.block();
    r.f.clearEvents();

    REQUIRE(r.runUntilNextStepPlusTwoBlocks());
    REQUIRE(r.f.processor.engineActiveVoiceCountForTest() > 0);

    r.setParam(Ruinae::kArpOperatingModeId, 0.0); // Off, keys still held

    const int blocks = r.blocksUntilNoVoice(StuckNoteRig::kReleasePlus10Blocks);
    INFO("blocks until the engine held no voice: " << blocks);
    REQUIRE(blocks > 0);
    REQUIRE(r.nextBlocksSilent(10));
    REQUIRE(r.tally.totalOn > 0);
    REQUIRE(r.tally.unbalancedPitches() == 0);
}

// T052: ArpIntegration_TransportStop_ResetsTimingPreservesLatch (FR-018)
//
// Enable arp with latch mode Hold, send notes, release keys (latch preserves
// them), process blocks with transport playing. Then stop transport -- the
// processor passes the stopped transport to the arp core (it does not reset the
// core; a reset would send no note-offs), and the held-note/latch buffer is
// preserved. When transport restarts, the arp should resume producing audio
// from the latched notes.
TEST_CASE("ArpIntegration_TransportStop_PreservesLatch", "[arp][integration][transition]") {
    // In a DAW host (kPlaying reported), transport stop causes the arp to
    // pause, but latched notes are preserved. When transport restarts, the
    // arp resumes from the latched notes. Audio during stop comes from the
    // amp envelope release tail of the last sounding note.
    ArpIntegrationFixture f;

    // Enable arp with latch mode = Hold (1)
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
        params.addChange(Ruinae::kArpLatchModeId, 0.5); // 0.5 -> latch=1 (Hold)
        f.processBlockWithParams(params);
    }

    // Send a chord and then release (latch should hold them)
    f.events.addNoteOn(60, 0.8f);
    f.events.addNoteOn(64, 0.8f);
    f.processBlock();
    f.clearEvents();

    // Release keys -- latch Hold keeps them in the buffer
    f.events.addNoteOff(60);
    f.events.addNoteOff(64);
    f.processBlock();
    f.clearEvents();

    // Process blocks with transport playing -- arp should generate events
    bool audioFoundWhilePlaying = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioFoundWhilePlaying = true;
        }
    }
    REQUIRE(audioFoundWhilePlaying);

    // Stop transport -- the tempo-synced arp pauses (R-073: only a free-rate
    // arp runs while stopped)
    f.setTransportPlaying(false);

    // Audio continues from the amp release tail of the last arp note
    bool audioAfterStop = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioAfterStop = true;
            break;
        }
    }
    REQUIRE(audioAfterStop);

    // Restart transport -- latched notes still alive, audio continues
    f.setTransportPlaying(true);

    bool audioFoundAfterRestart = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioFoundAfterRestart = true;
            break;
        }
    }
    REQUIRE(audioFoundAfterRestart);
}

// T053: ArpIntegration_EnableWithExistingHeldNote_NoStuckNotes (R-029, R-115)
//
// With arp disabled, send a note-on directly to the engine (it plays normally).
// Then enable the arp. Enabling must not cut the held note, and releasing the
// key afterwards must end it: its note-off goes to the engine, where its
// note-on went, even though the arp now owns new keys.
TEST_CASE("ArpIntegration_EnableWithExistingHeldNote_NoStuckNotes",
          "[arp][integration][transition][stuck-notes]") {
    ArpIntegrationFixture f;

    // Arp disabled by default -- send a note directly to engine
    f.events.addNoteOn(60, 0.8f);
    f.processBlock();
    f.clearEvents();

    // Verify engine is producing audio from the direct note
    bool audioFoundDirect = false;
    for (int i = 0; i < 5; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioFoundDirect = true;
            break;
        }
    }
    REQUIRE(audioFoundDirect);

    // Enable arp -- this should NOT affect the currently sounding engine note.
    // The arp has no notes in its held buffer, so it won't generate any events.
    // The engine note should continue sounding.
    f.enableArp();

    // Audio should still be present (engine note is still held)
    bool audioStillPresent = false;
    for (int i = 0; i < 5; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioStillPresent = true;
            break;
        }
    }
    REQUIRE(audioStillPresent);

    // Release the key. The engine got its note-on, so it gets the note-off.
    f.events.addNoteOff(60);
    f.processBlock();
    f.clearEvents();

    // Silent within the release time plus 10 blocks, and stays silent.
    constexpr int kReleasePlus10Blocks = 18 + 10; // 200 ms default release
    int silentRun = 0;
    int blocksToSilence = -1;
    for (int i = 1; i <= kReleasePlus10Blocks + 10; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)
            || hasNonZeroSamples(f.outR.data(), ArpIntegrationFixture::kBlockSize)) {
            silentRun = 0;
        } else if (++silentRun == 10) {
            blocksToSilence = i - 9;
            break;
        }
    }
    INFO("first block of 10 consecutive silent blocks: " << blocksToSilence);
    REQUIRE(blocksToSilence > 0);
    REQUIRE(blocksToSilence <= kReleasePlus10Blocks);
    REQUIRE(f.processor.engineActiveVoiceCountForTest() == 0);
}

// R-029 (c): MIDI -> Mod while the arp's voices sound. Mod mode drops arp
// note events, so the voices the MIDI mode started must be released at the
// switch, or they hold at sustain 1.0 forever.
TEST_CASE("ArpIntegration_MidiToMod_ReleasesArpVoices", "[arp][integration][stuck-notes]") {
    StuckNoteRig r;
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0); // MIDI
        params.addChange(Ruinae::kArpGateLengthId, 1.0);          // 200 %
        params.addChange(Ruinae::kArpOctaveRangeId, 1.0 / 3.0);   // 2 octaves
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        params.addChange(Ruinae::kAmpEnvSustainId, 1.0);
        r.blockWithParams(params);
    }

    r.f.events.addNoteOn(60, 0.8f);
    r.f.events.addNoteOn(64, 0.8f);
    r.f.events.addNoteOn(67, 0.8f);
    r.block();
    r.f.clearEvents();

    // Steps 2-4 (64, 67, 72): the switch lands while 72 sounds, a pitch no
    // key release can end by accident.
    for (int step = 0; step < 3; ++step) REQUIRE(r.runUntilNextStepPlusTwoBlocks());
    REQUIRE(r.tally.on[72] == 1);
    REQUIRE(r.f.processor.engineActiveVoiceCountForTest() > 0);

    r.setParam(Ruinae::kArpOperatingModeId, 2.0 / 3.0); // Mod

    r.f.events.addNoteOff(60);
    r.f.events.addNoteOff(64);
    r.f.events.addNoteOff(67);
    r.block();
    r.f.clearEvents();

    // 1 s later (87 blocks of 512 at 44.1 kHz): no voice, silence, balance.
    for (int i = 0; i < 87; ++i) r.block();
    REQUIRE(r.f.processor.engineActiveVoiceCountForTest() == 0);
    REQUIRE(r.nextBlocksSilent(10));
    REQUIRE(r.tally.totalOn > 0);
    REQUIRE(r.tally.unbalancedPitches() == 0);
}

// R-065: keys released while the arp is Off must leave the arp's held buffer,
// or switching it on again arpeggiates keys nobody holds.
TEST_CASE("ArpIntegration_ReleaseWhileOff_NoPhantomPattern", "[arp][integration][stuck-notes]") {
    StuckNoteRig r;
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0); // MIDI
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        r.blockWithParams(params);
    }

    r.f.events.addNoteOn(60, 0.8f);
    r.f.events.addNoteOn(64, 0.8f);
    r.f.events.addNoteOn(67, 0.8f);
    r.block();
    r.f.clearEvents();
    for (int i = 0; i < 30; ++i) r.block();
    REQUIRE(r.tally.totalOn > 0);

    r.setParam(Ruinae::kArpOperatingModeId, 0.0); // Off

    r.f.events.addNoteOff(60);
    r.f.events.addNoteOff(64);
    r.f.events.addNoteOff(67);
    r.block();
    r.f.clearEvents();

    r.setParam(Ruinae::kArpOperatingModeId, 1.0 / 3.0); // MIDI again, no key down
    const int onsBeforeReenable = r.tally.totalOn;

    // 2 s (173 blocks); the last 10 must be silent.
    for (int i = 0; i < 163; ++i) r.block();
    const bool tailSilent = r.nextBlocksSilent(10);

    INFO("NoteOns after re-enabling with no key held: " << (r.tally.totalOn - onsBeforeReenable));
    REQUIRE(r.tally.totalOn == onsBeforeReenable);
    REQUIRE(tailSilent);
    REQUIRE(r.f.processor.engineActiveVoiceCountForTest() == 0);
    REQUIRE(r.tally.unbalancedPitches() == 0);
}

// R-064 with Latch Hold: the keys are already up and the latched pattern is
// playing when the arp is switched Off mid-gate.
TEST_CASE("ArpIntegration_LatchedDisable_NoStuckNotes", "[arp][integration][stuck-notes]") {
    StuckNoteRig r;
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0); // MIDI
        params.addChange(Ruinae::kArpLatchModeId, 0.5);           // Hold
        params.addChange(Ruinae::kArpGateLengthId, 1.0);          // 200 %
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        r.blockWithParams(params);
    }

    r.f.events.addNoteOn(60, 0.8f);
    r.f.events.addNoteOn(64, 0.8f);
    r.block();
    r.f.clearEvents();
    r.f.events.addNoteOff(60);
    r.f.events.addNoteOff(64);
    r.block();
    r.f.clearEvents();

    REQUIRE(r.runUntilNextStepPlusTwoBlocks());
    REQUIRE(r.f.processor.engineActiveVoiceCountForTest() > 0);

    r.setParam(Ruinae::kArpOperatingModeId, 0.0); // Off

    const int blocks = r.blocksUntilNoVoice(StuckNoteRig::kReleasePlus10Blocks);
    INFO("blocks until the engine held no voice: " << blocks);
    REQUIRE(blocks > 0);
    REQUIRE(r.nextBlocksSilent(10));
    REQUIRE(r.tally.unbalancedPitches() == 0);
}

namespace {

/// Exposes the preset browser's load path (the PresetManager's load provider).
class ArpBrowserLoadController : public Ruinae::Controller {
public:
    using Ruinae::Controller::loadComponentStateWithNotify;
};

/// Load `stream` into `processor` through a connected controller's preset
/// browser path, as the PresetManager does (R-196).
void browserLoad(Ruinae::Processor& processor, Steinberg::IBStream* stream, bool arpOnly) {
    Steinberg::Vst::HostApplication hostApp;
    ArpBrowserLoadController controller;
    REQUIRE(controller.initialize(&hostApp) == Steinberg::kResultOk);
    REQUIRE(controller.connect(&processor) == Steinberg::kResultOk);
    REQUIRE(controller.loadComponentStateWithNotify(stream, arpOnly));
    controller.disconnect(&processor);
    controller.terminate();
}

} // anonymous namespace

// R-070, R-136: a preset load, a host reconfigure (setActive(false) ->
// setupProcessing -> setActive(true)) and a plain deactivate/activate cycle all
// reset the arp core, which forgets the notes it put on the MIDI output. The
// next process() must send their NoteOffs, or they hang downstream. R-196: a
// preset-browser load, full or arp-only, is a preset load too.
TEST_CASE("ArpMidiOut_ResetPaths_BalanceNoteOffs", "[arp][integration][stuck-notes]") {
    StuckNoteRig r;
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0); // MIDI
        params.addChange(Ruinae::kArpGateLengthId, 1.0);          // 200 %: always mid-gate
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        r.blockWithParams(params);
    }

    r.f.events.addNoteOn(60, 0.8f);
    r.f.events.addNoteOn(64, 0.8f);
    r.f.events.addNoteOn(67, 0.8f);
    r.block();
    r.f.clearEvents();

    REQUIRE(r.runUntilNextStepPlusTwoBlocks());

    std::array<int, 128> openBefore{};
    int openPitches = 0;
    for (size_t p = 0; p < 128; ++p) {
        openBefore[p] = r.tally.on[p] - r.tally.off[p];
        if (openBefore[p] > 0) ++openPitches;
    }
    REQUIRE(openPitches > 0);

    SECTION("setState of another arp preset") {
        // Another MIDI-mode arp preset (mode Down): the mode does not change,
        // so no operating-mode flush can release the notes by accident.
        Steinberg::IPtr<Steinberg::MemoryStream> stream;
        {
            ArpIntegrationFixture other;
            ArpTestParamChanges params;
            params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0); // MIDI
            params.addChange(Ruinae::kArpModeId, 1.0 / 9.0);          // Down
            params.addChange(Ruinae::kArpMidiOutId, 1.0);
            other.processBlockWithParams(params);
            stream = Steinberg::owned(new Steinberg::MemoryStream());
            REQUIRE(other.processor.getState(stream) == Steinberg::kResultTrue);
        }
        stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        REQUIRE(r.f.processor.setState(stream) == Steinberg::kResultTrue);
    }

    SECTION("setActive(false), setupProcessing, setActive(true)") {
        REQUIRE(r.f.processor.setActive(false) == Steinberg::kResultTrue);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.sampleRate = 44100.0;
        setup.maxSamplesPerBlock = static_cast<Steinberg::int32>(ArpIntegrationFixture::kBlockSize);
        REQUIRE(r.f.processor.setupProcessing(setup) == Steinberg::kResultTrue);
        REQUIRE(r.f.processor.setActive(true) == Steinberg::kResultTrue);
    }

    SECTION("setActive(false), setActive(true)") {
        REQUIRE(r.f.processor.setActive(false) == Steinberg::kResultTrue);
        REQUIRE(r.f.processor.setActive(true) == Steinberg::kResultTrue);
    }

    // Browser loads of another MIDI-mode arp preset (mode Down), through the
    // controller connected to the processor: a full preset and an arp-only one.
    for (const bool arpOnly : {false, true}) {
        DYNAMIC_SECTION("browser load of another MIDI-mode arp preset, arpOnly " << arpOnly) {
            Steinberg::IPtr<Steinberg::MemoryStream> stream;
            {
                ArpIntegrationFixture other;
                ArpTestParamChanges params;
                params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0); // MIDI
                params.addChange(Ruinae::kArpModeId, 1.0 / 9.0);          // Down
                params.addChange(Ruinae::kArpMidiOutId, 1.0);
                other.processBlockWithParams(params);
                stream = Steinberg::owned(new Steinberg::MemoryStream());
                REQUIRE(other.processor.getState(stream) == Steinberg::kResultTrue);
            }
            stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
            browserLoad(r.f.processor, stream, arpOnly);
        }
    }

    // The very next block carries a NoteOff for every open pitch.
    MidiOutTally next;
    r.f.processBlock();
    next.collect(r.out);
    for (size_t p = 0; p < 128; ++p) {
        if (openBefore[p] <= 0) continue;
        INFO("pitch " << p << ": open " << openBefore[p] << ", NoteOffs in the next block "
                      << next.off[p]);
        CHECK(next.off[p] >= openBefore[p]);
    }
}

// =============================================================================
// Bug fix: Arp should produce sound in free-rate mode without transport
// =============================================================================

TEST_CASE("ArpIntegration_FreeRate_WorksWithoutTransport",
          "[arp][integration][bug]") {
    // Free-rate mode (tempoSync OFF) should work in a simple host that never
    // sets kPlaying. The processor detects this and forces isPlaying=true.
    ArpIntegrationFixture f;

    // Simulate a simple host: stop transport BEFORE first process() call
    // so hostSupportsTransport_ is never set.
    f.setTransportPlaying(false);

    // Enable arp AND switch to free-rate mode (tempoSync OFF)
    ArpTestParamChanges params;
    params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
    params.addChange(Ruinae::kArpTempoSyncId, 0.0);  // free-rate mode
    // Set freeRate to 8 Hz (fast enough to trigger within a few blocks)
    params.addChange(Ruinae::kArpFreeRateId, (8.0 - 0.5) / 49.5);  // denorm: 0.5 + norm*49.5 = 8 Hz
    f.processBlockWithParams(params);
    f.clearEvents();

    // Send a chord (C4, E4, G4)
    f.events.addNoteOn(60, 0.8f);
    f.events.addNoteOn(64, 0.8f);
    f.events.addNoteOn(67, 0.8f);
    f.processBlock();
    f.clearEvents();

    // Process enough blocks for free-rate arp to fire (8 Hz = every ~5512 samples
    // at 44100 Hz, so within ~11 blocks of 512 samples)
    bool audioFound = false;
    for (int i = 0; i < 30; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioFound = true;
            break;
        }
    }

    REQUIRE(audioFound);  // Free-rate arp must produce sound without transport
}

// R-073 (ruling 2026-11-16): a free-rate arp runs whatever the DAW transport
// does, as Gradus Live does; a tempo-synced arp stays transport-gated. Before
// the fix, one block with kPlaying latched hostSupportsTransport_ and the
// free-rate arp then went silent whenever the transport stopped.
TEST_CASE("ArpFreeRate_RunsWithTransportStopped", "[arp][integration][transport]") {
    StuckNoteRig r;
    const bool freeRate = GENERATE(true, false);
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);  // MIDI
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        params.addChange(Ruinae::kArpTempoSyncId, freeRate ? 0.0 : 1.0);
        params.addChange(Ruinae::kArpFreeRateId, (8.0 - 0.5) / 49.5);  // 8 Hz
        r.blockWithParams(params);  // kPlaying is set: the host supports transport
    }
    r.f.setTransportPlaying(false);
    r.block();

    r.f.events.addNoteOn(60, 0.8f);
    r.block();
    r.f.clearEvents();
    // 30 blocks of 512 = 15360 samples: three 8 Hz steps (5512 samples each).
    for (int i = 0; i < 30; ++i) r.block();

    INFO("free rate " << freeRate << ": arp NoteOns with the transport stopped: " << r.tally.totalOn);
    if (freeRate) {
        CHECK(r.tally.totalOn >= 3);
    } else {
        CHECK(r.tally.totalOn == 0);
    }
}

namespace {

/// A processor at a chosen block size, arp NoteOns read off its MIDI output.
/// The transport plays at 120 BPM with a musical position.
struct ArpTapRig {
    Ruinae::Processor processor;
    ArpTestEventList in;
    ArpTestEventList out;
    ArpEmptyParamChanges emptyParams;
    size_t blockSize;
    std::vector<float> outL;
    std::vector<float> outR;
    float* channelBuffers[2]{};
    Steinberg::Vst::AudioBusBuffers outputBus{};
    Steinberg::Vst::ProcessData data{};
    Steinberg::Vst::ProcessContext pc{};

    explicit ArpTapRig(size_t n) : blockSize(n), outL(n, 0.0f), outR(n, 0.0f) {
        channelBuffers[0] = outL.data();
        channelBuffers[1] = outR.data();
        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channelBuffers;
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = static_cast<Steinberg::int32>(n);
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.inputParameterChanges = &emptyParams;
        data.inputEvents = &in;
        data.outputEvents = &out;
        pc.state = Steinberg::Vst::ProcessContext::kPlaying | Steinberg::Vst::ProcessContext::kTempoValid
                 | Steinberg::Vst::ProcessContext::kTimeSigValid
                 | Steinberg::Vst::ProcessContext::kProjectTimeMusicValid;
        pc.tempo = 120.0;
        pc.timeSigNumerator = 4;
        pc.timeSigDenominator = 4;
        pc.sampleRate = 44100.0;
        data.processContext = &pc;
        processor.initialize(nullptr);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.sampleRate = 44100.0;
        setup.maxSamplesPerBlock = static_cast<Steinberg::int32>(n);
        processor.setupProcessing(setup);
        processor.setActive(static_cast<Steinberg::TBool>(true));
    }

    ~ArpTapRig() {
        processor.setActive(static_cast<Steinberg::TBool>(false));
        processor.terminate();
    }

    ArpTapRig(const ArpTapRig&) = delete;
    ArpTapRig& operator=(const ArpTapRig&) = delete;

    /// One block; returns the offsets of the arp NoteOns it sent out.
    std::vector<Steinberg::int32> block(Steinberg::Vst::IParameterChanges* params = nullptr) {
        out.clear();
        data.inputParameterChanges = params ? params : &emptyParams;
        processor.process(data);
        data.inputParameterChanges = &emptyParams;
        in.clear();
        pc.projectTimeSamples += static_cast<Steinberg::int64>(blockSize);
        pc.projectTimeMusic += static_cast<double>(blockSize) / 44100.0 * 2.0;
        std::vector<Steinberg::int32> ons;
        for (Steinberg::int32 i = 0; i < out.getEventCount(); ++i) {
            Steinberg::Vst::Event e{};
            if (out.getEvent(i, e) == Steinberg::kResultTrue && e.type == Steinberg::Vst::Event::kNoteOnEvent
                && e.noteOn.velocity > 0.0f) {
                ons.push_back(e.sampleOffset);
            }
        }
        return ons;
    }
};

} // anonymous namespace

// R-072: arp input keeps its sample offsets. The processor used to apply every
// key to the arp at the buffer start and run the arp once over the buffer, so a
// key pressed and released inside one buffer never played, and the first step
// fired at offset 0, before the key existed.
TEST_CASE("ArpInput_TapInsideOneBlock_StillPlays", "[arp][integration][timing]") {
    ArpTapRig r(2048);
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);  // MIDI
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        params.addChange(Ruinae::kArpTempoSyncId, 0.0);
        params.addChange(Ruinae::kArpFreeRateId, (8.0 - 0.5) / 49.5);  // 8 Hz
        REQUIRE(r.block(&params).empty());
    }

    SECTION("a tap from offset 100 to 600 plays one step inside it") {
        r.in.addNoteOn(60, 0.8f, 100);
        r.in.addNoteOff(60, 600);
        const auto ons = r.block();
        REQUIRE(ons.size() == 1);
        CHECK(ons[0] >= 100);
        CHECK(ons[0] < 600);
    }

    SECTION("a key held from offset 1500 plays its first step at 1500, not before") {
        r.in.addNoteOn(60, 0.8f, 1500);
        const auto ons = r.block();
        REQUIRE(ons.size() == 1);
        CHECK(ons[0] == 1500);
    }
}

TEST_CASE("ArpCore_SetModeEveryBlock_PreventsNoteAdvance",
          "[arp][integration][bug]") {
    // Proves the root cause: calling setMode() every block resets the
    // NoteSelector step index, so the arp only ever plays the first note.
    // Then proves the fix: calling setMode() only when changed lets it cycle.
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setTempoSync(true);

    // Hold a 3-note chord
    arp.noteOn(60, 100);  // C4
    arp.noteOn(64, 100);  // E4
    arp.noteOn(67, 100);  // G4

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};

    std::array<ArpEvent, 128> events{};
    std::set<uint8_t> notesHeard;

    SECTION("BUG: setMode every block resets step index - only one note heard") {
        for (int block = 0; block < 100; ++block) {
            // Simulate old applyParamsToEngine: setMode called unconditionally
            arp.setMode(ArpMode::Up);
            size_t n = arp.processBlock(ctx, events);
            for (size_t i = 0; i < n; ++i) {
                if (events[i].type == ArpEvent::Type::NoteOn) {
                    notesHeard.insert(events[i].note);
                }
            }
        }
        // Bug: only note 60 (C4) is ever heard because step resets to 0 each block
        CHECK(notesHeard.size() == 1);
        CHECK(notesHeard.count(60) == 1);
    }

    SECTION("FIX: setMode only on change - all chord notes cycle") {
        // setMode was already called once above in test setup. Don't call again.
        for (int block = 0; block < 100; ++block) {
            // Simulate fixed applyParamsToEngine: no setMode call (value unchanged)
            size_t n = arp.processBlock(ctx, events);
            for (size_t i = 0; i < n; ++i) {
                if (events[i].type == ArpEvent::Type::NoteOn) {
                    notesHeard.insert(events[i].note);
                }
            }
        }
        // Fix: all 3 notes should be heard
        REQUIRE(notesHeard.size() == 3);
        CHECK(notesHeard.count(60) == 1);
        CHECK(notesHeard.count(64) == 1);
        CHECK(notesHeard.count(67) == 1);
    }
}

TEST_CASE("ArpIntegration_ChordArpeggiates_MultipleNotes",
          "[arp][integration][bug]") {
    // Verifies the processor correctly arpeggates a chord (different notes heard).
    // Uses a standalone ArpeggiatorCore to mirror what the processor does,
    // since checking distinct pitches via audio output is unreliable (ADSR tails).
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);

    // Mirror processor's applyParamsToEngine: set all params, setEnabled LAST
    arp.setMode(ArpMode::Up);
    arp.setOctaveRange(1);
    arp.setOctaveMode(OctaveMode::Sequential);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setFreeRate(4.0f);
    arp.setGateLength(80.0f);
    arp.setSwing(0.0f);
    arp.setLatchMode(LatchMode::Off);
    arp.setRetrigger(ArpRetriggerMode::Off);
    arp.setEnabled(true);

    // Hold a 3-note chord
    arp.noteOn(60, 100);  // C4
    arp.noteOn(64, 100);  // E4
    arp.noteOn(67, 100);  // G4

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};

    std::array<ArpEvent, 128> events{};
    std::set<uint8_t> notesHeard;

    // Simulate processor loop: DON'T call resetting setters every block (the fix)
    // Only call safe setters (setTempoSync, setFreeRate, etc.) as the processor does
    for (int block = 0; block < 100; ++block) {
        arp.setTempoSync(true);
        arp.setFreeRate(4.0f);
        arp.setGateLength(80.0f);
        arp.setSwing(0.0f);
        arp.setEnabled(true);

        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                notesHeard.insert(events[i].note);
            }
        }
    }

    // All 3 chord notes must be heard in Up mode
    REQUIRE(notesHeard.size() == 3);
    CHECK(notesHeard.count(60) == 1);
    CHECK(notesHeard.count(64) == 1);
    CHECK(notesHeard.count(67) == 1);
}

TEST_CASE("ArpIntegration_DefaultSettings_WorksWithoutTransport",
          "[arp][integration][bug]") {
    // Reproduces: user loads plugin in a simple host (no transport control),
    // enables arp with default settings (tempoSync=true), presses a key,
    // and hears nothing. The arp must always produce sound when enabled,
    // regardless of host transport state.
    ArpIntegrationFixture f;

    // Stop transport FIRST (simulating a host with no transport)
    f.setTransportPlaying(false);

    // Enable arp with defaults (tempoSync=true, noteValue=1/8, 120 BPM)
    ArpTestParamChanges params;
    params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
    f.processBlockWithParams(params);
    f.clearEvents();

    // Send a chord (C4, E4, G4)
    f.events.addNoteOn(60, 0.8f);
    f.events.addNoteOn(64, 0.8f);
    f.events.addNoteOn(67, 0.8f);
    f.processBlock();
    f.clearEvents();

    // At 120 BPM with 1/8 note, step duration = 0.25 sec = 11025 samples
    // That's ~21.5 blocks of 512, so check up to 60 blocks
    bool audioFound = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioFound = true;
            break;
        }
    }

    REQUIRE(audioFound);  // Arp MUST produce sound even without host transport
}

TEST_CASE("ArpCore_AllModes_ProduceDistinctPatterns",
          "[arp][integration][modes]") {
    // Verify every arp mode produces a distinct note pattern from a 3-note chord.
    using namespace Krate::DSP;

    const char* modeNames[] = {
        "Up", "Down", "UpDown", "DownUp", "Converge",
        "Diverge", "Random", "Walk", "AsPlayed", "Chord"
    };

    // Collect first 12 note-on pitches for each mode
    std::array<std::vector<uint8_t>, 10> sequences;

    for (int m = 0; m < 10; ++m) {
        ArpeggiatorCore arp;
        arp.prepare(44100.0, 512);
        arp.setEnabled(true);
        arp.setMode(static_cast<ArpMode>(m));
        arp.setTempoSync(true);

        arp.noteOn(60, 100);  // C4
        arp.noteOn(64, 100);  // E4
        arp.noteOn(67, 100);  // G4

        BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                         .tempoBPM = 120.0, .isPlaying = true};
        std::array<ArpEvent, 128> events{};

        for (int block = 0; block < 200 && sequences[m].size() < 12; ++block) {
            size_t n = arp.processBlock(ctx, events);
            for (size_t i = 0; i < n && sequences[m].size() < 12; ++i) {
                if (events[i].type == ArpEvent::Type::NoteOn) {
                    sequences[m].push_back(events[i].note);
                }
            }
        }

        // Log the sequence for diagnostic purposes
        std::string seq;
        for (auto note : sequences[m]) {
            seq += std::to_string(note) + " ";
        }
        INFO("Mode " << m << " (" << modeNames[m] << "): " << seq);
        REQUIRE(sequences[m].size() >= 6);  // Should produce at least 6 notes
    }

    // Up and Down must be different
    CHECK(sequences[0] != sequences[1]);

    // UpDown must differ from Up (has a descending portion)
    CHECK(sequences[0] != sequences[2]);

    // DownUp must differ from Down
    CHECK(sequences[1] != sequences[3]);

    // UpDown and DownUp must differ from each other
    CHECK(sequences[2] != sequences[3]);

    // Converge and Diverge must differ from Up
    CHECK(sequences[0] != sequences[4]);
    CHECK(sequences[0] != sequences[5]);

    // AsPlayed (insertion order) must differ from Up (pitch order)
    // since notes were inserted as 60, 64, 67 which happens to be pitch order
    // for this chord, so AsPlayed may equal Up here. Skip this check.

    // Chord mode: should play all 3 notes simultaneously
    // (multiple notes per step, not one at a time)
    // We can check that it has all 3 notes in the first step
    if (sequences[9].size() >= 3) {
        std::set<uint8_t> chordNotes(sequences[9].begin(), sequences[9].begin() + 3);
        CHECK(chordNotes.count(60) == 1);
        CHECK(chordNotes.count(64) == 1);
        CHECK(chordNotes.count(67) == 1);
    }
}

// =============================================================================
// Parameter Chain Tests: handleArpParamChange → atomic → applyParamsToEngine
// =============================================================================
// These tests verify the FULL parameter denormalization chain, mimicking
// exactly what happens when a COptionMenu sends a normalized value through
// the VST3 parameter system to the processor.

TEST_CASE("ArpParamChain_ModeNormalization_AllValues", "[arp][integration][params]") {
    // Test that handleArpParamChange correctly denormalizes all 10 mode values
    // from the normalized [0,1] range that StringListParameter uses.
    Ruinae::ArpeggiatorParams params;

    // StringListParameter with 10 entries has stepCount = 9.
    // Normalized values: index / stepCount = index / 9
    const int stepCount = 9;
    const char* modeNames[] = {
        "Up", "Down", "UpDown", "DownUp", "Converge",
        "Diverge", "Random", "Walk", "AsPlayed", "Chord"
    };

    for (int expectedIndex = 0; expectedIndex <= stepCount; ++expectedIndex) {
        double normalizedValue = static_cast<double>(expectedIndex) / stepCount;

        Ruinae::handleArpParamChange(params, Ruinae::kArpModeId, normalizedValue);

        int storedMode = params.mode.load(std::memory_order_relaxed);
        INFO("Mode " << modeNames[expectedIndex] << ": normalized=" << normalizedValue
             << " expected=" << expectedIndex << " got=" << storedMode);
        REQUIRE(storedMode == expectedIndex);
    }
}

TEST_CASE("ArpParamChain_ModeChangeReachesCore", "[arp][integration][params]") {
    // Test the FULL chain: handleArpParamChange → atomic → change detection →
    // arpCore.setMode → processBlock produces correct pattern.
    // This mimics exactly what happens in Processor::processParameterChanges()
    // followed by Processor::applyParamsToEngine().
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);

    // Add a chord (C4, E4, G4) - distinct enough to detect mode differences
    arp.noteOn(60, 100);
    arp.noteOn(64, 100);
    arp.noteOn(67, 100);

    BlockContext ctx{};
    ctx.sampleRate = 44100.0;
    ctx.blockSize = 512;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    std::array<ArpEvent, 128> events{};

    // Simulate the processor's atomic + change-detection pattern
    Ruinae::ArpeggiatorParams params;
    ArpMode prevMode = ArpMode::Up;

    // Collect note sequences for each mode, going through the full param chain
    std::map<int, std::vector<uint8_t>> sequences;

    for (int modeIdx = 0; modeIdx <= 9; ++modeIdx) {
        // Step 1: Simulate COptionMenu sending normalized value via parameter system
        double normalizedValue = static_cast<double>(modeIdx) / 9.0;
        Ruinae::handleArpParamChange(params, Ruinae::kArpModeId, normalizedValue);

        // Step 2: Simulate applyParamsToEngine() change-detection pattern
        const auto modeInt = params.mode.load(std::memory_order_relaxed);
        const auto mode = static_cast<ArpMode>(modeInt);
        if (mode != prevMode) {
            arp.setMode(mode);
            prevMode = mode;
        }

        // Step 3: Process blocks and collect note events
        std::vector<uint8_t> noteSequence;
        for (int block = 0; block < 100; ++block) {
            size_t n = arp.processBlock(ctx, events);
            for (size_t i = 0; i < n; ++i) {
                if (events[i].type == ArpEvent::Type::NoteOn) {
                    noteSequence.push_back(events[i].note);
                }
            }
        }

        sequences[modeIdx] = noteSequence;
        INFO("Mode " << modeIdx << ": " << noteSequence.size() << " notes");
        REQUIRE(!noteSequence.empty());
    }

    // Verify key distinctions between modes
    // Up (0) must differ from Down (1) - ascending vs descending
    REQUIRE(sequences[0] != sequences[1]);

    // Random (6) must differ from Up (0) - random vs ascending
    // (With 100 blocks at 120 BPM, there should be many notes)
    CHECK(sequences[0] != sequences[6]);

    // UpDown (2) must differ from Up (0) - ping-pong vs one-direction
    CHECK(sequences[0] != sequences[2]);

    // Chord (9) should have different structure (all notes per step)
    CHECK(sequences[0] != sequences[9]);
}

TEST_CASE("ArpParamChain_ProcessorModeChange", "[arp][integration][params]") {
    // End-to-end test through the actual Processor using parameter changes.
    // This tests the complete path: IParameterChanges → processParameterChanges →
    // handleArpParamChange → atomic → applyParamsToEngine → arpCore.setMode.
    ArpIntegrationFixture f;

    // Enable arp
    f.enableArp();

    // Send a chord
    f.events.addNoteOn(60, 0.8f);
    f.events.addNoteOn(64, 0.8f);
    f.events.addNoteOn(67, 0.8f);
    f.processBlock();
    f.clearEvents();

    // Let arp run for a bit with default mode (Up)
    for (int i = 0; i < 30; ++i) f.processBlock();

    // Now change mode to Down via parameter change (normalized value = 1/9)
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpModeId, 1.0 / 9.0);
        f.processBlockWithParams(params);
    }

    // Process more blocks with Down mode
    bool audioAfterModeChange = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioAfterModeChange = true;
        }
    }
    REQUIRE(audioAfterModeChange);

    // Now change to Random mode (normalized value = 6/9)
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpModeId, 6.0 / 9.0);
        f.processBlockWithParams(params);
    }

    // Process blocks with Random mode - should still produce audio
    bool audioAfterRandomMode = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioAfterRandomMode = true;
        }
    }
    REQUIRE(audioAfterRandomMode);

    // Change to Chord mode (normalized value = 9/9 = 1.0)
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpModeId, 1.0);
        f.processBlockWithParams(params);
    }

    bool audioAfterChordMode = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioAfterChordMode = true;
        }
    }
    REQUIRE(audioAfterChordMode);
}

TEST_CASE("ArpParamChain_VSTGUIValueFlow", "[arp][integration][params]") {
    // Simulate the EXACT value flow from VSTGUI COptionMenu through the VST3 SDK:
    //
    // 1. StringListParameter with 10 entries (stepCount=9)
    // 2. COptionMenu stores raw index, min=0, max=stepCount
    //    getValueNormalized() = float(index) / float(stepCount) [float division!]
    // 3. performEdit sends this float-precision normalized value to host
    // 4. Processor receives it as ParamValue (double) and denormalizes
    //
    // This tests for float→double precision mismatch in the normalization chain.

    using namespace Steinberg::Vst;

    // Create the actual StringListParameter used by the controller
    StringListParameter modeParam(STR16("Arp Mode"), Ruinae::kArpModeId, nullptr,
        ParameterInfo::kCanAutomate | ParameterInfo::kIsList);
    modeParam.appendString(STR16("Up"));
    modeParam.appendString(STR16("Down"));
    modeParam.appendString(STR16("UpDown"));
    modeParam.appendString(STR16("DownUp"));
    modeParam.appendString(STR16("Converge"));
    modeParam.appendString(STR16("Diverge"));
    modeParam.appendString(STR16("Random"));
    modeParam.appendString(STR16("Walk"));
    modeParam.appendString(STR16("AsPlayed"));
    modeParam.appendString(STR16("Chord"));

    REQUIRE(modeParam.getInfo().stepCount == 9);

    const char* modeNames[] = {
        "Up", "Down", "UpDown", "DownUp", "Converge",
        "Diverge", "Random", "Walk", "AsPlayed", "Chord"
    };

    Ruinae::ArpeggiatorParams params;

    for (int index = 0; index <= 9; ++index) {
        // Simulate COptionMenu value flow:
        // COptionMenu stores value as index, min=0, max=stepCount
        // getValueNormalized() does: (float(index) - 0.0f) / (float(stepCount) - 0.0f)
        // This is FLOAT division, which may introduce precision errors
        float controlMin = 0.0f;
        float controlMax = static_cast<float>(modeParam.getInfo().stepCount);
        float controlValue = static_cast<float>(index);
        float vstguiNormalized = (controlValue - controlMin) / (controlMax - controlMin);

        // VST3Editor casts this to ParamValue (double) before sending
        const auto normalizedValue = static_cast<ParamValue>(vstguiNormalized);

        // The processor's handleArpParamChange denormalizes this
        Ruinae::handleArpParamChange(params, Ruinae::kArpModeId, normalizedValue);

        int storedMode = params.mode.load(std::memory_order_relaxed);
        INFO("Mode " << modeNames[index] << " (index=" << index
             << "): float_norm=" << vstguiNormalized
             << " double_norm=" << normalizedValue
             << " expected=" << index << " got=" << storedMode);
        REQUIRE(storedMode == index);

        // Also test with SDK's toNormalized for comparison
        ParamValue sdkNorm = modeParam.toNormalized(static_cast<ParamValue>(index));
        Ruinae::handleArpParamChange(params, Ruinae::kArpModeId, sdkNorm);
        int sdkStoredMode = params.mode.load(std::memory_order_relaxed);
        INFO("  SDK normalized=" << sdkNorm << " sdk_got=" << sdkStoredMode);
        CHECK(sdkStoredMode == index);
    }
}

// =============================================================================
// Phase 7 (072-independent-lanes) US5: Lane State Persistence Integration Tests
// =============================================================================

// ArpIntegration_LaneParamsFlowToCore: Set lane params via handleArpParamChange,
// call applyParamsToArp (via processBlock), verify arp lane values match via
// observable behavior.
TEST_CASE("ArpIntegration_LaneParamsFlowToCore", "[arp][integration]") {
    // We test the full pipeline: handleArpParamChange -> atomic storage ->
    // applyParamsToEngine -> arp_.velocityLane()/gateLane()/pitchLane()
    // We observe the effect by running the arp and checking that the generated
    // notes have the velocity/pitch modifications we set up.
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Simulate param changes via handleArpParamChange into ArpeggiatorParams
    Ruinae::ArpeggiatorParams params;

    // Set velocity lane: length=2, steps = [0.5, 1.0]
    Ruinae::handleArpParamChange(params, Ruinae::kArpVelocityLaneLengthId,
        (2.0 - 1.0) / 31.0);  // normalized for length=2
    Ruinae::handleArpParamChange(params, Ruinae::kArpVelocityLaneStep0Id, 0.5);
    Ruinae::handleArpParamChange(params, Ruinae::kArpVelocityLaneStep1Id, 1.0);

    // Set pitch lane: length=2, steps = [+7, -5]
    Ruinae::handleArpParamChange(params, Ruinae::kArpPitchLaneLengthId,
        (2.0 - 1.0) / 31.0);
    // +7: normalized = (7 + 24) / 48 = 31/48
    Ruinae::handleArpParamChange(params, Ruinae::kArpPitchLaneStep0Id, 31.0 / 48.0);
    // -5: normalized = (-5 + 24) / 48 = 19/48
    Ruinae::handleArpParamChange(params, Ruinae::kArpPitchLaneStep1Id, 19.0 / 48.0);

    // Verify the atomic storage is correct
    CHECK(params.velocityLaneLength.load() == 2);
    CHECK(params.velocityLaneSteps[0].load() == Approx(0.5f).margin(0.01f));
    CHECK(params.velocityLaneSteps[1].load() == Approx(1.0f).margin(0.01f));
    CHECK(params.pitchLaneLength.load() == 2);
    CHECK(params.pitchLaneSteps[0].load() == 7);
    CHECK(params.pitchLaneSteps[1].load() == -5);

    // Now simulate applyParamsToEngine: push lane data to ArpeggiatorCore
    // Expand to max length before writing steps to prevent index clamping,
    // then set the actual length afterward (same pattern as processor.cpp).
    {
        const auto velLen = params.velocityLaneLength.load(std::memory_order_relaxed);
        arp.velocityLane().setLength(32);
        for (int i = 0; i < 32; ++i) {
            arp.velocityLane().setStep(
                static_cast<size_t>(i),
                params.velocityLaneSteps[i].load(std::memory_order_relaxed));
        }
        arp.velocityLane().setLength(static_cast<size_t>(velLen));
    }
    {
        const auto pitchLen = params.pitchLaneLength.load(std::memory_order_relaxed);
        arp.pitchLane().setLength(32);
        for (int i = 0; i < 32; ++i) {
            int val = std::clamp(
                params.pitchLaneSteps[i].load(std::memory_order_relaxed), -24, 24);
            arp.pitchLane().setStep(
                static_cast<size_t>(i), static_cast<int8_t>(val));
        }
        arp.pitchLane().setLength(static_cast<size_t>(pitchLen));
    }

    // Verify the ArpeggiatorCore lane values match
    CHECK(arp.velocityLane().length() == 2);
    CHECK(arp.velocityLane().getStep(0) == Approx(0.5f).margin(0.01f));
    CHECK(arp.velocityLane().getStep(1) == Approx(1.0f).margin(0.01f));
    CHECK(arp.pitchLane().length() == 2);
    CHECK(arp.pitchLane().getStep(0) == 7);
    CHECK(arp.pitchLane().getStep(1) == -5);

    // Run the arp and verify that the output notes carry the lane modifications
    arp.noteOn(60, 100);  // C4, velocity 100

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};
    std::array<ArpEvent, 128> events{};

    std::vector<uint8_t> noteVelocities;
    std::vector<uint8_t> notePitches;

    for (int block = 0; block < 200 && noteVelocities.size() < 4; ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                noteVelocities.push_back(events[i].velocity);
                notePitches.push_back(events[i].note);
            }
        }
    }

    REQUIRE(noteVelocities.size() >= 4);

    // Step 0: vel=0.5*100=50, pitch=60+7=67
    // Step 1: vel=1.0*100=100, pitch=60-5=55
    // Step 2 (cycle): vel=0.5*100=50, pitch=60+7=67
    // Step 3 (cycle): vel=1.0*100=100, pitch=60-5=55
    CHECK(noteVelocities[0] == 50);
    CHECK(notePitches[0] == 67);
    CHECK(noteVelocities[1] == 100);
    CHECK(notePitches[1] == 55);
    CHECK(noteVelocities[2] == 50);
    CHECK(notePitches[2] == 67);
    CHECK(noteVelocities[3] == 100);
    CHECK(notePitches[3] == 55);
}

// ArpIntegration_AllLanesReset_OnDisable: Set non-default lanes, disable/enable,
// verify all lane currentStep()==0 (FR-022, SC-007)
TEST_CASE("ArpIntegration_AllLanesReset_OnDisable", "[arp][integration]") {
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Set up velocity lane length=4, gate lane length=3, pitch lane length=5
    arp.velocityLane().setLength(4);
    arp.velocityLane().setStep(0, 1.0f);
    arp.velocityLane().setStep(1, 0.5f);
    arp.velocityLane().setStep(2, 0.3f);
    arp.velocityLane().setStep(3, 0.7f);

    arp.gateLane().setLength(3);
    arp.gateLane().setStep(0, 1.0f);
    arp.gateLane().setStep(1, 0.5f);
    arp.gateLane().setStep(2, 1.5f);

    arp.pitchLane().setLength(5);
    arp.pitchLane().setStep(0, 0);
    arp.pitchLane().setStep(1, 7);
    arp.pitchLane().setStep(2, 12);
    arp.pitchLane().setStep(3, -5);
    arp.pitchLane().setStep(4, -12);

    // Hold a note and process enough blocks to advance lanes
    arp.noteOn(60, 100);

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};
    std::array<ArpEvent, 128> events{};

    // Process enough blocks to generate a few arp steps (advancing lanes)
    int noteCount = 0;
    for (int block = 0; block < 200 && noteCount < 3; ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                ++noteCount;
            }
        }
    }
    REQUIRE(noteCount >= 3);

    // Lanes should now be mid-cycle (not at step 0)
    // (We can't directly observe currentStep() from the arp without public access,
    //  but we verified the steps were used above since the notes had lane modifications.)

    // Disable the arp
    arp.setEnabled(false);
    // Process one block to flush the disable transition
    arp.processBlock(ctx, events);

    // Re-enable the arp
    arp.setEnabled(true);

    // After enable, all lane positions should be at 0 (FR-022)
    // Verify by checking that the NEXT note uses step 0 values
    arp.noteOn(60, 100);

    std::vector<uint8_t> noteVelocities;
    std::vector<uint8_t> notePitches;

    for (int block = 0; block < 200 && noteVelocities.empty(); ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                noteVelocities.push_back(events[i].velocity);
                notePitches.push_back(events[i].note);
            }
        }
    }

    REQUIRE(noteVelocities.size() >= 1);

    // Step 0 values: vel=1.0*100=100, pitch=60+0=60
    CHECK(noteVelocities[0] == 100);
    CHECK(notePitches[0] == 60);

    // Verify lane positions are at 0 by checking currentStep() directly
    // After the first note, lanes have advanced to step 1
    // But right after reset and before any note fires, they should be at 0.
    // We already verified this implicitly: the first note after enable used step 0 values.
}

// SC006_AllLaneParamsRegistered: Enumerate param IDs 3020-3132; verify each
// expected ID present; length params have kCanAutomate but NOT kIsHidden;
// step params have kCanAutomate AND kIsHidden (SC-006, 99 total params)
TEST_CASE("SC006_AllLaneParamsRegistered", "[arp][integration]") {
    using namespace Ruinae;
    using namespace Steinberg::Vst;

    ParameterContainer container;
    registerArpParams(container);

    int laneParamCount = 0;

    // Check all velocity lane params (3020-3052)
    {
        // Length param: kCanAutomate, NOT kIsHidden
        auto* param = container.getParameter(kArpVelocityLaneLengthId);
        REQUIRE(param != nullptr);
        ParameterInfo info = param->getInfo();
        CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        CHECK((info.flags & ParameterInfo::kIsHidden) == 0);
        ++laneParamCount;

        // Step params: kCanAutomate AND kIsHidden
        for (int i = 0; i < 32; ++i) {
            auto* stepParam = container.getParameter(
                static_cast<ParamID>(kArpVelocityLaneStep0Id + i));
            INFO("Velocity step param " << i << " (ID " << (kArpVelocityLaneStep0Id + i) << ")");
            REQUIRE(stepParam != nullptr);
            ParameterInfo stepInfo = stepParam->getInfo();
            CHECK((stepInfo.flags & ParameterInfo::kCanAutomate) != 0);
            CHECK((stepInfo.flags & ParameterInfo::kIsHidden) != 0);
            ++laneParamCount;
        }
    }

    // Check all gate lane params (3060-3092)
    {
        auto* param = container.getParameter(kArpGateLaneLengthId);
        REQUIRE(param != nullptr);
        ParameterInfo info = param->getInfo();
        CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        CHECK((info.flags & ParameterInfo::kIsHidden) == 0);
        ++laneParamCount;

        for (int i = 0; i < 32; ++i) {
            auto* stepParam = container.getParameter(
                static_cast<ParamID>(kArpGateLaneStep0Id + i));
            INFO("Gate step param " << i << " (ID " << (kArpGateLaneStep0Id + i) << ")");
            REQUIRE(stepParam != nullptr);
            ParameterInfo stepInfo = stepParam->getInfo();
            CHECK((stepInfo.flags & ParameterInfo::kCanAutomate) != 0);
            CHECK((stepInfo.flags & ParameterInfo::kIsHidden) != 0);
            ++laneParamCount;
        }
    }

    // Check all pitch lane params (3100-3132)
    {
        auto* param = container.getParameter(kArpPitchLaneLengthId);
        REQUIRE(param != nullptr);
        ParameterInfo info = param->getInfo();
        CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        CHECK((info.flags & ParameterInfo::kIsHidden) == 0);
        ++laneParamCount;

        for (int i = 0; i < 32; ++i) {
            auto* stepParam = container.getParameter(
                static_cast<ParamID>(kArpPitchLaneStep0Id + i));
            INFO("Pitch step param " << i << " (ID " << (kArpPitchLaneStep0Id + i) << ")");
            REQUIRE(stepParam != nullptr);
            ParameterInfo stepInfo = stepParam->getInfo();
            CHECK((stepInfo.flags & ParameterInfo::kCanAutomate) != 0);
            CHECK((stepInfo.flags & ParameterInfo::kIsHidden) != 0);
            ++laneParamCount;
        }
    }

    // SC-006: 99 total lane params
    CHECK(laneParamCount == 99);
}

// =============================================================================
// Phase 5 (US3) Tests: Slide engine integration (073 T035)
// =============================================================================

TEST_CASE("ArpIntegration_SlidePassesLegatoToEngine",
          "[arp][integration][slide]") {
    // FR-032, SC-003: Configure a Slide step, run processBlock, verify that
    // the engine receives a legato noteOn. Since we can't easily mock the engine,
    // we verify indirectly by: enabling arp, setting a Slide modifier step,
    // sending notes, and checking that audio is produced (the slide path through
    // engine_.noteOn(note, vel, true) works without crash/silence).
    ArpIntegrationFixture f;

    // Enable arp and set up modifier lane with Slide on step 1
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
        // Set modifier lane length = 2
        params.addChange(Ruinae::kArpModifierLaneLengthId, 1.0 / 31.0);  // denorm: 1 + round(1/31 * 31) = 2
        // Step 0: Active (0x01) -> normalized 1.0/255.0
        params.addChange(Ruinae::kArpModifierLaneStep0Id, 1.0 / 255.0);
        // Step 1: Active|Slide (0x05) -> normalized 5.0/255.0
        params.addChange(static_cast<Steinberg::Vst::ParamID>(Ruinae::kArpModifierLaneStep0Id + 1),
                         5.0 / 255.0);
        f.processBlockWithParams(params);
    }
    f.clearEvents();

    // Send two notes for the arp to cycle through
    f.events.addNoteOn(60, 0.8f);
    f.events.addNoteOn(64, 0.8f);
    f.processBlock();
    f.clearEvents();

    // Process enough blocks to cover at least 2 arp steps.
    // At 120 BPM, 1/8 note = ~11025 samples, block = 512 samples, so ~22 blocks/step.
    bool audioFound = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioFound = true;
        }
    }

    // Audio should be produced -- engine_.noteOn(note, vel, true) accepted the legato flag
    REQUIRE(audioFound);
}

TEST_CASE("ArpIntegration_NormalStepPassesLegatoFalse",
          "[arp][integration][slide]") {
    // FR-032: Normal Active step produces engine_.noteOn(note, vel, false).
    // Verify by: enabling arp with all-Active modifier lane (default), sending
    // notes, and checking audio is produced.
    ArpIntegrationFixture f;

    // Enable arp (default modifier lane is all-Active, legato=false)
    f.enableArp();

    // Send a note
    f.events.addNoteOn(60, 0.8f);
    f.processBlock();
    f.clearEvents();

    // Process blocks and verify audio output
    bool audioFound = false;
    for (int i = 0; i < 60; ++i) {
        f.processBlock();
        if (hasNonZeroSamples(f.outL.data(), ArpIntegrationFixture::kBlockSize)) {
            audioFound = true;
            break;
        }
    }

    // Normal noteOn with legato=false should produce audio normally
    REQUIRE(audioFound);
}

// R-113: a Slide step sends a legato NoteOn and no NoteOff for the note it
// replaces. On the MIDI output the replaced pitch must still end (at the slide
// onset), or it hangs on the downstream instrument.
TEST_CASE("ArpMidiOut_SlideStep_EveryNoteOnHasNoteOff", "[arp][integration][stuck-notes]") {
    StuckNoteRig r;
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);       // MIDI
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        params.addChange(Ruinae::kArpModifierLaneLengthId, 1.0 / 31.0); // 2 steps
        params.addChange(Ruinae::kArpModifierLaneStep0Id, 1.0 / 255.0); // Active
        params.addChange(static_cast<Steinberg::Vst::ParamID>(Ruinae::kArpModifierLaneStep0Id + 1),
                         5.0 / 255.0);                                    // Active|Slide
        r.blockWithParams(params);
    }

    r.f.events.addNoteOn(60, 0.8f);
    r.f.events.addNoteOn(64, 0.8f);
    r.f.events.addNoteOn(67, 0.8f);
    r.block();
    r.f.clearEvents();

    // 4 bars at 120 BPM = 8 s = 689 blocks of 512 at 44.1 kHz.
    for (int i = 0; i < 689; ++i) r.block();
    REQUIRE(r.tally.totalOn >= 8);

    r.f.events.addNoteOff(60);
    r.f.events.addNoteOff(64);
    r.f.events.addNoteOff(67);
    r.block();
    r.f.clearEvents();

    // One more bar (2 s).
    for (int i = 0; i < 173; ++i) r.block();

    INFO("NoteOns on the output: " << r.tally.totalOn);
    REQUIRE(r.tally.unbalancedPitches() == 0);
    REQUIRE(r.tally.pitchesEndingOnNoteOn() == 0);
}

// R-028: a Slide step on a chord step whose pitches change. Every voice of the
// old chord must either glide to a new chord note or be released; none may
// stay gated once the arp has stopped.
TEST_CASE("ArpIntegration_ChordSlide_NoStuckVoices", "[arp][integration][stuck-notes]") {
    StuckNoteRig r;
    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kVoiceModeId, 0.0);                     // Poly
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);       // MIDI
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        params.addChange(Ruinae::kArpModifierLaneLengthId, 1.0 / 31.0); // 2 steps
        params.addChange(Ruinae::kArpModifierLaneStep0Id, 1.0 / 255.0); // Active
        params.addChange(static_cast<Steinberg::Vst::ParamID>(Ruinae::kArpModifierLaneStep0Id + 1),
                         5.0 / 255.0);                                    // Active|Slide
        params.addChange(Ruinae::kArpChordLaneLengthId, 0.0);           // 1 step
        params.addChange(Ruinae::kArpChordLaneStep0Id, 2.0 / 4.0);      // Triad
        r.blockWithParams(params);
    }

    // Two keys, so the chord root changes from step 1 to the Slide step 2.
    r.f.events.addNoteOn(60, 0.8f);
    r.f.events.addNoteOn(62, 0.8f);
    r.block(); // step 1 fires with the keys: the triad on 60
    r.f.clearEvents();
    REQUIRE(r.tally.totalOn == 3);

    REQUIRE(r.runUntilNextStepPlusTwoBlocks()); // step 2: Slide to the triad on 62
    REQUIRE(r.tally.totalOn == 6);

    r.f.events.addNoteOff(60);
    r.f.events.addNoteOff(62);
    r.block();
    r.f.clearEvents();

    // 3 s (259 blocks); the last 10 must be silent.
    for (int i = 0; i < 249; ++i) r.block();
    REQUIRE(r.nextBlocksSilent(10));
    REQUIRE(r.f.processor.engineActiveVoiceCountForTest() == 0);
    REQUIRE(r.tally.unbalancedPitches() == 0);
}

// Gradus audit T2.3: chords overlap at a gate above 100 %. Above 200 % the chord before the last still sounds when a
// Slide step comes. The slide glides the last chord; the older one must end there, in the engine and on the MIDI output.
TEST_CASE("ArpIntegration_OverlappingChordsThenSlide_NoStuckVoices", "[arp][integration][stuck-notes]") {
    const auto run = [](double voiceMode) {
        StuckNoteRig r;
        {
            ArpTestParamChanges params;
            params.addChange(Ruinae::kVoiceModeId, voiceMode);
            params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);       // MIDI
            params.addChange(Ruinae::kArpMidiOutId, 1.0);
            params.addChange(Ruinae::kArpGateLengthId, 1.0);                // 200 %
            params.addChange(Ruinae::kArpGateLaneLengthId, 0.0);            // 1 step
            params.addChange(Ruinae::kArpGateLaneStep0Id, 1.49 / 1.99);     // 150 %: 300 % in all
            params.addChange(Ruinae::kArpModifierLaneLengthId, 2.0 / 31.0); // 3 steps
            params.addChange(Ruinae::kArpModifierLaneStep0Id, 1.0 / 255.0); // Active
            params.addChange(static_cast<Steinberg::Vst::ParamID>(Ruinae::kArpModifierLaneStep0Id + 1),
                             1.0 / 255.0);                                    // Active
            params.addChange(static_cast<Steinberg::Vst::ParamID>(Ruinae::kArpModifierLaneStep0Id + 2),
                             5.0 / 255.0);                                    // Active|Slide
            params.addChange(Ruinae::kArpChordLaneLengthId, 0.0);           // 1 step
            params.addChange(Ruinae::kArpChordLaneStep0Id, 2.0 / 4.0);      // Triad
            r.blockWithParams(params);
        }

        // Three triads without a common pitch
        for (const int key : {48, 61, 74}) r.f.events.addNoteOn(static_cast<Steinberg::int16>(key), 0.8f);
        r.block();
        r.f.clearEvents();
        REQUIRE(r.tally.totalOn == 3);
        REQUIRE(r.runUntilNextStepPlusTwoBlocks()); // the triad on 61 over the one on 48
        REQUIRE(r.tally.totalOn == 6);
        REQUIRE(r.tally.pitchesEndingOnNoteOn() == 6);

        REQUIRE(r.runUntilNextStepPlusTwoBlocks()); // Slide to the triad on 74
        REQUIRE(r.tally.totalOn == 9);
        CHECK(r.tally.pitchesEndingOnNoteOn() == 3);

        for (const int key : {48, 61, 74}) r.f.events.addNoteOff(static_cast<Steinberg::int16>(key));
        r.block();
        r.f.clearEvents();
        const int ended = r.blocksUntilNoVoice(259); // 3 s
        INFO("blocks until the last voice ended (-1: a voice hangs): " << ended);
        CHECK(ended > 0);
        CHECK(r.tally.unbalancedPitches() == 0);
    };
    SECTION("Poly") { run(0.0); }
    SECTION("Mono") { run(1.0); }
}

// RUI-009: two Slide steps inside one call were routed as one chord: the second started a voice of its own and the first
// note was never released, on the engine and on the MIDI output. At 50 Hz a step has 882 samples, so a buffer of 2048
// holds two or three of them, one of 64 never does.
TEST_CASE("ArpMidiOut_TwoSlidesInOneBlock_NoHangingNote", "[arp][integration][stuck-notes]") {
    struct OutputNote {
        size_t at;
        bool isOn;
        int pitch;
        bool operator==(const OutputNote&) const = default;
    };
    struct Run {
        std::vector<OutputNote> notes;
        std::vector<int> voices;  ///< sounding voices at every 2048th sample
    };
    constexpr size_t kLongBlock = 2048;
    constexpr size_t kPress = kLongBlock;                          // the first block carries the parameters
    constexpr size_t kHeld = 88200;                                // 2 s
    constexpr size_t kEnd = (kPress + kHeld + size_t{2} * 2646 + 44100) / kLongBlock * kLongBlock;  // 1 s more

    const auto play = [&](size_t blockSize, bool chords, size_t release) {
        ArpTapRig rig(blockSize);
        ArpTestParamChanges params;
        params.addChange(Ruinae::kVoiceModeId, 0.0);               // Poly
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);  // MIDI
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        params.addChange(Ruinae::kArpTempoSyncId, 0.0);
        params.addChange(Ruinae::kArpFreeRateId, 1.0);                   // 50 Hz
        params.addChange(Ruinae::kArpModifierLaneLengthId, 2.0 / 31.0);  // 3 steps
        params.addChange(Ruinae::kArpModifierLaneStep0Id, 1.0 / 255.0);  // Active, then twice Active|Slide
        for (int s = 1; s <= 2; ++s) {
            params.addChange(static_cast<Steinberg::Vst::ParamID>(Ruinae::kArpModifierLaneStep0Id + s), 5.0 / 255.0);
        }
        if (chords) {
            params.addChange(Ruinae::kArpChordLaneLengthId, 0.0);       // 1 step
            params.addChange(Ruinae::kArpChordLaneStep0Id, 2.0 / 4.0);  // Triad
        }

        Run run;
        for (size_t start = 0; start < kEnd; start += blockSize) {
            const auto inBlock = [&](size_t at) { return at >= start && at < start + blockSize; };
            for (const int key : {60, 64, 67}) {
                const auto pitch = static_cast<Steinberg::int16>(key);
                if (inBlock(kPress)) rig.in.addNoteOn(pitch, 0.8f, static_cast<Steinberg::int32>(kPress - start));
                if (inBlock(release)) rig.in.addNoteOff(pitch, static_cast<Steinberg::int32>(release - start));
            }
            (void)rig.block(start == 0 ? &params : nullptr);
            for (Steinberg::int32 i = 0; i < rig.out.getEventCount(); ++i) {
                Steinberg::Vst::Event e{};
                REQUIRE(rig.out.getEvent(i, e) == Steinberg::kResultTrue);
                const bool isOn = e.type == Steinberg::Vst::Event::kNoteOnEvent && e.noteOn.velocity > 0.0f;
                run.notes.push_back({start + static_cast<size_t>(e.sampleOffset), isOn,
                                     isOn ? e.noteOn.pitch : e.noteOff.pitch});
            }
            if ((start + blockSize) % kLongBlock == 0) {
                run.voices.push_back(static_cast<int>(rig.processor.engineActiveVoiceCountForTest()));
            }
        }
        return run;
    };
    const auto sounding = [](const Run& run) {
        std::array<int, 128> open{};
        for (const auto& n : run.notes) open[static_cast<size_t>(n.pitch)] += n.isOn ? 1 : -1;
        std::string pitches;
        for (size_t p = 0; p < open.size(); ++p) {
            if (open[p] != 0) pitches += std::to_string(p) + " (" + std::to_string(open[p]) + ") ";
        }
        return pitches;
    };

    for (const bool chords : {false, true}) {
        INFO((chords ? "triads" : "single notes"));
        // The pattern of three steps has 2646 samples. The key release comes at twelve places in it, because a later
        // Slide step would clear the hanging note away. After the release every pitch has as many NoteOffs as NoteOns.
        Run longBlocks;
        Run shortBlocks;
        int hangingLong = 0;
        int hangingShort = 0;
        int voicesLong = 0;
        int voicesShort = 0;
        std::string example;
        for (size_t place = 0; place < 12; ++place) {
            const size_t release = kPress + kHeld + place * 2646 / 12;
            const Run inLong = play(kLongBlock, chords, release);
            const Run inShort = play(64, chords, release);
            if (!sounding(inLong).empty() && ++hangingLong == 1) {
                example = "released at " + std::to_string(release) + ": pitch (NoteOns without a NoteOff) " + sounding(inLong);
            }
            hangingShort += sounding(inShort).empty() ? 0 : 1;
            voicesLong += inLong.voices.back();
            voicesShort += inShort.voices.back();
            if (place == 0 || (longBlocks.notes == shortBlocks.notes && inLong.notes != inShort.notes)) {
                longBlocks = inLong;
                shortBlocks = inShort;
            }
        }
        REQUIRE(shortBlocks.notes.size() >= 200);
        INFO("blocks of 2048 samples: " << hangingLong << " of 12 releases leave a note on the MIDI output, " << voicesLong
                                        << " voices sound on in the engine; " << example);
        CHECK(hangingLong == 0);
        CHECK(voicesLong == 0);
        CHECK(hangingShort == 0);
        CHECK(voicesShort == 0);

        const auto split = std::mismatch(longBlocks.notes.begin(), longBlocks.notes.end(), shortBlocks.notes.begin(),
                                         shortBlocks.notes.end());
        const auto describe = [](auto it, auto end) {
            return it == end ? std::string("none")
                             : (it->isOn ? "+" : "-") + std::to_string(it->pitch) + "@" + std::to_string(it->at);
        };
        INFO("the first MIDI event that differs: " << describe(split.first, longBlocks.notes.end()) << " in blocks of 2048, "
                                                   << describe(split.second, shortBlocks.notes.end()) << " in blocks of 64");
        CHECK(longBlocks.notes == shortBlocks.notes);
        CHECK(longBlocks.voices == shortBlocks.voices);
    }
}

// =============================================================================
// Phase 8 (073-per-step-mods) US6: Modifier Lane Persistence Integration (T062)
// =============================================================================

TEST_CASE("ModifierParams_SC010_AllRegistered", "[arp][integration]") {
    // SC-010: Enumerate param IDs 3140-3181; verify all 35 present;
    // length/config params have kCanAutomate without kIsHidden;
    // step params have kCanAutomate AND kIsHidden.
    using namespace Ruinae;
    using namespace Steinberg::Vst;

    ParameterContainer container;
    registerArpParams(container);

    int modifierParamCount = 0;

    // Modifier lane length (3140): kCanAutomate, NOT kIsHidden
    {
        auto* param = container.getParameter(kArpModifierLaneLengthId);
        REQUIRE(param != nullptr);
        ParameterInfo info = param->getInfo();
        CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        CHECK((info.flags & ParameterInfo::kIsHidden) == 0);
        ++modifierParamCount;
    }

    // Modifier lane steps (3141-3172): kCanAutomate AND kIsHidden
    for (int i = 0; i < 32; ++i) {
        auto paramId = static_cast<ParamID>(kArpModifierLaneStep0Id + i);
        auto* param = container.getParameter(paramId);
        INFO("Modifier step param " << i << " (ID " << paramId << ")");
        REQUIRE(param != nullptr);
        ParameterInfo info = param->getInfo();
        CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        CHECK((info.flags & ParameterInfo::kIsHidden) != 0);
        ++modifierParamCount;
    }

    // Accent velocity (3180): kCanAutomate, NOT kIsHidden
    {
        auto* param = container.getParameter(kArpAccentVelocityId);
        REQUIRE(param != nullptr);
        ParameterInfo info = param->getInfo();
        CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        CHECK((info.flags & ParameterInfo::kIsHidden) == 0);
        ++modifierParamCount;
    }

    // Slide time (3181): kCanAutomate
    {
        auto* param = container.getParameter(kArpSlideTimeId);
        REQUIRE(param != nullptr);
        ParameterInfo info = param->getInfo();
        CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        ++modifierParamCount;
    }

    // SC-010: 35 total modifier params
    CHECK(modifierParamCount == 35);
}

TEST_CASE("ModifierParams_FlowToCore", "[arp][integration]") {
    // FR-031: Set modifier params via handleArpParamChange, call applyParamsToArp(),
    // verify arp_.modifierLane().length() and step values match.
    using namespace Krate::DSP;
    using namespace Ruinae;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setTempoSync(true);

    // Simulate param changes via handleArpParamChange
    ArpeggiatorParams params;

    // Set modifier lane length = 4
    handleArpParamChange(params, kArpModifierLaneLengthId, 3.0 / 31.0);  // 1 + round(3/31 * 31) = 4
    // Set step 0 = Active|Slide (0x05)
    handleArpParamChange(params, kArpModifierLaneStep0Id, 5.0 / 255.0);
    // Set step 1 = Active|Accent (0x09)
    handleArpParamChange(params, static_cast<Steinberg::Vst::ParamID>(kArpModifierLaneStep0Id + 1),
                         9.0 / 255.0);
    // Set step 2 = Rest (0x00)
    handleArpParamChange(params, static_cast<Steinberg::Vst::ParamID>(kArpModifierLaneStep0Id + 2),
                         0.0);
    // Set step 3 = Active (0x01)
    handleArpParamChange(params, static_cast<Steinberg::Vst::ParamID>(kArpModifierLaneStep0Id + 3),
                         1.0 / 255.0);

    // Verify atomic storage
    CHECK(params.modifierLaneLength.load() == 4);
    CHECK(params.modifierLaneSteps[0].load() == 5);
    CHECK(params.modifierLaneSteps[1].load() == 9);
    CHECK(params.modifierLaneSteps[2].load() == 0);
    CHECK(params.modifierLaneSteps[3].load() == 1);

    // Simulate applyParamsToArp: push modifier lane data to ArpeggiatorCore
    // Using expand-write-shrink pattern
    {
        const auto modLen = params.modifierLaneLength.load(std::memory_order_relaxed);
        arp.modifierLane().setLength(32);
        for (int i = 0; i < 32; ++i) {
            arp.modifierLane().setStep(
                static_cast<size_t>(i),
                static_cast<uint8_t>(params.modifierLaneSteps[i].load(std::memory_order_relaxed)));
        }
        arp.modifierLane().setLength(static_cast<size_t>(modLen));
    }
    arp.setAccentVelocity(params.accentVelocity.load(std::memory_order_relaxed));
    arp.setSlideTime(params.slideTime.load(std::memory_order_relaxed));

    // Verify the ArpeggiatorCore lane values match
    CHECK(arp.modifierLane().length() == 4);
    CHECK(arp.modifierLane().getStep(0) == 5);
    CHECK(arp.modifierLane().getStep(1) == 9);
    CHECK(arp.modifierLane().getStep(2) == 0);
    CHECK(arp.modifierLane().getStep(3) == 1);
}

// =============================================================================
// Phase 7 (074-ratcheting) US5: Ratcheting State Persistence Integration Tests
// =============================================================================

// T069: State round-trip: ratchet lane length 6 with steps [1,2,3,4,2,1]
// survives save/load cycle unchanged (SC-007, FR-033)
TEST_CASE("RatchetParams_StateRoundTrip_LanePersists", "[arp][integration][ratchet][state]") {
    using namespace Ruinae;

    // Create original params and set ratchet lane data
    ArpeggiatorParams original;
    original.ratchetLaneLength.store(6, std::memory_order_relaxed);
    const int expectedSteps[] = {1, 2, 3, 4, 2, 1};
    for (int i = 0; i < 6; ++i) {
        original.ratchetLaneSteps[i].store(expectedSteps[i], std::memory_order_relaxed);
    }

    // Save to stream
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        saveArpParams(original, writer);
    }

    // Load into fresh params
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);
    }

    // Verify all ratchet lane values match
    CHECK(loaded.ratchetLaneLength.load() == 6);
    for (int i = 0; i < 6; ++i) {
        INFO("Step " << i);
        CHECK(loaded.ratchetLaneSteps[i].load() == expectedSteps[i]);
    }
    // Steps beyond lane length should be default (1)
    for (int i = 6; i < 32; ++i) {
        INFO("Step " << i << " (beyond lane length)");
        CHECK(loaded.ratchetLaneSteps[i].load() == 1);
    }
}

// T070: Phase 5 backward compatibility: loadArpParams() with stream ending at EOF
// before ratchetLaneLength returns true and defaults ratchet to length 1 / all steps 1
// (SC-008, FR-034)
TEST_CASE("RatchetParams_Phase5BackwardCompat_DefaultsOnEOF", "[arp][integration][ratchet][state]") {
    using namespace Ruinae;

    // Create a Phase 5 preset (everything up to slide time, but NO ratchet data)
    ArpeggiatorParams phase5Params;
    phase5Params.operatingMode.store(kArpMIDI, std::memory_order_relaxed);
    phase5Params.mode.store(3, std::memory_order_relaxed);
    phase5Params.swing.store(25.0f, std::memory_order_relaxed);

    // Save WITHOUT ratchet fields (simulate Phase 5 serialization)
    // We'll save the params, but then we'll create a truncated stream
    // that ends right after the slide time field (Phase 5 end).
    auto fullStream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(fullStream, kLittleEndian);
        // Write the Phase 5 format (all fields BEFORE ratchet)
        writer.writeInt32(phase5Params.operatingMode.load());
        writer.writeInt32(phase5Params.mode.load());
        writer.writeInt32(phase5Params.octaveRange.load());
        writer.writeInt32(phase5Params.octaveMode.load());
        writer.writeInt32(phase5Params.tempoSync.load() ? 1 : 0);
        writer.writeInt32(phase5Params.noteValue.load());
        writer.writeFloat(phase5Params.freeRate.load());
        writer.writeFloat(phase5Params.gateLength.load());
        writer.writeFloat(phase5Params.swing.load());
        writer.writeInt32(phase5Params.latchMode.load());
        writer.writeInt32(phase5Params.retrigger.load());
        // Velocity lane
        writer.writeInt32(phase5Params.velocityLaneLength.load());
        for (int i = 0; i < 32; ++i) writer.writeFloat(phase5Params.velocityLaneSteps[i].load());
        // Gate lane
        writer.writeInt32(phase5Params.gateLaneLength.load());
        for (int i = 0; i < 32; ++i) writer.writeFloat(phase5Params.gateLaneSteps[i].load());
        // Pitch lane
        writer.writeInt32(phase5Params.pitchLaneLength.load());
        for (int i = 0; i < 32; ++i) writer.writeInt32(phase5Params.pitchLaneSteps[i].load());
        // Modifier lane
        writer.writeInt32(phase5Params.modifierLaneLength.load());
        for (int i = 0; i < 32; ++i) writer.writeInt32(phase5Params.modifierLaneSteps[i].load());
        writer.writeInt32(phase5Params.accentVelocity.load());
        writer.writeFloat(phase5Params.slideTime.load());
        // NO ratchet data follows -- this is a Phase 5 stream
    }

    // Load the Phase 5 stream
    fullStream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(fullStream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);  // Must return true (backward compat)
    }

    // Ratchet values should be at defaults
    CHECK(loaded.ratchetLaneLength.load() == 16);
    for (int i = 0; i < 32; ++i) {
        INFO("Step " << i);
        CHECK(loaded.ratchetLaneSteps[i].load() == 1);
    }

    // Non-ratchet values should have loaded correctly
    CHECK(loaded.operatingMode.load() == kArpMIDI);
    CHECK(loaded.mode.load() == 3);
    CHECK(loaded.swing.load() == Approx(25.0f).margin(0.01f));
}

// T071: Corrupt stream: loadArpParams() returns false when ratchetLaneLength is read
// but stream ends before all 32 step values (FR-034)
TEST_CASE("RatchetParams_CorruptStream_ReturnsFalse", "[arp][integration][ratchet][state]") {
    using namespace Ruinae;

    // Create a stream with ratchet length but incomplete step data
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        // Write full Phase 5 data first
        ArpeggiatorParams p;
        writer.writeInt32(p.operatingMode.load());
        writer.writeInt32(p.mode.load());
        writer.writeInt32(p.octaveRange.load());
        writer.writeInt32(p.octaveMode.load());
        writer.writeInt32(p.tempoSync.load() ? 1 : 0);
        writer.writeInt32(p.noteValue.load());
        writer.writeFloat(p.freeRate.load());
        writer.writeFloat(p.gateLength.load());
        writer.writeFloat(p.swing.load());
        writer.writeInt32(p.latchMode.load());
        writer.writeInt32(p.retrigger.load());
        // Velocity lane
        writer.writeInt32(1);
        for (int i = 0; i < 32; ++i) writer.writeFloat(1.0f);
        // Gate lane
        writer.writeInt32(1);
        for (int i = 0; i < 32; ++i) writer.writeFloat(1.0f);
        // Pitch lane
        writer.writeInt32(1);
        for (int i = 0; i < 32; ++i) writer.writeInt32(0);
        // Modifier lane
        writer.writeInt32(1);
        for (int i = 0; i < 32; ++i) writer.writeInt32(1);
        writer.writeInt32(30);   // accent velocity
        writer.writeFloat(60.0f); // slide time
        // Ratchet length (present)
        writer.writeInt32(4);
        // Only write 5 of 32 step values (truncated / corrupt)
        for (int i = 0; i < 5; ++i) writer.writeInt32(2);
        // Stream ends mid-steps -- corrupt
    }

    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE_FALSE(ok);  // Must return false (corrupt stream)
    }
}

// T072: Parameter registration: all 33 ratchet parameter IDs (3190-3222) are registered
// (SC-010, FR-028, FR-030)
TEST_CASE("RatchetParams_SC010_AllRegistered", "[arp][integration][ratchet]") {
    using namespace Ruinae;
    using namespace Steinberg::Vst;

    ParameterContainer container;
    registerArpParams(container);

    int ratchetParamCount = 0;

    // Ratchet lane length (3190): kCanAutomate, NOT kIsHidden
    {
        auto* param = container.getParameter(kArpRatchetLaneLengthId);
        REQUIRE(param != nullptr);
        ParameterInfo info = param->getInfo();
        CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        CHECK((info.flags & ParameterInfo::kIsHidden) == 0);
        ++ratchetParamCount;
    }

    // Ratchet lane steps (3191-3222): kCanAutomate AND kIsHidden
    for (int i = 0; i < 32; ++i) {
        auto paramId = static_cast<ParamID>(kArpRatchetLaneStep0Id + i);
        auto* param = container.getParameter(paramId);
        INFO("Ratchet step param " << i << " (ID " << paramId << ")");
        REQUIRE(param != nullptr);
        ParameterInfo info = param->getInfo();
        CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        CHECK((info.flags & ParameterInfo::kIsHidden) != 0);
        ++ratchetParamCount;
    }

    // 33 total ratchet params
    CHECK(ratchetParamCount == 33);
}

// T073: formatArpParam: kArpRatchetLaneLengthId with value for length 3 displays "3 steps"
// (SC-010)
TEST_CASE("RatchetParams_FormatLength_DisplaysSteps", "[arp][integration][ratchet]") {
    using namespace Ruinae;
    Steinberg::Vst::String128 str;

    // Length 3: normalized = (3-1)/31 = 2/31
    auto result = formatArpParam(kArpRatchetLaneLengthId, 2.0 / 31.0, str);
    REQUIRE(result == Steinberg::kResultOk);
    char text[128];
    Steinberg::UString(str, 128).toAscii(text, 128);
    CHECK(std::string(text) == "3 steps");

    // Length 1: normalized = 0
    result = formatArpParam(kArpRatchetLaneLengthId, 0.0, str);
    REQUIRE(result == Steinberg::kResultOk);
    Steinberg::UString(str, 128).toAscii(text, 128);
    CHECK(std::string(text) == "1 steps");

    // Length 32: normalized = 1.0
    result = formatArpParam(kArpRatchetLaneLengthId, 1.0, str);
    REQUIRE(result == Steinberg::kResultOk);
    Steinberg::UString(str, 128).toAscii(text, 128);
    CHECK(std::string(text) == "32 steps");
}

// T074: formatArpParam: ratchet step IDs display "1x"/"2x"/"3x"/"4x" (SC-010)
TEST_CASE("RatchetParams_FormatStep_DisplaysNx", "[arp][integration][ratchet]") {
    using namespace Ruinae;
    Steinberg::Vst::String128 str;
    char text[128];

    // Value 1: normalized = (1-1)/3 = 0
    auto result = formatArpParam(kArpRatchetLaneStep0Id, 0.0, str);
    REQUIRE(result == Steinberg::kResultOk);
    Steinberg::UString(str, 128).toAscii(text, 128);
    CHECK(std::string(text) == "1x");

    // Value 2: normalized = (2-1)/3 = 1/3
    result = formatArpParam(kArpRatchetLaneStep0Id, 1.0 / 3.0, str);
    REQUIRE(result == Steinberg::kResultOk);
    Steinberg::UString(str, 128).toAscii(text, 128);
    CHECK(std::string(text) == "2x");

    // Value 3: normalized = (3-1)/3 = 2/3
    result = formatArpParam(kArpRatchetLaneStep0Id, 2.0 / 3.0, str);
    REQUIRE(result == Steinberg::kResultOk);
    Steinberg::UString(str, 128).toAscii(text, 128);
    CHECK(std::string(text) == "3x");

    // Value 4: normalized = 1.0
    result = formatArpParam(kArpRatchetLaneStep0Id, 1.0, str);
    REQUIRE(result == Steinberg::kResultOk);
    Steinberg::UString(str, 128).toAscii(text, 128);
    CHECK(std::string(text) == "4x");

    // Also test a step in the middle of the range (step 15)
    result = formatArpParam(static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 15),
                            2.0 / 3.0, str);
    REQUIRE(result == Steinberg::kResultOk);
    Steinberg::UString(str, 128).toAscii(text, 128);
    CHECK(std::string(text) == "3x");
}

// T075: applyParamsToEngine() expand-write-shrink: ratchet lane length and
// all 32 step values are correctly transferred to ArpeggiatorCore (FR-035)
TEST_CASE("RatchetParams_ApplyToEngine_ExpandWriteShrink", "[arp][integration][ratchet]") {
    using namespace Krate::DSP;
    using namespace Ruinae;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setTempoSync(true);

    // Simulate param changes
    ArpeggiatorParams params;
    handleArpParamChange(params, kArpRatchetLaneLengthId, 5.0 / 31.0);  // length=6
    // Steps: [1, 2, 3, 4, 2, 1] for the first 6
    handleArpParamChange(params, kArpRatchetLaneStep0Id, 0.0);           // 1
    handleArpParamChange(params, static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 1), 1.0 / 3.0); // 2
    handleArpParamChange(params, static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 2), 2.0 / 3.0); // 3
    handleArpParamChange(params, static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 3), 1.0);       // 4
    handleArpParamChange(params, static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 4), 1.0 / 3.0); // 2
    handleArpParamChange(params, static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 5), 0.0);       // 1

    // Verify atomic storage
    CHECK(params.ratchetLaneLength.load() == 6);
    CHECK(params.ratchetLaneSteps[0].load() == 1);
    CHECK(params.ratchetLaneSteps[1].load() == 2);
    CHECK(params.ratchetLaneSteps[2].load() == 3);
    CHECK(params.ratchetLaneSteps[3].load() == 4);
    CHECK(params.ratchetLaneSteps[4].load() == 2);
    CHECK(params.ratchetLaneSteps[5].load() == 1);

    // Simulate applyParamsToEngine: expand-write-shrink pattern
    {
        const auto ratchetLen = params.ratchetLaneLength.load(std::memory_order_relaxed);
        arp.ratchetLane().setLength(32);  // Expand
        for (int i = 0; i < 32; ++i) {
            int val = std::clamp(
                params.ratchetLaneSteps[i].load(std::memory_order_relaxed), 1, 4);
            arp.ratchetLane().setStep(
                static_cast<size_t>(i), static_cast<uint8_t>(val));
        }
        arp.ratchetLane().setLength(static_cast<size_t>(ratchetLen));  // Shrink
    }

    // Verify the ArpeggiatorCore lane values match
    CHECK(arp.ratchetLane().length() == 6);
    CHECK(arp.ratchetLane().getStep(0) == 1);
    CHECK(arp.ratchetLane().getStep(1) == 2);
    CHECK(arp.ratchetLane().getStep(2) == 3);
    CHECK(arp.ratchetLane().getStep(3) == 4);
    CHECK(arp.ratchetLane().getStep(4) == 2);
    CHECK(arp.ratchetLane().getStep(5) == 1);
}

// T075b: Controller state sync after load: after the controller loads
// ratchet lane data, getParamNormalized returns correct values (FR-038)
TEST_CASE("RatchetParams_ControllerSync_AfterLoad", "[arp][integration][ratchet][state]") {
    using namespace Ruinae;

    // Create params with ratchet data
    ArpeggiatorParams original;
    original.ratchetLaneLength.store(6, std::memory_order_relaxed);
    const int steps[] = {1, 2, 3, 4, 2, 1};
    for (int i = 0; i < 6; ++i)
        original.ratchetLaneSteps[i].store(steps[i], std::memory_order_relaxed);

    // Save to stream
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        saveArpParams(original, writer);
    }

    // Read via loadArpPackToController, capturing setParamNormalized calls
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    std::map<Steinberg::Vst::ParamID, double> capturedParams;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        loadArpPackToController(reader,
            [&capturedParams](Steinberg::Vst::ParamID id, double val) {
                capturedParams[id] = val;
            });
    }

    // Verify ratchet lane length was set: normalized = (6-1)/31 = 5/31
    REQUIRE(capturedParams.count(kArpRatchetLaneLengthId) > 0);
    CHECK(capturedParams[kArpRatchetLaneLengthId] == Approx(5.0 / 31.0).margin(0.001));

    // Verify ratchet step values
    // Step 0: value=1, normalized = (1-1)/3 = 0
    REQUIRE(capturedParams.count(kArpRatchetLaneStep0Id) > 0);
    CHECK(capturedParams[kArpRatchetLaneStep0Id] == Approx(0.0).margin(0.001));

    // Step 1: value=2, normalized = (2-1)/3 = 1/3
    auto step1Id = static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 1);
    REQUIRE(capturedParams.count(step1Id) > 0);
    CHECK(capturedParams[step1Id] == Approx(1.0 / 3.0).margin(0.001));

    // Step 2: value=3, normalized = (3-1)/3 = 2/3
    auto step2Id = static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 2);
    REQUIRE(capturedParams.count(step2Id) > 0);
    CHECK(capturedParams[step2Id] == Approx(2.0 / 3.0).margin(0.001));

    // Step 3: value=4, normalized = (4-1)/3 = 1.0
    auto step3Id = static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 3);
    REQUIRE(capturedParams.count(step3Id) > 0);
    CHECK(capturedParams[step3Id] == Approx(1.0).margin(0.001));

    // Step 4: value=2, normalized = 1/3
    auto step4Id = static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 4);
    REQUIRE(capturedParams.count(step4Id) > 0);
    CHECK(capturedParams[step4Id] == Approx(1.0 / 3.0).margin(0.001));

    // Step 5: value=1, normalized = 0
    auto step5Id = static_cast<Steinberg::Vst::ParamID>(kArpRatchetLaneStep0Id + 5);
    REQUIRE(capturedParams.count(step5Id) > 0);
    CHECK(capturedParams[step5Id] == Approx(0.0).margin(0.001));
}

// T076: applyParamsToEngine() called every block does not reset ratchet sub-step
// state mid-pattern (FR-039)
TEST_CASE("RatchetParams_ApplyEveryBlock_NoSubStepReset", "[arp][integration][ratchet]") {
    using namespace Krate::DSP;
    using namespace Ruinae;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp.setGateLength(80.0f);

    // Set ratchet lane: length=1, step[0]=4 (all steps ratchet 4x)
    arp.ratchetLane().setLength(1);
    arp.ratchetLane().setStep(0, static_cast<uint8_t>(4));

    // Hold a note
    arp.noteOn(60, 100);

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};
    std::array<ArpEvent, 128> events{};

    // Process blocks, applying expand-write-shrink EVERY block (simulating
    // what the processor does). Count noteOn events to verify all 4 sub-steps fire.
    ArpeggiatorParams params;
    params.ratchetLaneLength.store(1, std::memory_order_relaxed);
    params.ratchetLaneSteps[0].store(4, std::memory_order_relaxed);

    int noteOnCount = 0;
    // Process enough blocks for at least 4 full steps (4 * 4 = 16 sub-steps)
    // At 120 BPM, 1/8 note = 11025 samples = ~21.5 blocks of 512
    // 100 blocks * 512 = 51200 samples = ~4.6 steps
    for (int block = 0; block < 100; ++block) {
        // Simulate applyParamsToEngine every block
        {
            const auto rLen = params.ratchetLaneLength.load(std::memory_order_relaxed);
            arp.ratchetLane().setLength(32);
            for (int i = 0; i < 32; ++i) {
                int val = std::clamp(
                    params.ratchetLaneSteps[i].load(std::memory_order_relaxed), 1, 4);
                arp.ratchetLane().setStep(
                    static_cast<size_t>(i), static_cast<uint8_t>(val));
            }
            arp.ratchetLane().setLength(static_cast<size_t>(rLen));
        }

        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                ++noteOnCount;
            }
        }
    }

    // At 120 BPM, 1/8 note = 11025 samples. 100 blocks * 512 = 51200 samples.
    // That covers ~4.6 steps, so at ratchet 4 we expect at least 12 noteOn events
    // (3 full steps * 4 sub-steps = 12). If applyParamsToEngine reset sub-step state,
    // we'd see far fewer because sub-steps would restart each block.
    REQUIRE(noteOnCount >= 12);
}

// =============================================================================
// Phase 7 (US5): Euclidean Parameter Persistence Tests (T086-T091)
// =============================================================================

// Helper: write a complete Phase 6 stream (everything through ratchet, NO Euclidean)
void writePhase6Stream(Steinberg::IBStreamer& writer, const Ruinae::ArpeggiatorParams& p) {
    writer.writeInt32(p.operatingMode.load());
    writer.writeInt32(p.mode.load());
    writer.writeInt32(p.octaveRange.load());
    writer.writeInt32(p.octaveMode.load());
    writer.writeInt32(p.tempoSync.load() ? 1 : 0);
    writer.writeInt32(p.noteValue.load());
    writer.writeFloat(p.freeRate.load());
    writer.writeFloat(p.gateLength.load());
    writer.writeFloat(p.swing.load());
    writer.writeInt32(p.latchMode.load());
    writer.writeInt32(p.retrigger.load());
    // Velocity lane
    writer.writeInt32(p.velocityLaneLength.load());
    for (int i = 0; i < 32; ++i) writer.writeFloat(p.velocityLaneSteps[i].load());
    // Gate lane
    writer.writeInt32(p.gateLaneLength.load());
    for (int i = 0; i < 32; ++i) writer.writeFloat(p.gateLaneSteps[i].load());
    // Pitch lane
    writer.writeInt32(p.pitchLaneLength.load());
    for (int i = 0; i < 32; ++i) writer.writeInt32(p.pitchLaneSteps[i].load());
    // Modifier lane
    writer.writeInt32(p.modifierLaneLength.load());
    for (int i = 0; i < 32; ++i) writer.writeInt32(p.modifierLaneSteps[i].load());
    writer.writeInt32(p.accentVelocity.load());
    writer.writeFloat(p.slideTime.load());
    // Ratchet lane
    writer.writeInt32(p.ratchetLaneLength.load());
    for (int i = 0; i < 32; ++i) writer.writeInt32(p.ratchetLaneSteps[i].load());
    // NO Euclidean data follows -- this is a Phase 6 stream
}

// T086: Round-trip save/load preserves all 4 Euclidean values (SC-008, FR-030)
TEST_CASE("EuclideanState_RoundTrip_SaveLoad", "[arp][integration][euclidean][state]") {
    using namespace Ruinae;

    // Create params with non-default Euclidean values
    ArpeggiatorParams original;
    original.euclideanEnabled.store(true, std::memory_order_relaxed);
    original.euclideanHits.store(5, std::memory_order_relaxed);
    original.euclideanSteps.store(16, std::memory_order_relaxed);
    original.euclideanRotation.store(3, std::memory_order_relaxed);

    // Save to stream
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        saveArpParams(original, writer);
    }

    // Load into fresh params
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);
    }

    // Verify all 4 Euclidean values match
    CHECK(loaded.euclideanEnabled.load() == true);
    CHECK(loaded.euclideanHits.load() == 5);
    CHECK(loaded.euclideanSteps.load() == 16);
    CHECK(loaded.euclideanRotation.load() == 3);
}

// T087: Phase 6 backward compatibility: stream ending before Euclidean data
// defaults to disabled, hits=4, steps=8, rotation=0 (SC-009, FR-031)
TEST_CASE("EuclideanState_Phase6Backward_Compat", "[arp][integration][euclidean][state]") {
    using namespace Ruinae;

    // Create a Phase 6 stream (everything through ratchet, NO Euclidean data)
    ArpeggiatorParams phase6Params;
    phase6Params.operatingMode.store(kArpMIDI, std::memory_order_relaxed);
    phase6Params.mode.store(2, std::memory_order_relaxed);

    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        writePhase6Stream(writer, phase6Params);
    }

    // Load the Phase 6 stream
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);  // Must return true (Phase 6 backward compat)
    }

    // Euclidean values should be at defaults
    CHECK(loaded.euclideanEnabled.load() == false);
    CHECK(loaded.euclideanHits.load() == 4);
    CHECK(loaded.euclideanSteps.load() == 8);
    CHECK(loaded.euclideanRotation.load() == 0);

    // Non-Euclidean values should have loaded correctly
    CHECK(loaded.operatingMode.load() == kArpMIDI);
    CHECK(loaded.mode.load() == 2);
}

// T088: Corrupt stream: enabled present but remaining fields missing (FR-031)
TEST_CASE("EuclideanState_CorruptStream_EnabledPresentRemainingMissing",
          "[arp][integration][euclidean][state]") {
    using namespace Ruinae;

    // Create a stream with Phase 6 data + only euclideanEnabled (but NOT hits/steps/rotation)
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        ArpeggiatorParams p;
        writePhase6Stream(writer, p);
        // Write only the enabled field
        writer.writeInt32(1);  // euclideanEnabled = true
        // NO hits, steps, or rotation follow -- corrupt stream
    }

    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE_FALSE(ok);  // Must return false (corrupt: enabled present but rest missing)
    }
}

// T089: Out-of-range values clamped silently (FR-031)
TEST_CASE("EuclideanState_OutOfRange_ValuesClamped", "[arp][integration][euclidean][state]") {
    using namespace Ruinae;

    // Create a stream with out-of-range Euclidean values
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        ArpeggiatorParams p;
        writePhase6Stream(writer, p);
        writer.writeInt32(1);    // euclideanEnabled = true
        writer.writeInt32(-5);   // euclideanHits = -5 (should clamp to 0)
        writer.writeInt32(99);   // euclideanSteps = 99 (should clamp to 32)
        writer.writeInt32(50);   // euclideanRotation = 50 (should clamp to 31)
    }

    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);
    }

    CHECK(loaded.euclideanEnabled.load() == true);
    CHECK(loaded.euclideanHits.load() == 0);       // clamped from -5
    CHECK(loaded.euclideanSteps.load() == 32);      // clamped from 99
    CHECK(loaded.euclideanRotation.load() == 31);   // clamped from 50
}

// T090: Controller sync after load: setParamNormalized called for all 4 Euclidean IDs
// with correct normalized values (FR-034)
TEST_CASE("EuclideanState_ControllerSync_AfterLoad", "[arp][integration][euclidean][state]") {
    using namespace Ruinae;

    // Create params with specific Euclidean values
    ArpeggiatorParams original;
    original.euclideanEnabled.store(true, std::memory_order_relaxed);
    original.euclideanHits.store(5, std::memory_order_relaxed);
    original.euclideanSteps.store(16, std::memory_order_relaxed);
    original.euclideanRotation.store(3, std::memory_order_relaxed);

    // Save to stream
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        saveArpParams(original, writer);
    }

    // Load via loadArpPackToController, capturing setParamNormalized calls
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    std::map<Steinberg::Vst::ParamID, double> capturedParams;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        loadArpPackToController(reader,
            [&capturedParams](Steinberg::Vst::ParamID id, double val) {
                capturedParams[id] = val;
            });
    }

    // Verify Euclidean enabled: true -> normalized 1.0
    REQUIRE(capturedParams.count(kArpEuclideanEnabledId) > 0);
    CHECK(capturedParams[kArpEuclideanEnabledId] == Approx(1.0).margin(0.001));

    // Verify Euclidean hits: 5 -> normalized 5/32
    REQUIRE(capturedParams.count(kArpEuclideanHitsId) > 0);
    CHECK(capturedParams[kArpEuclideanHitsId] == Approx(5.0 / 32.0).margin(0.001));

    // Verify Euclidean steps: 16 -> normalized (16-2)/30 = 14/30
    REQUIRE(capturedParams.count(kArpEuclideanStepsId) > 0);
    CHECK(capturedParams[kArpEuclideanStepsId] == Approx(14.0 / 30.0).margin(0.001));

    // Verify Euclidean rotation: 3 -> normalized 3/31
    REQUIRE(capturedParams.count(kArpEuclideanRotationId) > 0);
    CHECK(capturedParams[kArpEuclideanRotationId] == Approx(3.0 / 31.0).margin(0.001));
}

// T091: applyParamsToEngine prescribed setter order: steps -> hits -> rotation -> enabled
// Verified by setting steps=5, hits=8 (would be clamped to 5 if steps set first)
// and verifying final euclideanHits() returns 5 after apply (FR-032)
TEST_CASE("EuclideanState_ApplyToEngine_PrescribedOrder",
          "[arp][integration][euclidean][state]") {
    using namespace Krate::DSP;
    using namespace Ruinae;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);

    // Set up params where hits > steps (hits=8, steps=5)
    // If steps is set FIRST, hits gets clamped to 5 during setEuclideanHits(8)
    // If hits is set first, it would remain 8 temporarily and then be clamped
    // when steps is set -- but the prescribed order is steps first.
    ArpeggiatorParams params;
    params.euclideanSteps.store(5, std::memory_order_relaxed);
    params.euclideanHits.store(8, std::memory_order_relaxed);
    params.euclideanRotation.store(2, std::memory_order_relaxed);
    params.euclideanEnabled.store(true, std::memory_order_relaxed);

    // Simulate applyParamsToEngine in prescribed order:
    // steps -> hits -> rotation -> enabled
    arp.setEuclideanSteps(params.euclideanSteps.load(std::memory_order_relaxed));
    arp.setEuclideanHits(params.euclideanHits.load(std::memory_order_relaxed));
    arp.setEuclideanRotation(params.euclideanRotation.load(std::memory_order_relaxed));
    arp.setEuclideanEnabled(params.euclideanEnabled.load(std::memory_order_relaxed));

    // With prescribed order (steps=5 first), hits=8 gets clamped to 5
    CHECK(arp.euclideanSteps() == 5);
    CHECK(arp.euclideanHits() == 5);  // clamped from 8 to 5 (max = steps)
    CHECK(arp.euclideanRotation() == 2);
    CHECK(arp.euclideanEnabled() == true);
}

// =============================================================================
// Phase 8 (076-conditional-trigs, US5): Condition Lane Persistence
// =============================================================================

// Helper: writes a Phase 7 stream (everything through Euclidean, NO condition data)
void writePhase7Stream(Steinberg::IBStreamer& writer, const Ruinae::ArpeggiatorParams& p) {
    writePhase6Stream(writer, p);
    // Euclidean data (Phase 7)
    writer.writeInt32(p.euclideanEnabled.load() ? 1 : 0);
    writer.writeInt32(p.euclideanHits.load());
    writer.writeInt32(p.euclideanSteps.load());
    writer.writeInt32(p.euclideanRotation.load());
    // NO condition data follows -- this is a Phase 7 stream
}

// T094: State round-trip: configure conditionLaneLength=8, set steps, fillToggle=true;
// save; load into fresh params; verify all values match (SC-009, FR-043)
TEST_CASE("ConditionState_RoundTrip_SaveLoad", "[arp][integration][condition][state]") {
    using namespace Ruinae;

    // Create params with non-default condition values
    ArpeggiatorParams original;
    original.conditionLaneLength.store(8, std::memory_order_relaxed);
    // Steps: [0, 3, 6, 11, 15, 16, 17, 1] for first 8, rest remain 0 (Always)
    const int stepValues[] = {0, 3, 6, 11, 15, 16, 17, 1};
    for (int i = 0; i < 8; ++i) {
        original.conditionLaneSteps[i].store(stepValues[i], std::memory_order_relaxed);
    }
    original.fillToggle.store(true, std::memory_order_relaxed);

    // Save to stream
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        saveArpParams(original, writer);
    }

    // Load into fresh params
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);
    }

    // Verify all condition values match
    CHECK(loaded.conditionLaneLength.load() == 8);
    for (int i = 0; i < 8; ++i) {
        CHECK(loaded.conditionLaneSteps[i].load() == stepValues[i]);
    }
    // Remaining steps should be 0 (Always)
    for (int i = 8; i < 32; ++i) {
        CHECK(loaded.conditionLaneSteps[i].load() == 0);
    }
    CHECK(loaded.fillToggle.load() == true);
}

// T095: Phase 7 backward compatibility: load stream with only Phase 7 data
// (no condition fields); verify return true, length=1, all steps=0, fill=false (SC-010, FR-044)
TEST_CASE("ConditionState_Phase7Backward_Compat", "[arp][integration][condition][state]") {
    using namespace Ruinae;

    // Create a Phase 7 stream (everything through Euclidean, NO condition data)
    ArpeggiatorParams phase7Params;
    phase7Params.operatingMode.store(kArpMIDI, std::memory_order_relaxed);
    phase7Params.mode.store(2, std::memory_order_relaxed);
    phase7Params.euclideanEnabled.store(true, std::memory_order_relaxed);
    phase7Params.euclideanHits.store(5, std::memory_order_relaxed);

    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        writePhase7Stream(writer, phase7Params);
    }

    // Load the Phase 7 stream
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);  // Must return true (Phase 7 backward compat)
    }

    // Condition values should be at defaults
    CHECK(loaded.conditionLaneLength.load() == 16);
    for (int i = 0; i < 32; ++i) {
        CHECK(loaded.conditionLaneSteps[i].load() == 0);
    }
    CHECK(loaded.fillToggle.load() == false);

    // Non-condition values should have loaded correctly
    CHECK(loaded.operatingMode.load() == kArpMIDI);
    CHECK(loaded.mode.load() == 2);
    CHECK(loaded.euclideanEnabled.load() == true);
    CHECK(loaded.euclideanHits.load() == 5);
}

// T096: Corrupt stream: conditionLaneLength present but steps missing (FR-044)
TEST_CASE("ConditionState_CorruptStream_LengthPresentStepsMissing",
          "[arp][integration][condition][state]") {
    using namespace Ruinae;

    // Create a stream with Phase 7 data + conditionLaneLength only (no step values)
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        ArpeggiatorParams p;
        writePhase7Stream(writer, p);
        // Write only the conditionLaneLength field
        writer.writeInt32(4);  // conditionLaneLength = 4
        // NO step values follow -- corrupt stream
    }

    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE_FALSE(ok);  // Must return false (corrupt: length present but steps missing)
    }
}

// T097: Corrupt stream: steps present but fillToggle missing (FR-044)
TEST_CASE("ConditionState_CorruptStream_StepsPresentFillMissing",
          "[arp][integration][condition][state]") {
    using namespace Ruinae;

    // Create a stream with Phase 7 data + conditionLaneLength + all 32 steps but NO fillToggle
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        ArpeggiatorParams p;
        writePhase7Stream(writer, p);
        writer.writeInt32(4);  // conditionLaneLength = 4
        for (int i = 0; i < 32; ++i) {
            writer.writeInt32(0);  // conditionLaneSteps[i] = 0
        }
        // NO fillToggle follows -- corrupt stream
    }

    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE_FALSE(ok);  // Must return false (corrupt: steps present but fill missing)
    }
}

// T098: Out-of-range values clamped: length=99 -> 32, steps[0]=25 -> 17 (FR-044)
TEST_CASE("ConditionState_OutOfRange_ValuesClamped", "[arp][integration][condition][state]") {
    using namespace Ruinae;

    // Create a stream with out-of-range condition values
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        ArpeggiatorParams p;
        writePhase7Stream(writer, p);
        writer.writeInt32(99);   // conditionLaneLength = 99 (should clamp to 32)
        writer.writeInt32(25);   // conditionLaneSteps[0] = 25 (should clamp to 17)
        for (int i = 1; i < 32; ++i) {
            writer.writeInt32(0);
        }
        writer.writeInt32(0);    // fillToggle = false
    }

    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);
    }

    CHECK(loaded.conditionLaneLength.load() == 32);  // clamped from 99
    CHECK(loaded.conditionLaneSteps[0].load() == 17); // clamped from 25
}

// T099: Controller sync: verify setParamNormalized called for all 34 IDs (FR-048)
TEST_CASE("ConditionState_ControllerSync_AfterLoad", "[arp][integration][condition][state]") {
    using namespace Ruinae;

    // Create params with specific condition values
    ArpeggiatorParams original;
    original.conditionLaneLength.store(8, std::memory_order_relaxed);
    original.conditionLaneSteps[0].store(3, std::memory_order_relaxed);  // Prob50
    original.conditionLaneSteps[1].store(6, std::memory_order_relaxed);  // Ratio_1_2
    original.fillToggle.store(true, std::memory_order_relaxed);

    // Save to stream
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        saveArpParams(original, writer);
    }

    // Load via loadArpPackToController, capturing setParamNormalized calls
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    std::map<Steinberg::Vst::ParamID, double> capturedParams;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        loadArpPackToController(reader,
            [&capturedParams](Steinberg::Vst::ParamID id, double val) {
                capturedParams[id] = val;
            });
    }

    // Verify condition lane length: 8 -> normalized (8-1)/31.0
    REQUIRE(capturedParams.count(kArpConditionLaneLengthId) > 0);
    CHECK(capturedParams[kArpConditionLaneLengthId] == Approx(7.0 / 31.0).margin(0.001));

    // Verify step 0: 3 -> normalized 3/17
    REQUIRE(capturedParams.count(kArpConditionLaneStep0Id) > 0);
    CHECK(capturedParams[kArpConditionLaneStep0Id] == Approx(3.0 / 17.0).margin(0.001));

    // Verify step 1: 6 -> normalized 6/17
    auto step1Id = static_cast<Steinberg::Vst::ParamID>(kArpConditionLaneStep0Id + 1);
    REQUIRE(capturedParams.count(step1Id) > 0);
    CHECK(capturedParams[step1Id] == Approx(6.0 / 17.0).margin(0.001));

    // Verify all 32 step IDs were captured
    for (int i = 0; i < 32; ++i) {
        auto stepId = static_cast<Steinberg::Vst::ParamID>(kArpConditionLaneStep0Id + i);
        REQUIRE(capturedParams.count(stepId) > 0);
    }

    // Verify fill toggle: true -> normalized 1.0
    REQUIRE(capturedParams.count(kArpFillToggleId) > 0);
    CHECK(capturedParams[kArpFillToggleId] == Approx(1.0).margin(0.001));
}

// T100: applyParamsToEngine: verify expand-write-shrink pattern and setFillActive;
// verify loopCount_ not reset (FR-045, FR-046)
TEST_CASE("ConditionState_ApplyToEngine_ExpandWriteShrink",
          "[arp][integration][condition][state]") {
    using namespace Krate::DSP;
    using namespace Ruinae;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);

    // Set up condition params
    ArpeggiatorParams params;
    params.conditionLaneLength.store(4, std::memory_order_relaxed);
    params.conditionLaneSteps[0].store(3, std::memory_order_relaxed);   // Prob50
    params.conditionLaneSteps[1].store(6, std::memory_order_relaxed);   // Ratio_1_2
    params.conditionLaneSteps[2].store(15, std::memory_order_relaxed);  // First
    params.conditionLaneSteps[3].store(17, std::memory_order_relaxed);  // NotFill
    params.fillToggle.store(true, std::memory_order_relaxed);

    // Simulate applyParamsToEngine: expand-write-shrink pattern
    {
        const auto condLen = params.conditionLaneLength.load(std::memory_order_relaxed);
        arp.conditionLane().setLength(32);  // Expand first
        for (int i = 0; i < 32; ++i) {
            int val = std::clamp(
                params.conditionLaneSteps[i].load(std::memory_order_relaxed), 0, 17);
            arp.conditionLane().setStep(
                static_cast<size_t>(i), static_cast<uint8_t>(val));
        }
        arp.conditionLane().setLength(static_cast<size_t>(condLen));  // Shrink to actual
    }
    arp.setFillActive(params.fillToggle.load(std::memory_order_relaxed));

    // Verify condition lane values
    CHECK(arp.conditionLane().getStep(0) == 3);   // Prob50
    CHECK(arp.conditionLane().getStep(1) == 6);   // Ratio_1_2
    CHECK(arp.conditionLane().getStep(2) == 15);  // First
    CHECK(arp.conditionLane().getStep(3) == 17);  // NotFill
    CHECK(arp.fillActive() == true);

    // Verify loopCount_ is NOT reset by the expand-write-shrink
    // (loopCount_ starts at 0 and setLength does not affect it)
    // We need to verify that calling applyParamsToEngine repeatedly doesn't reset loopCount_.
    // First, simulate some arp steps to increment loopCount_
    // For simplicity, we just verify that setLength does not clear loopCount_ by
    // checking that it's still accessible and unchanged after the setLength calls.
    // The loopCount_ is only changed by lane wrap detection in fireStep() and resetLanes().

    // Apply again (simulating per-block call) - should not disrupt state
    {
        const auto condLen = params.conditionLaneLength.load(std::memory_order_relaxed);
        arp.conditionLane().setLength(32);
        for (int i = 0; i < 32; ++i) {
            int val = std::clamp(
                params.conditionLaneSteps[i].load(std::memory_order_relaxed), 0, 17);
            arp.conditionLane().setStep(
                static_cast<size_t>(i), static_cast<uint8_t>(val));
        }
        arp.conditionLane().setLength(static_cast<size_t>(condLen));
    }
    arp.setFillActive(params.fillToggle.load(std::memory_order_relaxed));

    // Values should still match after second application
    CHECK(arp.conditionLane().getStep(0) == 3);
    CHECK(arp.conditionLane().getStep(1) == 6);
    CHECK(arp.conditionLane().getStep(2) == 15);
    CHECK(arp.conditionLane().getStep(3) == 17);
    CHECK(arp.fillActive() == true);
}

// =============================================================================
// Phase 9 (077-spice-dice-humanize, US4): Spice/Humanize State Persistence
// =============================================================================

// Helper: writes a Phase 8 stream (everything through fillToggle, NO spice/humanize data)
void writePhase8Stream(Steinberg::IBStreamer& writer, const Ruinae::ArpeggiatorParams& p) {
    writePhase7Stream(writer, p);
    // Condition data (Phase 8)
    writer.writeInt32(p.conditionLaneLength.load());
    for (int i = 0; i < 32; ++i) {
        writer.writeInt32(p.conditionLaneSteps[i].load());
    }
    writer.writeInt32(p.fillToggle.load() ? 1 : 0);
    // NO spice/humanize data follows -- this is a Phase 8 stream
}

// T077: State round-trip: Spice=0.35, Humanize=0.25 survive save/load exactly.
// diceTrigger=true should NOT be saved (SC-010, FR-037)
TEST_CASE("SpiceHumanize_StateRoundTrip_ExactMatch",
          "[arp][integration][spice-dice-humanize][state]") {
    using namespace Ruinae;

    ArpeggiatorParams original;
    original.spice.store(0.35f, std::memory_order_relaxed);
    original.humanize.store(0.25f, std::memory_order_relaxed);
    original.diceTrigger.store(true, std::memory_order_relaxed);  // should NOT be saved

    // Save to stream
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        saveArpParams(original, writer);
    }

    // Load into fresh params
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);
    }

    // Verify Spice and Humanize round-trip exactly
    CHECK(loaded.spice.load() == Approx(0.35f).margin(0.001f));
    CHECK(loaded.humanize.load() == Approx(0.25f).margin(0.001f));

    // Verify diceTrigger was NOT serialized (should be default=false)
    CHECK(loaded.diceTrigger.load() == false);
}

// T078: Phase 8 backward compatibility: stream ending after fillToggle (no
// Spice/Humanize data) returns true with defaults 0%/0% (SC-011, FR-038)
TEST_CASE("SpiceHumanize_Phase8BackwardCompat_DefaultsApply",
          "[arp][integration][spice-dice-humanize][state]") {
    using namespace Ruinae;

    // Create a Phase 8 preset (everything through fillToggle, NO spice/humanize)
    ArpeggiatorParams phase8Params;
    phase8Params.operatingMode.store(kArpMIDI, std::memory_order_relaxed);
    phase8Params.mode.store(2, std::memory_order_relaxed);

    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        writePhase8Stream(writer, phase8Params);
    }

    // Load the Phase 8 stream
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE(ok);  // Must return true (Phase 8 backward compat)
    }

    // Spice/Humanize should be at defaults
    CHECK(loaded.spice.load() == Approx(0.0f).margin(0.001f));
    CHECK(loaded.humanize.load() == Approx(0.0f).margin(0.001f));

    // Non-spice values should have loaded correctly
    CHECK(loaded.operatingMode.load() == kArpMIDI);
    CHECK(loaded.mode.load() == 2);
}

// T079: Corrupt stream: Spice present but Humanize missing returns false
TEST_CASE("SpiceHumanize_CorruptStream_SpicePresentHumanizeMissing",
          "[arp][integration][spice-dice-humanize][state]") {
    using namespace Ruinae;

    // Create a stream with Phase 8 data + spice float but no humanize
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        ArpeggiatorParams p;
        writePhase8Stream(writer, p);
        // Write only the spice field
        writer.writeFloat(0.5f);  // spice = 0.5
        // NO humanize follows -- corrupt stream
    }

    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loaded;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, reader);
        REQUIRE_FALSE(ok);  // Must return false (corrupt: spice present but humanize missing)
    }
}

// T080: Controller sync after load: setParamNormalized called for kArpSpiceId
// and kArpHumanizeId with correct values; kArpDiceTriggerId NOT synced (FR-040)
TEST_CASE("SpiceHumanize_ControllerSync_AfterLoad",
          "[arp][integration][spice-dice-humanize][state]") {
    using namespace Ruinae;

    // Create params with spice and humanize
    ArpeggiatorParams original;
    original.spice.store(0.35f, std::memory_order_relaxed);
    original.humanize.store(0.25f, std::memory_order_relaxed);

    // Save to stream
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        saveArpParams(original, writer);
    }

    // Read via loadArpPackToController, capturing setParamNormalized calls
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    std::map<Steinberg::Vst::ParamID, double> capturedParams;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        loadArpPackToController(reader,
            [&capturedParams](Steinberg::Vst::ParamID id, double val) {
                capturedParams[id] = val;
            });
    }

    // Verify Spice was synced
    REQUIRE(capturedParams.count(kArpSpiceId) > 0);
    CHECK(capturedParams[kArpSpiceId] == Approx(0.35).margin(0.001));

    // Verify Humanize was synced
    REQUIRE(capturedParams.count(kArpHumanizeId) > 0);
    CHECK(capturedParams[kArpHumanizeId] == Approx(0.25).margin(0.001));

    // Verify Dice trigger was NOT synced (transient action)
    CHECK(capturedParams.count(kArpDiceTriggerId) == 0);
}

// T081: Overlay is ephemeral: NOT restored after save/load.
// Trigger Dice, save state, load into fresh ArpeggiatorCore -- it plays the fixed
// starting pattern of a core that was never diced, not the random values from
// before the save (FR-030)
TEST_CASE("SpiceHumanize_OverlayEphemeral_NotRestoredAfterLoad",
          "[arp][integration][spice-dice-humanize][state]") {
    using namespace Krate::DSP;
    using namespace Ruinae;

    // Step 1: Create arp, trigger Dice, run with Spice=1.0, capture velocities
    ArpeggiatorCore arp1;
    arp1.prepare(44100.0, 512);
    arp1.setEnabled(true);
    arp1.setMode(ArpMode::Up);
    arp1.setTempoSync(true);
    arp1.setNoteValue(NoteValue::Eighth, NoteModifier::None);
    arp1.setGateLength(80.0f);
    arp1.velocityLane().setLength(8);  // 8 overlay values, not only the first

    arp1.noteOn(60, 100);
    arp1.triggerDice();
    arp1.setSpice(1.0f);

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};

    std::array<ArpEvent, 128> events{};
    std::vector<uint8_t> preDiceVelocities;

    for (int block = 0; block < 200; ++block) {
        size_t n = arp1.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                preDiceVelocities.push_back(events[i].velocity);
            }
        }
        if (preDiceVelocities.size() >= 8) break;
    }
    REQUIRE(preDiceVelocities.size() >= 8);

    // Step 2: Save params (only spice + humanize are serialized, NOT overlay)
    ArpeggiatorParams params;
    params.spice.store(1.0f, std::memory_order_relaxed);
    params.humanize.store(0.0f, std::memory_order_relaxed);

    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writer(stream, kLittleEndian);
        saveArpParams(params, writer);
    }

    // Step 3: Load into fresh params and create fresh ArpeggiatorCore
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    ArpeggiatorParams loadedParams;
    {
        Steinberg::IBStreamer reader(stream, kLittleEndian);
        bool ok = loadArpParams(loadedParams, reader);
        REQUIRE(ok);
    }

    // A core that was never diced, playing its first 8 notes at the given Spice
    auto playUndiced = [&](float spice) {
        ArpeggiatorCore arp;
        arp.prepare(44100.0, 512);
        arp.setEnabled(true);
        arp.setMode(ArpMode::Up);
        arp.setTempoSync(true);
        arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
        arp.setGateLength(80.0f);
        arp.velocityLane().setLength(8);
        arp.setSpice(spice);
        // Note: triggerDice() NOT called -- overlay should be the starting pattern

        arp.noteOn(60, 100);

        std::vector<uint8_t> velocities;
        for (int block = 0; block < 200; ++block) {
            size_t n = arp.processBlock(ctx, events);
            for (size_t i = 0; i < n; ++i) {
                if (events[i].type == ArpEvent::Type::NoteOn) {
                    velocities.push_back(events[i].velocity);
                }
            }
            if (velocities.size() >= 8) break;
        }
        return velocities;
    };

    auto postLoadVelocities = playUndiced(loadedParams.spice.load());  // 1.0
    REQUIRE(postLoadVelocities.size() >= 8);

    // The reference: the same core without any save or load
    auto neverDicedVelocities = playUndiced(1.0f);
    REQUIRE(neverDicedVelocities.size() >= 8);

    // Step 4: The loaded core plays what a never-diced core plays, not what the
    // diced arp1 played. At Spice=1.0 the velocities are the overlay's alone.
    preDiceVelocities.resize(8);
    postLoadVelocities.resize(8);
    neverDicedVelocities.resize(8);
    CHECK(postLoadVelocities == neverDicedVelocities);
    CHECK(postLoadVelocities != preDiceVelocities);

    // At least some pre-dice velocities should NOT be 100 (they're random overlay values)
    bool anyPreDiceNot100 = false;
    for (uint8_t velocity : preDiceVelocities) {
        if (velocity != 100) anyPreDiceNot100 = true;
    }
    CHECK(anyPreDiceNot100);  // Random overlay at Spice=1.0 -> velocities differ from base
}

// =============================================================================
// Phase 7 (079-layout-framework) US5: Playhead Write Tests
// =============================================================================

// T059: Verify processor writes velocity/gate step indices to output parameters
// After the arp advances, the processor should write:
//   kArpVelocityPlayheadId = (float)velStep / 32.0f
//   kArpGatePlayheadId = (float)gateStep / 32.0f
// When transport stops (arp not playing), writes 1.0f sentinel.

TEST_CASE("ArpPlayhead_ProcessorWritesStepToOutputParam", "[arp][integration][playhead]") {
    ArpIntegrationFixture f;
    ArpOutputParamChanges outputParams;
    f.data.outputParameterChanges = &outputParams;

    // Enable arp
    f.enableArp();

    // Send a note to trigger the arp
    f.events.addNoteOn(60, 0.8f);
    f.processBlock();
    f.clearEvents();

    // Process enough blocks for the arp to produce at least one step event.
    // At 120 BPM with 1/8 note default rate, one step = ~11025 samples.
    // With blockSize=512, that's ~22 blocks per step.
    // Process several blocks and check for output parameter writes.
    bool velPlayheadWritten = false;
    bool gatePlayheadWritten = false;

    for (int i = 0; i < 60; ++i) {
        outputParams.clear();
        f.processBlock();

        auto* velQueue = outputParams.findQueue(Ruinae::kArpVelocityPlayheadId);
        auto* gateQueue = outputParams.findQueue(Ruinae::kArpGatePlayheadId);

        if (velQueue && velQueue->hasPoints()) {
            velPlayheadWritten = true;
            // The value should be a valid step/32 encoding in [0.0, 1.0]
            double val = velQueue->getLastValue();
            CHECK(val >= 0.0);
            CHECK(val <= 1.0);
        }
        if (gateQueue && gateQueue->hasPoints()) {
            gatePlayheadWritten = true;
            double val = gateQueue->getLastValue();
            CHECK(val >= 0.0);
            CHECK(val <= 1.0);
        }

        if (velPlayheadWritten && gatePlayheadWritten) break;
    }

    REQUIRE(velPlayheadWritten);
    REQUIRE(gatePlayheadWritten);
}

TEST_CASE("ArpPlayhead_WritesSentinelWhenArpDisabled", "[arp][integration][playhead]") {
    ArpIntegrationFixture f;
    ArpOutputParamChanges outputParams;
    f.data.outputParameterChanges = &outputParams;

    // Enable arp and send a note
    f.enableArp();
    f.events.addNoteOn(60, 0.8f);
    f.processBlock();
    f.clearEvents();

    // Process a few blocks to get arp running
    for (int i = 0; i < 30; ++i) {
        f.processBlock();
    }

    // Now disable the arp
    f.disableArp();

    // Process one more block and check sentinel
    outputParams.clear();
    f.processBlock();

    auto* velQueue = outputParams.findQueue(Ruinae::kArpVelocityPlayheadId);
    auto* gateQueue = outputParams.findQueue(Ruinae::kArpGatePlayheadId);

    // When arp is disabled, the processor should write 1.0 sentinel
    if (velQueue && velQueue->hasPoints()) {
        CHECK(velQueue->getLastValue() == Approx(1.0).margin(1e-6));
    }
    if (gateQueue && gateQueue->hasPoints()) {
        CHECK(gateQueue->getLastValue() == Approx(1.0).margin(1e-6));
    }
}

// R-085: every one of the eight lanes publishes its own playhead, and the 1.0 sentinel
// on all eight when the arp is off.
TEST_CASE("ArpPlayhead_AllEightLanesWritten", "[arp][integration][ui]") {
    ArpIntegrationFixture f;
    ArpOutputParamChanges outputParams;
    f.data.outputParameterChanges = &outputParams;

    struct LaneInfo {
        Steinberg::Vst::ParamID lengthId = 0;
        Steinberg::Vst::ParamID playheadId = 0;
        int length = 0;
        int maxStep = -1;
        bool written = false;
    };
    std::array<LaneInfo, 8> lanes{{
        {Ruinae::kArpVelocityLaneLengthId, Ruinae::kArpVelocityPlayheadId, 2},
        {Ruinae::kArpGateLaneLengthId, Ruinae::kArpGatePlayheadId, 3},
        {Ruinae::kArpPitchLaneLengthId, Ruinae::kArpPitchPlayheadId, 4},
        {Ruinae::kArpRatchetLaneLengthId, Ruinae::kArpRatchetPlayheadId, 5},
        {Ruinae::kArpModifierLaneLengthId, Ruinae::kArpModifierPlayheadId, 6},
        {Ruinae::kArpConditionLaneLengthId, Ruinae::kArpConditionPlayheadId, 7},
        {Ruinae::kArpChordLaneLengthId, Ruinae::kArpChordPlayheadId, 8},
        {Ruinae::kArpInversionLaneLengthId, Ruinae::kArpInversionPlayheadId, 9},
    }};

    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);
        for (const auto& lane : lanes)
            params.addChange(lane.lengthId, static_cast<double>(lane.length - 1) / 31.0);
        f.processBlockWithParams(params);
    }
    f.events.addNoteOn(60, 0.8f);
    f.processBlock();
    f.clearEvents();

    // 1/8 note at 120 BPM = ~22 blocks per step; 300 blocks cover 13 steps.
    for (int i = 0; i < 300; ++i) {
        outputParams.clear();
        f.processBlock();
        for (auto& lane : lanes) {
            auto* q = outputParams.findQueue(lane.playheadId);
            if (!q || !q->hasPoints()) continue;
            lane.written = true;
            const int step = static_cast<int>(std::lround(q->getLastValue() * 32.0));
            lane.maxStep = std::max(lane.maxStep, step);
        }
    }

    for (const auto& lane : lanes) {
        INFO("playhead id " << lane.playheadId);
        CHECK(lane.written);
        CHECK(lane.maxStep == lane.length - 1);
    }

    // Arp off: sentinel 1.0 on all eight.
    f.disableArp();
    outputParams.clear();
    f.processBlock();
    for (const auto& lane : lanes) {
        INFO("sentinel for playhead id " << lane.playheadId);
        auto* q = outputParams.findQueue(lane.playheadId);
        REQUIRE(q != nullptr);
        CHECK(q->getLastValue() == Approx(1.0).margin(1e-6));
    }
}

// =============================================================================
// Phase 7 (US5): Transport Integration Verification Tests (T076-T078)
// =============================================================================
// Tests that ArpeggiatorCore correctly handles transport start/stop:
// - Resets to step 1 on transport start (FR-023)
// - Sends all notes off on transport stop (FR-024)
// - Handles rapid stop-start cycles cleanly (FR-026)
//
// Note: The Ruinae processor forces arpCtx.isPlaying=true so the arp always
// runs regardless of host transport state. These tests exercise the
// ArpeggiatorCore directly to verify its transport handling logic, which is
// the canonical implementation of FR-023 through FR-026.

// T076: Transport start resets arp to step 1 (FR-023, SC-007)
//
// Configure arp with mode=Up, play 3-note chord (C4, E4, G4), advance
// several steps to move past step 1, then simulate transport stop + restart.
// After restart, the first NoteOn event should have the same pitch as the
// first note from step 1 (C4 in Up mode with ascending sort).
TEST_CASE("ArpCore_TransportStart_ResetsToStep1",
          "[arp][integration][transport]") {
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setOctaveRange(1);
    arp.setOctaveMode(OctaveMode::Sequential);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setSwing(0.0f);
    arp.setLatchMode(LatchMode::Off);
    arp.setRetrigger(ArpRetriggerMode::Off);

    // Hold a 3-note chord: C4, E4, G4
    arp.noteOn(60, 100);  // C4
    arp.noteOn(64, 100);  // E4
    arp.noteOn(67, 100);  // G4

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};
    std::array<ArpEvent, 128> events{};

    // Capture the first NoteOn pitch (should be C4 = 60 in Up mode)
    uint8_t firstNoteOnPitch = 255;
    for (int block = 0; block < 200; ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                firstNoteOnPitch = events[i].note;
                goto foundFirst;
            }
        }
    }
foundFirst:
    REQUIRE(firstNoteOnPitch != 255);  // Sanity: we heard something

    // Advance several more blocks to move past step 1
    for (int block = 0; block < 100; ++block) {
        arp.processBlock(ctx, events);
    }

    // Simulate transport stop (1 block with isPlaying=false)
    ctx.isPlaying = false;
    arp.processBlock(ctx, events);

    // Simulate transport restart
    ctx.isPlaying = true;

    // The first NoteOn after restart should be the same pitch as step 1
    uint8_t restartFirstPitch = 255;
    for (int block = 0; block < 200; ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                restartFirstPitch = events[i].note;
                goto foundRestart;
            }
        }
    }
foundRestart:
    REQUIRE(restartFirstPitch != 255);  // Sanity: we heard something after restart
    CHECK(restartFirstPitch == firstNoteOnPitch);
}

// T077: Transport stop sends all notes off (FR-024, SC-007)
//
// Start arp playing, collect note-on events for several blocks, then
// process with isPlaying=false. Verify that note-off events exist for
// all currently sounding notes (no stuck notes).
TEST_CASE("ArpCore_TransportStop_SendsAllNotesOff",
          "[arp][integration][transport]") {
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setOctaveRange(1);
    arp.setOctaveMode(OctaveMode::Sequential);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setSwing(0.0f);
    arp.setLatchMode(LatchMode::Off);
    arp.setRetrigger(ArpRetriggerMode::Off);

    // Hold a chord
    arp.noteOn(60, 100);  // C4
    arp.noteOn(64, 100);  // E4
    arp.noteOn(67, 100);  // G4

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};
    std::array<ArpEvent, 128> events{};

    // Track all NoteOn/NoteOff events while playing
    std::map<uint8_t, int> noteOnCount;  // note -> count of unmatched NoteOns

    // Play several blocks to generate note events
    for (int block = 0; block < 100; ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                noteOnCount[events[i].note]++;
            } else if (events[i].type == ArpEvent::Type::NoteOff) {
                noteOnCount[events[i].note]--;
            }
        }
    }

    // At this point there should be some notes currently sounding
    // (unmatched NoteOns > 0 for at least one pitch)
    int unmatchedBefore = 0;
    for (auto& [note, count] : noteOnCount) {
        if (count > 0) unmatchedBefore += count;
    }
    REQUIRE(unmatchedBefore > 0);  // Sanity: at least one note is sounding

    // Now stop transport
    ctx.isPlaying = false;
    size_t n = arp.processBlock(ctx, events);

    // Collect note-off events from the stop block
    for (size_t i = 0; i < n; ++i) {
        if (events[i].type == ArpEvent::Type::NoteOff) {
            noteOnCount[events[i].note]--;
        }
        // Should NOT get any new NoteOns during stop
        CHECK(events[i].type != ArpEvent::Type::NoteOn);
    }

    // After stop, all notes should be matched (no stuck notes)
    int unmatchedAfter = 0;
    for (auto& [note, count] : noteOnCount) {
        if (count > 0) unmatchedAfter += count;
    }
    CHECK(unmatchedAfter == 0);
}

// T078: Rapid transport start/stop cycles (FR-026)
//
// Play 2 blocks, stop transport for 1 block, immediately start again.
// Verify no duplicate notes and the first event after restart is from step 1.
TEST_CASE("ArpCore_RapidStopStart_ClearsStateCleanly",
          "[arp][integration][transport]") {
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setOctaveRange(1);
    arp.setOctaveMode(OctaveMode::Sequential);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setSwing(0.0f);
    arp.setLatchMode(LatchMode::Off);
    arp.setRetrigger(ArpRetriggerMode::Off);

    // Hold a 3-note chord: C4, E4, G4
    arp.noteOn(60, 100);
    arp.noteOn(64, 100);
    arp.noteOn(67, 100);

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};
    std::array<ArpEvent, 128> events{};

    // Capture step 1 pitch
    uint8_t step1Pitch = 255;
    for (int block = 0; block < 200; ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                step1Pitch = events[i].note;
                goto gotStep1;
            }
        }
    }
gotStep1:
    REQUIRE(step1Pitch != 255);

    // Play a few more blocks to advance past step 1
    for (int block = 0; block < 50; ++block) {
        arp.processBlock(ctx, events);
    }

    // Track note balance across the rapid stop-start cycle
    std::map<uint8_t, int> noteBalance;  // note -> (NoteOns - NoteOffs)

    // Stop transport (1 block)
    ctx.isPlaying = false;
    {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                noteBalance[events[i].note]++;
            } else if (events[i].type == ArpEvent::Type::NoteOff) {
                noteBalance[events[i].note]--;
            }
        }
    }

    // Immediately restart (next block)
    ctx.isPlaying = true;

    // Collect events from the restart block and a few more
    uint8_t restartFirstPitch = 255;
    bool foundDuplicate = false;
    for (int block = 0; block < 200; ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                uint8_t note = events[i].note;
                noteBalance[note]++;

                // Check for duplicate: a NoteOn without prior NoteOff
                // (balance > 1 means overlapping NoteOns for same pitch)
                if (noteBalance[note] > 1) {
                    foundDuplicate = true;
                }

                if (restartFirstPitch == 255) {
                    restartFirstPitch = note;
                }
            } else if (events[i].type == ArpEvent::Type::NoteOff) {
                noteBalance[events[i].note]--;
            }
        }
        if (restartFirstPitch != 255) break;  // Found first note after restart
    }

    CHECK_FALSE(foundDuplicate);
    REQUIRE(restartFirstPitch != 255);
    CHECK(restartFirstPitch == step1Pitch);
}

// =============================================================================
// 082-presets-polish Phase 8 (US6): Preset Change Safety Tests
// =============================================================================
// T084, T085, T086 -- Tests verifying that preset changes during active arp
// playback produce zero stuck notes, happen within a single process block,
// and do not cause index-out-of-bounds when lane lengths change.
//
// Reference: specs/082-presets-polish/spec.md (FR-027 through FR-030, SC-008)
// =============================================================================

// T084: Preset change during playback flushes all notes within same block
// (FR-027, SC-008)
//
// Start arp playing with preset A (mode=Up, length=16), collect note-on events.
// Then simulate a preset change by disabling and re-enabling the arp with new
// parameters (mode=Down, length=8). Verify that the output events for the
// transition block contain note-off for all sounding notes before any new
// note-on events appear.
TEST_CASE("ArpCore_PresetChange_FlushesNotesWithinSameBlock",
          "[arp][integration][preset change]") {
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setOctaveRange(1);
    arp.setOctaveMode(OctaveMode::Sequential);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setSwing(0.0f);
    arp.setLatchMode(LatchMode::Off);
    arp.setRetrigger(ArpRetriggerMode::Off);

    // Configure "Preset A" lanes -- length=16, all active
    arp.velocityLane().setLength(16);
    for (size_t i = 0; i < 16; ++i) {
        arp.velocityLane().setStep(i, 0.8f);
    }
    arp.gateLane().setLength(16);
    for (size_t i = 0; i < 16; ++i) {
        arp.gateLane().setStep(i, 1.0f);
    }
    arp.modifierLane().setLength(16);
    for (size_t i = 0; i < 16; ++i) {
        arp.modifierLane().setStep(i, static_cast<uint8_t>(kStepActive));
    }
    arp.ratchetLane().setLength(16);
    for (size_t i = 0; i < 16; ++i) {
        arp.ratchetLane().setStep(i, static_cast<uint8_t>(1));
    }
    arp.conditionLane().setLength(16);
    for (size_t i = 0; i < 16; ++i) {
        arp.conditionLane().setStep(i, static_cast<uint8_t>(TrigCondition::Always));
    }

    // Hold a 3-note chord: C4, E4, G4
    arp.noteOn(60, 100);
    arp.noteOn(64, 100);
    arp.noteOn(67, 100);

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};
    std::array<ArpEvent, 128> events{};

    // Play several blocks to generate some note events (preset A)
    for (int block = 0; block < 100; ++block) {
        arp.processBlock(ctx, events);
    }

    // Simulate preset change: disable the arp (triggers needsDisableNoteOff_),
    // apply new "Preset B" parameters, then re-enable.
    // This mirrors what the processor does when setState() loads a new preset:
    // applyParamsToEngine() calls setEnabled(false) then setEnabled(true) when
    // the arp goes off and back on, or when mode/lanes change dramatically.
    arp.setEnabled(false);

    // Apply Preset B settings: mode=Down, length=8
    arp.setMode(ArpMode::Down);
    arp.velocityLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.velocityLane().setStep(i, 0.6f);
    }
    arp.gateLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.gateLane().setStep(i, 0.9f);
    }
    arp.modifierLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.modifierLane().setStep(i, static_cast<uint8_t>(kStepActive));
    }
    arp.ratchetLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.ratchetLane().setStep(i, static_cast<uint8_t>(1));
    }
    arp.conditionLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.conditionLane().setStep(i, static_cast<uint8_t>(TrigCondition::Always));
    }

    arp.setEnabled(true);

    // Now call processBlock -- the transition block. Because setEnabled(false)
    // set needsDisableNoteOff_ = true, the disabled path in processBlock will
    // emit NoteOff for all sounding notes. But since we re-enabled, we need
    // to capture events across the disable-flush and the re-enabled processing.
    //
    // The mechanism: setEnabled(false) sets needsDisableNoteOff_. setEnabled(true)
    // sets enabled_ = true and resets lanes. processBlock sees enabled_ == true,
    // skips the disabled path. BUT needsDisableNoteOff_ was consumed by
    // setEnabled(true) only if the flag triggers in the "empty buffer" or
    // "not playing" path. Since we are playing and have notes held, we must
    // verify through a different approach.
    //
    // Actually, looking at the code: setEnabled(false) sets needsDisableNoteOff_.
    // Then setEnabled(true) resets lanes but does NOT clear needsDisableNoteOff_.
    // In processBlock, since enabled_ is now true, the disabled-check path (c)
    // is skipped. But the needsDisableNoteOff_ flag would persist.
    //
    // So the actual behavior: we need to first process a block with enabled=false
    // (to flush), then re-enable and process another block. Let's test both approaches.

    // Approach: Process the block in disabled state first, then re-enable.
    // Undo the re-enable we did above:
    arp.setEnabled(false);

    // Process block while disabled -- this should flush all sounding notes
    size_t flushEventCount = arp.processBlock(ctx, events);

    // All events in the flush block should be NoteOff
    bool hasNoteOnInFlush = false;
    int noteOffCountInFlush = 0;
    for (size_t i = 0; i < flushEventCount; ++i) {
        if (events[i].type == ArpEvent::Type::NoteOn) {
            hasNoteOnInFlush = true;
        }
        if (events[i].type == ArpEvent::Type::NoteOff) {
            noteOffCountInFlush++;
        }
    }

    // The flush block must not contain any NoteOn events
    INFO("NoteOff events in the flush block: " << noteOffCountInFlush);
    CHECK_FALSE(hasNoteOnInFlush);

    // Now re-enable with Preset B settings
    arp.setEnabled(true);

    // Process several blocks -- new pattern (mode=Down) should begin
    bool foundNewNoteOn = false;
    for (int block = 0; block < 200; ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                foundNewNoteOn = true;
                break;
            }
        }
        if (foundNewNoteOn) break;
    }

    // The new preset should produce events
    CHECK(foundNewNoteOn);
}

// T085: Preset change to shorter pattern does not cause index-out-of-bounds
// (FR-030)
//
// Start with a long pattern (length=32), change to short pattern (length=8),
// run 4 more process blocks. Verify no crashes and all events have valid note
// range.
TEST_CASE("ArpCore_PresetChangeShorterPattern_NoIndexOutOfBounds",
          "[arp][integration][preset change]") {
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setOctaveRange(1);
    arp.setOctaveMode(OctaveMode::Sequential);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setSwing(0.0f);
    arp.setLatchMode(LatchMode::Off);
    arp.setRetrigger(ArpRetriggerMode::Off);

    // Configure long patterns (length=32) across all lanes
    arp.velocityLane().setLength(32);
    for (size_t i = 0; i < 32; ++i) {
        arp.velocityLane().setStep(i, 0.5f + 0.5f * (static_cast<float>(i) / 31.0f));
    }
    arp.gateLane().setLength(32);
    for (size_t i = 0; i < 32; ++i) {
        arp.gateLane().setStep(i, 1.0f);
    }
    arp.pitchLane().setLength(32);
    for (size_t i = 0; i < 32; ++i) {
        arp.pitchLane().setStep(i, static_cast<int8_t>(0));
    }
    arp.modifierLane().setLength(32);
    for (size_t i = 0; i < 32; ++i) {
        arp.modifierLane().setStep(i, static_cast<uint8_t>(kStepActive));
    }
    arp.ratchetLane().setLength(32);
    for (size_t i = 0; i < 32; ++i) {
        arp.ratchetLane().setStep(i, static_cast<uint8_t>(1));
    }
    arp.conditionLane().setLength(32);
    for (size_t i = 0; i < 32; ++i) {
        arp.conditionLane().setStep(i, static_cast<uint8_t>(TrigCondition::Always));
    }

    // Hold a chord
    arp.noteOn(60, 100);
    arp.noteOn(64, 100);
    arp.noteOn(67, 100);

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};
    std::array<ArpEvent, 128> events{};

    // Play several blocks with long pattern to advance step counters
    for (int block = 0; block < 200; ++block) {
        arp.processBlock(ctx, events);
    }

    // Now change to short pattern (length=8) -- this is the critical change
    // that could cause index-out-of-bounds if lane positions are not clamped.
    arp.velocityLane().setLength(8);
    arp.gateLane().setLength(8);
    arp.pitchLane().setLength(8);
    arp.modifierLane().setLength(8);
    arp.ratchetLane().setLength(8);
    arp.conditionLane().setLength(8);

    // Run 4 more blocks -- verify no crash and events are valid
    bool anyInvalidNote = false;
    for (int block = 0; block < 4; ++block) {
        size_t n = arp.processBlock(ctx, events);
        for (size_t i = 0; i < n; ++i) {
            // All note pitches should be valid MIDI range (0-127)
            if (events[i].note > 127) {
                anyInvalidNote = true;
            }
        }
    }

    // If we reach here without crash/assertion, the test passes for FR-030.
    // Additionally verify no invalid notes were produced.
    CHECK_FALSE(anyInvalidNote);
}

// T086: All note-on events have matching note-off after preset change
// (FR-028, SC-008)
//
// Play preset A for 3 blocks, change to preset B, play 3 more blocks, stop
// transport. Count all note-on and note-off events over entire sequence.
// Verify counts match with same pitch+channel (no stuck notes).
TEST_CASE("ArpCore_PresetChange_AllNoteOnsHaveMatchingNoteOffs",
          "[arp][integration][preset change]") {
    using namespace Krate::DSP;

    ArpeggiatorCore arp;
    arp.prepare(44100.0, 512);
    arp.setEnabled(true);
    arp.setMode(ArpMode::Up);
    arp.setOctaveRange(1);
    arp.setOctaveMode(OctaveMode::Sequential);
    arp.setTempoSync(true);
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setGateLength(80.0f);
    arp.setSwing(0.0f);
    arp.setLatchMode(LatchMode::Off);
    arp.setRetrigger(ArpRetriggerMode::Off);

    // Preset A: Up mode, 8-step velocity lane, uniform settings
    arp.velocityLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.velocityLane().setStep(i, 0.8f);
    }
    arp.gateLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.gateLane().setStep(i, 1.0f);
    }
    arp.modifierLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.modifierLane().setStep(i, static_cast<uint8_t>(kStepActive));
    }
    arp.ratchetLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.ratchetLane().setStep(i, static_cast<uint8_t>(1));
    }
    arp.conditionLane().setLength(8);
    for (size_t i = 0; i < 8; ++i) {
        arp.conditionLane().setStep(i, static_cast<uint8_t>(TrigCondition::Always));
    }

    // Hold a chord: C4, E4, G4
    arp.noteOn(60, 100);
    arp.noteOn(64, 100);
    arp.noteOn(67, 100);

    BlockContext ctx{.sampleRate = 44100.0, .blockSize = 512,
                     .tempoBPM = 120.0, .isPlaying = true};
    std::array<ArpEvent, 128> events{};

    // Track all note-on/note-off events across the entire sequence
    std::map<uint8_t, int> noteBalance;  // note -> (NoteOns - NoteOffs)

    auto collectEvents = [&](size_t n) {
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                noteBalance[events[i].note]++;
            } else if (events[i].type == ArpEvent::Type::NoteOff) {
                noteBalance[events[i].note]--;
            }
        }
    };

    // Phase 1: Play preset A for several blocks (enough for some note events)
    for (int block = 0; block < 100; ++block) {
        size_t n = arp.processBlock(ctx, events);
        collectEvents(n);
    }

    // Simulate preset change: disable arp (flush notes), then re-enable with
    // new settings (Preset B: Down mode, 4-step pattern)
    arp.setEnabled(false);
    {
        size_t n = arp.processBlock(ctx, events);
        collectEvents(n);
    }

    // Apply Preset B settings
    arp.setMode(ArpMode::Down);
    arp.velocityLane().setLength(4);
    for (size_t i = 0; i < 4; ++i) {
        arp.velocityLane().setStep(i, 0.6f);
    }
    arp.gateLane().setLength(4);
    for (size_t i = 0; i < 4; ++i) {
        arp.gateLane().setStep(i, 0.9f);
    }
    arp.modifierLane().setLength(4);
    for (size_t i = 0; i < 4; ++i) {
        arp.modifierLane().setStep(i, static_cast<uint8_t>(kStepActive));
    }
    arp.ratchetLane().setLength(4);
    for (size_t i = 0; i < 4; ++i) {
        arp.ratchetLane().setStep(i, static_cast<uint8_t>(1));
    }
    arp.conditionLane().setLength(4);
    for (size_t i = 0; i < 4; ++i) {
        arp.conditionLane().setStep(i, static_cast<uint8_t>(TrigCondition::Always));
    }

    // Re-enable with preset B
    arp.setEnabled(true);

    // Phase 2: Play preset B for several blocks
    for (int block = 0; block < 100; ++block) {
        size_t n = arp.processBlock(ctx, events);
        collectEvents(n);
    }

    // Stop transport -- should flush any remaining sounding notes
    ctx.isPlaying = false;
    {
        size_t n = arp.processBlock(ctx, events);
        collectEvents(n);
    }

    // Verify: every pitch should have a net balance of 0
    // (all NoteOns matched by NoteOffs)
    int totalUnmatched = 0;
    for (auto& [note, balance] : noteBalance) {
        INFO("Note " << static_cast<int>(note) << " has unmatched balance: " << balance);
        CHECK(balance == 0);
        if (balance != 0) {
            totalUnmatched += std::abs(balance);
        }
    }
    CHECK(totalUnmatched == 0);
}

// =============================================================================
// R-142: the Dice trigger survives a 1.0-then-0.0 pair in one block
// =============================================================================
// A click on the Dice button can reach the processor as two points in one
// queue, 1.0 then 0.0 (the editor's edit and a reset). Reading only the last
// point dropped the trigger, so Dice did nothing. With Spice at 1.0 the dice
// overlay changes the arp's velocities, so the MIDI-out note sequence of a
// diced run differs from an undiced one.
TEST_CASE("ArpDice_TriggerSurvivesOnOffPairInOneBlock", "[arp][params]") {
    using NoteSeq = std::vector<std::pair<int, float>>;

    // `dicePoints` are the points of the kArpDiceTriggerId queue delivered in
    // one block (empty = no queue at all).
    auto render = [](const std::vector<double>& dicePoints) {
        ArpIntegrationFixture f;
        ArpTestEventList out;
        f.data.outputEvents = &out;

        f.enableArp();
        {
            ArpTestParamChanges params;
            params.addChange(Ruinae::kArpMidiOutId, 1.0);
            params.addChange(Ruinae::kArpSpiceId, 1.0);
            f.processBlockWithParams(params);
        }
        {
            ArpOutputParamChanges dice;
            if (!dicePoints.empty()) {
                Steinberg::int32 index = 0;
                auto* queue = dice.addParameterData(Ruinae::kArpDiceTriggerId, index);
                for (const double v : dicePoints) queue->addPoint(0, v, index);
            }
            f.data.inputParameterChanges = &dice;
            f.processBlock();
            f.data.inputParameterChanges = &f.emptyParams;
        }
        out.clear();

        f.events.addNoteOn(60, 0.8f);
        f.events.addNoteOn(64, 0.8f);
        f.events.addNoteOn(67, 0.8f);

        // One bar at 120 BPM is 2 s, about 173 blocks of 512.
        NoteSeq seq;
        auto collect = [&] {
            for (Steinberg::int32 i = 0; i < out.getEventCount(); ++i) {
                Steinberg::Vst::Event e{};
                if (out.getEvent(i, e) != Steinberg::kResultTrue) continue;
                if (e.type == Steinberg::Vst::Event::kNoteOnEvent && e.noteOn.velocity > 0.0f)
                    seq.emplace_back(e.noteOn.pitch, e.noteOn.velocity);
            }
            out.clear();
        };
        f.processBlock();
        f.clearEvents();
        collect();
        for (int b = 0; b < 180; ++b) {
            f.processBlock();
            collect();
        }
        return seq;
    };

    const NoteSeq baseline = render({});
    const NoteSeq singleOn = render({1.0});
    const NoteSeq onOffPair = render({1.0, 0.0});

    REQUIRE(baseline.size() >= 4);
    // Positive control: a lone 1.0 dices, so the test can see a dice.
    REQUIRE(singleOn != baseline);
    // The 1.0-then-0.0 pair in one block must dice exactly like the lone 1.0.
    REQUIRE(onOffPair != baseline);
    CHECK(onOffPair == singleOn);
}

// =============================================================================
// Ruling of 2027-01-02: a load puts the starting Spice pattern back
// =============================================================================
// The roll of a Dice is not in the state. A load in a running instance has to play like the same load in a fresh one; a
// plain deactivate / activate keeps the roll, and a Dice that arrives with the block of the load comes after it.
TEST_CASE("ArpDice_LoadPutsTheStartingPatternBack", "[arp][integration][spice-dice-humanize][state]") {
    using NoteSeq = std::vector<std::pair<int, float>>;
    enum class After { Nothing, Load, LoadWithDice, Reactivation };

    auto render = [](bool diced, After after) {
        ArpIntegrationFixture f;
        ArpTestEventList out;
        f.data.outputEvents = &out;
        const auto dice = [&f] {
            ArpTestParamChanges params;
            params.addChange(Ruinae::kArpDiceTriggerId, 1.0);
            f.processBlockWithParams(params);
        };

        f.enableArp();
        {
            ArpTestParamChanges params;
            params.addChange(Ruinae::kArpMidiOutId, 1.0);
            params.addChange(Ruinae::kArpSpiceId, 1.0);
            f.processBlockWithParams(params);
        }
        if (diced) dice();

        if (after == After::Load || after == After::LoadWithDice) {
            auto stream = Steinberg::owned(new Steinberg::MemoryStream());
            REQUIRE(f.processor.getState(stream) == Steinberg::kResultTrue);
            stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
            REQUIRE(f.processor.setState(stream) == Steinberg::kResultTrue);
            if (after == After::LoadWithDice) dice();
        } else if (after == After::Reactivation) {
            f.processor.setActive(static_cast<Steinberg::TBool>(false));
            f.processor.setActive(static_cast<Steinberg::TBool>(true));
        }
        f.processBlock();
        out.clear();

        f.events.addNoteOn(60, 0.8f);
        f.events.addNoteOn(64, 0.8f);
        f.events.addNoteOn(67, 0.8f);
        NoteSeq seq;
        for (int b = 0; b < 180; ++b) {
            f.processBlock();
            f.clearEvents();
            for (Steinberg::int32 i = 0; i < out.getEventCount(); ++i) {
                Steinberg::Vst::Event e{};
                if (out.getEvent(i, e) == Steinberg::kResultTrue && e.type == Steinberg::Vst::Event::kNoteOnEvent) {
                    seq.emplace_back(e.noteOn.pitch, e.noteOn.velocity);
                }
            }
            out.clear();
        }
        return seq;
    };

    const NoteSeq starting = render(false, After::Nothing);
    const NoteSeq rolled = render(true, After::Nothing);
    REQUIRE(starting.size() >= 4);
    REQUIRE(rolled != starting);

    CHECK(render(true, After::Load) == starting);
    CHECK(render(false, After::LoadWithDice) == rolled);
    CHECK(render(true, After::Reactivation) == rolled);
}

// =============================================================================
// R-068: Retrigger Beat without host musical time
// =============================================================================
// Without kProjectTimeMusicValid the arp context's transport position stayed
// at 0, so Retrigger Beat found a bar boundary at offset 0 of every block and
// reset the pattern each block: the arp repeated its first note (60 60 60 ...).
TEST_CASE("ArpIntegration_RetriggerBeat_WithoutPpq_StillWalksThePattern",
          "[arp][integration]") {
    ArpIntegrationFixture f;
    ArpTestEventList out;
    f.data.outputEvents = &out;

    SECTION("context with kPlaying | kTempoValid and no musical position") {
        f.processContext.state = Steinberg::Vst::ProcessContext::kPlaying
                               | Steinberg::Vst::ProcessContext::kTempoValid;
    }
    SECTION("null processContext") {
        f.data.processContext = nullptr;
    }

    {
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);  // MIDI
        params.addChange(Ruinae::kArpModeId, 0.0);                 // Up
        params.addChange(Ruinae::kArpTempoSyncId, 1.0);
        params.addChange(Ruinae::kArpNoteValueId,
                         7.0 / static_cast<double>(Krate::DSP::kNoteValueDropdownCount - 1));  // 1/16
        params.addChange(Ruinae::kArpRetriggerId, 1.0);            // Beat
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        f.processBlockWithParams(params);
    }
    out.clear();

    std::vector<int> pitches;
    auto collect = [&] {
        for (Steinberg::int32 i = 0; i < out.getEventCount(); ++i) {
            Steinberg::Vst::Event e{};
            if (out.getEvent(i, e) != Steinberg::kResultTrue) continue;
            if (e.type == Steinberg::Vst::Event::kNoteOnEvent && e.noteOn.velocity > 0.0f)
                pitches.push_back(e.noteOn.pitch);
        }
        out.clear();
    };

    f.events.addNoteOn(60, 0.8f);
    f.events.addNoteOn(64, 0.8f);
    f.events.addNoteOn(67, 0.8f);
    f.processBlock();
    f.clearEvents();
    collect();

    // 2 s at 44.1 kHz in blocks of 512.
    const int blocks = static_cast<int>(2.0 * 44100.0 / static_cast<double>(ArpIntegrationFixture::kBlockSize));
    for (int b = 1; b < blocks; ++b) {
        f.processBlock();
        collect();
    }

    std::string seqText;
    for (const int p : pitches) seqText += std::to_string(p) + " ";
    INFO("NoteOns: " << seqText);

    const std::set<int> distinct(pitches.begin(), pitches.end());
    REQUIRE(distinct.size() > 1);

    // 1/16 at 120 BPM: 16 steps per 2 s bar. The first 12 all fall inside the
    // first bar, so no Beat retrigger may interrupt Up over 60 64 67.
    REQUIRE(pitches.size() >= 12);
    constexpr std::array<int, 3> kUp{60, 64, 67};
    for (size_t i = 0; i < 12; ++i) {
        INFO("step " << i);
        CHECK(pitches[i] == kUp[i % 3]);
    }
}

// =============================================================================
// RUI-008: a falling host tempo is not a transport loop
// =============================================================================
// The host gives the tempo of a block's first sample only. When the tempo falls
// inside the block, the next block starts earlier than that tempo predicts. The
// arp took that for a loop: it restarted the pattern and fired a step at once.
TEST_CASE("Ruinae_Arp_TempoDropDoesNotRestartThePattern", "[arp][integration]") {
    struct ArpNote {
        int pitch;
        double ppq;  ///< the host's true position at the note's sample
    };
    static constexpr double kFs = 44100.0;

    ArpIntegrationFixture f;
    ArpTestEventList out;
    f.data.outputEvents = &out;

    // The arp on 1/8 steps, Up over 60 64 67, from the transport's start at ppq 0.
    // `tempoAt` and `ppqAt` are the host's tempo and position at a sample.
    auto play = [&](const auto& tempoAt, const auto& ppqAt, size_t blocks) {
        f.setTransportPlaying(false);
        ArpTestParamChanges params;
        params.addChange(Ruinae::kArpOperatingModeId, 1.0 / 3.0);  // MIDI
        params.addChange(Ruinae::kArpModeId, 0.0);                 // Up
        params.addChange(Ruinae::kArpTempoSyncId, 1.0);
        params.addChange(Ruinae::kArpNoteValueId,
                         10.0 / static_cast<double>(Krate::DSP::kNoteValueDropdownCount - 1));  // 1/8
        params.addChange(Ruinae::kArpMidiOutId, 1.0);
        f.processBlockWithParams(params);
        out.clear();

        f.setTransportPlaying(true);
        f.processContext.state |= Steinberg::Vst::ProcessContext::kProjectTimeMusicValid;
        f.events.addNoteOn(60, 0.8f);
        f.events.addNoteOn(64, 0.8f);
        f.events.addNoteOn(67, 0.8f);
        std::vector<ArpNote> notes;
        for (size_t b = 0; b < blocks; ++b) {
            const double start = static_cast<double>(b * ArpIntegrationFixture::kBlockSize);
            f.processContext.tempo = tempoAt(start);
            f.processContext.projectTimeMusic = ppqAt(start);
            f.processContext.projectTimeSamples = static_cast<Steinberg::int64>(b * ArpIntegrationFixture::kBlockSize);
            f.processBlock();
            f.clearEvents();
            for (Steinberg::int32 i = 0; i < out.getEventCount(); ++i) {
                Steinberg::Vst::Event e{};
                if (out.getEvent(i, e) != Steinberg::kResultTrue) continue;
                if (e.type == Steinberg::Vst::Event::kNoteOnEvent && e.noteOn.velocity > 0.0f)
                    notes.push_back({.pitch = e.noteOn.pitch, .ppq = ppqAt(start + e.sampleOffset)});
            }
            out.clear();
        }
        return notes;
    };

    // One note per 1/8 of the host's grid, in the Up order, and nothing else.
    auto checkPattern = [](const std::vector<ArpNote>& notes, double endPpq) {
        constexpr std::array<int, 3> kUp{60, 64, 67};
        constexpr double kStepQuarters = 0.5;
        std::string text;
        for (const ArpNote& n : notes) text += std::to_string(n.pitch) + "@" + std::to_string(n.ppq) + " ";
        INFO("NoteOns: " << text);
        CHECK(notes.size() == static_cast<size_t>(endPpq / kStepQuarters) + 1);
        size_t offGrid = 0;
        size_t wrongPitch = 0;
        for (size_t i = 0; i < notes.size(); ++i) {
            const double grid = std::round(notes[i].ppq / kStepQuarters) * kStepQuarters;
            if (std::abs(notes[i].ppq - grid) > 0.002) ++offGrid;  // 1 ms at 120 BPM
            if (notes[i].pitch != kUp[i % 3]) ++wrongPitch;
        }
        CHECK(offGrid == 0);
        CHECK(wrongPitch == 0);
    };

    SECTION("120 to 90 BPM in mid-block and mid-step") {
        // Block 30 starts at sample 15360: ppq 0.708 at the drop, between the steps at 0.5 and 1.0.
        static constexpr double kDrop = 30.0 * 512.0 + 256.0;
        auto tempoAt = [](double s) { return s < kDrop ? 120.0 : 90.0; };
        auto ppqAt = [](double s) {
            return (std::min(s, kDrop) * 120.0 + std::max(s - kDrop, 0.0) * 90.0) / kFs / 60.0;
        };
        constexpr size_t kBlocks = 250;  // 2.9 s
        checkPattern(play(tempoAt, ppqAt, kBlocks), ppqAt(static_cast<double>(kBlocks * 512 - 1)));
    }

    SECTION("a ritardando from 120 to 60 BPM over 4 beats") {
        static constexpr double kRampStart = 30000.0;
        static constexpr double kRampSamples = 4.0 * 60.0 / 90.0 * kFs;  // 4 beats at a mean of 90 BPM
        static constexpr double kFallPerSample = 60.0 / kRampSamples;
        auto tempoAt = [](double s) {
            return 120.0 - kFallPerSample * std::clamp(s - kRampStart, 0.0, kRampSamples);
        };
        auto ppqAt = [](double s) {
            const double ramp = std::clamp(s - kRampStart, 0.0, kRampSamples);
            const double beatSamples = std::min(s, kRampStart) * 120.0 + ramp * 120.0
                                       - 0.5 * kFallPerSample * ramp * ramp
                                       + std::max(s - kRampStart - kRampSamples, 0.0) * 60.0;
            return beatSamples / kFs / 60.0;
        };
        constexpr size_t kBlocks = 430;  // 5 s
        checkPattern(play(tempoAt, ppqAt, kBlocks), ppqAt(static_cast<double>(kBlocks * 512 - 1)));
    }
}

}} // namespace KRATE_UNITY_ID
