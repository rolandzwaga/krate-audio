// Krate Demo host tests: the IPC thread never blocks, and end of file / a framing error shut the host down on the UI
// thread (specs/krate-demo-phase5 tasks.md T030; plan §7.1 rows DS11/PD8 and FR-087/FR-054, §3.4 continuation table,
// §3.6, §3.20 "The shutdown chain"; spec DS11, FR-054, FR-086, FR-087). Red until G6 (T058 test support, host core).
//
// Every session goes through HostSessionFixture (FR-124): its teardown CHECKs the seam counters, pendingCount == 0 and
// waits for TestUiThread::loopReturned() (tasks.md T058). Two requests in flight at once (a continuation method and
// host.ping) are sent from two threads through HostSessionFixture::request; only the main thread asserts.

#include "host_test_support.h"

#include "host_clock.h"
#include "host_log.h"
#include "host_sync.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoHost::Test {

using Krate::DemoFixture::Test::requireValue;

namespace {

using json = nlohmann::json;
using namespace std::chrono_literals;

constexpr int kSampleRate = 48000;
constexpr int kBlockSize = 256;
constexpr std::uint32_t kTailSamples = 3u * 48000u;     // getTailSamples = 3 s at 48 kHz
constexpr std::int64_t kTailBlocks = 563;               // ceil(144000 / 256): the default tailBlocks (plan row DS11)
constexpr std::int64_t kHeartbeatPeriodNs = 250'000'000; // DS11: every 250 ms

// The three held notes, {channel, note}.
const std::set<std::pair<int, int>>& heldNotes()
{
    static const std::set<std::pair<int, int>> notes{{0, 60}, {0, 64}, {0, 67}};
    return notes;
}

bool waitUntil(const std::function<bool()>& predicate, std::chrono::milliseconds guard)
{
    const auto end = std::chrono::steady_clock::now() + guard;
    while (!predicate()) {
        if (std::chrono::steady_clock::now() >= end)
            return false;
        std::this_thread::sleep_for(5ms);
    }
    return true;
}

json realtimeConfiguration()
{
    return {{"sampleRate", kSampleRate}, {"blockSize", kBlockSize}, {"pacing", "realtime"}};
}

// Three note-ons at the run's first sample and no note-off: the notes stay held until a panic, a stop or a shutdown.
json heldChordUpload()
{
    json entries = json::array();
    for (const auto& [channel, note] : heldNotes())
        entries.push_back({{"sample", 0}, {"kind", "noteOn"}, {"channel", channel}, {"note", note}, {"velocity", 100}});
    return {{"baseSample", 0}, {"entries", std::move(entries)}};
}

std::vector<AudioLogRecord> recordsOfKind(HostApp& app, AudioLogKind kind)
{
    std::vector<AudioLogRecord> out;
    for (const AudioLogRecord& record : HostTestAccess::deliveryRecords(app))
        if (record.kind == static_cast<std::uint32_t>(kind))
            out.push_back(record);
    return out;
}

std::set<std::pair<int, int>> releasedSet(const json& released)
{
    std::set<std::pair<int, int>> out;
    for (const json& entry : released)
        out.emplace(entry.at("channel").get<int>(), entry.at("note").get<int>());
    return out;
}

std::uint64_t decimal(const json& value)
{
    return std::stoull(value.get<std::string>());
}

// The process seam counters (host_sync.h), all 0 when no thread rule was broken.
void checkSeamCountsZero()
{
    const sync::SeamCounts counts = sync::seamCounts();
    CHECK(counts.offUiCalls == 0);
    CHECK(counts.audioWaits == 0);
    CHECK(counts.ipcWaits == 0);
    CHECK(counts.handlerCallsOnAudio == 0);
    CHECK(counts.handlerCallsOffUi == 0);
}

// True when no handle to `file` is open: a share-mode-0 open fails while any other handle exists.
bool fileClosedEverywhere(const std::filesystem::path& file)
{
    HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(handle);
    return true;
}

// The fixture loaded, editor-less, a realtime run processing with three notes held.
void startRunWithHeldNotes(HostSessionFixture& fx)
{
    fx.loadFixture();
    fx.call("process.configure", realtimeConfiguration());
    fx.call("schedule.upload", heldChordUpload());
    fx.call("process.start", {{"wavPath", fx.path("run.wav").string()}});
    REQUIRE(waitUntil([&] { return recordsOfKind(fx.app(), kAudioLogApplyNoteOn).size() == heldNotes().size(); },
                      10s));
}

std::size_t countOf(const HostSessionFixture& fx, std::string_view method)
{
    return fx.notifications(method).size();
}

// Plan §7.1 row FR-087 / FR-054: `trigger` ends the session from the client side; `reason` is host.exiting's.
void checkShutdownOnUiThread(HostSessionFixture& fx, const std::function<void()>& trigger, const std::string& reason)
{
    startRunWithHeldNotes(fx);
    const std::uint64_t blockBefore = fx.audioBlock();

    trigger();

    REQUIRE(waitUntil([&] { return countOf(fx, "host.exiting") > 0; }, 30s));
    const std::vector<json> exiting = fx.notifications("host.exiting");
    REQUIRE(exiting.size() == 1);
    CHECK(exiting.front().at("reason") == reason);

    // terminate() closes the log only after joining the IPC and writer threads (plan §3.20), so a log no handle holds
    // open means both joined.
    const std::filesystem::path logFile = fx.path("host.log");
    REQUIRE(std::filesystem::exists(logFile));
    CHECK(waitUntil([&] { return fileClosedEverywhere(logFile); }, 10s));

    // host.exiting is the last line: nothing more is written over three heartbeat periods (the IPC thread is gone).
    const std::vector<std::string_view> kinds{"host.ready",     "host.heartbeat", "host.log",
                                              "schedule.applied", "plugin.edit",  "plugin.restart",
                                              "editor.closed",  "host.error",     "host.exiting"};
    std::vector<std::size_t> before;
    before.reserve(kinds.size());
    for (const std::string_view kind : kinds)
        before.push_back(countOf(fx, kind));
    std::this_thread::sleep_for(750ms);
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        INFO("notification " << kinds[i]);
        CHECK(countOf(fx, kinds[i]) == before[i]);
    }

