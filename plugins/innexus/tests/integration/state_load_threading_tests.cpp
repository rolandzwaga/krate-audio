// ==============================================================================
// Innexus: a state load hands the analysis-dependent work to the audio thread (block-rate audit T6.11, BR-129)
// ==============================================================================
// specs/block-rate-audit/tasks/T6.11.md. Processor::setState runs on the message thread while process() may run.
// applyState must touch no DSP object the audio thread renders with (the voices' residual synths, the live analysis
// pipeline): it publishes the new analysis through the atomic hand-off and stores the latency mode, and the audio
// thread applies both at its next call.
// - Deterministic interleaving: one test thread steps setState between two process() calls of a playing instance;
//   the held note's residual continues as if nothing was loaded (it was the same state).
// - The latency mode of a state reaches the live analysis at the next process() call, never inside setState.
// - Stress (for the nightly ThreadSanitizer lane, tools/tsan-scope.js): a second thread loads states while the test
//   thread renders.
//
// The follow-up (the first ThreadSanitizer night reported applyState's memory-slot write against sendDisplayData):
// a load or a slot import is parked for the audio thread, which applies the memory slots, the evolution waypoints,
// the blend weights, the bow oversampling and the state's analysis at the top of its next call; getState reads a
// published copy of the slots and a parked load, never the audio thread's objects (processor_state.cpp, "State-load
// hand-off").
// - Deterministic: right after setState or the import, the audio thread's objects are untouched and a save already
//   holds the new state; after one process() call they hold it.
// - Stress: a second thread loads, saves and imports while the test thread renders with Evolution, Blend or the bow
//   exciter on and captures slots.
// ==============================================================================

#include "dsp/dual_stft_config.h"
#include "dsp/sample_analysis.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/component_state.h"
#include "vst_param_changes.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/processors/harmonic_snapshot.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/residual_types.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace I = Innexus;
using Steinberg::int32;

constexpr double kRate = 44100.0;
constexpr int32 kBlock = 512;
constexpr std::uint64_t kStateInstanceId = 0x5374617465543611ull;

