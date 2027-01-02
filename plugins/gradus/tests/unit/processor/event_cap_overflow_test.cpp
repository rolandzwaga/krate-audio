// ==============================================================================
// 128-event span cap must not produce phantom or stranded NoteOffs (GMF-006)
// ==============================================================================
// Gradus::Processor hands ArpeggiatorCore a fixed arpEvents_[128] span, so
// processBlock caps emission at 128 events. The NoteOn writes were guarded by
// `eventCount < maxEvents`, but the currentArpNotes_ tracking and the
// addPendingNoteOff scheduling that follow them were not:
//
//   * phantom off  -- a NoteOn dropped at the cap was still tracked as sounding
//                     and still scheduled a pending NoteOff, so a later block
//                     emitted a release for a note that never sounded (routed to
//                     the host AND to the mono audition voice).
//   * stranded note -- the chord/ratchet replace loops ARE cap-guarded but then
//                     zeroed currentArpNoteCount_ unconditionally. After a
//                     Tie/Slide step (which schedules no pending NoteOff) a
//                     truncated replace loop erased those notes from tracking
//                     with no output NoteOff and no pending one, leaving them
//                     unreleasable even by a panic flush.
//
// Driving the real Processor is required: a core-only test supplies its own span
// and cannot see the plugin's 128-event boundary.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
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

namespace {

constexpr double kSampleRate = 44100.0;
// A large block gives one process() call enough samples for several arp steps,
// which is how eventCount crosses 128 mid-step. The chord size below is chosen
// so the cap lands INSIDE a chord: 20 notes emit 40 events per step, and 128 is
// not a multiple of 40, so the third step is truncated part-way. (A 32-note
// chord emits exactly 64 events per step and 128 lands cleanly on a step
// boundary, which never exercises the defect.)
constexpr int32 kBlockSize = 16384;

struct Driver {
    std::unique_ptr<Gradus::Processor> proc = std::make_unique<Gradus::Processor>();
    std::vector<float> outL = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    float* channels[2] = { outL.data(), outR.data() };
    AudioBusBuffers outputBus{};

    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    Krate::Test::ParameterChanges noParams;

    ProcessContext ctx{};
    ProcessData data{};

    std::array<int, 128> onCount{};
    std::array<int, 128> offCount{};
    // Per-pitch running balance in emission order. A NoteOff for a note that
    // never sounded drives it negative -- a per-pitch total would miss it,
    // because the same pitches are re-struck on every step.
    std::array<int, 128> balance{};
    int phantomOffs = 0;
    int maxEventsInOneBlock = 0;

    Driver()
    {
        proc->initialize(nullptr);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = kBlockSize;
        proc->setupProcessing(setup);
        proc->setActive(static_cast<TBool>(true));

        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channels;

        ctx.state = ProcessContext::kPlaying | ProcessContext::kTempoValid;
        ctx.tempo = 120.0;
        ctx.sampleRate = kSampleRate;

        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlockSize;
        data.numInputs = 0;
        data.inputs = nullptr;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.outputParameterChanges = nullptr;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;
    }

    ~Driver()
    {
        proc->setActive(static_cast<TBool>(false));
        proc->terminate();
    }

    void runBlock(IParameterChanges* params = nullptr)
    {
        outEvents.clear();
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        data.inputParameterChanges = params ? params : &noParams;
        proc->process(data);
        inEvents.clear();

        const int32 count = outEvents.getEventCount();
        maxEventsInOneBlock = std::max(maxEventsInOneBlock, static_cast<int>(count));
        for (int32 i = 0; i < count; ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultTrue) continue;
            if (e.type == Event::kNoteOnEvent) {
                const auto p = static_cast<size_t>(e.noteOn.pitch);
                ++onCount[p];
                ++balance[p];
            } else if (e.type == Event::kNoteOffEvent) {
                const auto p = static_cast<size_t>(e.noteOff.pitch);
                ++offCount[p];
                if (--balance[p] < 0) ++phantomOffs;
            }
        }
        ctx.projectTimeSamples += kBlockSize;
    }

    void runBlocks(int n) { for (int i = 0; i < n; ++i) runBlock(); }
};

// Chord mode over a 32-note held chord at a fast rate: each step emits 32
// NoteOffs + 32 NoteOns, so 128 events is crossed within two steps of a block.
void buildOverflowSetup(Krate::Test::ParameterChanges& p)
{
    using namespace Gradus;
    p.add(kArpSourceModeId, 0.0);        // Live
    p.add(kArpModeId, 9.0 / 11.0);       // Chord (ArpMode index 9 of 0-11)
    p.add(kArpTempoSyncId, 1.0);
    // 1/64 (dropdown index 1 of 30): ~1378 samples per step at 120 BPM, so a
    // 4096-sample block fires ~3 steps -- 3 x (32 NoteOff + 32 NoteOn) events,
    // well past the 128-entry arpEvents_ span.
    p.add(kArpNoteValueId, 1.0 / 29.0);
}

