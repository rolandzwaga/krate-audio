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
// ==============================================================================

#include "dsp/dual_stft_config.h"
#include "dsp/sample_analysis.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/component_state.h"
#include "vst_param_changes.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/residual_types.h>

#include "public.sdk/source/common/memorystream.h"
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

/// A rendering instance: stereo out, no input.
struct Instance
{
    I::Processor proc;
    std::vector<float> left = std::vector<float>(static_cast<std::size_t>(kBlock), 0.0f);
    std::vector<float> right = std::vector<float>(static_cast<std::size_t>(kBlock), 0.0f);

    void start(int numFrames)
    {
        REQUIRE(proc.initialize(nullptr) == Steinberg::kResultOk);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.maxSamplesPerBlock = kBlock;
        setup.sampleRate = kRate;
        REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultOk);
        proc.testInjectAnalysis(makeAnalysis(numFrames, 0.05f));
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