    // The held notes are released by the stop's first step: one note-off each, in one block, at offset 0 (FR-054).
    const std::vector<AudioLogRecord> panic = recordsOfKind(fx.app(), kAudioLogPanic);
    REQUIRE(panic.size() == heldNotes().size());
    std::set<std::pair<int, int>> released;
    for (const AudioLogRecord& record : panic) {
        CHECK(record.block == panic.front().block);
        CHECK(record.offset == 0);
        CHECK(std::cmp_greater_equal(record.block, blockBefore));
        released.emplace(static_cast<int>(record.transition), static_cast<int>(record.id));
    }
    CHECK(released == heldNotes());
    for (const AudioLogRecord& noteOn : recordsOfKind(fx.app(), kAudioLogApplyNoteOn))
        CHECK(noteOn.block < panic.front().block);

    // Every unload step on the UI thread (stop, terminate, release, setPluginContext(nullptr); plan §3.20).
    const std::vector<std::string> unloadLines = fx.hostLogEvents("unload");
    REQUIRE(unloadLines.size() == 1);
    const json unload = json::parse(unloadLines.front());
    CHECK(unload.at("thread") == "ui");
    const json& steps = unload.at("fields").at("steps");
    REQUIRE_FALSE(steps.empty());
    bool sawTerminate = false;
    bool sawRelease = false;
    for (const json& step : steps) {
        const std::string name = step.at("step").get<std::string>();
        INFO("unload step " << name);
        CHECK(step.at("thread") == "ui");
        sawTerminate = sawTerminate || name.find("terminate") != std::string::npos;
        sawRelease = sawRelease || name.find("release") != std::string::npos;
    }
    CHECK(sawTerminate);
    CHECK(sawRelease);

    const std::vector<std::string> shutdownLines = fx.hostLogEvents("shutdown");
    REQUIRE(shutdownLines.size() == 1);
    CHECK(json::parse(shutdownLines.front()).at("fields").at("reason") == reason);

    checkSeamCountsZero();
    // The QuitFn on the UI thread and the test UI loop's return are checked by the fixture's teardown
    // (TestUiThread::loopReturned, tasks.md T058).
}

} // namespace