/// An analysis with harmonic and residual frames at the short-window sizes (the only ones a state carries).
I::SampleAnalysis* makeAnalysis(int numFrames, float residualEnergy)
{
    auto* analysis = new I::SampleAnalysis();
    analysis->sampleRate = static_cast<float>(kRate);
    analysis->hopTimeSec = static_cast<float>(I::kShortWindowConfig.hopSize) / static_cast<float>(kRate);
    analysis->analysisFFTSize = I::kShortWindowConfig.fftSize;
    analysis->analysisHopSize = I::kShortWindowConfig.hopSize;
    for (int f = 0; f < numFrames; ++f)
    {
        Krate::DSP::HarmonicFrame h{};
        h.f0 = 220.0f;
        h.f0Confidence = 0.9f;
        h.numPartials = 4;
        h.globalAmplitude = 0.5f;
        for (int p = 0; p < 4; ++p)
        {
            auto& partial = h.partials[static_cast<std::size_t>(p)];
            partial.harmonicIndex = p + 1;
            partial.frequency = 220.0f * static_cast<float>(p + 1);
            partial.amplitude = 0.5f / static_cast<float>(p + 1);
            partial.relativeFrequency = static_cast<float>(p + 1);
            partial.stability = 1.0f;
            partial.age = 10;
        }
        analysis->frames.push_back(h);

        Krate::DSP::ResidualFrame r{};
        r.totalEnergy = residualEnergy;
        for (std::size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
            r.bandEnergies[b] = residualEnergy * 0.5f;
        analysis->residualFrames.push_back(r);
    }
    analysis->totalFrames = analysis->frames.size();
    return analysis;
}

/// The snapshot a capture stores for four partials on f0.
Krate::DSP::HarmonicSnapshot makeSnapshot(float f0)
{
    Krate::DSP::HarmonicFrame h{};
    h.f0 = f0;
    h.f0Confidence = 0.9f;
    h.numPartials = 4;
    h.globalAmplitude = 0.5f;
    for (int p = 0; p < 4; ++p)
    {
        auto& partial = h.partials[static_cast<std::size_t>(p)];
        partial.harmonicIndex = p + 1;
        partial.frequency = f0 * static_cast<float>(p + 1);
        partial.amplitude = 0.5f / static_cast<float>(p + 1);
        partial.relativeFrequency = static_cast<float>(p + 1);
        partial.stability = 1.0f;
        partial.age = 10;
    }
    return Krate::DSP::captureSnapshot(h, Krate::DSP::ResidualFrame{});
}

/// An occupied memory slot holding makeSnapshot(f0).
Krate::DSP::MemorySlot makeSlot(float f0)
{
    Krate::DSP::MemorySlot slot{};
    slot.snapshot = makeSnapshot(f0);
    slot.occupied = true;
    return slot;
}

/// A rendering instance: stereo out, no input.
struct Instance
{
    I::Processor proc;
    std::vector<float> left = std::vector<float>(static_cast<std::size_t>(kBlock), 0.0f);
    std::vector<float> right = std::vector<float>(static_cast<std::size_t>(kBlock), 0.0f);

    void start(int numFrames, bool activate = true)
    {
        REQUIRE(proc.initialize(nullptr) == Steinberg::kResultOk);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.maxSamplesPerBlock = kBlock;
        setup.sampleRate = kRate;
        REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultOk);
        proc.testInjectAnalysis(makeAnalysis(numFrames, 0.05f));
        if (activate)
            REQUIRE(proc.setActive(true) == Steinberg::kResultOk);
    }

    void stop()
    {
        proc.setActive(false);
        proc.terminate();
    }

    Steinberg::tresult render(Steinberg::Vst::IParameterChanges* changes = nullptr)
    {
        Steinberg::Vst::ProcessData data{};
        data.numSamples = kBlock;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numInputs = 0;
        data.numOutputs = 1;
        data.inputParameterChanges = changes;
        Steinberg::Vst::AudioBusBuffers out{};
        out.numChannels = 2;
        float* channels[2] = {left.data(), right.data()};
        out.channelBuffers32 = channels;
        data.outputs = &out;
        return proc.process(data);
    }

    /// Harmonic level 0 and residual level 1 (plain = normalized x 2): the output is the residual alone.
    void residualOnly()
    {
        Krate::Test::ParameterChanges changes;
        changes.addChange(I::kHarmonicLevelId, 0.0);
        changes.addChange(I::kResidualLevelId, 0.5);
        REQUIRE(render(&changes) == Steinberg::kResultOk);
    }

    std::string state()
    {
        Steinberg::MemoryStream stream;
        REQUIRE(proc.getState(&stream) == Steinberg::kResultOk);
        return {stream.getData(), static_cast<std::size_t>(stream.getSize())};
    }

    Steinberg::tresult load(const std::string& bytes)
    {
        Steinberg::MemoryStream stream(const_cast<char*>(bytes.data()), static_cast<Steinberg::TSize>(bytes.size()));
        return proc.setState(&stream);
    }

    /// The controller's slot import (the "HarmonicSnapshotImport" message).
    Steinberg::tresult importSlot(int index, const Krate::DSP::HarmonicSnapshot& snapshot)
    {
        Steinberg::Vst::HostMessage message;
        message.setMessageID("HarmonicSnapshotImport");
        auto* attributes = message.getAttributes();
        attributes->setInt("slotIndex", index);
        attributes->setBinary("snapshotData", &snapshot, sizeof(snapshot));
        return proc.notify(&message);
    }

    /// A save that reads back as a whole state; no assertion, for a thread that is not the test's.
    bool savesAWholeState()
    {
        Steinberg::MemoryStream stream;
        if (proc.getState(&stream) != Steinberg::kResultOk)
            return false;
        Steinberg::int64 start = 0;
        stream.seek(0, Steinberg::IBStream::kIBSeekSet, &start);
        auto s = std::make_unique<I::ComponentState>();
        return I::readComponentState(&stream, *s) == Steinberg::kResultOk;
    }
};

