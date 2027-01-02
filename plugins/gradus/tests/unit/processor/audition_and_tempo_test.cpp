// ==============================================================================
// Audition silence reporting + tempo validity (Gradus audit F18, F19)
// ==============================================================================
// F18 -- process() cleared the output buffers, rendered the audition voice only
// when auditionEnabled_, but then set silenceFlags from auditionVoice_.isActive()
// unconditionally. AuditionVoice::active_ only clears from inside processBlock,
// so switching audition off mid-envelope froze the voice "active" forever and
// the plugin reported a non-silent buffer that was in fact all zeros.
//
// F19 -- blockCtx.tempoBPM was taken straight from processContext->tempo, and
// the `tempo > 0 ? tempo : 120` fallback only ran inside the !transportPlaying
// branch. A host reporting kPlaying with tempo 0 therefore left tempoBPM at 0,
// and synced step math divides 60.0 / tempoBPM.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "vst_param_changes.h"
#include "vst_event_list.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Gradus;

namespace {

constexpr double kSampleRate = 44100.0;
constexpr int32  kBlockSize  = 512;

struct Harness {
    std::unique_ptr<Gradus::Processor> proc;
    int32 blockSize;

    std::vector<float> outL;
    std::vector<float> outR;
    float* channels[2]{};
    AudioBusBuffers outputBus{};

    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    Krate::Test::ParameterChanges noParams;

    ProcessContext ctx{};
    ProcessData data{};

    explicit Harness(int32 samplesPerBlock = kBlockSize) : blockSize(samplesPerBlock)
    {
        proc = std::make_unique<Gradus::Processor>();
        proc->initialize(nullptr);

        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = blockSize;
        proc->setupProcessing(setup);
        proc->setActive(static_cast<Steinberg::TBool>(true));

        outL.assign(static_cast<size_t>(blockSize), 0.0f);
        outR.assign(static_cast<size_t>(blockSize), 0.0f);
        channels[0] = outL.data();
        channels[1] = outR.data();
        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channels;

        ctx.state = ProcessContext::kPlaying | ProcessContext::kTempoValid
                  | ProcessContext::kTimeSigValid;
        ctx.tempo = 120.0;
        ctx.timeSigNumerator = 4;
        ctx.timeSigDenominator = 4;
        ctx.sampleRate = kSampleRate;
        ctx.projectTimeSamples = 0;

        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = blockSize;
        data.numInputs = 0;
        data.inputs = nullptr;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.outputParameterChanges = nullptr;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;
    }

    ~Harness()
    {
        proc->setActive(static_cast<Steinberg::TBool>(false));
        proc->terminate();
    }

    void noteOn(int16 pitch)
    {
        Event e{};
        e.type = Event::kNoteOnEvent;
        e.noteOn.pitch = pitch;
        e.noteOn.velocity = 100.0f / 127.0f;
        e.noteOn.noteId = -1;
        inEvents.addEvent(e);
    }

    /// Run one block; returns the number of MIDI events emitted.
    int runBlock(IParameterChanges* params = nullptr)
    {
        outEvents.clear();
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        outputBus.silenceFlags = 0;
        data.inputParameterChanges = params ? params : &noParams;
        proc->process(data);
        inEvents.clear();
        ctx.projectTimeSamples += blockSize;
        return static_cast<int>(outEvents.getEventCount());
    }

    [[nodiscard]] bool buffersAreSilent() const
    {
        for (int i = 0; i < blockSize; ++i) {
            if (outL[static_cast<size_t>(i)] != 0.0f) return false;
            if (outR[static_cast<size_t>(i)] != 0.0f) return false;
        }
        return true;
    }
};

}  // namespace

TEST_CASE("silenceFlags reports silent after audition is disabled mid-note",
          "[processor][gradus][audition][F18]")
{
    Harness h;

    Krate::Test::ParameterChanges enableAudition;
    enableAudition.add(kArpTempoSyncId, 1.0);
    enableAudition.add(kArpNoteValueId, 16.0 / 20.0);  // 1/2 note -- long envelope
    enableAudition.add(kAuditionEnabledId, 1.0);
    enableAudition.add(kAuditionDecayId, 1.0);          // slowest decay

    h.noteOn(60);
    h.runBlock(&enableAudition);
    h.runBlock();

    // Sanity: with audition on and a note sounding, the buffer is non-silent.
    REQUIRE(h.outputBus.silenceFlags == 0);
    REQUIRE_FALSE(h.buffersAreSilent());

    // Switch audition off mid-envelope. The note is released (30 ms, 3 blocks),
    // and the buffers are all zeros from there on.
    Krate::Test::ParameterChanges disableAudition;
    disableAudition.add(kAuditionEnabledId, 0.0);
    h.runBlock(&disableAudition);
    for (int b = 0; b < 3; ++b) h.runBlock();

    INFO("buffers silent: " << h.buffersAreSilent()
         << ", silenceFlags: " << h.outputBus.silenceFlags);
    REQUIRE(h.buffersAreSilent());
    REQUIRE(h.outputBus.silenceFlags == 0x3);
}

TEST_CASE("kPlaying with tempo 0 still yields sane synced step timing",
          "[processor][gradus][transport][F19]")
{
    // A host reporting kPlaying with tempo == 0 must not produce a degenerate
    // step duration. Compare event traffic against the same run at a valid
    // tempo: with the fallback applied the two must be in the same ballpark;
    // without it the step duration collapses and the arp machine-guns.
    auto runWithTempo = [](double tempo) {
        Harness h;
        h.ctx.tempo = tempo;

        Krate::Test::ParameterChanges setupParams;
        setupParams.add(kArpTempoSyncId, 1.0);
        setupParams.add(kArpNoteValueId, 7.0 / 20.0);  // 1/16

        h.noteOn(60);
        int events = h.runBlock(&setupParams);
        for (int b = 0; b < 20; ++b) events += h.runBlock();
        return events;
    };

    const int atValidTempo = runWithTempo(120.0);
    const int atZeroTempo  = runWithTempo(0.0);

    INFO("events at 120 BPM: " << atValidTempo
         << ", events at tempo 0: " << atZeroTempo);
    REQUIRE(atValidTempo > 0);
    // The 120 BPM fallback must apply, so the two runs emit the same traffic.
    REQUIRE(atZeroTempo == atValidTempo);
}

