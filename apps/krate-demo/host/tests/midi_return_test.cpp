// Krate Demo host tests: panic and stop return the controllers (specs/krate-demo-phase25 SC-005, FR-007, FR-009,
// FR-010; plan §3.4, §3.5, §7.1). Cases: T030. What the plugin got is read from the fixture's received record, what the
// host says of it from the replies and the --log file, and what the editor shows from param.get.

#include "host_test_support.h"

#include "fixture_ids.h"
#include "fixture_processor.h"
#include "fixture_received_record.h"
#include "fixture_test_support.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/vst/utility/midiconvert.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {

using Krate::DemoFixture::FixtureProcessor;
using Krate::DemoFixture::FixtureReceivedEvent;
using Krate::DemoFixture::FixtureReceivedPoint;
using Krate::DemoFixture::FixtureTestAccess;
using Krate::DemoFixture::kChannelPressureId;
using Krate::DemoFixture::kGainId;
using Krate::DemoFixture::kModWheelId;
using Krate::DemoFixture::kPitchBendId;
using Krate::DemoFixture::kSustainId;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using nlohmann::json;
using Steinberg::Vst::ParamID;

constexpr std::int64_t kBlockSize = 256;
constexpr auto kGuard = std::chrono::seconds{30}; // a safety guard against a hang, never a time bar
constexpr double kValueMargin = 1e-9;             // SC-001: a controller's normalized value
constexpr std::uint64_t kSettledBlock = 8;        // every entry of moveControllers lies in an earlier block

// The four parameters the schedule leaves away from their defaults (fixture_ids.h).
struct Moved {
    ParamID id;
    double away;
    double rest;
};

std::array<Moved, 4> movedParameters()
{
    using Steinberg::Vst::midi14BitToNormalized;
    using Steinberg::Vst::midi7BitToNormalized;
    return {Moved{.id = kPitchBendId, .away = midi14BitToNormalized<double>(12288), .rest = 0.5},
            Moved{.id = kModWheelId, .away = midi7BitToNormalized<double>(100), .rest = 0.0},
            Moved{.id = kSustainId, .away = 1.0, .rest = 0.0},
            Moved{.id = kChannelPressureId, .away = midi7BitToNormalized<double>(90), .rest = 0.0}};
}

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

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

double controllerValue(HostSessionFixture& fx, ParamID id)
{
    return fx.call("param.get", {{"id", id}}).at("value").get<double>();
}

json controlEntry(std::int64_t sample, int channel, int controller, int value)
{
    return {{"sample", sample}, {"kind", "controlChange"}, {"channel", channel}, {"controller", controller},
            {"value", value}};
}

// A held note, the four controllers away from their defaults, and CC 7 (Gain) moved and brought back by the schedule.
json moveControllers()
{
    json entries = json::array();
    entries.push_back({{"sample", 600}, {"kind", "noteOn"}, {"channel", 0}, {"note", 60}, {"velocity", 100}});
    entries.push_back({{"sample", 610}, {"kind", "pitchBend"}, {"channel", 0}, {"value", 12288}});
    entries.push_back(controlEntry(620, 1, 1, 100));
    entries.push_back(controlEntry(630, 2, 64, 127));
    entries.push_back({{"sample", 640}, {"kind", "channelPressure"}, {"channel", 3}, {"value", 90}});
    entries.push_back(controlEntry(650, 0, 7, 64));
    entries.push_back(controlEntry(900, 0, 7, 127));
    return entries;
}