std::unique_ptr<I::ComponentState> decode(const std::string& bytes)
{
    Steinberg::MemoryStream stream(const_cast<char*>(bytes.data()), static_cast<Steinberg::TSize>(bytes.size()));
    auto s = std::make_unique<I::ComponentState>();
    REQUIRE(I::readComponentState(&stream, *s) == Steinberg::kResultOk);
    return s;
}

std::string encode(const I::ComponentState& s)
{
    Steinberg::MemoryStream stream;
    REQUIRE(I::writeComponentState(s, kStateInstanceId, &stream) == Steinberg::kResultOk);
    return {stream.getData(), static_cast<std::size_t>(stream.getSize())};
}

} // namespace

TEST_CASE("Innexus: a state load during a held note leaves the residual running (BR-129)",
          "[innexus][state][threading][BR-129]")
{
    constexpr int kFrames = 200;  // about 2.3 s of frames: the note never runs out in the 40 blocks rendered
    Instance a;
    Instance b;
    a.start(kFrames);
    b.start(kFrames);
    a.residualOnly();
    b.residualOnly();

    a.proc.onNoteOn(60, 1.0f);
    b.proc.onNoteOn(60, 1.0f);
    for (int k = 0; k < 20; ++k)
    {
        REQUIRE(a.render() == Steinberg::kResultOk);
        REQUIRE(b.render() == Steinberg::kResultOk);
    }

    const std::string stateBytes = a.state();
    REQUIRE_FALSE(decode(stateBytes)->residualFrames.empty());  // the load carries residual frames, or this proves nothing

    // The message-thread call, stepped between block 20 and block 21 of A only
    REQUIRE(a.load(stateBytes) == Steinberg::kResultOk);

    float maxDiff = 0.0f;
    float peakB = 0.0f;
    for (int k = 0; k < 20; ++k)
    {
        REQUIRE(a.render() == Steinberg::kResultOk);
        REQUIRE(b.render() == Steinberg::kResultOk);
        for (std::size_t i = 0; i < static_cast<std::size_t>(kBlock); ++i)
        {
            maxDiff = std::max({maxDiff, std::abs(a.left[i] - b.left[i]), std::abs(a.right[i] - b.right[i])});
            peakB = std::max({peakB, std::abs(b.left[i]), std::abs(b.right[i])});
        }
    }
    INFO("max |A - B| = " << maxDiff << ", peak(B) = " << peakB);
    REQUIRE(peakB > 1e-4f);  // the residual sounds
    CHECK(maxDiff <= 1e-4f * peakB);

    a.stop();
    b.stop();
}

TEST_CASE("Innexus: a state's latency mode reaches the live analysis at the next process call (BR-129)",
          "[innexus][state][threading][BR-129]")
{
    Instance inst;
    inst.start(40);
    REQUIRE(inst.render() == Steinberg::kResultOk);
    REQUIRE(inst.proc.liveLatencyModeForTest() == I::LatencyMode::LowLatency);

    auto s = decode(inst.state());
    s->latencyMode = 1;
    const std::string highPrecision = encode(*s);

    REQUIRE(inst.load(highPrecision) == Steinberg::kResultOk);
    // The message thread wrote no DSP object
    CHECK(inst.proc.liveLatencyModeForTest() == I::LatencyMode::LowLatency);

    REQUIRE(inst.render() == Steinberg::kResultOk);
    CHECK(inst.proc.liveLatencyModeForTest() == I::LatencyMode::HighPrecision);

    inst.stop();
}

