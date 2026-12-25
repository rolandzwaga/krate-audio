// Krate Demo host tests: presentation work leaves the audio alone (specs/krate-demo-phase12 tasks.md T014; plan §7.2
// rows "006" and "006 timed"; spec SC-006, FR-004, FR-042).
//
// The fixture cases run 2000 blocks of 128 samples at 48 kHz, paced in real time, with a gain ramp and notes uploaded
// before the start and a headless editor attached. Meanwhile 200 presentation operations run, each issued when the one
// before has ended. Real-time pacing only spreads the operations over the run: unpaced, the blocks could all be over
// before the first operation is applied. No gate case asserts a time.
//
// KrateDemoHost_PresentationRealtimeBound carries [performance]: no gate and no agent runs it, lane B12 runs it alone.
// It prints one line, `P12-PRESENTATION-REALTIME-RESULT {json}`, before its assertions.

#include "host_test_support.h"
#include "null_depth.h"

#include "fixture_ids.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HeadlessEditor;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::nullDepthDb;
using Krate::DemoHost::Test::readWav;
using Krate::DemoHost::Test::RedirectedSettings;
using Krate::DemoHost::Test::TestDoubleHandle;
using Krate::DemoHost::Test::TestDoubleOptions;
using Krate::DemoHost::Test::TestDoublePresentation;
using Krate::DemoHost::Test::TestDoublePresentationMode;
using Krate::DemoHost::Test::WavInfo;
using json = nlohmann::json;
using namespace std::chrono_literals;

constexpr std::int64_t kRunSampleRate = 48000;
constexpr std::int64_t kRunBlockSize = 128;
constexpr std::uint64_t kRunBlocks = 2000;
constexpr std::size_t kOperations = 200;
constexpr std::size_t kMinEndsInsideRun = 100;
constexpr double kNullBarDb = -80.0;
constexpr double kSilenceDbfs = -60.0;      // SC-025's null form: a channel below it cannot prove a null
constexpr std::int64_t kWaitTimeoutMs = 10000; // a guard against a hang, never a bar

// ------------------------------------------------------------------------------
// The operations
// ------------------------------------------------------------------------------

struct OperationRequest {
    std::string method;    // the host's method
    std::string operation; // the contract's operation name (operationKind)
    json request;
};

[[nodiscard]] OperationRequest actionOn(std::string_view elementId, std::string_view action)
{
    return {.method = "presentation.performAction",
            .operation = "perform_presentation_action",
            .request = json{{"elementId", std::string(elementId)}, {"action", std::string(action)}}};
}

// Ten operations that start and end in the fixture's default view, so every round of them can complete.
[[nodiscard]] std::vector<OperationRequest> operationRound()
{
    json showTooltip = json::object();
    showTooltip["changes"] = json::array();
    showTooltip["changes"].push_back(
        json{{"elementId", "controls.gain_control.tooltip"}, {"property", "tooltipVisible"}, {"value", true}});

    std::vector<OperationRequest> round;
    round.push_back(actionOn("controls.gain_control", "highlight"));
    round.push_back(actionOn("controls.mode_popup", "open"));
    round.push_back(actionOn("controls.mode_popup", "close"));
    round.push_back({.method = "presentation.setState", .operation = "set_presentation_state", .request = showTooltip});
    round.push_back(actionOn("controls.tone_panel", "expand"));
    round.push_back(actionOn("controls.tone_panel", "collapse"));
    round.push_back({.method = "presentation.clearAllHighlights",
                     .operation = "clear_all_highlights",
                     .request = json::object()});
    round.push_back(actionOn("main.about_tab", "select"));
    round.push_back(actionOn("about.notes_region", "scroll_to"));
    round.push_back({.method = "presentation.resetState",
                     .operation = "reset_presentation_state",
                     .request = json::object()});
    return round;
}

// Starts one operation and returns its identifier.
[[nodiscard]] std::int64_t startOperation(HostSessionFixture& host, const OperationRequest& op)
{
    json params = json::object();
    params["request"] = op.request;
    const json answer = host.call(op.method, params);
    INFO("answer " << answer.dump());
    REQUIRE(answer.contains("response"));
    const json& response = answer.at("response");
    REQUIRE(response.contains("operationId"));
    return response.at("operationId").get<std::int64_t>();
}

