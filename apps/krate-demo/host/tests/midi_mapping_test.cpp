// Krate Demo host tests: the MIDI mapping and its snapshot (specs/krate-demo-phase25 SC-002, SC-003; FR-001 to FR-004,
// FR-008, FR-011, FR-055, DS5; plan §3.1, §3.2, §7.1). The mapping is read as plugin.listParameters' `midi` member
// reports it: the fixture (from the build tree, by explicit path) and DS15's test double with a scripted IMidiMapping
// and getUnitByBus. The conversion functions are compared with the SDK's own (midiconvert.h).

#include "host_test_support.h"

#include "midi_mapping.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "public.sdk/source/vst/utility/midiconvert.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoHost::ControllerKind;
using Krate::DemoHost::HostApp;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::TestDoubleAssignment;
using Krate::DemoHost::Test::TestDoubleHandle;
using Krate::DemoHost::Test::TestDoubleMidiCall;
using Krate::DemoHost::Test::TestDoubleOptions;
using Krate::DemoHost::Test::TestDoubleParam;
using Krate::DemoHost::Test::TestDoubleUnit;
using nlohmann::json;
using Steinberg::Vst::ParameterInfo;
using Steinberg::Vst::ParamID;

namespace sync = Krate::DemoHost::sync;

constexpr auto kGuard = std::chrono::seconds{30}; // a safety guard against a hang, never a time bar
constexpr int kSampleRate = 48000;
constexpr int kBlockSize = 256;
constexpr int kModWheel = 1;    // CC 1
constexpr int kNumberA = 127;   // normalized 1.0 and 0.0: exact (DS5)
constexpr int kNumberB = 0;

// The double's parameters (defaultTestDoubleParams) and the program parameters the cases add.
constexpr ParamID kContinuous = 10;
constexpr ParamID kNotAutomatable = 11;
constexpr ParamID kReadOnly = 12;
constexpr ParamID kUnknown = 999; // in no list
constexpr ParamID kProgramA = 20;
constexpr ParamID kProgramB = 21;

// ------------------------------------------------------------------------------
// Small helpers
// ------------------------------------------------------------------------------

bool waitUntil(const std::function<bool()>& predicate)
{
    const auto deadline = std::chrono::steady_clock::now() + kGuard;
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    return predicate();
}

// Runs `fn` on the host's UI thread and waits for it; false when it did not run inside the guard.
bool runOnUi(HostApp& app, std::function<void()> fn)
{
    auto done = std::make_shared<std::atomic<bool>>(false);
    HostTestAccess::postToUi(app, [fn = std::move(fn), done] {
        fn();
        done->store(true, std::memory_order_release);
    });
    return waitUntil([&done] { return done->load(std::memory_order_acquire); });
}

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

// A transport sample: an integer, or a decimal string of one (common.schema.json sampleCount).
std::int64_t asSample(const json& value)
{
    if (value.is_string())
        return std::stoll(value.get<std::string>());
    return value.get<std::int64_t>();
}

json midiOf(HostSessionFixture& fx)
{
    const json listed = fx.call("plugin.listParameters");
    REQUIRE(listed.contains("midi"));
    return listed.at("midi");
}

json noMidi()
{
    return {{"controllers", json::array()}, {"programs", json::array()}};
}

TestDoubleAssignment assignment(int channel, int controller, ParamID id)
{
    return {.channel = static_cast<std::int16_t>(channel),
            .controller = static_cast<std::int16_t>(controller),
            .id = id};
}

TestDoubleParam programParam(ParamID id, std::int32_t stepCount, Steinberg::Vst::UnitID unitId,
                             std::int32_t flags = ParameterInfo::kIsProgramChange)
{
    return {.id = id,
            .title = u"Program",
            .stepCount = stepCount,
            .defaultValue = 0.0,
            .flags = flags,
            .unitId = unitId};
}

json programEntry(int channel, ParamID id, int count)
{
    return {{"channel", channel}, {"id", id}, {"count", count}};
}

json controllerEntry(int channel, std::string_view kind, ParamID id, int defaultNumber)
{
    return {{"kind", kind}, {"channel", channel}, {"id", id}, {"default", defaultNumber}};
}

json controlChangeEntry(int channel, int controller, ParamID id, int defaultNumber)
{
    json entry = controllerEntry(channel, "controlChange", id, defaultNumber);
    entry["controller"] = controller;
    return entry;
}

