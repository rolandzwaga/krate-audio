// ==============================================================================
// A loop wrap inside a host block plays the downbeat once (Gradus audit GRA-013)
// ==============================================================================
// A host need not cut its block at the loop point (ivstprocesscontext.h: the
// split "is not mandatory"). It reports the loop in cycleStartMusic / cycleEndMusic
// and the next block's position is folded. The arp used to render such a block as
// if the song ran on, struck the downbeat from the running pattern, then saw the
// jump in the next block and struck step 0 again there, off the grid.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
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

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int32 kBlockSize = 512;
constexpr int64_t kBeatSamples = 24000;             // 120 BPM
constexpr int64_t kStepSamples = kBeatSamples / 4;  // 1/16
constexpr int64_t kLoopSamples = 4 * kBeatSamples;  // 187.5 blocks: every second wrap falls inside a block
constexpr int64_t kLoops = 8;
constexpr int64_t kStepsPerLoop = kLoopSamples / kStepSamples;

struct NoteOnAt {
    int64_t sample;  ///< stream time
    int pitch;
};

/// Plays `kLoops` passes of a loop from beat 0 to beat 4 and returns every NoteOn.
std::vector<NoteOnAt> playLoops(const Krate::Test::ParameterChanges& setupParams, const std::vector<int16>& keys)
{
    auto proc = std::make_unique<Gradus::Processor>();
    proc->initialize(nullptr);
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.sampleRate = kSampleRate;
    setup.maxSamplesPerBlock = kBlockSize;
    proc->setupProcessing(setup);
    proc->setActive(true);

    std::vector<float> outL(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlockSize), 0.0f);
    std::array<float*, 2> channels{outL.data(), outR.data()};
    AudioBusBuffers outputBus{};
    outputBus.numChannels = 2;
    outputBus.channelBuffers32 = channels.data();

    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    Krate::Test::ParameterChanges params = setupParams;
    for (const int16 key : keys) inEvents.addNoteOn(key, 0.8f);

    ProcessContext ctx{};
    ctx.state = ProcessContext::kPlaying | ProcessContext::kTempoValid | ProcessContext::kTimeSigValid |
                ProcessContext::kProjectTimeMusicValid | ProcessContext::kCycleValid | ProcessContext::kCycleActive;
    ctx.tempo = 120.0;
    ctx.timeSigNumerator = 4;
    ctx.timeSigDenominator = 4;
    ctx.sampleRate = kSampleRate;
    ctx.cycleStartMusic = 0.0;
    ctx.cycleEndMusic = 4.0;

    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kBlockSize;
    data.numOutputs = 1;
    data.outputs = &outputBus;
    data.inputParameterChanges = &params;
    data.inputEvents = &inEvents;
    data.outputEvents = &outEvents;
    data.processContext = &ctx;

    std::vector<NoteOnAt> noteOns;
    for (int64_t start = 0; start < kLoops * kLoopSamples; start += kBlockSize) {
        ctx.projectTimeSamples = start % kLoopSamples;
        ctx.projectTimeMusic = static_cast<double>(start % kLoopSamples) / static_cast<double>(kBeatSamples);
        outEvents.clear();
        proc->process(data);
        inEvents.clear();
        params.clear();
        for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) == kResultOk && e.type == Event::kNoteOnEvent) {
                noteOns.push_back({start + e.sampleOffset, e.noteOn.pitch});
            }
        }
    }

    proc->setActive(false);
    proc->terminate();
    return noteOns;
}

}  // namespace

TEST_CASE("Gradus: a loop wrap inside a block plays the downbeat once", "[gradus][processor][transport][loop]")
{
    using namespace Gradus;
    // Five pitches against 16 steps: only a pattern restart puts the lowest one on every downbeat.
    const std::array<int16, 5> pitches{60, 62, 64, 65, 67};

    Krate::Test::ParameterChanges params;
    params.add(kArpModeId, 0.0);                // Up
    params.add(kArpTempoSyncId, 1.0);
    params.add(kArpNoteValueId, 7.0 / 29.0);    // 1/16
    std::vector<int16> keys;

    SECTION("Live: five held keys") {
        params.add(kArpSourceModeId, 0.0);
        keys.assign(pitches.begin(), pitches.end());
    }
    SECTION("Sequencer: a pattern of five notes") {
        params.add(kArpSourceModeId, 1.0);
        params.add(kArpSequencerNoteLaneLengthId, 4.0 / 31.0);
        for (size_t i = 0; i < pitches.size(); ++i) {
            params.add(static_cast<ParamID>(kArpSequencerNoteLaneStep0Id + i), pitches[i] / 127.0);
            params.add(static_cast<ParamID>(kArpSequencerNoteLaneRestStep0Id + i), 0.0);
        }
    }

    const auto noteOns = playLoops(params, keys);

    std::string offGrid;
    std::array<std::vector<int>, static_cast<size_t>(kLoops)> loops;
    for (const auto& n : noteOns) {
        const int64_t step = (n.sample + kStepSamples / 2) / kStepSamples;
        if (std::llabs(n.sample - step * kStepSamples) > 1) {
            offGrid += std::to_string(n.pitch);
            offGrid += '@';
            offGrid += std::to_string(n.sample);
            offGrid += ' ';
        }
        const auto loop = static_cast<size_t>((n.sample + 1) / kLoopSamples);
        REQUIRE(loop < loops.size());
        loops[loop].push_back(n.pitch);
    }
    INFO("NoteOns off the 1/16 grid, pitch@sample (a loop is 96000 samples, a step 6000): " << offGrid);
    CHECK(offGrid.empty());

    for (size_t i = 0; i < loops.size(); ++i) {
        INFO("loop " << i + 1 << " of " << kLoops);
        CHECK(loops[i].size() == static_cast<size_t>(kStepsPerLoop));
        REQUIRE_FALSE(loops[i].empty());
        CHECK(loops[i].front() == pitches[0]);
    }
}

}} // namespace KRATE_UNITY_ID
