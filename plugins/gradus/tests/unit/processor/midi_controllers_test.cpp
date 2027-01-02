// ==============================================================================
// MIDI controllers: the panic, the sustain pedal, and what passes through (Gradus audit GRA-F302, F303, F304)
// ==============================================================================
// Hosts send MIDI controllers only to a parameter that the controller names through IMidiMapping. Gradus named none, so
// a panic reached neither a latched arp nor the waiting echoes: the next step played again. Ruling (2027-01-01): CC 120
// and CC 123 clear the held and latched notes and the echoes; a Sequencer pattern goes on with the transport. CC 64 keeps
// released keys in a Live arp, and pitch bend, mod wheel and channel pressure go on to the instrument behind Gradus.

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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "block_rate_probe.h"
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

/// One event for the instrument behind Gradus: a note, or a controller.
struct Sent {
    int64_t sample = 0;
    int channel = 0;
    int controller = -1;  ///< -1: a note
    int pitch = -1;
    int value = 0;  ///< of a controller (pitch bend: 14 bits); of a note its velocity, 0 for a NoteOff
    bool operator==(const Sent&) const = default;
};

std::string listed(const std::vector<Sent>& events)
{
    constexpr size_t kShown = 60;
    std::ostringstream s;
    for (size_t i = 0; i < std::min(events.size(), kShown); ++i) {
        const Sent& e = events[i];
        if (e.controller >= 0)
            s << "cc" << e.controller << "=" << e.value;
        else
            s << (e.value > 0 ? "on" : "off") << e.pitch;
        s << "@" << e.sample << " ";
    }
    if (events.size() > kShown) s << "... (" << events.size() << ")";
    return s.str();
}

/// A host's event list with a limited room: once it holds `capacity` events it refuses the next one.
class BoundedEventList final : public Krate::Test::EventList {
public:
    static constexpr int kUnlimited = std::numeric_limits<int>::max();
    int capacity = kUnlimited;
    tresult PLUGIN_API addEvent(Event& e) override
    {
        return getEventCount() < capacity ? Krate::Test::EventList::addEvent(e) : kResultFalse;
    }
};