// The `midi_mapping` log lines as "<id> <reason>" -> how often.
std::map<std::string, int> droppedLines(const HostSessionFixture& fx)
{
    std::map<std::string, int> counts;
    for (const std::string& line : fx.hostLogEvents("midi_mapping")) {
        const json fields = json::parse(line).at("fields");
        ++counts[std::to_string(fields.at("id").get<ParamID>()) + " " + fields.at("reason").get<std::string>()];
    }
    return counts;
}

std::size_t callsNamed(const std::vector<TestDoubleMidiCall>& calls, std::string_view name)
{
    return static_cast<std::size_t>(
        std::ranges::count_if(calls, [name](const TestDoubleMidiCall& call) { return call.name == name; }));
}

// Plan §3.15's table, written out: channels 0 to 14, controllers 1, 7, 64, 128, 129; channel 15 maps nothing.
json fixtureMidi()
{
    json expected = noMidi();
    for (int channel = 0; channel < 15; ++channel) {
        json& controllers = expected["controllers"];
        controllers.push_back(controlChangeEntry(channel, 1, 3, 0));
        controllers.push_back(controlChangeEntry(channel, 7, 0, 127));
        controllers.push_back(controlChangeEntry(channel, 64, 4, 0));
        controllers.push_back(controllerEntry(channel, "channelPressure", 5, 0));
        controllers.push_back(controllerEntry(channel, "pitchBend", 2, 8192));
        expected["programs"].push_back(programEntry(channel, 6, 8));
    }
    return expected;
}

} // namespace

// SC-002 (FR-001 to FR-003, FR-011, FR-055).
TEST_CASE("KrateDemoHost_ReadsMidiMapping", "[krate-demo][host][midi]")
{
    HostSessionFixture fx("KrateDemoHost_ReadsMidiMapping");

    SECTION("the fixture reports its table, and a recreated instance reports it anew")
    {
        fx.loadFixture();
        CHECK(midiOf(fx) == fixtureMidi());
        CHECK(droppedLines(fx).empty());

        fx.call("state.reset");
        CHECK(midiOf(fx) == fixtureMidi());
    }

    SECTION("a double without a mapping and without units has two empty lists")
    {
        const TestDoubleHandle& handle = fx.loadDouble(TestDoubleOptions{});
        CHECK(midiOf(fx) == noMidi());
        CHECK(handle.midiCalls().empty());
        CHECK(droppedLines(fx).empty());
    }

    SECTION("one program parameter and no unit on any channel: it serves all 16 channels")
    {
        TestDoubleOptions options;
        options.params.push_back(programParam(kProgramA, 7, 1));
        options.unitByBus = std::vector<TestDoubleUnit>{};
        fx.loadDouble(options);

        json expected = noMidi();
        for (int channel = 0; channel < 16; ++channel)
            expected["programs"].push_back(programEntry(channel, kProgramA, 8));
        CHECK(midiOf(fx) == expected);
    }

    SECTION("two program parameters and no unit on any channel: no programs")
    {
        TestDoubleOptions options;
        options.params.push_back(programParam(kProgramA, 7, 1));
        options.params.push_back(programParam(kProgramB, 3, 2));
        options.unitByBus = std::vector<TestDoubleUnit>{};
        fx.loadDouble(options);
        CHECK(midiOf(fx) == noMidi());
    }

    SECTION("an unknown and a read-only parameter are left out, each logged once")
    {
        TestDoubleOptions options;
        options.midiMapping = std::vector<TestDoubleAssignment>{
            assignment(0, 1, kContinuous), assignment(0, 2, kUnknown),  assignment(1, 2, kUnknown),
            assignment(9, 74, kUnknown),   assignment(0, 3, kReadOnly), assignment(15, 3, kReadOnly),
        };
        fx.loadDouble(options);

        json expected = noMidi();
        expected["controllers"].push_back(controlChangeEntry(0, 1, kContinuous, 0));
        CHECK(midiOf(fx) == expected);
        CHECK(droppedLines(fx) == std::map<std::string, int>{{"12 read_only", 1}, {"999 not_in_dump", 1}});
    }

    SECTION("a double without an event input is asked nothing")
    {
        TestDoubleOptions options;
        options.eventInput = false;
        options.params.push_back(programParam(kProgramA, 7, 1));
        options.midiMapping =
            std::vector<TestDoubleAssignment>{assignment(0, 1, kContinuous), assignment(0, 2, kUnknown)};
        options.unitByBus = std::vector<TestDoubleUnit>{{.channel = 0, .unit = 1}};
        const TestDoubleHandle& handle = fx.loadDouble(options);

        CHECK(midiOf(fx) == noMidi());
        CHECK(handle.midiCalls().empty());
        CHECK(droppedLines(fx).empty());
    }

    // FR-002: a channel gets the program parameter of its own unit; a channel without a unit, or whose unit has no
    // usable program parameter, gets none, although another channel has one. Every call is made on the UI thread.
    SECTION("units per channel, and every call on the UI thread")
    {
        TestDoubleOptions options;
        options.params.push_back(programParam(30, 7, 1, ParameterInfo::kIsProgramChange | ParameterInfo::kIsReadOnly));
        options.params.push_back(programParam(31, 0, 1));
        options.params.push_back(programParam(kProgramA, 7, 1));
        options.params.push_back(programParam(32, 5, 1)); // a second one of unit 1: the first in dump order counts
        options.params.push_back(programParam(kProgramB, 3, 2));
        options.midiMapping = std::vector<TestDoubleAssignment>{
            assignment(3, Steinberg::Vst::kPitchBend, kContinuous),
            assignment(3, Steinberg::Vst::kAfterTouch, kNotAutomatable),
        };
        options.unitByBus = std::vector<TestDoubleUnit>{
            {.channel = 0, .unit = 1}, {.channel = 3, .unit = 2}, {.channel = 5, .unit = 9}};
        const TestDoubleHandle& handle = fx.loadDouble(options);

        json expected = noMidi();
        expected["controllers"].push_back(controllerEntry(3, "channelPressure", kNotAutomatable, 0));
        expected["controllers"].push_back(controllerEntry(3, "pitchBend", kContinuous, 0));
        expected["programs"].push_back(programEntry(0, kProgramA, 8));
        expected["programs"].push_back(programEntry(3, kProgramB, 4));
        CHECK(midiOf(fx) == expected);

        const std::vector<TestDoubleMidiCall> calls = handle.midiCalls();
        CHECK(callsNamed(calls, "getMidiControllerAssignment") >= 1u);
        CHECK(callsNamed(calls, "getUnitByBus") >= 1u);
        CHECK(std::ranges::all_of(calls,
                                  [](const TestDoubleMidiCall& call) { return call.role == sync::ThreadRole::Ui; }));
    }
}

