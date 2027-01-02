// ==============================================================================
// All Sound Off and All Notes Off end the arp and its echoes (Gradus audit GRA-F302)
// ==============================================================================
// Hosts send MIDI controllers only to a parameter that the controller names through IMidiMapping. Gradus named none, so
// a panic reached neither a latched arp nor the waiting echoes: the next step played again. Ruling (2027-01-01): CC 120
// and CC 123 clear the held and latched notes and the echoes; a Sequencer pattern goes on with the transport.

#include "controller/controller.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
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
using namespace Gradus;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int32 kBlockSize = 480;  // 10 ms
constexpr int kBlocksPerSecond = 100;

struct Start {
    int64_t sample;
    int pitch;
    bool operator==(const Start&) const = default;
};

std::string listed(const std::vector<Start>& starts)
{
    std::ostringstream s;
    for (const Start& start : starts) s << start.pitch << "@" << start.sample << " ";
    return s.str();
}

/// Processor and controller as a host runs them, at 120 BPM.
struct Rig {
    std::unique_ptr<Processor> proc = std::make_unique<Processor>();
    IPtr<Controller> controller = Steinberg::owned(new Controller());
    std::vector<float> left = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> right = std::vector<float>(static_cast<size_t>(kBlockSize), 0.0f);
    std::array<float*, 2> channels{};
    AudioBusBuffers outputBus{};
    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    ProcessContext ctx{};
    ProcessData data{};
    int64_t clock = 0;
    std::array<int, 128> sounding{};  ///< NoteOns without their NoteOff
    std::vector<Start> starts;        ///< every NoteOn since the last clear

    explicit Rig(bool transportPlays = false)
    {
        REQUIRE(controller->initialize(nullptr) == kResultOk);
        REQUIRE(proc->initialize(nullptr) == kResultOk);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = kSampleRate;
        setup.maxSamplesPerBlock = kBlockSize;
        REQUIRE(proc->setupProcessing(setup) == kResultOk);
        REQUIRE(proc->setActive(static_cast<TBool>(true)) == kResultOk);

        channels = {left.data(), right.data()};
        outputBus.numChannels = 2;
        outputBus.channelBuffers32 = channels.data();
        ctx.state = ProcessContext::kTempoValid | ProcessContext::kProjectTimeMusicValid;
        if (transportPlays) ctx.state |= ProcessContext::kPlaying;
        ctx.tempo = 120.0;
        ctx.sampleRate = kSampleRate;
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlockSize;
        data.numOutputs = 1;
        data.outputs = &outputBus;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;
    }
    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    Rig(Rig&&) = delete;
    Rig& operator=(Rig&&) = delete;
    ~Rig()
    {
        proc->setActive(static_cast<TBool>(false));
        proc->terminate();
        controller->terminate();
    }

    void press(int16 pitch) { inEvents.addNoteOn(pitch, 100.0f / 127.0f); }
    void release(int16 pitch) { inEvents.addNoteOff(pitch); }

    void block(Krate::Test::ParameterChanges* params = nullptr)
    {
        Krate::Test::ParameterChanges none;
        data.inputParameterChanges = params != nullptr ? params : &none;
        outEvents.clear();
        REQUIRE(proc->process(data) == kResultOk);
        inEvents.clear();
        for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultTrue) continue;
            if (e.type == Event::kNoteOnEvent) {
                ++sounding.at(static_cast<size_t>(e.noteOn.pitch));
                starts.push_back({clock + e.sampleOffset, e.noteOn.pitch});
            } else if (e.type == Event::kNoteOffEvent) {
                int& count = sounding.at(static_cast<size_t>(e.noteOff.pitch));
                count = std::max(count - 1, 0);
            }
        }
        clock += kBlockSize;
        if ((ctx.state & ProcessContext::kPlaying) != 0) ctx.projectTimeMusic += kBlockSize / kSampleRate * 2.0;
    }
    void seconds(int n)
    {
        for (int b = 0; b < n * kBlocksPerSecond; ++b) block();
    }

    [[nodiscard]] int soundingNotes() const
    {
        int total = 0;
        for (const int count : sounding) total += count;
        return total;
    }

    /// The parameter a host sends this controller to, if the plugin names one.
    [[nodiscard]] std::optional<ParamID> parameterOf(CtrlNumber cc, int16 channel = 0, int32 bus = 0) const
    {
        void* found = nullptr;
        if (controller->queryInterface(IMidiMapping::iid, &found) != kResultOk || found == nullptr) return {};
        const IPtr<IMidiMapping> mapping = owned(static_cast<IMidiMapping*>(found));
        ParamID id = kNoParamId;
        if (mapping->getMidiControllerAssignment(bus, channel, cc, id) != kResultOk) return {};
        return id;
    }

    /// One block at whose start the controller arrives. A host drops a controller that has no parameter.
    void blockWithController(CtrlNumber cc, double value)
    {
        Krate::Test::ParameterChanges params;
        if (const auto id = parameterOf(cc)) params.add(*id, value);
        block(&params);
    }

    [[nodiscard]] std::vector<char> state() const
    {
        MemoryStream stream;
        REQUIRE(proc->getState(&stream) == kResultOk);
        return {stream.getData(), stream.getData() + stream.getSize()};
    }
};

}  // namespace