/// Parameter changes with several points in one block
using Changes = Krate::TestSupport::BlockRateProbeDetail::Changes;
void addPoint(Changes& changes, ParamID id, int32 offset, double value)
{
    int32 index = 0;
    changes.addParameterData(id, index)->addPoint(offset, value, index);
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
    BoundedEventList outEvents;
    ProcessContext ctx{};
    ProcessData data{};
    int64_t clock = 0;
    std::array<int, 128> sounding{};  ///< NoteOns without their NoteOff
    std::vector<Start> starts;        ///< every NoteOn since the last clear
    std::vector<Sent> sent;           ///< every event since the last clear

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

    void block(IParameterChanges* params = nullptr, int32 samples = kBlockSize)
    {
        Krate::Test::ParameterChanges none;
        data.inputParameterChanges = params != nullptr ? params : &none;
        data.numSamples = samples;
        outEvents.clear();
        REQUIRE(proc->process(data) == kResultOk);
        inEvents.clear();
        for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultTrue) continue;
            if (e.type == Event::kNoteOnEvent) {
                ++sounding.at(static_cast<size_t>(e.noteOn.pitch));
                starts.push_back({clock + e.sampleOffset, e.noteOn.pitch});
                sent.push_back({.sample = clock + e.sampleOffset, .channel = e.noteOn.channel, .pitch = e.noteOn.pitch,
                                .value = static_cast<int>(std::lround(e.noteOn.velocity * 127.0f))});
            } else if (e.type == Event::kNoteOffEvent) {
                int& count = sounding.at(static_cast<size_t>(e.noteOff.pitch));
                count = std::max(count - 1, 0);
                sent.push_back({.sample = clock + e.sampleOffset, .channel = e.noteOff.channel, .pitch = e.noteOff.pitch});
            } else if (e.type == Event::kLegacyMIDICCOutEvent) {
                const LegacyMIDICCOutEvent& cc = e.midiCCOut;
                const int value = cc.controlNumber == kPitchBend ? cc.value | (cc.value2 << 7) : cc.value;
                sent.push_back({.sample = clock + e.sampleOffset, .channel = cc.channel, .controller = cc.controlNumber,
                                .value = value});
            }
        }
        clock += samples;
        if ((ctx.state & ProcessContext::kPlaying) != 0) ctx.projectTimeMusic += samples / kSampleRate * 2.0;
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

    [[nodiscard]] bool plays(int pitch) const
    {
        return std::ranges::any_of(starts, [pitch](const Start& s) { return s.pitch == pitch; });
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

namespace {

/// What a player does, at absolute samples: the controllers and the keys.
struct Move {
    int64_t sample;
    CtrlNumber cc;
    double value;
};
struct Key {
    int64_t sample;
    int16 pitch;
    bool down;
};
struct Performance {
    std::vector<Key> keys = {};
    std::vector<Move> moves = {};
    int64_t length = 0;
    bool audition = false;
};

/// Everything the instrument behind Gradus gets, and the audition's left channel.
struct Heard {
    std::vector<Sent> notes;
    std::vector<Sent> controllers;
    bool inTimeOrder = true;
    std::vector<float> audio;
};

/// Plays it in host blocks of `blockSize` samples. A host drops the moves of a controller that has no parameter.
Heard play(const Performance& what, int32 blockSize)
{
    Rig rig;
    Heard heard;
    for (int64_t start = 0; start < what.length; start += blockSize) {
        const auto samples = static_cast<int32>(std::min<int64_t>(blockSize, what.length - start));
        const auto now = [start, samples](int64_t sample) { return sample >= start && sample < start + samples; };
        Changes changes;
        if (start == 0 && what.audition) addPoint(changes, kAuditionEnabledId, 0, 1.0);
        for (const Move& move : what.moves) {
            if (!now(move.sample)) continue;
            if (const auto id = rig.parameterOf(move.cc))
                addPoint(changes, *id, static_cast<int32>(move.sample - start), move.value);
        }
        for (const Key& key : what.keys) {
            if (!now(key.sample)) continue;
            const auto offset = static_cast<int32>(key.sample - start);
            if (key.down)
                rig.inEvents.addNoteOn(key.pitch, 100.0f / 127.0f, offset);
            else
                rig.inEvents.addNoteOff(key.pitch, offset);
        }
        rig.block(&changes, samples);
        heard.audio.insert(heard.audio.end(), rig.left.begin(), rig.left.begin() + samples);
    }
    heard.inTimeOrder = std::ranges::is_sorted(rig.sent, {}, &Sent::sample);
    for (const Sent& each : rig.sent) (each.controller < 0 ? heard.notes : heard.controllers).push_back(each);
    return heard;
}

double largestDifference(const std::vector<float>& a, const std::vector<float>& b)
{
    REQUIRE(a.size() == b.size());
    double largest = 0.0;
    for (size_t i = 0; i < a.size(); ++i) largest = std::max(largest, std::abs(static_cast<double>(a[i]) - b[i]));
    return largest;
}

/// The Sequencer pattern of the tests: 1/8, 8 steps with the pitches 60..67.
void addPattern(Krate::Test::ParameterChanges& pattern)
{
    pattern.add(kArpSequencerNoteLaneLengthId, 7.0 / 31.0);
    for (int i = 0; i < 8; ++i) {
        pattern.add(static_cast<ParamID>(kArpSequencerNoteLaneStep0Id + i), (60 + i) / 127.0);
        pattern.add(static_cast<ParamID>(kArpSequencerNoteLaneRestStep0Id + i), 0.0);
    }
}

}  // namespace

// Gradus audit GRA-F303, ruling (2027-01-01): in Live the sustain pedal (CC 64) keeps released keys in the arp until it
// goes up. In Sequencer mode it holds nothing.
TEST_CASE("Gradus: the sustain pedal holds the arp until it is released", "[gradus][processor][midi]")
{
    constexpr double kDown = 1.0;
    constexpr double kUp = 0.0;

    SECTION("every key up, the pedal down")
    {
        const auto [down, up] = GENERATE(std::pair{1.0, 0.0}, std::pair{64.0 / 127.0, 63.0 / 127.0});
        INFO("pedal " << down << " and " << up);
        Rig rig;
        rig.block();
        const auto stateBefore = rig.state();
        rig.blockWithController(kCtrlSustainOnOff, down);
        rig.press(60);
        rig.block();
        rig.release(60);
        rig.block();
        rig.starts.clear();
        rig.seconds(2);
        {
            INFO("in the 2 s after the key went up: " << listed(rig.starts));
            CHECK(rig.starts.size() >= 7);  // 1/8 at 120 BPM: 8
        }
        rig.blockWithController(kCtrlSustainOnOff, kDown);  // a pedal that sends its way down in steps
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.size() >= 3);
        CHECK(rig.state() == stateBefore);  // nothing of it is saved

        rig.starts.clear();
        rig.blockWithController(kCtrlSustainOnOff, up);
        rig.seconds(2);
        INFO("after the pedal went up: " << listed(rig.starts));
        CHECK(rig.starts.empty());
        CHECK(rig.soundingNotes() == 0);
    }

    SECTION("the pedal going up is the release of the keys it held, at its own sample")
    {
        const Performance pedal{.keys = {{1000, 60, true}, {1500, 64, true}, {9000, 60, false}, {20000, 64, false}},
                          .moves = {{500, kCtrlSustainOnOff, kDown}, {100123, kCtrlSustainOnOff, kUp}},
                          .length = 150000};
        const Performance keys{.keys = {{1000, 60, true}, {1500, 64, true}, {100123, 60, false}, {100123, 64, false}},
                               .length = 150000};
        const Heard expected = play(keys, 480);
        REQUIRE(expected.notes.size() > 12);
        for (const int32 blockSize : {480, 333, 37}) {
            const Heard heard = play(pedal, blockSize);
            INFO("blocks of " << blockSize << "\nwith the pedal: " << listed(heard.notes)
                              << "\nwith the keys:  " << listed(expected.notes));
            CHECK(heard.notes == expected.notes);
        }
    }

    SECTION("a key that is still down when the pedal goes up plays on")
    {
        Rig rig;
        rig.blockWithController(kCtrlSustainOnOff, kDown);
        rig.press(60);
        rig.press(64);
        rig.block();
        rig.release(64);
        rig.block();
        rig.starts.clear();
        rig.seconds(1);
        {
            INFO("60 down, 64 on the pedal: " << listed(rig.starts));
            CHECK(rig.plays(60));
            CHECK(rig.plays(64));
        }
        rig.blockWithController(kCtrlSustainOnOff, kUp);
        rig.starts.clear();
        rig.seconds(1);
        {
            INFO("the pedal up: " << listed(rig.starts));
            CHECK(rig.plays(60));
            CHECK_FALSE(rig.plays(64));
        }
        rig.release(60);
        rig.block();
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.empty());
        CHECK(rig.soundingNotes() == 0);
    }

    SECTION("a key pressed again under the pedal")
    {
        const bool staysDown = GENERATE(false, true);
        INFO((staysDown ? "its last press stays down" : "every press is released"));
        Rig rig;
        rig.blockWithController(kCtrlSustainOnOff, kDown);
        for (int i = 0; i < 3; ++i) {
            rig.press(60);
            rig.block();
            if (staysDown && i == 2) break;
            rig.release(60);
            rig.block();
        }
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.size() >= 3);
        rig.blockWithController(kCtrlSustainOnOff, kUp);
        rig.starts.clear();
        rig.seconds(1);
        {
            INFO("the pedal up: " << listed(rig.starts));
            CHECK(rig.starts.empty() != staysDown);
        }
        if (staysDown) rig.release(60);
        rig.block();
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.empty());
        CHECK(rig.soundingNotes() == 0);
    }

    SECTION("All Sound Off and All Notes Off end a note that only the pedal holds")
    {
        const CtrlNumber cc = GENERATE(kCtrlAllSoundsOff, kCtrlAllNotesOff);
        INFO("CC " << cc);
        Rig rig;
        rig.blockWithController(kCtrlSustainOnOff, kDown);
        rig.press(60);
        rig.block();
        rig.release(60);
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.size() >= 3);
        for (int b = 0; b < kBlocksPerSecond && rig.soundingNotes() == 0; ++b) rig.block();
        rig.blockWithController(cc, 0.0);
        CHECK(rig.soundingNotes() == 0);
        rig.starts.clear();
        rig.seconds(2);
        {
            INFO("started in the 2 s after it: " << listed(rig.starts));
            CHECK(rig.starts.empty());
        }

        // The releases it held are gone with the notes: a key pressed since outlasts the pedal.
        rig.press(60);
        rig.block();
        rig.blockWithController(kCtrlSustainOnOff, kUp);
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.size() >= 3);
        rig.release(60);
        rig.block();
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.empty());
        CHECK(rig.soundingNotes() == 0);
    }

    // As without the pedal (GRA-F302): a key that was down at the panic no longer counts, and neither does its release.
    SECTION("a late release under the pedal lets go of no key pressed since")
    {
        Rig rig;
        rig.press(60);
        rig.block();
        rig.blockWithController(kCtrlAllNotesOff, 0.0);
        rig.blockWithController(kCtrlSustainOnOff, kDown);
        rig.release(60);  // late
        rig.block();
        rig.press(60);
        rig.block();
        rig.blockWithController(kCtrlSustainOnOff, kUp);
        rig.starts.clear();
        rig.seconds(1);
        {
            INFO("60 is down: " << listed(rig.starts));
            CHECK(rig.starts.size() >= 3);
        }
        rig.release(60);
        rig.block();
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.empty());
    }

    SECTION("a deactivation forgets what the pedal held")
    {
        Rig rig;
        rig.blockWithController(kCtrlSustainOnOff, kDown);
        rig.press(60);
        rig.block();
        rig.release(60);
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.size() >= 3);
        REQUIRE(rig.proc->setActive(static_cast<TBool>(false)) == kResultOk);
        REQUIRE(rig.proc->setActive(static_cast<TBool>(true)) == kResultOk);
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.empty());
        CHECK(rig.soundingNotes() == 0);
        rig.press(60);
        rig.block();
        rig.blockWithController(kCtrlSustainOnOff, kUp);
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.size() >= 3);
    }

    SECTION("with Latch on Hold the chord stays latched when the pedal goes up")
    {
        Rig rig;
        Krate::Test::ParameterChanges setting;
        setting.add(kArpLatchModeId, 0.5);
        rig.block(&setting);
        rig.blockWithController(kCtrlSustainOnOff, kDown);
        rig.press(60);
        rig.block();
        rig.release(60);
        rig.block();
        rig.press(64);  // the pedal still holds 60, so 64 joins it
        rig.block();
        rig.release(64);
        rig.block();
        rig.blockWithController(kCtrlSustainOnOff, kUp);
        rig.starts.clear();
        rig.seconds(1);
        {
            INFO("the pedal up: " << listed(rig.starts));
            CHECK(rig.plays(60));
            CHECK(rig.plays(64));
        }
        rig.press(67);  // a new chord
        rig.block();
        rig.starts.clear();
        rig.seconds(1);
        INFO("after the key 67: " << listed(rig.starts));
        CHECK(rig.plays(67));
        CHECK_FALSE(rig.plays(60));
        CHECK_FALSE(rig.plays(64));
    }

    SECTION("in Sequencer mode it holds no key")
    {
        Rig rig(true);
        Rig noPedal(true);
        for (Rig* each : {&rig, &noPedal}) {
            Krate::Test::ParameterChanges pattern;
            pattern.add(kArpSourceModeId, 1.0);
            addPattern(pattern);
            each->block(&pattern);
        }
        rig.blockWithController(kCtrlSustainOnOff, kDown);
        noPedal.block();
        for (Rig* each : {&rig, &noPedal}) {
            each->press(72);
            each->seconds(1);
            each->release(72);
            each->block();
            each->seconds(2);
        }
        REQUIRE(noPedal.starts.size() > 10);
        INFO("with the pedal: " << listed(rig.starts) << "\nwithout: " << listed(noPedal.starts));
        CHECK(rig.starts == noPedal.starts);
    }

    SECTION("held in Live, then Source goes to Sequencer and the host plays")
    {
        Rig rig;
        Rig noKey;
        for (Rig* each : {&rig, &noKey}) {
            Krate::Test::ParameterChanges pattern;
            addPattern(pattern);
            each->block(&pattern);
        }
        rig.blockWithController(kCtrlSustainOnOff, kDown);
        rig.press(67);
        rig.block();
        rig.release(67);
        rig.block();
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.size() >= 3);

        for (Rig* each : {&rig, &noKey}) {
            Krate::Test::ParameterChanges source;
            source.add(kArpSourceModeId, 1.0);
            each->block(&source);
            each->clock = 0;
            each->starts.clear();
            each->ctx.state |= ProcessContext::kPlaying;
            each->seconds(3);
        }
        REQUIRE(noKey.starts.size() > 10);
        {
            INFO("after Play, with the pedal down: " << listed(rig.starts) << "\nno key at all: " << listed(noKey.starts));
            CHECK(rig.starts == noKey.starts);
        }

        rig.blockWithController(kCtrlSustainOnOff, kUp);
        Krate::Test::ParameterChanges live;
        live.add(kArpSourceModeId, 0.0);
        rig.block(&live);
        rig.block();
        rig.starts.clear();
        rig.seconds(1);
        INFO("back in Live, no key and no pedal: " << listed(rig.starts));
        CHECK(rig.starts.empty());
        CHECK(rig.soundingNotes() == 0);
    }

    SECTION("the host finds a hidden parameter for it")
    {
        const Rig rig;
        int channels = 0;
        for (int16 channel = 0; channel < 16; ++channel) channels += rig.parameterOf(kCtrlSustainOnOff, channel) ? 1 : 0;
        CHECK(channels == 16);
        CHECK_FALSE(rig.parameterOf(kCtrlSustainOnOff, 0, 1).has_value());  // Gradus has one event input
        if (const auto id = rig.parameterOf(kCtrlSustainOnOff)) {
            auto* param = rig.controller->getParameterObject(*id);
            REQUIRE(param != nullptr);
            CHECK((param->getInfo().flags & ParameterInfo::kIsHidden) != 0);
            CHECK_FALSE((*id >= 3000 && *id <= 3811));
            CHECK_FALSE((*id >= 4000 && *id <= 4003));
            CHECK(id != rig.parameterOf(kCtrlAllNotesOff));
        }
    }
}