// SC-003 (FR-004): uploads before the start and in a run, each on either side of a mapping change.
TEST_CASE("KrateDemoHost_MappingChangeRepublished", "[krate-demo][host][midi]")
{
    const bool inRun = GENERATE(false, true);
    CAPTURE(inRun);

    HostSessionFixture fx("KrateDemoHost_MappingChangeRepublished");
    TestDoubleOptions options;
    // Defaults away from both numbers sent, so a returned default could not be mistaken for an entry.
    options.params = {
        {.id = kContinuous, .title = u"Old", .stepCount = 0, .defaultValue = 0.5},
        {.id = kNotAutomatable, .title = u"New", .stepCount = 0, .defaultValue = 0.5},
    };
    options.midiMapping = std::vector<TestDoubleAssignment>{assignment(0, kModWheel, kContinuous)};
    TestDoubleHandle& handle = fx.loadDouble(options);
    fx.call("process.configure", {{"sampleRate", kSampleRate}, {"blockSize", kBlockSize}, {"pacing", "realtime"}});

    const auto start = [&fx] {
        fx.call("process.start", {{"wavPath", utf8(fx.path("run.wav"))}, {"startSample", 0}});
    };
    // 1 s ahead of a running loop: far beyond schedule_in_past, and the first entry is still waiting at the change.
    const auto upload = [&fx, inRun](std::int64_t stoppedSample, int number) {
        const std::int64_t base =
            inRun ? asSample(fx.call("process.stats").at("samples")) + kSampleRate : stoppedSample;
        const json entry = {{"sample", 0},
                            {"kind", "controlChange"},
                            {"channel", 0},
                            {"controller", kModWheel},
                            {"value", number}};
        const json reply = fx.call("schedule.upload", {{"baseSample", base}, {"entries", json::array({entry})}});
        REQUIRE(reply.at("accepted").get<int>() == 1);
    };

    if (inRun)
        start();
    upload(4800, kNumberA);

    REQUIRE(runOnUi(fx.app(), [&handle] {
        handle.setMidiMapping({assignment(0, kModWheel, kNotAutomatable)});
        handle.restart(Steinberg::Vst::kMidiCCAssignmentChanged);
    }));
    REQUIRE(waitUntil([&fx] { return !fx.notifications("plugin.restart").empty(); }));
    const std::vector<json> restarts = fx.notifications("plugin.restart");
    REQUIRE(restarts.size() == 1u);
    CHECK(restarts.front().at("named") == json::array({"kMidiCCAssignmentChanged"}));
    CHECK(restarts.front().at("unhandled") == json::array());

    upload(9600, kNumberB);
    if (!inRun)
        start();

    const auto pointsOf = [&handle](ParamID id) {
        std::vector<double> values;
        for (const TestDoubleHandle::ReceivedPoint& point : handle.points())
            if (point.id == id)
                values.push_back(point.value);
        return values;
    };
    REQUIRE(waitUntil([&pointsOf] { return !pointsOf(kContinuous).empty() && !pointsOf(kNotAutomatable).empty(); }));
    CHECK(pointsOf(kContinuous) == std::vector<double>{1.0});     // uploaded before: the old parameter
    CHECK(pointsOf(kNotAutomatable) == std::vector<double>{0.0}); // uploaded after: the new one
    fx.call("process.stop");

    json expected = noMidi();
    expected["controllers"].push_back(controlChangeEntry(0, kModWheel, kNotAutomatable, 64));
    CHECK(midiOf(fx) == expected);
}