TEST_CASE("Innexus: state loads on a second thread while audio renders (BR-129)",
          "[innexus][state][threading][stress][BR-129]")
{
    constexpr int kLoads = 200;
    constexpr int kBlocks = 2000;

    Instance inst;
    inst.start(64);
    inst.residualOnly();

    // Two states that differ in latency mode and residual frames
    const std::string first = inst.state();
    auto other = decode(first);
    REQUIRE_FALSE(other->residualFrames.empty());
    other->latencyMode = other->latencyMode > 0 ? 0 : 1;
    for (auto& frame : other->residualFrames)
    {
        frame.totalEnergy *= 0.5f;
        for (auto& band : frame.bandEnergies)
            band *= 0.5f;
    }
    const std::string second = encode(*other);

    inst.proc.onNoteOn(60, 1.0f);

    std::atomic<int> loadFailures{0};
    std::thread messageThread([&] {
        for (int k = 0; k < kLoads; ++k)
        {
            if (inst.load(k % 2 == 0 ? second : first) != Steinberg::kResultOk)
                loadFailures.fetch_add(1, std::memory_order_relaxed);
            std::this_thread::yield();
        }
    });

    int processFailures = 0;
    int nonFinite = 0;
    for (int k = 0; k < kBlocks; ++k)
    {
        if (inst.render() != Steinberg::kResultOk)
            ++processFailures;
        for (std::size_t i = 0; i < static_cast<std::size_t>(kBlock); ++i)
        {
            if (!Krate::DSP::detail::isFinite(inst.left[i]) || !Krate::DSP::detail::isFinite(inst.right[i]))
                ++nonFinite;
        }
    }
    messageThread.join();

    CHECK(loadFailures.load() == 0);
    CHECK(processFailures == 0);
    CHECK(nonFinite == 0);

    inst.stop();
}

// ==============================================================================
// The follow-up: memory slots, evolution waypoints, bow oversampling, the state's analysis, the slot import, getState
// ==============================================================================

TEST_CASE("Innexus: a state's memory slots reach the audio thread at the next process call (BR-129)",
          "[innexus][state][threading][BR-129]")
{
    Instance inst;
    inst.start(40);
    inst.proc.onNoteOn(60, 1.0f);  // a sounding call publishes the display data
    REQUIRE(inst.render() == Steinberg::kResultOk);
    REQUIRE(inst.proc.evolutionWaypointCountForTest() == 0);

    auto s = decode(inst.state());
    s->memorySlots[1] = makeSlot(220.0f);
    s->memorySlots[4] = makeSlot(330.0f);
    const std::string twoSlots = encode(*s);
    const auto expected = decode(twoSlots);

    REQUIRE(inst.load(twoSlots) == Steinberg::kResultOk);
    // The message thread wrote no object the audio thread renders with
    CHECK_FALSE(inst.proc.getMemorySlot(1).occupied);
    CHECK_FALSE(inst.proc.getMemorySlot(4).occupied);
    CHECK(inst.proc.evolutionWaypointCountForTest() == 0);
    // A save between the load and the next process call holds the loaded slots
    {
        const auto saved = decode(inst.state());
        CHECK_FALSE(saved->memorySlots[0].occupied);
        CHECK(saved->memorySlots[1].occupied);
        CHECK(saved->memorySlots[4].occupied);
        CHECK(saved->memorySlots[1].snapshot.f0Reference == expected->memorySlots[1].snapshot.f0Reference);
        CHECK(saved->memorySlots[4].snapshot.f0Reference == expected->memorySlots[4].snapshot.f0Reference);
        CHECK(saved->memorySlots[4].snapshot.numPartials == 4);
    }

    REQUIRE(inst.render() == Steinberg::kResultOk);
    CHECK_FALSE(inst.proc.getMemorySlot(0).occupied);
    CHECK(inst.proc.getMemorySlot(1).occupied);
    CHECK(inst.proc.getMemorySlot(4).occupied);
    CHECK(inst.proc.getMemorySlot(1).snapshot.f0Reference == expected->memorySlots[1].snapshot.f0Reference);
    CHECK(inst.proc.getMemorySlot(4).snapshot.f0Reference == expected->memorySlots[4].snapshot.f0Reference);
    CHECK(inst.proc.getMemorySlot(4).snapshot.numPartials == 4);
    CHECK(inst.proc.evolutionWaypointCountForTest() == 2);
    // The display block is sent about 30 times a second: within three more calls
    for (int k = 0; k < 3; ++k)
        REQUIRE(inst.render() == Steinberg::kResultOk);
    CHECK(inst.proc.testDisplayData().slotOccupied[1] == 1);
    CHECK(inst.proc.testDisplayData().slotOccupied[4] == 1);
    CHECK(inst.proc.testDisplayData().slotOccupied[0] == 0);
    // And a save after it still holds them
    {
        const auto saved = decode(inst.state());
        CHECK(saved->memorySlots[1].occupied);
        CHECK(saved->memorySlots[4].occupied);
        CHECK_FALSE(saved->memorySlots[0].occupied);
    }

    inst.stop();
}