// Gradus audit GRA-F304, ruling (2027-01-01): pitch bend, mod wheel and channel pressure pass through on channel 1. They
// stopped at Gradus, so the instrument behind it could be neither bent nor swelled.
TEST_CASE("Gradus: pitch bend, mod wheel and channel pressure reach the instrument behind it",
          "[gradus][processor][midi]")
{
    constexpr std::array<CtrlNumber, 3> kPassed = {kPitchBend, kCtrlModWheel, kAfterTouch};
    const auto full = [](CtrlNumber cc) { return cc == kPitchBend ? 16383.0 : 127.0; };

    SECTION("with its value, on channel 1, also when no key is down")
    {
        const CtrlNumber cc = GENERATE(kPitchBend, kCtrlModWheel, kAfterTouch);
        INFO("controller " << cc);
        Rig rig;
        rig.block();
        const auto stateBefore = rig.state();
        // Pitch bend has 14 bits, 8192 is its centre.
        const std::vector<int> values =
            cc == kPitchBend ? std::vector{0, 8192, 16383, 3000, 1, 8192} : std::vector{127, 0, 1, 37, 64, 100, 0};
        for (const int value : values) {
            INFO("value " << value);
            rig.sent.clear();
            const int64_t at = rig.clock;
            rig.blockWithController(cc, value / full(cc));
            INFO("sent on: " << listed(rig.sent));
            CHECK(rig.sent == std::vector{Sent{.sample = at, .channel = 0, .controller = cc, .value = value}});
        }
        rig.sent.clear();
        rig.seconds(1);
        CHECK(rig.sent.empty());  // once, not again and again
        CHECK(rig.state() == stateBefore);  // nothing of it is saved

        // A host without an event output list
        rig.data.outputEvents = nullptr;
        rig.blockWithController(cc, 0.25);
        rig.data.outputEvents = &rig.outEvents;
    }

    SECTION("at their own samples, in time order with the notes, which they do not change")
    {
        const Performance notesOnly{.keys = {{1000, 60, true}, {1500, 64, true}, {60000, 60, false}, {70000, 64, false}},
                              .length = 80000,
                              .audition = true};
        Performance played = notesOnly;
        std::vector<Sent> expected;
        for (int i = 0; i < 600; ++i) {  // a sweep of each, every 130 samples
            for (size_t c = 0; c < kPassed.size(); ++c) {
                const CtrlNumber cc = kPassed.at(c);
                const int64_t at = 7 + 130 * i + 40 * static_cast<int64_t>(c);
                const int value = cc == kPitchBend ? (i * 27) % 16384 : (i * 3) % 128;
                if (cc == kPitchBend ? value == 8192 : i == 0) continue;  // where the controller rests anyway
                played.moves.push_back({.sample = at, .cc = cc, .value = value / full(cc)});
                expected.push_back({.sample = at, .channel = 0, .controller = cc, .value = value});
            }
        }
        const Heard plain = play(notesOnly, 480);
        REQUIRE(plain.notes.size() > 10);
        for (const int32 blockSize : {480, 37}) {
            INFO("blocks of " << blockSize);
            const Heard heard = play(played, blockSize);
            CHECK(heard.inTimeOrder);
            CHECK(heard.controllers.size() == expected.size());
            CHECK(heard.controllers == expected);
            CHECK(heard.notes == plain.notes);
            CHECK(largestDifference(heard.audio, plain.audio) < 1.0e-5);  // the audition does not react to them
        }
    }

    SECTION("a wheel that fills the host's event list does not hold up a NoteOff")
    {
        Rig rig;
        rig.press(60);
        rig.block();
        for (int b = 0; b < kBlocksPerSecond && rig.sounding[60] == 0; ++b) rig.block();
        REQUIRE(rig.sounding[60] == 1);

        rig.outEvents.capacity = 4;
        const auto wheel = rig.parameterOf(kCtrlModWheel);
        REQUIRE(wheel.has_value());
        int step = 0;
        const auto blockWithSweep = [&rig, &wheel, &step] {
            Changes sweep;
            for (int32 offset = 0; offset < 300; offset += 50) addPoint(sweep, *wheel, offset, (++step % 100) / 127.0);
            rig.block(&sweep);
        };
        rig.inEvents.addNoteOff(60, 400);  // its NoteOff comes after the list is full
        blockWithSweep();
        blockWithSweep();  // and goes ahead of everything in the next one
        CHECK(rig.soundingNotes() == 0);
        rig.outEvents.capacity = BoundedEventList::kUnlimited;
        rig.starts.clear();
        rig.seconds(1);
        CHECK(rig.starts.empty());
    }

    SECTION("the sustain pedal and the panic stay in Gradus")
    {
        Rig rig;
        for (const CtrlNumber cc : {kCtrlSustainOnOff, kCtrlAllSoundsOff, kCtrlAllNotesOff}) {
            rig.blockWithController(cc, 1.0);
            rig.blockWithController(cc, 0.0);
        }
        INFO("sent on: " << listed(rig.sent));
        CHECK(rig.sent.empty());
    }

    SECTION("the host finds a hidden parameter for each")
    {
        const Rig rig;
        std::vector<ParamID> ids;
        for (const CtrlNumber cc : kPassed) {
            INFO("controller " << cc);
            int channels = 0;
            for (int16 channel = 0; channel < 16; ++channel) channels += rig.parameterOf(cc, channel) ? 1 : 0;
            CHECK(channels == 16);
            CHECK_FALSE(rig.parameterOf(cc, 0, 1).has_value());  // Gradus has one event input
            const auto id = rig.parameterOf(cc);
            if (!id) continue;
            ids.push_back(*id);
            auto* param = rig.controller->getParameterObject(*id);
            REQUIRE(param != nullptr);
            CHECK((param->getInfo().flags & ParameterInfo::kIsHidden) != 0);
            CHECK_FALSE((*id >= 3000 && *id <= 3811));
            CHECK_FALSE((*id >= 4000 && *id <= 4003));
        }
        std::ranges::sort(ids);
        CHECK(std::ranges::adjacent_find(ids) == ids.end());
        CHECK(ids.size() == 3);
    }
}

// The last message of a wheel that goes back to rest must arrive, or the instrument stays bent.
TEST_CASE("Gradus: a pitch bend that the host's full event list refused goes out with the next block",
          "[gradus][processor][midi]")
{
    Rig rig;
    rig.outEvents.capacity = 0;
    rig.blockWithController(kPitchBend, 1.0);
    rig.blockWithController(kPitchBend, 0.5);  // the centre
    CHECK(rig.sent.empty());

    rig.outEvents.capacity = BoundedEventList::kUnlimited;
    const int64_t at = rig.clock;
    rig.seconds(1);
    INFO("sent on: " << listed(rig.sent));
    CHECK(rig.sent == std::vector{Sent{.sample = at, .channel = 0, .controller = kPitchBend, .value = 8192}});
}

}} // namespace KRATE_UNITY_ID