// The 200 operations one after another, each `completed` before the next one is issued. Returns, per operation, the
// count of processed blocks read right after its end was reported.
[[nodiscard]] std::vector<std::uint64_t> runOperations(HostSessionFixture& host)
{
    const std::vector<OperationRequest> round = operationRound();
    std::vector<std::uint64_t> endBlocks;
    endBlocks.reserve(kOperations);
    for (std::size_t i = 0; i < kOperations; ++i) {
        const OperationRequest& op = round[i % round.size()];
        INFO("operation " << i << ": " << op.method << " " << op.request.dump());
        const std::int64_t id = startOperation(host, op);
        const json ended = host.call("presentation.waitForOperation",
                                     json{{"operationId", id}, {"timeoutMs", kWaitTimeoutMs}});
        INFO("wait " << ended.dump());
        REQUIRE(ended.value("outcome", std::string{}) == "ended");
        REQUIRE(ended.at("record").value("status", std::string{}) == "completed");
        endBlocks.push_back(host.audioBlock());
    }
    return endBlocks;
}

// ------------------------------------------------------------------------------
// The audio run
// ------------------------------------------------------------------------------

[[nodiscard]] bool waitForBlocks(HostSessionFixture& host, std::uint64_t blocks)
{
    const auto deadline = std::chrono::steady_clock::now() + 60s;
    while (host.audioBlock() < blocks) {
        if (std::chrono::steady_clock::now() > deadline)
            return false;
        std::this_thread::sleep_for(5ms);
    }
    return true;
}

// A gain ramp over nearly the whole run (a point every 240 samples, so the offsets in the block vary) and 19 notes that
// overlap in pairs. The last entry stands before sample 256000 = 2000 blocks.
[[nodiscard]] json runSchedule()
{
    constexpr std::int64_t kRampStart = 4800;
    constexpr std::int64_t kRampStep = 240;
    constexpr std::int64_t kRampSteps = 1000;
    constexpr std::int64_t kNoteSpacing = 12000;
    constexpr std::int64_t kNoteLength = 18000;
    constexpr int kNotes = 19;
    static_assert(kRampStart + (kRampSteps * kRampStep) < static_cast<std::int64_t>(kRunBlocks) * kRunBlockSize);
    static_assert(2400 + ((kNotes - 1) * kNoteSpacing) + kNoteLength <
                  static_cast<std::int64_t>(kRunBlocks) * kRunBlockSize);

    json entries = json::array();
    for (std::int64_t i = 0; i <= kRampSteps; ++i) {
        const double value = 0.2 + (0.7 * static_cast<double>(i) / static_cast<double>(kRampSteps));
        entries.push_back(json{{"sample", kRampStart + (i * kRampStep)},
                               {"kind", "param"},
                               {"id", static_cast<std::uint32_t>(Krate::DemoFixture::kGainId)},
                               {"value", value},
                               {"transition", 0}});
    }
    for (int n = 0; n < kNotes; ++n) {
        const std::int64_t on = 2400 + (n * kNoteSpacing);
        const int pitch = 48 + n;
        entries.push_back(
            json{{"sample", on}, {"kind", "noteOn"}, {"channel", 0}, {"note", pitch}, {"velocity", 100}});
        entries.push_back(json{{"sample", on + kNoteLength}, {"kind", "noteOff"}, {"channel", 0}, {"note", pitch}});
    }
    return json{{"baseSample", 0}, {"entries", entries}};
}

void configureRun(HostSessionFixture& host)
{
    (void)host.call("process.configure",
                    json{{"sampleRate", kRunSampleRate}, {"blockSize", kRunBlockSize}, {"pacing", "realtime"}});
}

// process.start, then the first processed block. Returns the run's number.
std::uint32_t startRun(HostSessionFixture& host)
{
    const json started = host.call("process.start", json{{"wavPath", host.path("run.wav").string()}});
    REQUIRE(waitForBlocks(host, 1));
    return started.at("run").get<std::uint32_t>();
}