TEST_CASE("Gradus: CC 123 ends a latched arp and its echoes", "[gradus][processor][midi]")
{
    SECTION("a latched arp with echoes")
    {
        // CC 123 carries 0, which is also what the parameter holds before.
        const auto [cc, value] =
            GENERATE(std::pair{kCtrlAllNotesOff, 0.0}, std::pair{kCtrlAllNotesOff, 1.0},
                     std::pair{kCtrlAllSoundsOff, 0.0});
        INFO("CC " << cc << ", value " << value);

        Rig rig;
        Krate::Test::ParameterChanges setting;
        setting.add(kArpLatchModeId, 0.5);                 // Hold
        setting.add(kArpMidiDelayLaneLengthId, 0.0);       // one delay step for all notes:
        setting.add(kArpMidiDelayActiveStep0Id, 1.0);
        setting.add(kArpMidiDelayFeedbackStep0Id, 0.25);   // 4 echoes,
        setting.add(kArpMidiDelayTimeModeStep0Id, 0.0);
        setting.add(kArpMidiDelayTimeStep0Id, 0.0955);     // 200 ms apart,
        setting.add(kArpMidiDelayPitchShiftStep0Id, 0.75); // each an octave higher
        rig.press(60);
        rig.block(&setting);
        rig.release(60);
        rig.seconds(1);
        for (int b = 0; b < kBlocksPerSecond && (rig.sounding[60] == 0 || rig.sounding[72] == 0); ++b) rig.block();
        REQUIRE(rig.sounding[60] > 0);  // the arp plays on without a key,
        REQUIRE(rig.sounding[72] > 0);  // and an echo sounds

        const auto stateBefore = rig.state();
        rig.starts.clear();
        rig.blockWithController(cc, value);
        CHECK(rig.soundingNotes() == 0);  // every NoteOff in the block of the controller
        rig.seconds(5);
        {
            INFO("started in the 5 s after it: " << rig.starts.size() << " notes: " << listed(rig.starts));
            CHECK(rig.starts.empty());
        }
        CHECK(rig.state() == stateBefore);  // nothing of it is saved

        // The next key plays alone, and is latched as the first one was.
        rig.starts.clear();
        rig.press(65);
        rig.block();
        rig.release(65);
        rig.seconds(1);
        {
            INFO("after the key 65: " << listed(rig.starts));
            CHECK(rig.starts.size() > 4);
            CHECK(std::ranges::all_of(rig.starts, [](const Start& s) { return s.pitch % 12 == 65 % 12; }));
        }

        // The same controller with the same value ends this one too.
        rig.blockWithController(cc, value);
        rig.starts.clear();
        rig.seconds(2);
        INFO("started in the 2 s after the second one: " << listed(rig.starts));
        CHECK(rig.starts.empty());
        CHECK(rig.soundingNotes() == 0);
    }

    SECTION("held keys whose NoteOffs never come")
    {
        Rig rig;
        rig.press(60);
        rig.press(64);
        rig.seconds(1);
        REQUIRE(rig.starts.size() > 2);
        rig.blockWithController(kCtrlAllNotesOff, 0.0);
        CHECK(rig.soundingNotes() == 0);
        rig.starts.clear();
        rig.seconds(2);
        {
            INFO("started in the 2 s after it: " << listed(rig.starts));
            CHECK(rig.starts.empty());
        }

        rig.release(60);  // late, and without effect
        rig.press(67);
        rig.starts.clear();
        rig.seconds(1);
        {
            INFO("after the key 67: " << listed(rig.starts));
            CHECK_FALSE(rig.starts.empty());
            CHECK(std::ranges::all_of(rig.starts, [](const Start& s) { return s.pitch == 67; }));
        }
        rig.release(67);
        rig.block();
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.empty());
        CHECK(rig.soundingNotes() == 0);
    }

    SECTION("a Sequencer pattern goes on with the transport")
    {
        Krate::Test::ParameterChanges pattern;  // 1/8, 8 steps with the pitches 60..67
        pattern.add(kArpSourceModeId, 1.0);
        pattern.add(kArpSequencerNoteLaneLengthId, 7.0 / 31.0);
        for (int i = 0; i < 8; ++i) {
            pattern.add(static_cast<ParamID>(kArpSequencerNoteLaneStep0Id + i), (60 + i) / 127.0);
            pattern.add(static_cast<ParamID>(kArpSequencerNoteLaneRestStep0Id + i), 0.0);
        }
        Rig rig(true);
        Rig untouched(true);
        for (Rig* each : {&rig, &untouched}) {
            each->block(&pattern);
            each->seconds(1);
            for (int b = 0; b < kBlocksPerSecond && each->soundingNotes() == 0; ++b) each->block();
            REQUIRE(each->soundingNotes() == 1);
            each->starts.clear();
        }
        rig.blockWithController(kCtrlAllNotesOff, 0.0);
        untouched.block();
        CHECK(rig.soundingNotes() == 0);
        rig.seconds(3);
        untouched.seconds(3);
        REQUIRE(untouched.starts.size() > 10);
        INFO("with the controller: " << listed(rig.starts) << "\nwithout: " << listed(untouched.starts));
        CHECK(rig.starts == untouched.starts);
    }

    SECTION("the host finds a hidden parameter for both controllers")
    {
        const Rig rig;
        for (const CtrlNumber cc : {kCtrlAllSoundsOff, kCtrlAllNotesOff}) {
            INFO("CC " << cc);
            int channels = 0;
            for (int16 channel = 0; channel < 16; ++channel) channels += rig.parameterOf(cc, channel) ? 1 : 0;
            CHECK(channels == 16);
            CHECK_FALSE(rig.parameterOf(cc, 0, 1).has_value());  // Gradus has one event input
            const auto id = rig.parameterOf(cc);
            if (!id) continue;
            auto* param = rig.controller->getParameterObject(*id);
            REQUIRE(param != nullptr);
            CHECK((param->getInfo().flags & ParameterInfo::kIsHidden) != 0);
            CHECK_FALSE((*id >= 3000 && *id <= 3811));
            CHECK_FALSE((*id >= 4000 && *id <= 4003));
        }
    }
}

