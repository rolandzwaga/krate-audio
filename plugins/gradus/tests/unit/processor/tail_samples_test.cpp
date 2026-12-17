// ==============================================================================
// Gradus - the tail the processor reports (block-rate audit BR-136, T6.12)
// ==============================================================================
// getTailSamples() reports, through the shared tailSamplesFromSeconds (shared-design 2.6):
// - kInfiniteTail while Latch is Hold or Add (the arp plays on after the keys are released) or the Source is Sequencer
//   (it plays from the transport with no key);
// - otherwise the audition voice's 30 ms release plus the longest MIDI-echo chain: over every active delay step with
//   repeats, d = the step's delay (Free: clamp(ms, 10, 2000); Synced: the note value at the last call's tempo),
//   n = clamp(repeats, 0, 16), g = clamp(gate scaling, 0.1, 2): the last echo ends n x d + 0.8 x d x g^n ms after
//   its source step (MidiNoteDelay's own law).
// Before T6.12 the SDK default (kNoTail, 0) was reported. Expectations are computed here from those definitions.
// ==============================================================================

#include "processor/processor.h"
#include "processor/process_bus.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <vector>

#include "vst_event_list.h"
#include "vst_param_changes.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr int32 kBlock = 512;
constexpr double kAuditionReleaseSeconds = 0.030;  // the audition voice's release, 30 ms

struct TailHarness {
    std::unique_ptr<Gradus::Processor> proc = std::make_unique<Gradus::Processor>();
    std::vector<float> outL = std::vector<float>(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outR = std::vector<float>(static_cast<size_t>(kBlock), 0.0f);
    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    ProcessContext ctx{};
    double rate;

    explicit TailHarness(double sampleRate) : rate(sampleRate)
    {
        REQUIRE(proc->initialize(nullptr) == kResultOk);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.maxSamplesPerBlock = kBlock;
        setup.sampleRate = sampleRate;
        REQUIRE(proc->setupProcessing(setup) == kResultOk);
        REQUIRE(proc->setActive(true) == kResultOk);
        ctx.state = ProcessContext::kTempoValid | ProcessContext::kTimeSigValid;
        ctx.tempo = 120.0;
        ctx.timeSigNumerator = 4;
        ctx.timeSigDenominator = 4;
        ctx.sampleRate = sampleRate;
    }
    ~TailHarness()
    {
        proc->setActive(false);
        proc->terminate();
    }
    TailHarness(const TailHarness&) = delete;
    TailHarness& operator=(const TailHarness&) = delete;
    TailHarness(TailHarness&&) = delete;
    TailHarness& operator=(TailHarness&&) = delete;

    void process(IParameterChanges* changes)
    {
        float* channels[2] = {outL.data(), outR.data()};
        AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = channels;
        outEvents.clear();
        ProcessData data{};
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlock;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputParameterChanges = changes;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;
        proc->process(data);
        ctx.projectTimeSamples += kBlock;
    }

    /// One call carrying the changes, then enough calls that every reference-cell tick has delivered them at any rate.
    void apply(Krate::Test::ParameterChanges& changes)
    {
        process(&changes);
        for (int i = 0; i < 8; ++i) {
            process(nullptr);
        }
    }

    [[nodiscard]] uint32 expected(double seconds) const
    {
        return Krate::Plugins::tailSamplesFromSeconds(seconds, rate, false);
    }
};

[[nodiscard]] int64_t sampleDiff(uint32 a, uint32 b)
{
    return static_cast<int64_t>(a) - static_cast<int64_t>(b);
}

/// The last echo of a chain ends n x d + 0.8 x d x g^n ms after its source step.
[[nodiscard]] double echoChainMs(double d, int n, double g)
{
    double gn = 1.0;
    for (int i = 0; i < n; ++i) {
        gn *= g;
    }
    return static_cast<double>(n) * d + 0.8 * d * gn;
}

/// Step 0 active, 3 repeats, gate scaling 100 %.
void activateStep0(Krate::Test::ParameterChanges& changes)
{
    changes.add(Gradus::kArpMidiDelayActiveStep0Id, 1.0);
    changes.add(Gradus::kArpMidiDelayFeedbackStep0Id, 3.0 / 16.0);
    changes.add(Gradus::kArpMidiDelayGateScaleStep0Id, (1.0 - 0.1) / 1.9);
}

}  // namespace

TEST_CASE("Gradus_TailSamples", "[gradus][processor][tail][BR-136]")
{
    const double rate = GENERATE(44100.0, 192000.0);
    INFO("sample rate " << rate);

    SECTION("(a) defaults: Latch Off, Source Live, no delay step active: the audition release")
    {
        TailHarness h(rate);
        h.process(nullptr);
        CHECK(h.proc->getTailSamples() == h.expected(kAuditionReleaseSeconds));
    }

    SECTION("(b) delay step 0, Free 500 ms, 3 repeats, gate 1.0: 1.93 s")
    {
        TailHarness h(rate);
        Krate::Test::ParameterChanges changes;
        activateStep0(changes);
        changes.add(Gradus::kArpMidiDelayTimeModeStep0Id, 0.0);                  // Free
        changes.add(Gradus::kArpMidiDelayTimeStep0Id, (500.0 - 10.0) / 1990.0);  // 10 + norm x 1990 ms
        h.apply(changes);
        const double seconds = echoChainMs(500.0, 3, 1.0) / 1000.0 + kAuditionReleaseSeconds;
        REQUIRE(std::abs(seconds - 1.93) < 1.0e-12);
        // The Free time is a float-mapped parameter: within one sample of the nominal 500 ms.
        CHECK(std::abs(sampleDiff(h.proc->getTailSamples(), h.expected(seconds))) <= 1);
    }

    SECTION("(c) the same step Synced to 1/8 at 100 BPM: d = 300 ms")
    {
        TailHarness h(rate);
        h.ctx.tempo = 100.0;
        Krate::Test::ParameterChanges changes;
        activateStep0(changes);
        changes.add(Gradus::kArpMidiDelayTimeModeStep0Id, 1.0);         // Synced
        changes.add(Gradus::kArpMidiDelayTimeStep0Id, 10.0 / 29.0);     // note value index 10: 1/8
        h.apply(changes);
        const double d = 0.5 * 60000.0 / 100.0;  // half a beat at 100 BPM
        REQUIRE(d == 300.0);
        const double seconds = echoChainMs(d, 3, 1.0) / 1000.0 + kAuditionReleaseSeconds;
        CHECK(std::abs(sampleDiff(h.proc->getTailSamples(), h.expected(seconds))) <= 1);
    }

    SECTION("(d) Latch Hold: infinite")
    {
        TailHarness h(rate);
        Krate::Test::ParameterChanges changes;
        changes.add(Gradus::kArpLatchModeId, 0.5);  // Off / Hold / Add over 0..1
        h.apply(changes);
        CHECK(h.proc->getTailSamples() == kInfiniteTail);
    }

    SECTION("(e) Source Sequencer: infinite")
    {
        TailHarness h(rate);
        Krate::Test::ParameterChanges changes;
        changes.add(Gradus::kArpSourceModeId, 1.0);
        h.apply(changes);
        CHECK(h.proc->getTailSamples() == kInfiniteTail);
    }
}

}} // namespace KRATE_UNITY_ID