// DS5, plan §3.1: exact for the default number, 0 and the largest number, the SDK's function for every other.
TEST_CASE("KrateDemoHost_ConvertsMidiNumbers", "[krate-demo][host][midi]")
{
    using Krate::DemoHost::defaultNumberOf;
    using Krate::DemoHost::maxNumberOf;
    using Krate::DemoHost::normalizedOf;
    using Krate::DemoHost::normalizedProgram;

    CHECK(maxNumberOf(ControllerKind::ControlChange) == 127);
    CHECK(maxNumberOf(ControllerKind::ChannelPressure) == 127);
    CHECK(maxNumberOf(ControllerKind::PitchBend) == 16383);

    SECTION("every number of every kind")
    {
        const ControllerKind kind =
            GENERATE(ControllerKind::ControlChange, ControllerKind::PitchBend, ControllerKind::ChannelPressure);
        // 0.001 and 0.9999 have the default number 0 or the largest one, or stand right beside it.
        const double defaultValue = GENERATE(0.0, 0.001, 0.3, 0.5, 0.75, 0.9999, 1.0);
        const bool bend = kind == ControllerKind::PitchBend;
        const std::int32_t last = bend ? 16383 : 127;
        const std::int32_t defaultNumber = bend ? Steinberg::Vst::midi14BitFromNormalized<double>(defaultValue)
                                                : Steinberg::Vst::midi7BitFromNormalized<double>(defaultValue);
        CAPTURE(static_cast<int>(kind), defaultValue, defaultNumber);
        CHECK(defaultNumberOf(kind, defaultValue) == defaultNumber);

        std::vector<std::int32_t> wrong;
        for (std::int32_t number = 0; number <= last; ++number) {
            const double value = normalizedOf(kind, number, defaultValue);
            double expected = bend ? Steinberg::Vst::midi14BitToNormalized<double>(static_cast<std::uint16_t>(number))
                                   : Steinberg::Vst::midi7BitToNormalized<double>(static_cast<std::uint8_t>(number));
            double tolerance = 1e-9;
            if (number == defaultNumber || number == 0 || number == last) {
                const double end = number == 0 ? 0.0 : 1.0;
                expected = number == defaultNumber ? defaultValue : end;
                tolerance = 0.0;
            }
            if (std::abs(value - expected) > tolerance)
                wrong.push_back(number);
        }
        CHECK(wrong.empty());
    }

    SECTION("the centre and the programs")
    {
        CHECK(defaultNumberOf(ControllerKind::PitchBend, 0.5) == 8192);
        CHECK(normalizedOf(ControllerKind::PitchBend, 8192, 0.5) == 0.5);

        for (const std::int32_t stepCount : {1, 7, 127}) {
            CAPTURE(stepCount);
            CHECK(normalizedProgram(0, stepCount) == 0.0);
            CHECK(normalizedProgram(stepCount, stepCount) == 1.0);
        }
        CHECK(std::abs(normalizedProgram(5, 7) - 5.0 / 7.0) <= 1e-9);
    }
}

// FR-008: the six kinds, in the order of the contract, and nothing unsupported.
TEST_CASE("KrateDemoHost_DeclaresMidiKinds", "[krate-demo][host][midi]")
{
    HostSessionFixture fx("KrateDemoHost_DeclaresMidiKinds");
    const json supported =
        json::array({"noteOn", "noteOff", "controlChange", "pitchBend", "channelPressure", "programChange"});
    const json expected = {{"supported", supported}, {"unsupported", json::array()}};
    CHECK(fx.call("host.capabilities").at("midi") == expected);
}
