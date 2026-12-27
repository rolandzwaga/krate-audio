// Krate Demo host tests: a run's index table and the stopped flush (specs/krate-demo-phase25 SC-024). Cases: T014, T030.
//
// A run's audio side addresses its tables by dump index, so every index of a run must come from the dump it started
// with (FR-020). Indices of two dumps in one block are what goes wrong: the second parameter then finds the first one's
// queue. RunKeepsItsParameterIndices makes that meeting certain, whatever the timing: a stream of controller entries
// resolved before the list changed has one point in every block, so each entry sent after the change shares its block
// with one of them.

#include "controller_tracker.h"
#include "host_test_support.h"
#include "state_blob.h"

#include "fixture_ids.h"
#include "fixture_processor.h"
#include "fixture_received_record.h"
#include "fixture_test_support.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/vst/utility/midiconvert.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using Krate::DemoFixture::FixtureProcessor;
using Krate::DemoFixture::FixtureReceivedPoint;
using Krate::DemoFixture::FixtureTestAccess;
using Krate::DemoFixture::kGainId;
using Krate::DemoFixture::kProgramId;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::TestDoubleAssignment;
using Krate::DemoHost::Test::TestDoubleHandle;
using Krate::DemoHost::Test::TestDoubleOptions;
using Krate::DemoHost::Test::TestDoubleParam;
using nlohmann::json;
using Steinberg::Vst::ParamID;

constexpr std::int64_t kBlockSize = 256;
constexpr auto kGuard = std::chrono::seconds{30}; // a safety guard against a hang, never a time bar
constexpr double kValueMargin = 1e-9;             // SC-001: a controller's normalized value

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

void runOnUi(HostSessionFixture& fx, std::function<void()> fn)
{
    auto done = std::make_shared<std::promise<void>>();
    std::future<void> finished = done->get_future();
    HostTestAccess::postToUi(fx.app(), [fn = std::move(fn), done] {
        fn();
        done->set_value();
    });
    REQUIRE(finished.wait_for(kGuard) == std::future_status::ready);
}