// Every record of the delivery log except the blocks themselves, without its wall-clock time, in log order.
[[nodiscard]] std::vector<std::string> deliveryLog(HostSessionFixture& host)
{
    std::vector<std::string> out;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(host.app())) {
        if (r.kind == Krate::DemoHost::kAudioLogBlock)
            continue;
        std::ostringstream text;
        text << "kind " << r.kind << " run " << r.run << " upload " << r.uploadId << " scheduled " << r.a
             << " applied " << r.b << " block " << r.block << " offset " << r.offset << " id " << r.id
             << " transition " << r.transition << " v " << r.v;
        out.push_back(text.str());
    }
    return out;
}

struct RunResult {
    WavInfo wav;
    std::vector<std::string> delivered;
    std::size_t uploaded = 0;
    std::vector<std::uint64_t> endBlocks; // empty without operations
};

[[nodiscard]] RunResult fixtureRun(const std::string& caseName, bool withOperations)
{
    INFO("run " << caseName);
    RedirectedSettings settings; // before the session, so its threads join before the restore
    HostSessionFixture host(caseName);
    (void)host.loadFixture();
    const HeadlessEditor editor(host, settings);
    REQUIRE(editor.isOpen());

    configureRun(host);
    const json schedule = runSchedule();
    const json accepted = host.call("schedule.upload", schedule);

    RunResult out;
    out.uploaded = schedule.at("entries").size();
    CHECK(accepted.value("accepted", std::size_t{0}) == out.uploaded);

    (void)startRun(host);
    if (withOperations)
        out.endBlocks = runOperations(host);
    REQUIRE(waitForBlocks(host, kRunBlocks));
    const json stopped = host.call("process.stop", json::object(), 60s);
    CHECK(stopped.value("wavRingOverflows", std::int64_t{-1}) == 0);
    CHECK(host.call("process.stats").value("droppedLogRecords", std::int64_t{-1}) == 0);

    out.wav = readWav(host.path("run.wav"));
    out.delivered = deliveryLog(host);
    return out;
}

// The level of the channel that has the least sound, over the run's 2000 blocks.
[[nodiscard]] double quietestChannelDbfs(const WavInfo& wav)
{
    const std::size_t channels = wav.channels;
    const std::size_t frames = static_cast<std::size_t>(kRunBlocks) * static_cast<std::size_t>(kRunBlockSize);
    if (channels == 0 || wav.interleaved.size() < frames * channels)
        return -400.0;
    double quietest = 400.0;
    for (std::size_t c = 0; c < channels; ++c) {
        double sum = 0.0;
        for (std::size_t f = 0; f < frames; ++f) {
            const double x = wav.interleaved[(f * channels) + c];
            sum += x * x;
        }
        quietest = std::min(quietest, 10.0 * std::log10(std::max(sum / static_cast<double>(frames), 1e-40)));
    }
    return quietest;
}

// ------------------------------------------------------------------------------
// The timed case
// ------------------------------------------------------------------------------

// SC-006 takes the lateness bars of KrateDemoHost_RealtimePacingBound. They are private to pacing_test.cpp, so this reads
// that file's own declaration: one source, no copy that could drift.
[[nodiscard]] std::int64_t pacingBarNs(std::string_view constant)
{
    const std::filesystem::path file =
        std::filesystem::path(KRATE_DEMO_REPO_ROOT) / "apps" / "krate-demo" / "host" / "tests" / "pacing_test.cpp";
    std::ifstream in(file, std::ios::binary);
    const std::string source{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const std::string declaration = "constexpr std::int64_t " + std::string(constant) + " = ";
    INFO("the declaration of " << constant << " in " << file.string());
    const std::size_t at = source.find(declaration);
    REQUIRE(at != std::string::npos);
    std::int64_t value = 0;
    for (std::size_t i = at + declaration.size(); i < source.size() && source[i] != ';'; ++i) {
        const char c = source[i];
        if (c == '\'') // a digit separator
            continue;
        REQUIRE((c >= '0' && c <= '9'));
        value = (value * 10) + (c - '0');
    }
    REQUIRE(value > 0);
    return value;
}

} // namespace