// The NoteOff of a key that was down at the panic comes after it. That key no longer counts, so its release must not
// count either (GRA-F302).
TEST_CASE("Gradus: a key released after CC 123 does not let go of the keys pressed since", "[gradus][processor][midi]")
{
    Rig rig;
    Krate::Test::ParameterChanges setting;
    setting.add(kArpLatchModeId, 0.5);  // Hold
    rig.press(60);
    rig.block(&setting);
    rig.blockWithController(kCtrlAllNotesOff, 0.0);
    rig.press(64);
    rig.block();
    rig.release(60);  // late
    rig.block();
    rig.press(67);  // 64 is still down, so 67 joins it
    rig.block();
    rig.starts.clear();
    rig.seconds(2);
    const auto plays = [&rig](int pitch) {
        return std::ranges::any_of(rig.starts, [pitch](const Start& s) { return s.pitch == pitch; });
    };
    {
        INFO("with 64 and 67 down: " << listed(rig.starts));
        CHECK(plays(64));
        CHECK(plays(67));
        CHECK_FALSE(plays(60));
    }

    // With both keys up the chord is latched, and the next key replaces it.
    rig.release(64);
    rig.release(67);
    rig.block();
    rig.press(72);
    rig.block();
    rig.starts.clear();
    rig.seconds(1);
    INFO("after the key 72: " << listed(rig.starts));
    CHECK(plays(72));
    CHECK_FALSE(plays(64));
    CHECK_FALSE(plays(67));
}

}} // namespace KRATE_UNITY_ID