TEST_CASE("KrateDemoHost_HeartbeatContinuesDuringLongStop", "[krate-demo][host][ipc][wallclock]")
{
    HostSessionFixture fx("KrateDemoHost_HeartbeatContinuesDuringLongStop");
    TestDoubleOptions options;
    options.tailSamples = kTailSamples;
    fx.loadDouble(options);
    fx.call("process.configure", realtimeConfiguration());
    fx.call("process.start", {{"wavPath", fx.path("run.wav").string()}});
    REQUIRE(waitUntil([&] { return fx.audioBlock() >= 8; }, 10s));

    std::int64_t stopSentNs = 0;
    std::int64_t stopRepliedNs = 0;
    auto stop = std::async(std::launch::async, [&] {
        stopSentNs = steadyNowNs();
        HostReply reply = fx.request("process.stop");
        stopRepliedNs = steadyNowNs();
        return reply;
    });
    std::this_thread::sleep_for(20ms);
    const HostReply ping = fx.request("host.ping");
    // Ordering, not time: the stop is still pending when the ping is answered.
    const bool stopPendingAtPing = stop.wait_for(0ms) == std::future_status::timeout;
    const HostReply stopReply = stop.get();

    const auto& pingResult = requireValue(ping.result);
    REQUIRE(stopReply.result.has_value());
    CHECK(stopPendingAtPing);
    const json& stopResult = *stopReply.result;
    // The ping was answered while the audio thread was still running the tail, before the stop's reply.
    CHECK(decimal(pingResult.at("audioBlock")) < stopResult.at("blocks").get<std::uint64_t>());

    // Heartbeats between the stop request and its reply, relative to the elapsed time on the same steady clock.
    const std::int64_t elapsedNs = stopRepliedNs - stopSentNs;
    std::int64_t heartbeats = 0;
    for (const json& beat : fx.notifications("host.heartbeat")) {
        const auto nowNs = static_cast<std::int64_t>(decimal(beat.at("nowNs")));
        if (nowNs >= stopSentNs && nowNs <= stopRepliedNs)
            ++heartbeats;
    }
    INFO("elapsed ns " << elapsedNs << ", heartbeats " << heartbeats);
    CHECK(heartbeats >= elapsedNs / kHeartbeatPeriodNs - 2);
    CHECK(heartbeats >= 10);
    CHECK(sync::seamCounts().ipcWaits == 0);

    // The stop's steps and threads as SC-036 (plan §3.15).
    CHECK(stopResult.at("tailBlocks").get<std::int64_t>() == kTailBlocks);
    const std::vector<std::pair<std::string, std::string>> expectedSteps{{"note_offs", "audio"},
                                                                         {"tail_blocks", "audio"},
                                                                         {"wav_closed", "writer"},
                                                                         {"setProcessing(false)", "ui"},
                                                                         {"setActive(false)", "ui"}};
    std::vector<std::pair<std::string, std::string>> steps;
    for (const json& step : stopResult.at("steps"))
        steps.emplace_back(step.at("step").get<std::string>(), step.at("thread").get<std::string>());
    CHECK(steps == expectedSteps);
}

TEST_CASE("KrateDemoHost_StartAndPanicNeverBlockIpc", "[krate-demo][host][ipc]")
{
    HostSessionFixture fx("KrateDemoHost_StartAndPanicNeverBlockIpc");
    fx.loadDouble(TestDoubleOptions{});
    fx.call("process.configure", realtimeConfiguration());
    fx.call("schedule.upload", heldChordUpload());

    auto start = std::async(std::launch::async,
                            [&] { return fx.request("process.start", {{"wavPath", fx.path("run.wav").string()}}); });
    const HostReply pingAfterStart = fx.request("host.ping");
    const HostReply startReply = start.get();
    REQUIRE(pingAfterStart.result.has_value());
    const auto& startReplyResult = requireValue(startReply.result);
    CHECK(startReplyResult.at("run") == 1);

    REQUIRE(waitUntil([&] { return recordsOfKind(fx.app(), kAudioLogApplyNoteOn).size() == heldNotes().size(); },
                      10s));

    auto panic = std::async(std::launch::async, [&] { return fx.request("transport.panic"); });
    const HostReply pingAfterPanic = fx.request("host.ping");
    const HostReply panicReply = panic.get();
    REQUIRE(pingAfterPanic.result.has_value());
    const auto& panicReplyResult = requireValue(panicReply.result);
    CHECK(releasedSet(panicReplyResult.at("released")) == heldNotes());
    CHECK(panicReplyResult.at("released").size() == heldNotes().size());

    CHECK(sync::seamCounts().ipcWaits == 0);
}

TEST_CASE("KrateDemoHost_EofShutsDownOnUiThread", "[krate-demo][host][ipc]")
{
    HostSessionFixture fx("KrateDemoHost_EofShutsDownOnUiThread");
    checkShutdownOnUiThread(fx, [&] { fx.closeInput(); }, "stdin_closed");
}

TEST_CASE("KrateDemoHost_FramingErrorShutsDownOnUiThread", "[krate-demo][host][ipc]")
{
    HostSessionFixture fx("KrateDemoHost_FramingErrorShutsDownOnUiThread");
    checkShutdownOnUiThread(fx, [&] { fx.sendRawLine("this line is not JSON {"); }, "framing_error");
}

} // namespace Krate::DemoHost::Test