TEST_CASE("Innexus: a state's residual frames reach the audio thread at the next process call (BR-129)",
          "[innexus][state][threading][BR-129]")
{
    Instance inst;
    inst.start(64);
    REQUIRE(inst.render() == Steinberg::kResultOk);
    REQUIRE(inst.proc.getResidualFrameCount() == 64);

    auto s = decode(inst.state());
    REQUIRE(s->residualFrames.size() == 64);
    s->residualFrames.resize(10);
    const std::string tenFrames = encode(*s);

    REQUIRE(inst.load(tenFrames) == Steinberg::kResultOk);
    // The analysis the audio thread reads is still the one it had
    CHECK(inst.proc.getResidualFrameCount() == 64);
    // A save between the load and the next process call holds the loaded frames
    CHECK(decode(inst.state())->residualFrames.size() == 10);
    // A second load before any process call replaces the first
    s->residualFrames.resize(7);
    REQUIRE(inst.load(encode(*s)) == Steinberg::kResultOk);
    CHECK(inst.proc.getResidualFrameCount() == 64);
    CHECK(decode(inst.state())->residualFrames.size() == 7);

    REQUIRE(inst.render() == Steinberg::kResultOk);
    CHECK(inst.proc.getResidualFrameCount() == 7);
    CHECK(decode(inst.state())->residualFrames.size() == 7);

    // The next load finds the analysis this one replaced handed back, and frees it
    REQUIRE(inst.load(tenFrames) == Steinberg::kResultOk);
    REQUIRE(inst.render() == Steinberg::kResultOk);
    CHECK(inst.proc.getResidualFrameCount() == 10);

    inst.stop();
}

TEST_CASE("Innexus: a state's bow oversampling reaches the voices at the next process call (BR-129)",
          "[innexus][state][threading][BR-129]")
{
    Instance inst;
    inst.start(40);
    REQUIRE(inst.render() == Steinberg::kResultOk);
    REQUIRE_FALSE(inst.proc.testVoiceBowOversampling(0));

    auto s = decode(inst.state());
    s->bowOversampling = 1.0f;
    const std::string oversampled = encode(*s);

    REQUIRE(inst.load(oversampled) == Steinberg::kResultOk);
    // The message thread wrote no voice
    for (std::size_t v = 0; v < 8; ++v)
        CHECK_FALSE(inst.proc.testVoiceBowOversampling(v));

    REQUIRE(inst.render() == Steinberg::kResultOk);
    for (std::size_t v = 0; v < 8; ++v)
        CHECK(inst.proc.testVoiceBowOversampling(v));

    inst.stop();
}