// SC-006: 200 operations during the run change neither one delivery nor the sound.
TEST_CASE("KrateDemoHost_PresentationLeavesAudioAlone", "[krate-demo][host][presentation]")
{
    const RunResult plain = fixtureRun("PresentationLeavesAudioAlone-plain", false);
    const RunResult busy = fixtureRun("PresentationLeavesAudioAlone-operations", true);

    // runOperations REQUIREs `completed` of each one before it counts it.
    REQUIRE(busy.endBlocks.size() == kOperations);
    const auto inside = std::ranges::count_if(
        busy.endBlocks, [](std::uint64_t blocks) { return blocks > 0 && blocks < kRunBlocks; });
    CHECK(std::cmp_greater_equal(inside, kMinEndsInsideRun));

    CHECK(plain.delivered.size() == plain.uploaded);
    CHECK(busy.delivered == plain.delivered);

    constexpr std::uint64_t kRunFrames = kRunBlocks * static_cast<std::uint64_t>(kRunBlockSize);
    CHECK(plain.wav.frames >= kRunFrames);
    CHECK(busy.wav.frames >= kRunFrames);
    CHECK(quietestChannelDbfs(plain.wav) >= kSilenceDbfs); // two silent takes prove nothing
    CHECK(nullDepthDb(plain.wav, busy.wav) <= kNullBarDb);
}

// SC-006, FR-004: the same 200 operations, during a run, reach the plugin on the UI thread only.
TEST_CASE("KrateDemoHost_PresentationCallsOnUiThread", "[krate-demo][host][presentation]")
{
    HostSessionFixture host("PresentationCallsOnUiThread");
    TestDoubleOptions options;
    options.presentation = TestDoublePresentationMode::Scripted;
    TestDoubleHandle& handle = host.loadDouble(options);
    TestDoublePresentation& plugin = handle.presentation();
    REQUIRE(plugin.selfCheck());

    auto uiPromise = std::make_shared<std::promise<std::thread::id>>();
    std::future<std::thread::id> uiFuture = uiPromise->get_future();
    HostTestAccess::postToUi(host.app(), [uiPromise] { uiPromise->set_value(std::this_thread::get_id()); });
    REQUIRE(uiFuture.wait_for(30s) == std::future_status::ready);
    const std::thread::id uiThread = uiFuture.get();

    configureRun(host);
    (void)startRun(host);

    const std::vector<OperationRequest> round = operationRound();
    for (std::size_t i = 0; i < kOperations; ++i) {
        const OperationRequest& op = round[i % round.size()];
        INFO("operation " << i << ": " << op.method);
        const std::int64_t id = startOperation(host, op);

        // The double ends nothing by itself: script the record, then deliver the end event on the UI thread.
        plugin.setAnswer("get_operation_status", json{{"apiVersion", {{"major", 1}, {"minor", 0}}},
                                                      {"operationId", id},
                                                      {"operation", op.operation},
                                                      {"status", "completed"}}
                                                     .dump());
        const std::string event =
            json{{"type", "action_completed"}, {"sequence", 1}, {"operationId", id}, {"status", "completed"}}.dump();
        HostTestAccess::postToUi(host.app(), [&plugin, event] { plugin.sendEvent(event); });

        const json ended = host.call("presentation.waitForOperation",
                                     json{{"operationId", id}, {"timeoutMs", kWaitTimeoutMs}});
        INFO("wait " << ended.dump());
        REQUIRE(ended.value("outcome", std::string{}) == "ended");
    }
    (void)host.call("process.stop", json::object(), 60s);

    const std::vector<TestDoublePresentation::Call> calls = plugin.calls();
    const auto foreign = std::ranges::count_if(
        calls, [uiThread](const TestDoublePresentation::Call& call) { return call.thread != uiThread; });
    CHECK(foreign == 0);

    // The count above is about something: all 200 operations did reach the plugin.
    const std::size_t started =
        plugin.callCount("perform_presentation_action") + plugin.callCount("set_presentation_state") +
        plugin.callCount("clear_all_highlights") + plugin.callCount("reset_presentation_state");
    CHECK(started == kOperations);
    CHECK(plugin.selfCheck());
}