// Gradus audit GRA-052 (F18 incomplete): the flag came from the voices still active at the END of the last slice, so a
// block in which the last release ended was called silent although it carried the end of the note.
TEST_CASE("silenceFlags is never set for a block with audition signal", "[processor][gradus][audition]")
{
    const int32 blockSize = GENERATE(512, 2048);
    CAPTURE(blockSize);
    Harness h(blockSize);

    Krate::Test::ParameterChanges enableAudition;
    enableAudition.add(kAuditionEnabledId, 1.0);
    h.runBlock(&enableAudition);
    REQUIRE(h.buffersAreSilent());  // no key yet
    CHECK(h.outputBus.silenceFlags == 0x3);

    h.noteOn(60);
    const int blocks = static_cast<int>(2.0 * kSampleRate) / blockSize;
    int withSignal = 0;
    int signalCalledSilent = 0;
    int silenceCalledSignal = 0;
    for (int b = 0; b < blocks; ++b) {
        h.runBlock();
        const bool silent = h.buffersAreSilent();
        const bool flagged = h.outputBus.silenceFlags == 0x3;
        if (!silent) ++withSignal;
        if (!silent && flagged) ++signalCalledSilent;
        if (silent && !flagged) ++silenceCalledSignal;
    }
    INFO("blocks " << blocks << ", with signal " << withSignal << ", of which flagged silent " << signalCalledSilent
                   << "; silent but not flagged " << silenceCalledSignal);
    REQUIRE(withSignal > blocks / 2);
    CHECK(signalCalledSilent == 0);
    CHECK(silenceCalledSignal == 0);
}

// Gradus audit GRA-057: without a host position the step clock took a new length only at the end of the running step,
// so leaving a 12-second step while auditioning with the transport stopped did nothing for up to 12 seconds.
TEST_CASE("Live, transport stopped: a shorter note value takes effect within one new step",
          "[processor][gradus][transport]")
{
    Harness h;
    h.ctx.state &= ~static_cast<uint32>(ProcessContext::kPlaying);
    const auto blocksFor = [](double seconds) { return static_cast<int>(seconds * kSampleRate / kBlockSize); };

    Krate::Test::ParameterChanges slow;
    Krate::Test::ParameterChanges fast;
    double stepSeconds = 0.0;     // of the new setting
    double deliveredWithin = 0.0;  // blocks until the value reaches the arp
    const auto setUp = [&](double step, double blocks) {
        stepSeconds = step;
        deliveredWithin = blocks;
    };

    SECTION("note value 4/1 dotted to 1/16") {
        slow.add(kArpTempoSyncId, 1.0);
        slow.add(kArpNoteValueId, 1.0);  // index 29
        fast.add(kArpNoteValueId, 7.0 / 29.0);
        setUp(0.125, 1.0);
    }
    SECTION("tempo sync at 4/1 dotted to the free rate, 10 Hz") {
        slow.add(kArpTempoSyncId, 1.0);
        slow.add(kArpNoteValueId, 1.0);
        slow.add(kArpFreeRateId, 9.5 / 49.5);
        fast.add(kArpTempoSyncId, 0.0);
        setUp(0.1, 1.0);
    }
    SECTION("free rate 0.5 Hz to 10 Hz") {
        slow.add(kArpTempoSyncId, 0.0);
        slow.add(kArpFreeRateId, 0.0);
        fast.add(kArpFreeRateId, 9.5 / 49.5);
        setUp(0.1, 2.0);  // a continuous value waits for its cell tick, at most one block
    }

    h.noteOn(60);
    std::vector<int64_t> ons;
    const auto run = [&](int blocks, IParameterChanges* params) {
        for (int b = 0; b < blocks; ++b) {
            const int64_t start = h.ctx.projectTimeSamples;
            h.runBlock(b == 0 ? params : nullptr);
            for (int32 i = 0; i < h.outEvents.getEventCount(); ++i) {
                Event e{};
                if (h.outEvents.getEvent(i, e) == kResultTrue && e.type == Event::kNoteOnEvent) {
                    ons.push_back(start + e.sampleOffset);
                }
            }
        }
    };
    run(blocksFor(0.5), &slow);  // one beat
    REQUIRE(ons.size() == 1);    // the long step has started

    const int64_t changedAt = h.ctx.projectTimeSamples;
    ons.clear();
    run(blocksFor(1.0), &fast);
    REQUIRE_FALSE(ons.empty());
    INFO("first NoteOn " << static_cast<double>(ons.front() - changedAt) / kSampleRate << " s after the change, "
                         << ons.size() << " in the second after it");
    CHECK(static_cast<double>(ons.front() - changedAt) <= stepSeconds * kSampleRate + deliveredWithin * kBlockSize);
    // From there on it steps at the new length.
    CHECK(ons.size() >= 7);
    for (size_t i = 1; i < ons.size(); ++i) {
        INFO("step " << i);
        CHECK(std::abs(static_cast<double>(ons[i] - ons[i - 1]) - stepSeconds * kSampleRate) <= 1.5);
    }
}

}} // namespace KRATE_UNITY_ID