TEST_CASE("Innexus: a slot import reaches the audio thread at the next process call (BR-129)",
          "[innexus][state][threading][BR-129]")
{
    Instance inst;
    inst.start(40);
    REQUIRE(inst.render() == Steinberg::kResultOk);

    const auto imported = makeSnapshot(275.0f);

    SECTION("into a live slot")
    {
        REQUIRE(inst.importSlot(3, imported) == Steinberg::kResultOk);
        // The message thread wrote no slot the audio thread reads
        CHECK_FALSE(inst.proc.getMemorySlot(3).occupied);
        // A save between the import and the next process call holds it
        {
            const auto saved = decode(inst.state());
            CHECK(saved->memorySlots[3].occupied);
            CHECK(saved->memorySlots[3].snapshot.f0Reference == imported.f0Reference);
            CHECK_FALSE(saved->memorySlots[2].occupied);
        }

        REQUIRE(inst.render() == Steinberg::kResultOk);
        CHECK(inst.proc.getMemorySlot(3).occupied);
        CHECK(inst.proc.getMemorySlot(3).snapshot.f0Reference == imported.f0Reference);
        CHECK(inst.proc.getMemorySlot(3).snapshot.numPartials == imported.numPartials);
        CHECK_FALSE(inst.proc.getMemorySlot(2).occupied);
        CHECK(decode(inst.state())->memorySlots[3].occupied);
    }

    SECTION("onto a state the audio thread has not applied yet")
    {
        auto s = decode(inst.state());
        s->memorySlots[1] = makeSlot(220.0f);
        s->memorySlots[1].adsrAttackMs = 250.0f;
        s->memorySlots[4] = makeSlot(330.0f);
        const std::string twoSlots = encode(*s);
        const auto expected = decode(twoSlots);

        REQUIRE(inst.load(twoSlots) == Steinberg::kResultOk);
        REQUIRE(inst.importSlot(1, imported) == Steinberg::kResultOk);  // replaces the loaded slot's snapshot
        REQUIRE(inst.importSlot(6, imported) == Steinberg::kResultOk);  // a slot the state left empty
        CHECK_FALSE(inst.proc.getMemorySlot(1).occupied);
        CHECK_FALSE(inst.proc.getMemorySlot(6).occupied);

        const auto check = [&](const Krate::DSP::MemorySlot& one, const Krate::DSP::MemorySlot& four,
                               const Krate::DSP::MemorySlot& six) {
            // The import replaces the snapshot; the slot's ADSR values are the state's
            CHECK(one.occupied);
            CHECK(one.snapshot.f0Reference == imported.f0Reference);
            CHECK(one.adsrAttackMs == expected->memorySlots[1].adsrAttackMs);
            CHECK(four.occupied);
            CHECK(four.snapshot.f0Reference == expected->memorySlots[4].snapshot.f0Reference);
            CHECK(six.occupied);
            CHECK(six.snapshot.f0Reference == imported.f0Reference);
            CHECK(six.adsrAttackMs == expected->memorySlots[6].adsrAttackMs);
        };
        {
            const auto saved = decode(inst.state());
            check(saved->memorySlots[1], saved->memorySlots[4], saved->memorySlots[6]);
        }
        REQUIRE(inst.render() == Steinberg::kResultOk);
        check(inst.proc.getMemorySlot(1), inst.proc.getMemorySlot(4), inst.proc.getMemorySlot(6));
        {
            const auto saved = decode(inst.state());
            check(saved->memorySlots[1], saved->memorySlots[4], saved->memorySlots[6]);
        }
    }

    inst.stop();
}

TEST_CASE("Innexus: a save holds the slot the audio thread captured (BR-129)",
          "[innexus][state][threading][BR-129]")
{
    Instance inst;
    inst.start(40);
    inst.proc.onNoteOn(60, 1.0f);
    for (int k = 0; k < 4; ++k)
        REQUIRE(inst.render() == Steinberg::kResultOk);

    Krate::Test::ParameterChanges capture;
    capture.addChange(I::kMemorySlotId, 2.0 / 7.0);
    capture.addChange(I::kMemoryCaptureId, 1.0);
    REQUIRE(inst.render(&capture) == Steinberg::kResultOk);
    REQUIRE(inst.proc.getMemorySlot(2).occupied);
    REQUIRE(inst.proc.getMemorySlot(2).snapshot.numPartials == 4);

    {
        const auto saved = decode(inst.state());
        CHECK(saved->memorySlots[2].occupied);
        CHECK(saved->memorySlots[2].snapshot.numPartials == 4);
        CHECK(saved->memorySlots[2].snapshot.f0Reference == inst.proc.getMemorySlot(2).snapshot.f0Reference);
        CHECK_FALSE(saved->memorySlots[1].occupied);
    }

    // A state loaded after the capture replaces it, slot 2 included; a capture after that load stays
    REQUIRE(inst.render() == Steinberg::kResultOk);  // the capture trigger re-arms one call after it fired
    auto s = decode(inst.state());
    s->memorySlots[2] = {};
    s->memorySlots[5] = makeSlot(330.0f);
    REQUIRE(inst.load(encode(*s)) == Steinberg::kResultOk);
    Krate::Test::ParameterChanges captureSeven;
    captureSeven.addChange(I::kMemorySlotId, 1.0);
    captureSeven.addChange(I::kMemoryCaptureId, 1.0);
    REQUIRE(inst.render(&captureSeven) == Steinberg::kResultOk);
    {
        const auto saved = decode(inst.state());
        CHECK_FALSE(saved->memorySlots[2].occupied);
        CHECK(saved->memorySlots[5].occupied);
        CHECK(saved->memorySlots[7].occupied);
    }
    CHECK(inst.proc.evolutionWaypointCountForTest() == 2);

    inst.stop();
}