// SC-006, lane B12 only: with the 200 operations no block is skipped and the lateness bars of pacing_test.cpp hold over
// every block from the first to the last one an operation could disturb.
TEST_CASE("KrateDemoHost_PresentationRealtimeBound", "[krate-demo][host][performance]")
{
    const std::int64_t medianBarNs = pacingBarNs("kMedianBarNs");
    const std::int64_t p99BarNs = pacingBarNs("kP99BarNs");
    const std::int64_t maxBarNs = pacingBarNs("kMaxBarNs");
    const std::int64_t lastBlockBarNs = pacingBarNs("kLastBlockBarNs");

    RedirectedSettings settings;
    HostSessionFixture host("PresentationRealtimeBound");
    (void)host.loadFixture();
    const HeadlessEditor editor(host, settings);
    REQUIRE(editor.isOpen());
    configureRun(host);
    (void)host.call("schedule.upload", runSchedule());
    const std::uint32_t run = startRun(host);
    const std::vector<std::uint64_t> endBlocks = runOperations(host);
    REQUIRE(endBlocks.size() == kOperations);
    const std::uint64_t blocks = std::max(kRunBlocks, endBlocks.back());
    REQUIRE(waitForBlocks(host, blocks));
    (void)host.call("process.stop", json::object(), 60s);
    const std::int64_t droppedLogRecords =
        host.call("process.stats").value("droppedLogRecords", std::int64_t{-1});

    // Lateness per block index = the block's start minus its scheduled start (host_log.h, kAudioLogBlock). The writer
    // drains the log every 1 ms, so the last record may follow the answer to process.stop.
    std::vector<std::int64_t> lateness;
    std::int64_t lastBlockLatenessNs = 0;
    const auto drainDeadline = std::chrono::steady_clock::now() + 5s;
    for (;;) {
        lateness.clear();
        bool lastThere = false;
        std::vector<bool> seen(static_cast<std::size_t>(blocks), false);
        for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(host.app())) {
            if (r.kind != Krate::DemoHost::kAudioLogBlock || r.run != run || r.block < 0 ||
                std::cmp_greater_equal(r.block, blocks) || seen[static_cast<std::size_t>(r.block)])
                continue;
            seen[static_cast<std::size_t>(r.block)] = true;
            lateness.push_back(r.tNs - r.a);
            if (std::cmp_equal(r.block, blocks - 1)) {
                lastThere = true;
                lastBlockLatenessNs = r.tNs - r.a;
            }
        }
        if (lastThere || std::chrono::steady_clock::now() > drainDeadline)
            break;
        std::this_thread::sleep_for(20ms);
    }
    REQUIRE_FALSE(lateness.empty());
    const std::uint64_t skipped = blocks - lateness.size();

    // Median and p99 as pacing_test.cpp takes them: the mean of the two middle values, and the nearest rank.
    std::ranges::sort(lateness);
    const std::size_t n = lateness.size();
    const std::int64_t medianNs =
        (n % 2 == 1) ? lateness[n / 2] : (lateness[(n / 2) - 1] + lateness[n / 2]) / 2;
    const std::int64_t p99Ns = lateness[(((n * 99) + 99) / 100) - 1];
    const std::int64_t maxNs = lateness.back();

    const json result = {{"case", "KrateDemoHost_PresentationRealtimeBound"},
                         {"operations", endBlocks.size()},
                         {"blocks", blocks},
                         {"skippedBlocks", skipped},
                         {"droppedLogRecords", droppedLogRecords},
                         {"medianLatenessNs", medianNs},
                         {"p99LatenessNs", p99Ns},
                         {"maxLatenessNs", maxNs},
                         {"lastBlockLatenessNs", lastBlockLatenessNs},
                         {"bars",
                          {{"medianLatenessNs", medianBarNs},
                           {"p99LatenessNs", p99BarNs},
                           {"maxLatenessNs", maxBarNs},
                           {"lastBlockLatenessNs", lastBlockBarNs}}}};
    std::cout << "P12-PRESENTATION-REALTIME-RESULT " << result.dump() << '\n';
    std::cout.flush();

    INFO(result.dump());
    CHECK(skipped == 0U);
    CHECK(droppedLogRecords == 0);
    CHECK(medianNs <= medianBarNs);
    CHECK(p99Ns <= p99BarNs);
    CHECK(maxNs <= maxBarNs);
    CHECK(lastBlockLatenessNs <= lastBlockBarNs);
}