/// A host's event list with a limited room, as the SDK's own EventList: once it holds `capacity` events it refuses
/// the next one (kResultFalse).
class BoundedEventList final : public Krate::Test::EventList {
public:
    int capacity = 2048;
    int refusedOns = 0;
    int refusedOffs = 0;

    tresult PLUGIN_API addEvent(Event& e) override
    {
        if (getEventCount() >= capacity) {
            if (e.type == Event::kNoteOnEvent) ++refusedOns;
            if (e.type == Event::kNoteOffEvent) ++refusedOffs;
            return kResultFalse;
        }
        return Krate::Test::EventList::addEvent(e);
    }
};

/// The Processor with such a host: what the host got, per pitch, in the order of its list.
struct BoundedHost {
    Driver d;
    BoundedEventList host;
    std::vector<Event> lastBlock;
    std::array<int, 128> ons{};
    std::array<int, 128> offs{};
    std::array<bool, 128> sounding{};  // the last event the host got for this pitch was a NoteOn

    BoundedHost() { d.data.outputEvents = &host; }

    void run(int32 samples, IParameterChanges* params = nullptr)
    {
        host.clear();
        lastBlock.clear();
        d.data.numSamples = samples;
        d.data.inputParameterChanges = params ? params : &d.noParams;
        d.proc->process(d.data);
        d.inEvents.clear();
        d.ctx.projectTimeSamples += samples;
        for (int32 i = 0; i < host.getEventCount(); ++i) {
            Event e{};
            if (host.getEvent(i, e) != kResultTrue) continue;
            lastBlock.push_back(e);
            if (e.type == Event::kNoteOnEvent) {
                const auto p = static_cast<size_t>(e.noteOn.pitch);
                ++ons[p];
                sounding[p] = true;
            } else if (e.type == Event::kNoteOffEvent) {
                const auto p = static_cast<size_t>(e.noteOff.pitch);
                ++offs[p];
                sounding[p] = false;
            }
        }
    }
};

}  // namespace

TEST_CASE("GMF-006: 128-event cap never emits a phantom NoteOff",
          "[gradus][processor][overflow][stuck]")
{
    Driver d;
    Krate::Test::ParameterChanges setupParams;
    buildOverflowSetup(setupParams);

    for (int16 pitch = 40; pitch < 60; ++pitch)
        d.inEvents.addNoteOn(pitch, 0.8f);
    d.runBlock(&setupParams);
    d.runBlocks(40);

    // Guard against a vacuous pass: a block must actually saturate the span.
    INFO("most events emitted in a single block: " << d.maxEventsInOneBlock);
    REQUIRE(d.maxEventsInOneBlock >= 128);

    INFO("note-offs released for a note that never sounded: " << d.phantomOffs);
    CHECK(d.phantomOffs == 0);
}

TEST_CASE("GMF-006: 128-event cap never strands a tied note",
          "[gradus][processor][overflow][stuck]")
{
    using namespace Gradus;
    Driver d;
    Krate::Test::ParameterChanges setupParams;
    buildOverflowSetup(setupParams);

    // Modifier lane alternating Tie / normal: a Tie step schedules no pending
    // NoteOff, so its notes rely entirely on the next step's replace loop -- the
    // loop the cap can truncate.
    // Modifier flags are bits: kStepActive=0x01, kStepTie=0x02, stored 0-255.
    setupParams.add(kArpModifierLaneLengthId, 1.0 / 31.0);  // length 2
    setupParams.add(kArpModifierLaneStep0Id, 3.0 / 255.0);  // Active | Tie
    setupParams.add(kArpModifierLaneStep1Id, 1.0 / 255.0);  // Active

    for (int16 pitch = 40; pitch < 60; ++pitch)
        d.inEvents.addNoteOn(pitch, 0.8f);
    d.runBlock(&setupParams);
    d.runBlocks(40);

    // Release everything and let the engine flush, then require balance: a note
    // erased from tracking by a truncated replace loop can never be closed.
    for (int16 pitch = 40; pitch < 72; ++pitch)
        d.inEvents.addNoteOff(pitch);
    d.runBlock();
    d.runBlocks(20);

    INFO("most events emitted in a single block: " << d.maxEventsInOneBlock);
    REQUIRE(d.maxEventsInOneBlock >= 128);

    INFO("note-offs released for a note that never sounded: " << d.phantomOffs);
    CHECK(d.phantomOffs == 0);

    for (int p = 0; p < 128; ++p) {
        INFO("pitch " << p << ": on=" << d.onCount[static_cast<size_t>(p)]
                      << " off=" << d.offCount[static_cast<size_t>(p)]
                      << " outstanding=" << d.balance[static_cast<size_t>(p)]);
        CHECK(d.balance[static_cast<size_t>(p)] == 0);
    }
}