TEST_CASE("Innexus: a state loaded while inactive is applied at once (BR-129)",
          "[innexus][state][threading][BR-129]")
{
    Instance source;
    source.start(40);
    auto s = decode(source.state());
    s->memorySlots[1] = makeSlot(220.0f);
    s->memorySlots[4] = makeSlot(330.0f);
    s->bowOversampling = 1.0f;
    const std::string bytes = encode(*s);
    source.stop();

    // No process() can run before setActive(true): the load needs no hand-off
    Instance inst;
    inst.start(40, false);
    REQUIRE(inst.load(bytes) == Steinberg::kResultOk);
    CHECK(inst.proc.getMemorySlot(1).occupied);
    CHECK(inst.proc.getMemorySlot(4).occupied);
    CHECK(inst.proc.evolutionWaypointCountForTest() == 2);
    CHECK(inst.proc.testVoiceBowOversampling(0));
    CHECK(inst.proc.getResidualFrameCount() == 40);
    CHECK(decode(inst.state())->memorySlots[4].occupied);

    REQUIRE(inst.importSlot(6, makeSnapshot(275.0f)) == Steinberg::kResultOk);
    CHECK(inst.proc.getMemorySlot(6).occupied);

    // Activation keeps it; a deactivation applies a load no process() call took
    REQUIRE(inst.proc.setActive(true) == Steinberg::kResultOk);
    CHECK(inst.proc.getMemorySlot(1).occupied);
    CHECK(inst.proc.testVoiceBowOversampling(7));
    s->memorySlots[1] = {};
    REQUIRE(inst.load(encode(*s)) == Steinberg::kResultOk);
    CHECK(inst.proc.getMemorySlot(1).occupied);  // parked: processing may run
    REQUIRE(inst.proc.setActive(false) == Steinberg::kResultOk);
    CHECK_FALSE(inst.proc.getMemorySlot(1).occupied);
    CHECK(inst.proc.getMemorySlot(4).occupied);

    inst.stop();
}