void configureRealtime(HostSessionFixture& fx)
{
    const json config = fx.call("process.configure",
                                {{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", "realtime"}});
    REQUIRE(config.at("blockSize").get<std::int64_t>() == kBlockSize);
}

void start(HostSessionFixture& fx, const char* wavName)
{
    const json started = fx.call("process.start", {{"wavPath", utf8(fx.path(wavName))}, {"startSample", 0}});
    REQUIRE(started.contains("run"));
}

// ------------------------------------------------------------------------------
// The fixture's side (StoppedProgramKeepsOrder)
// ------------------------------------------------------------------------------

void setStopped(HostSessionFixture& fx, ParamID id, double value)
{
    const json reply = fx.call("param.set", {{"id", id}, {"value", value}});
    REQUIRE(reply.at("block").is_null()); // held: no run took it (Phase 5 FR-143)
}

// The gain in the component state that state.capture answers: its first four bytes, a little-endian float
// (fixture_processor.cpp getState).
double capturedGain(HostSessionFixture& fx)
{
    const json capture = fx.call("state.capture");
    const std::optional<std::vector<std::byte>> bytes =
        Krate::DemoHost::base64Decode(capture.at("component").at("base64").get<std::string>());
    float gain = -1.0f;
    if (bytes.has_value() && bytes->size() >= sizeof(gain))
        std::memcpy(&gain, bytes->data(), sizeof(gain));
    return static_cast<double>(gain);
}

std::vector<FixtureReceivedPoint> receivedPoints(FixtureProcessor& processor)
{
    const auto& record = FixtureTestAccess::received(processor);
    const std::size_t count =
        std::min<std::size_t>(record.pointCount.load(std::memory_order_acquire), record.points.size());
    return {record.points.begin(), record.points.begin() + static_cast<std::ptrdiff_t>(count)};
}

// ------------------------------------------------------------------------------
// The double's side (RunKeepsItsParameterIndices)
// ------------------------------------------------------------------------------

constexpr ParamID kPlainId = 20;
constexpr ParamID kWheelId = 21; // CC 1
constexpr ParamID kPedalId = 22; // CC 64
constexpr ParamID kNewId = 23;   // CC 2, only in the second list
constexpr double kPedalDefault = 1.0; // the double's other defaults are 0

TestDoubleParam doubleParam(ParamID id)
{
    TestDoubleParam param;
    param.id = id;
    param.title = u"P" + std::u16string(1, static_cast<char16_t>(u'A' + (id - kPlainId)));
    if (id == kPedalId)
        param.defaultValue = kPedalDefault;
    return param;
}

// The normalized value of a 7-bit number by the SDK's conversion (DS5). The double's defaults are 0 and 1, so its
// three branches (the default number, 0 and 127) give the same.
double normalized7(int number)
{
    return Steinberg::Vst::midi7BitToNormalized<double>(static_cast<std::uint8_t>(number));
}

json controlEntry(std::int64_t sample, int controller, int value)
{
    return {{"sample", sample}, {"kind", "controlChange"}, {"channel", 0}, {"controller", controller}, {"value", value}};
}

// One point as the double must receive it.
struct ExpectedPoint {
    std::int64_t block;
    std::int32_t offset;
    ParamID id;
    double value;
};

std::vector<ParamID> listedIds(const json& listing)
{
    std::vector<ParamID> ids;
    for (const json& entry : listing.at("parameters"))
        ids.push_back(entry.at("id").get<ParamID>());
    return ids;
}

// The final schedule.applied of one upload; it is written before the stop's reply.
json finalApplied(const HostSessionFixture& fx, std::uint32_t uploadId)
{
    for (const json& applied : fx.notifications("schedule.applied")) {
        if (applied.at("uploadId").get<std::uint32_t>() == uploadId && applied.at("final").get<bool>())
            return applied;
    }
    FAIL("no final schedule.applied for upload " << uploadId);
    return {};
}

} // namespace

// SC-024, FR-021: a capture between two stopped sets gives them an order in the plugin. A program of the fixture sets
// its gain, so a program sent again after the last Gain would show in the captured state.
TEST_CASE("KrateDemoHost_StoppedProgramKeepsOrder", "[krate-demo][host][midi]")
{
    constexpr double kFirstGain = 0.9;
    constexpr double kLastGain = 0.6;
    constexpr double kProgram = 5.0 / 7.0;   // program 5 of 8 (stepCount 7)
    constexpr double kGainOfProgram = 0.375; // kProgramGains[5]
    constexpr double kGainMargin = 1e-6;     // the state holds a float

    HostSessionFixture fx("KrateDemoHost_StoppedProgramKeepsOrder");
    fx.loadFixture();
    configureRealtime(fx);

    setStopped(fx, kGainId, kFirstGain);
    CHECK(capturedGain(fx) == Catch::Approx(kFirstGain).margin(kGainMargin));
    setStopped(fx, kProgramId, kProgram);
    CHECK(capturedGain(fx) == Catch::Approx(kGainOfProgram).margin(kGainMargin));
    setStopped(fx, kGainId, kLastGain);
    CHECK(capturedGain(fx) == Catch::Approx(kLastGain).margin(kGainMargin));

    FixtureProcessor* processor = fx.fixtureProcessor();
    REQUIRE(processor != nullptr);
    const std::uint64_t callsOfFlushes = FixtureTestAccess::processCalls(*processor);
    CHECK(callsOfFlushes == 3u);

    // Nothing was set since: this capture delivers nothing and does not process.
    CHECK(capturedGain(fx) == Catch::Approx(kLastGain).margin(kGainMargin));
    CHECK(FixtureTestAccess::processCalls(*processor) == callsOfFlushes);

    // Each capture delivered the one value set since the last one, in a process() call of its own.
    const std::vector<FixtureReceivedPoint> flushed = receivedPoints(*processor);
    REQUIRE(flushed.size() == 3u);
    CHECK(flushed[0].id == kGainId);
    CHECK(flushed[0].value == kFirstGain);
    CHECK(flushed[1].id == kProgramId);
    CHECK(flushed[1].value == kProgram);
    CHECK(flushed[2].id == kGainId);
    CHECK(flushed[2].value == kLastGain);
    CHECK(flushed[0].processCall < flushed[1].processCall);
    CHECK(flushed[1].processCall < flushed[2].processCall);

    // The start's first block still holds every held value, once (Phase 5 FR-143, FR-144).
    start(fx, "run.wav");
    REQUIRE(waitUntil([&fx] { return fx.audioBlock() >= 4; }));
    fx.call("process.stop");
    std::vector<FixtureReceivedPoint> all = receivedPoints(*processor);
    REQUIRE(all.size() == 5u);
    std::sort(all.begin() + 3, all.end(),
              [](const FixtureReceivedPoint& a, const FixtureReceivedPoint& b) { return a.id < b.id; });
    CHECK(all[3].id == kGainId);
    CHECK(all[3].value == kLastGain);
    CHECK(all[4].id == kProgramId);
    CHECK(all[4].value == kProgram);
    for (std::size_t i = 3; i < all.size(); ++i) {
        CHECK(all[i].processCall == callsOfFlushes);
        CHECK(all[i].offset == 0);
    }
}

// SC-024, FR-020: the plugin reports a longer parameter list in another order in the middle of a run. Every point after
// it still has the ParamID and the value that were sent; a controller of a new parameter waits for the next start.
TEST_CASE("KrateDemoHost_RunKeepsItsParameterIndices", "[krate-demo][host][midi]")
{
    SECTION("a longer list in the middle of a run")
    {
        HostSessionFixture fx("KrateDemoHost_RunKeepsItsParameterIndices");
        TestDoubleOptions options;
        options.params = {doubleParam(kPlainId), doubleParam(kWheelId), doubleParam(kPedalId)};
        options.midiMapping = std::vector<TestDoubleAssignment>{{.channel = 0, .controller = 1, .id = kWheelId},
                                                                {.channel = 0, .controller = 64, .id = kPedalId}};
        TestDoubleHandle& handle = fx.loadDouble(options);
        configureRealtime(fx);
        REQUIRE(listedIds(fx.call("plugin.listParameters")) == std::vector<ParamID>{kPlainId, kWheelId, kPedalId});

        // One CC 1 entry in every block, resolved against the first list: about 21 s of blocks, far more than the case
        // runs. None is the default number, so CC 1 is away from its default whenever the panic comes.
        const auto streamNumber = [](std::int64_t block) { return static_cast<int>(1 + (block % 127)); };
        constexpr std::int64_t kStreamBlocks = 4000;
        constexpr std::int32_t kStreamOffset = 7;
        json stream = json::array();
        for (std::int64_t block = 0; block < kStreamBlocks; ++block)
            stream.push_back(controlEntry((block * kBlockSize) + kStreamOffset, 1, streamNumber(block)));
        const json streamUpload = fx.call("schedule.upload", {{"baseSample", 0}, {"entries", stream}});
        REQUIRE(streamUpload.at("accepted").get<std::int64_t>() == kStreamBlocks);
        constexpr std::int64_t kPedalBlock = 2;
        constexpr int kPedalNumber = 64;
        const json pedal = json::array({controlEntry(9, 64, kPedalNumber)});
        fx.call("schedule.upload", {{"baseSample", kPedalBlock * kBlockSize}, {"entries", pedal}});

        start(fx, "run.wav");
        REQUIRE(waitUntil([&fx] { return fx.audioBlock() >= 4; })); // both controllers are away

        // The second list moves every parameter to another place.
        const std::vector<ParamID> secondList{kPedalId, kPlainId, kWheelId, kNewId};
        runOnUi(fx, [&] {
            std::vector<TestDoubleParam> params;
            params.reserve(secondList.size());
            for (const ParamID id : secondList)
                params.push_back(doubleParam(id));
            handle.setParams(std::move(params));
            handle.setMidiMapping({{.channel = 0, .controller = 1, .id = kWheelId},
                                   {.channel = 0, .controller = 64, .id = kPedalId},
                                   {.channel = 0, .controller = 2, .id = kNewId}});
            handle.restart(Steinberg::Vst::kParamTitlesChanged | Steinberg::Vst::kMidiCCAssignmentChanged);
        });
        REQUIRE(listedIds(fx.call("plugin.listParameters")) == secondList);

        // One param.set, then one param and one CC 1 entry in one later block.
        constexpr double kLiveValue = 0.3;
        constexpr double kEntryValue = 0.7;
        constexpr int kWheelNumber = 100;
        const json set = fx.call("param.set", {{"id", kPlainId}, {"value", kLiveValue}});
        REQUIRE(set.at("block").is_number_integer());
        const auto setBlock = set.at("block").get<std::int64_t>();

        const std::int64_t entryBlock = static_cast<std::int64_t>(fx.audioBlock()) + 200;
        REQUIRE(entryBlock < kStreamBlocks);
        const json later = json::array(
            {{{"sample", 20}, {"kind", "param"}, {"id", kPlainId}, {"value", kEntryValue}, {"transition", 0}},
             controlEntry(40, 1, kWheelNumber)});
        const json laterUpload =
            fx.call("schedule.upload", {{"baseSample", entryBlock * kBlockSize}, {"entries", later}});
        REQUIRE(laterUpload.at("accepted").get<std::int64_t>() == 2);

        // CC 2 moves a parameter the run does not know.
        const auto uploadNew = [](std::int64_t baseSample) {
            return json{{"baseSample", baseSample}, {"entries", json::array({controlEntry(5, 2, 64)})}};
        };
        const HostReply refused = fx.request("schedule.upload", uploadNew((entryBlock + 200) * kBlockSize));
        REQUIRE_FALSE(refused.result.has_value());
        REQUIRE(refused.error.has_value());
        if (refused.error.has_value()) {
            CHECK(refused.error->at("code").get<int>() == -32023);
            CHECK(refused.error->at("data").at("name").get<std::string>() == "controller_not_mapped");
            CHECK(refused.error->at("data").at("path").get<std::string>() == "/params/entries/0/kind");
            CHECK(refused.error->at("message").get<std::string>().find("stop the run and start it again") !=
                  std::string::npos);
        }

        REQUIRE(waitUntil([&] { return static_cast<std::int64_t>(fx.audioBlock()) > entryBlock + 1; }));

        // The double was never processed before this run, so its process() call index is the run's block index.
        std::vector<ExpectedPoint> expected;
        for (std::int64_t block = 0; block <= entryBlock; ++block)
            expected.push_back({.block = block, .offset = kStreamOffset, .id = kWheelId,
                                .value = normalized7(streamNumber(block))});
        expected.push_back({.block = kPedalBlock, .offset = 9, .id = kPedalId, .value = normalized7(kPedalNumber)});
        expected.push_back({.block = setBlock, .offset = 0, .id = kPlainId, .value = kLiveValue});
        expected.push_back({.block = entryBlock, .offset = 20, .id = kPlainId, .value = kEntryValue});
        expected.push_back({.block = entryBlock, .offset = 40, .id = kWheelId, .value = normalized7(kWheelNumber)});
        std::sort(expected.begin(), expected.end(), [](const ExpectedPoint& a, const ExpectedPoint& b) {
            return std::tie(a.block, a.offset, a.id) < std::tie(b.block, b.offset, b.id);
        });

        std::vector<TestDoubleHandle::ReceivedPoint> received = handle.points();
        std::erase_if(received, [&](const TestDoubleHandle::ReceivedPoint& point) {
            return std::cmp_greater(point.block, entryBlock);
        });
        std::sort(received.begin(), received.end(),
                  [](const TestDoubleHandle::ReceivedPoint& a, const TestDoubleHandle::ReceivedPoint& b) {
                      return std::tie(a.block, a.sampleOffset, a.id) < std::tie(b.block, b.sampleOffset, b.id);
                  });
        REQUIRE(received.size() == expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i) {
            INFO("point " << i << ": block " << expected[i].block << ", offset " << expected[i].offset);
            const auto receivedBlock = static_cast<std::int64_t>(received[i].block);
            CHECK(receivedBlock == expected[i].block);
            CHECK(received[i].sampleOffset == expected[i].offset);
            CHECK(received[i].id == expected[i].id);
            CHECK(received[i].value == Catch::Approx(expected[i].value).margin(kValueMargin));
        }

        // The panic returns each moved controller once, to its own default, by the run's own indices (FR-009, FR-010).
        const json panic = fx.call("transport.panic");
        REQUIRE(panic.contains("returnedControllers"));
        std::vector<std::pair<ParamID, double>> returned;
        for (const json& entry : panic.at("returnedControllers"))
            returned.emplace_back(entry.at("id").get<ParamID>(), entry.at("value").get<double>());
        std::sort(returned.begin(), returned.end());
        CHECK(returned == std::vector<std::pair<ParamID, double>>{{kWheelId, 0.0}, {kPedalId, kPedalDefault}});
        // No entry sent either default, so the points that hold one are the panic's.
        std::vector<TestDoubleHandle::ReceivedPoint> atRest = handle.points();
        std::erase_if(atRest, [](const TestDoubleHandle::ReceivedPoint& point) {
            return (point.id != kWheelId || point.value != 0.0) &&
                   (point.id != kPedalId || point.value != kPedalDefault);
        });
        REQUIRE(atRest.size() == 2u);
        CHECK(atRest[0].id != atRest[1].id);
        CHECK(atRest[0].block == atRest[1].block);
        CHECK(atRest[0].sampleOffset == 0);
        CHECK(atRest[1].sampleOffset == 0);

        const json stopped = fx.call("process.stop");
        CHECK(stopped.at("returnedControllers").empty());
        const auto blocksOfFirstRun = stopped.at("blocks").get<std::int64_t>();

        // FR-007: the new kinds are counted as param entries are, and nothing of this run was a mismatch.
        const json streamApplied = finalApplied(fx, streamUpload.at("uploadId").get<std::uint32_t>());
        CHECK(streamApplied.at("mismatches").get<int>() == 0);
        CHECK(streamApplied.at("firstAppliedSample").get<std::int64_t>() == kStreamOffset);
        CHECK(streamApplied.at("applied").get<std::int64_t>() > entryBlock);
        CHECK(streamApplied.at("applied").get<std::int64_t>() + streamApplied.at("dropped").get<std::int64_t>() ==
              kStreamBlocks);
        const json laterApplied = finalApplied(fx, laterUpload.at("uploadId").get<std::uint32_t>());
        CHECK(laterApplied.at("applied").get<int>() == 2);
        CHECK(laterApplied.at("dropped").get<int>() == 0);
        CHECK(laterApplied.at("mismatches").get<int>() == 0);

        const auto newPoints = [&handle] {
            std::vector<TestDoubleHandle::ReceivedPoint> points = handle.points();
            std::erase_if(points, [](const TestDoubleHandle::ReceivedPoint& point) { return point.id != kNewId; });
            return points;
        };
        CHECK(newPoints().empty()); // nothing of the refused upload

        // The next start knows the new parameter.
        start(fx, "second.wav");
        REQUIRE(waitUntil([&fx] { return fx.audioBlock() >= 4; }));
        const std::int64_t newBlock = static_cast<std::int64_t>(fx.audioBlock()) + 200;
        const json accepted = fx.call("schedule.upload", uploadNew(newBlock * kBlockSize));
        CHECK(accepted.at("accepted").get<int>() == 1);
        REQUIRE(waitUntil([&newPoints] { return !newPoints().empty(); }));
        const std::vector<TestDoubleHandle::ReceivedPoint> delivered = newPoints();
        REQUIRE(delivered.size() == 1u);
        CHECK(static_cast<std::int64_t>(delivered.front().block) - blocksOfFirstRun == newBlock);
        CHECK(delivered.front().sampleOffset == 5);
        CHECK(delivered.front().value == Catch::Approx(normalized7(64)).margin(kValueMargin));
        fx.call("process.stop");
    }

    SECTION("only the run's own index of a parameter is tracked")
    {
        const std::vector<ParamID> ids{kPlainId, kWheelId, kPedalId};
        Krate::DemoHost::ControllerTracker tracker;
        tracker.prepare(ids);
        CHECK(tracker.canTrack(1, kWheelId));
        CHECK_FALSE(tracker.canTrack(-1, kWheelId));
        CHECK_FALSE(tracker.canTrack(static_cast<std::int32_t>(ids.size()), kWheelId));
        CHECK_FALSE(tracker.canTrack(2, kWheelId));
    }
}