// Gradus audit GRA-F202: the AUv2 wrapper gives the plug-in room for 128 events per call. render() ignored the answer of
// addEvent(), so a NoteOff beyond the room was lost for good: the arp and the echoes counted it as sent.
TEST_CASE("Gradus: a NoteOff that the host's full event list refuses goes out in the next block",
          "[gradus][processor][overflow][stuck]")
{
    using namespace Gradus;

    SECTION("one held note, and a host without room at its NoteOff")
    {
        constexpr int32 kBlock = 512;
        constexpr size_t kNote = 60;
        BoundedHost h;
        Krate::Test::ParameterChanges params;
        params.add(kArpSourceModeId, 0.0);       // Live
        params.add(kArpModeId, 0.0);             // Up
        params.add(kArpTempoSyncId, 1.0);
        params.add(kArpNoteValueId, 7.0 / 29.0); // 1/16
        h.d.inEvents.addNoteOn(static_cast<int16>(kNote), 0.8f);
        h.run(kBlock, &params);
        for (int i = 0; i < 100 && h.ons[kNote] == 0; ++i) h.run(kBlock);
        REQUIRE(h.ons[kNote] == 1);
        REQUIRE(h.offs[kNote] == 0);

        h.d.inEvents.addNoteOff(static_cast<int16>(kNote));
        h.host.capacity = 0;
        for (int i = 0; i < 100 && h.host.refusedOffs == 0; ++i) h.run(kBlock);
        REQUIRE(h.host.refusedOffs == 1);
        REQUIRE(h.host.refusedOns == 0);

        h.host.capacity = 2048;
        h.run(kBlock);
        REQUIRE(h.lastBlock.size() == 1);
        CHECK(h.lastBlock.front().type == Event::kNoteOffEvent);
        CHECK(h.lastBlock.front().noteOff.pitch == static_cast<int16>(kNote));
        CHECK(h.lastBlock.front().sampleOffset == 0);

        // Once, and no second time.
        for (int i = 0; i < 100; ++i) h.run(kBlock);
        CHECK(h.ons[kNote] == 1);
        CHECK(h.offs[kNote] == 1);
    }

    SECTION("a dense pattern in the room of the AUv2 wrapper")
    {
        constexpr int32 kBlock = 4096;
        BoundedHost h;
        h.host.capacity = 128;
        Krate::Test::ParameterChanges params;
        buildOverflowSetup(params);                       // Live, Chord, 1/64
        params.add(kArpRatchetLaneLengthId, 0.0);         // 1 step
        params.add(kArpRatchetLaneStep0Id, 1.0);          // ratchet 4
        params.add(kArpPitchLaneLengthId, 7.0 / 31.0);    // 8 steps: -12, -9, ... +9
        for (int step = 0; step < 8; ++step)
            params.add(static_cast<ParamID>(kArpPitchLaneStep0Id + step), (24.0 - 12.0 + 3.0 * step) / 48.0);
        params.add(kArpMidiDelayLaneLengthId, 0.0);       // 1 step
        params.add(kArpMidiDelayActiveStep0Id, 1.0);
        params.add(kArpMidiDelayTimeModeStep0Id, 1.0);    // synced
        params.add(kArpMidiDelayTimeStep0Id, 7.0 / 29.0); // 1/16
        params.add(kArpMidiDelayFeedbackStep0Id, 4.0 / 16.0);
        params.add(kArpMidiDelayVelDecayStep0Id, 0.0);
        params.add(kArpMidiDelayPitchShiftStep0Id, (24.0 + 7.0) / 48.0);

        constexpr std::array<int16, 8> kKeys{48, 52, 55, 59, 62, 65, 69, 72};
        for (const int16 key : kKeys) h.d.inEvents.addNoteOn(key, 0.8f);
        h.run(kBlock, &params);
        const auto blocksOf = [](double seconds) { return static_cast<int>(seconds * kSampleRate / kBlock); };
        for (int i = 0; i < blocksOf(8.0); ++i) h.run(kBlock);
        for (const int16 key : kKeys) h.d.inEvents.addNoteOff(key);
        for (int i = 0; i < blocksOf(20.0); ++i) h.run(kBlock);

        INFO("refused: " << h.host.refusedOns << " NoteOns, " << h.host.refusedOffs << " NoteOffs");
        REQUIRE(h.host.refusedOns > 0);
        REQUIRE(h.host.refusedOffs > 0);

        std::vector<int> stillOn;
        for (int p = 0; p < 128; ++p) {
            if (h.sounding[static_cast<size_t>(p)]) stillOn.push_back(p);
        }
        CAPTURE(stillOn);
        CHECK(stillOn.empty());
    }
}

}} // namespace KRATE_UNITY_ID