namespace {

enum class StressMode { Evolution, Blend, Bow };

/// A second thread loads two states in turn, saves and imports a slot, while the test thread renders a held note in
/// the given mode and captures a slot every 16th call. Its job is the nightly ThreadSanitizer lane; here it asserts
/// that nothing failed and every sample is finite.
void stressLoadsAgainstRender(StressMode mode)
{
    constexpr int kLoads = 150;
    constexpr int kBlocks = 1200;

    Instance inst;
    inst.start(64);

    auto base = decode(inst.state());
    REQUIRE_FALSE(base->residualFrames.empty());
    base->memorySlots[0] = makeSlot(220.0f);
    base->memorySlots[1] = makeSlot(330.0f);
    base->memorySlots[2] = makeSlot(440.0f);
    switch (mode)
    {
    case StressMode::Evolution:
        base->evolutionEnable = 1.0f;
        base->evolutionSpeed = 1.0f;
        base->evolutionDepth = 1.0f;
        break;
    case StressMode::Blend:
        base->blendEnable = 1.0f;
        base->blendSlotWeights = {0.5f, 0.3f, 0.2f, 0.0f, 0.0f, 0.1f, 0.0f, 0.0f};
        break;
    case StressMode::Bow:
        base->exciterType = 1.0f;  // Bow
        base->physModelMix = 1.0f;
        base->bowOversampling = 1.0f;
        break;
    }
    const std::string first = encode(*base);

    // The other state: latency mode, slot occupancy, blend weights, bow oversampling and residual frames all differ
    auto other = decode(first);
    other->latencyMode = other->latencyMode > 0 ? 0 : 1;
    other->memorySlots[1] = {};
    other->memorySlots[5] = makeSlot(550.0f);
    other->blendSlotWeights.fill(0.25f);
    other->bowOversampling = 0.0f;
    for (auto& frame : other->residualFrames)
    {
        frame.totalEnergy *= 0.5f;
        for (auto& band : frame.bandEnergies)
            band *= 0.5f;
    }
    const std::string second = encode(*other);

    REQUIRE(inst.load(first) == Steinberg::kResultOk);
    REQUIRE(inst.render() == Steinberg::kResultOk);  // the audio thread takes the load
    REQUIRE(inst.proc.evolutionWaypointCountForTest() == 3);
    inst.proc.onNoteOn(60, 1.0f);

    const auto imported = makeSnapshot(660.0f);
    std::atomic<int> loadFailures{0};
    std::atomic<int> saveFailures{0};
    std::atomic<int> importFailures{0};
    std::thread messageThread([&] {
        for (int k = 0; k < kLoads; ++k)
        {
            if (inst.load(k % 2 == 0 ? second : first) != Steinberg::kResultOk)
                loadFailures.fetch_add(1, std::memory_order_relaxed);
            if (k % 3 == 0 && !inst.savesAWholeState())
                saveFailures.fetch_add(1, std::memory_order_relaxed);
            if (k % 5 == 0 && inst.importSlot(k % 8, imported) != Steinberg::kResultOk)
                importFailures.fetch_add(1, std::memory_order_relaxed);
            std::this_thread::yield();
        }
    });

    int processFailures = 0;
    int nonFinite = 0;
    float peak = 0.0f;
    for (int k = 0; k < kBlocks; ++k)
    {
        Krate::Test::ParameterChanges capture;
        const bool capturing = k % 16 == 8;
        if (capturing)
        {
            capture.addChange(I::kMemorySlotId, static_cast<double>((k / 16) % 8) / 7.0);
            capture.addChange(I::kMemoryCaptureId, 1.0);
        }
        if (inst.render(capturing ? &capture : nullptr) != Steinberg::kResultOk)
            ++processFailures;
        for (std::size_t i = 0; i < static_cast<std::size_t>(kBlock); ++i)
        {
            if (!Krate::DSP::detail::isFinite(inst.left[i]) || !Krate::DSP::detail::isFinite(inst.right[i]))
                ++nonFinite;
            else
                peak = std::max({peak, std::abs(inst.left[i]), std::abs(inst.right[i])});
        }
    }
    messageThread.join();

    CHECK(loadFailures.load() == 0);
    CHECK(saveFailures.load() == 0);
    CHECK(importFailures.load() == 0);
    CHECK(processFailures == 0);
    CHECK(nonFinite == 0);
    CHECK(peak > 1e-4f);  // the mode's path rendered sound, or the run proves nothing about it

    // The last load is applied by the next call, and a save reads back as a whole state
    REQUIRE(inst.render() == Steinberg::kResultOk);
    CHECK(inst.savesAWholeState());

    inst.stop();
}

} // namespace

TEST_CASE("Innexus: loads, saves and imports on a second thread while the audio thread evolves between slots (BR-129)",
          "[innexus][state][threading][stress][BR-129]")
{
    stressLoadsAgainstRender(StressMode::Evolution);
}

TEST_CASE("Innexus: loads, saves and imports on a second thread while the audio thread blends slots (BR-129)",
          "[innexus][state][threading][stress][BR-129]")
{
    stressLoadsAgainstRender(StressMode::Blend);
}

TEST_CASE("Innexus: loads, saves and imports on a second thread while the audio thread bows (BR-129)",
          "[innexus][state][threading][stress][BR-129]")
{
    stressLoadsAgainstRender(StressMode::Bow);
}

}} // namespace KRATE_UNITY_ID