// Starts a paced run of moveControllers() and waits until the edit controller reads every moved value. Returns the
// fixture's process() calls before the run, so that a call's number less this one is the run's block.
std::uint64_t startMoved(HostSessionFixture& fx, const json& extraConfig = json::object())
{
    fx.loadFixture();
    json config{{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", "realtime"}};
    config.update(extraConfig);
    fx.call("process.configure", config);
    const json entries = moveControllers();
    const json accepted = fx.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
    REQUIRE(accepted.at("accepted").get<std::size_t>() == entries.size());
    FixtureProcessor* processor = fx.fixtureProcessor();
    REQUIRE(processor != nullptr);
    const std::uint64_t callsBefore = FixtureTestAccess::processCalls(*processor);
    REQUIRE(fx.call("process.start", {{"wavPath", utf8(fx.path("run.wav"))}}).contains("run"));
    REQUIRE(waitUntil([&fx] { return fx.audioBlock() >= kSettledBlock; }));
    for (const Moved& moved : movedParameters()) {
        INFO("ParamID " << moved.id);
        REQUIRE(waitUntil(
            [&] { return controllerValue(fx, moved.id) == Catch::Approx(moved.away).margin(kValueMargin); }));
    }
    return callsBefore;
}

std::vector<FixtureReceivedPoint> pointsOf(HostSessionFixture& fx, ParamID id)
{
    FixtureProcessor* processor = fx.fixtureProcessor();
    REQUIRE(processor != nullptr);
    const auto& record = FixtureTestAccess::received(*processor);
    const std::size_t count =
        std::min<std::size_t>(record.pointCount.load(std::memory_order_acquire), record.points.size());
    std::vector<FixtureReceivedPoint> points;
    for (std::size_t i = 0; i < count; ++i) {
        if (record.points[i].id == id)
            points.push_back(record.points[i]);
    }
    return points;
}

// The process() call that got the one note-off, that of the held note.
std::uint64_t noteOffCall(HostSessionFixture& fx)
{
    FixtureProcessor* processor = fx.fixtureProcessor();
    REQUIRE(processor != nullptr);
    const auto& record = FixtureTestAccess::received(*processor);
    const std::size_t count =
        std::min<std::size_t>(record.eventCount.load(std::memory_order_acquire), record.events.size());
    std::vector<FixtureReceivedEvent> offs;
    for (std::size_t i = 0; i < count; ++i) {
        if (record.events[i].type == Steinberg::Vst::Event::kNoteOffEvent)
            offs.push_back(record.events[i]);
    }
    REQUIRE(offs.size() == 1u);
    CHECK(offs.front().offset == 0);
    return offs.front().processCall;
}

// {ParamID: value} of a reply's returnedControllers; each parameter at most once.
std::map<ParamID, double> returnedOf(const json& reply)
{
    REQUIRE(reply.contains("returnedControllers"));
    std::map<ParamID, double> returned;
    for (const json& entry : reply.at("returnedControllers")) {
        INFO("ParamID " << entry.at("id"));
        CHECK(returned.emplace(entry.at("id").get<ParamID>(), entry.at("value").get<double>()).second);
    }
    return returned;
}

std::map<ParamID, double> everyDefault()
{
    std::map<ParamID, double> defaults;
    for (const Moved& moved : movedParameters())
        defaults.emplace(moved.id, moved.rest);
    return defaults;
}

void checkHeldNoteReleased(const json& released)
{
    REQUIRE(released.size() == 1u);
    CHECK(released.front().at("channel").get<int>() == 0);
    CHECK(released.front().at("note").get<int>() == 60);
}

// FR-010: asked right after the reply, the edit controller already has each default.
void checkControllerAtRest(HostSessionFixture& fx)
{
    for (const Moved& moved : movedParameters()) {
        INFO("ParamID " << moved.id);
        CHECK(controllerValue(fx, moved.id) == moved.rest);
    }
}

// One point per moved parameter at offset 0 of the block with the note-off, holding the exact default; after `setId`'s
// own live point of `setValue` in that block when there is one. Gain, which the schedule brought back, gets none.
void checkReturnPoints(HostSessionFixture& fx, std::optional<ParamID> setId = std::nullopt, double setValue = 0.0)
{
    const std::uint64_t call = noteOffCall(fx);
    for (const Moved& moved : movedParameters()) {
        INFO("ParamID " << moved.id);
        const std::vector<FixtureReceivedPoint> points = pointsOf(fx, moved.id);
        const bool set = setId == moved.id;
        REQUIRE(points.size() == (set ? 3u : 2u));
        CHECK(points.front().processCall < call);
        CHECK(points.front().value == Catch::Approx(moved.away).margin(kValueMargin));
        if (set) {
            CHECK(points[1].processCall == call);
            CHECK(points[1].offset == 0);
            CHECK(points[1].value == setValue);
        }
        CHECK(points.back().processCall == call);
        CHECK(points.back().offset == 0);
        CHECK(points.back().value == moved.rest);
    }
    CHECK(pointsOf(fx, kGainId).size() == 2u);
}

// FR-007: exactly one return_controller line per moved parameter, at the start of the block with the note-off.
void checkReturnLines(HostSessionFixture& fx, std::uint64_t callsBefore)
{
    const std::size_t expected = movedParameters().size();
    REQUIRE(waitUntil([&] { return fx.hostLogEvents("return_controller").size() >= expected; }));
    const std::int64_t sample = static_cast<std::int64_t>(noteOffCall(fx) - callsBefore) * kBlockSize;
    std::map<ParamID, double> logged;
    for (const std::string& text : fx.hostLogEvents("return_controller")) {
        INFO(text);
        const json fields = json::parse(text).at("fields");
        CHECK(fields.at("sample").get<std::int64_t>() == sample);
        CHECK(logged.emplace(fields.at("id").get<ParamID>(), fields.at("value").get<double>()).second);
    }
    CHECK(logged == everyDefault());
}

// TestSeams::onAudioBlock: when armed, parks the audio thread at the end of a block until released (kGuard at most).
// Atomics only.
struct BlockHold {
    std::atomic<bool> armed{false};
    std::atomic<bool> held{false};
    std::atomic<bool> release{false};
};

BlockHold& blockHold()
{
    static BlockHold hold;
    return hold;
}

void holdAtBlockEnd()
{
    BlockHold& hold = blockHold();
    if (!hold.armed.exchange(false, std::memory_order_acq_rel))
        return;
    hold.held.store(true, std::memory_order_release);
    const auto until = std::chrono::steady_clock::now() + kGuard;
    while (!hold.release.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < until)
        std::this_thread::yield();
}

} // namespace

// SC-005: whichever way the sound ends, every parameter a controller left away from its default gets it back in the
// block of the note-offs, and the reply, the log and the edit controller say so.
TEST_CASE("KrateDemoHost_ReturnsControllersOnEveryEnd", "[krate-demo][host][midi]")
{
    SECTION("panic")
    {
        HostSessionFixture fx("KrateDemoHost_ReturnsControllersOnEveryEnd-panic");
        const std::uint64_t callsBefore = startMoved(fx);
        const json panic = fx.call("transport.panic");
        checkControllerAtRest(fx);
        checkHeldNoteReleased(panic.at("released"));
        CHECK(returnedOf(panic) == everyDefault());
        checkReturnPoints(fx);
        checkReturnLines(fx, callsBefore);
        fx.call("process.stop");
    }

    SECTION("stop")
    {
        HostSessionFixture fx("KrateDemoHost_ReturnsControllersOnEveryEnd-stop");
        const std::uint64_t callsBefore = startMoved(fx);
        const json stopped = fx.call("process.stop");
        checkControllerAtRest(fx);
        checkHeldNoteReleased(stopped.at("releasedNotes"));
        CHECK(returnedOf(stopped) == everyDefault());
        checkReturnPoints(fx);
        checkReturnLines(fx, callsBefore);
    }

    SECTION("panic, then stop")
    {
        HostSessionFixture fx("KrateDemoHost_ReturnsControllersOnEveryEnd-panic-stop");
        const std::uint64_t callsBefore = startMoved(fx);
        CHECK(returnedOf(fx.call("transport.panic")) == everyDefault());
        // The set is empty now: neither a second panic nor the stop returns anything again.
        CHECK(returnedOf(fx.call("transport.panic")).empty());
        const json stopped = fx.call("process.stop");
        checkControllerAtRest(fx);
        CHECK(returnedOf(stopped).empty());
        CHECK(stopped.at("releasedNotes").empty());
        checkReturnPoints(fx);
        checkReturnLines(fx, callsBefore);
    }

    // No tail block follows and a queue holds the fewest points a run allows: the set value and the default share the
    // block of the note-offs, the default last. The order is forced, not hoped for: param.set runs on the UI thread and
    // process.stop on the IPC thread, so the audio thread is parked until both have arrived.
    SECTION("stop without tail blocks, a param.set in the same block")
    {
        constexpr double kSetValue = 0.3;
        HostSessionFixture fx("KrateDemoHost_ReturnsControllersOnEveryEnd-no-tail");
        const std::uint64_t callsBefore = startMoved(fx, {{"tailBlocks", 0}, {"maxPointsPerBlock", 6}});

        std::future<HostReply> set;
        std::future<HostReply> stop;
        struct SeamGuard { // after the futures: it lets the audio thread go before they wait for their replies
            ~SeamGuard()
            {
                Krate::DemoHost::testSeams().onAudioBlock.store(nullptr, std::memory_order_release);
                blockHold().release.store(true, std::memory_order_release);
            }
        } seamGuard;
        BlockHold& hold = blockHold();
        hold.release.store(false);
        hold.held.store(false);
        hold.armed.store(true);
        Krate::DemoHost::testSeams().onAudioBlock.store(&holdAtBlockEnd, std::memory_order_release);

        REQUIRE(waitUntil([&hold] { return hold.held.load(std::memory_order_acquire); }));
        set = std::async(std::launch::async, [&fx] {
            return fx.request("param.set", {{"id", kModWheelId}, {"value", kSetValue}});
        });
        REQUIRE(waitUntil([&fx] { return HostTestAccess::livePointsWaiting(fx.app()) == 1u; }));
        stop = std::async(std::launch::async, [&fx] { return fx.request("process.stop"); });
        REQUIRE(waitUntil([&fx] { return HostTestAccess::stopRequested(fx.app()); }));
        hold.release.store(true, std::memory_order_release);

        const HostReply stopReply = stop.get();
        checkControllerAtRest(fx);
        const HostReply setReply = set.get();
        REQUIRE(stopReply.result.has_value());
        REQUIRE(setReply.result.has_value());
        const json stopped = stopReply.result.value_or(json::object());
        const json setResult = setReply.result.value_or(json::object());
        CHECK(stopped.at("tailBlocks").get<int>() == 0);
        CHECK(setResult.at("block").get<std::uint64_t>() == noteOffCall(fx) - callsBefore);
        CHECK(returnedOf(stopped) == everyDefault());
        checkReturnPoints(fx, kModWheelId, kSetValue);
        checkReturnLines(fx, callsBefore);
    }
}
