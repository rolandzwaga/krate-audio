// Krate Demo host tests: presentation in a real window (specs/krate-demo-phase12 tasks.md T015; plan §7.2 rows "003
// window" and 028; spec SC-003, SC-028, FR-005, FR-006). Tags [.][krate-demo-host-window]: no gate runs them (every gate
// filter ends ~[.]); lane C12 runs them on the unattended desktop. An agent only compiles them (tasks.md rule 3).
//
// Both cases hold APPDATA and USERPROFILE at one temp directory for their whole life (RedirectedSettings, declared
// before the HostSessionFixture). The plugin is the fixture: its core linked into this executable, or its bundle in the
// build tree by explicit path. The one window message a case sends is WM_CLOSE to its own editor window, with
// SendMessageW on the UI thread (window_test.cpp's hook); no mouse or key message, no input of any kind.

#include "host_test_support.h"

#include "editor_lifecycle_harness.h"
#include "fixture_test_support.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoFixture::FixtureController;
using Krate::DemoFixture::FixtureTestAccess;
using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostApp;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::RedirectedSettings;
using Krate::DemoHost::Test::WavInfo;
using json = nlohmann::json;
using namespace std::chrono_literals;

constexpr std::int64_t kPresWindowSampleRate = 48000;
constexpr std::int64_t kPresWindowBlockSize = 256;
constexpr std::int64_t kPresWindowRmsFrames = kPresWindowSampleRate / 10; // 100 ms
// The metric of Phase 5 SC-011 (profundum_test.cpp, KrateDemoHostProfundum_PanicLeavesSilence): the RMS of each channel.
constexpr double kPresWindowSilenceRms = 1e-5; // -100 dBFS
constexpr double kPresWindowAudibleRms = 1e-3; // -60 dBFS: the notes sounded before the panic

// One posted call's shared state (window_test.cpp's form): fn runs under the mutex unless the waiter gave up first.
struct PresWindowUiCall {
    std::mutex mutex;
    std::condition_variable ran;
    bool done = false;
    bool cancelled = false;
};

// Runs `fn` on the host's UI thread and waits for it (10 s guard). false = it did not run (and now never will).
[[nodiscard]] bool presWindowRunOnUi(HostApp& app, std::function<void()> fn)
{
    auto call = std::make_shared<PresWindowUiCall>();
    HostTestAccess::postToUi(app, [call, fn = std::move(fn)] {
        const std::scoped_lock lock(call->mutex);
        if (call->cancelled)
            return;
        fn();
        call->done = true;
        call->ran.notify_all();
    });
    std::unique_lock lock(call->mutex);
    if (call->ran.wait_for(lock, 10s, [&call] { return call->done; }))
        return true;
    call->cancelled = true;
    return false;
}

// WM_CLOSE to the open editor window, from the UI thread. false = no editor window.
[[nodiscard]] bool presWindowSendClose(HostApp& app)
{
    bool sent = false;
    REQUIRE(presWindowRunOnUi(app, [&app, &sent] {
        HWND hwnd = HostTestAccess::editorHwnd(app);
        if (hwnd == nullptr)
            return;
        SendMessageW(hwnd, WM_CLOSE, 0, 0);
        sent = true;
    }));
    return sent;
}

// The byUser of the one editor.closed notification (10 s guard).
void presWindowCheckClosed(HostSessionFixture& host, bool byUser)
{
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (host.notifications("editor.closed").empty() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(10ms);
    const std::vector<json> closed = host.notifications("editor.closed");
    REQUIRE(closed.size() == 1u);
    const json& notification = closed.front();
    INFO(notification.dump());
    const json& params = notification.contains("params") ? notification.at("params") : notification;
    CHECK(params.at("byUser").get<bool>() == byUser);
}

// An integer the protocol carries as a JSON integer or a decimal string (common.schema.json sampleCount).
[[nodiscard]] std::int64_t presWindowInt(const json& value)
{
    if (value.is_number_integer())
        return value.get<std::int64_t>();
    if (value.is_string()) {
        const auto& text = value.get_ref<const std::string&>();
        std::int64_t out = 0;
        const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), out);
        if (ec == std::errc{} && end == text.data() + text.size())
            return out;
    }
    FAIL("not an integer: " << value.dump());
    return 0;
}

// Starts one element action; returns its operation identifier. The plugin must have taken it, not ended it.
[[nodiscard]] std::int64_t presWindowPerform(HostSessionFixture& host, std::string_view elementId,
                                             std::string_view action)
{
    const json document{{"elementId", std::string(elementId)}, {"action", std::string(action)}};
    const json reply = host.call("presentation.performAction", json{{"request", document}});
    INFO(reply.dump());
    const json& response = reply.at("response");
    const std::string status = response.value("status", std::string{});
    REQUIRE((status == "accepted" || status == "pending"));
    return response.at("operationId").get<std::int64_t>();
}

[[nodiscard]] json presWindowWait(HostSessionFixture& host, std::int64_t operationId, int timeoutMs)
{
    return host.call("presentation.waitForOperation", json{{"operationId", operationId}, {"timeoutMs", timeoutMs}});
}

// The guard right before a close: the operation is still unfinished, so its end can only come from the close.
void presWindowRequireUnfinished(HostSessionFixture& host, std::int64_t operationId)
{
    const json reply = presWindowWait(host, operationId, 1);
    INFO(reply.dump());
    REQUIRE(reply.value("outcome", std::string{}) == "timed_out");
    const std::string status = reply.at("record").value("status", std::string{});
    REQUIRE((status == "accepted" || status == "pending"));
}

[[nodiscard]] bool presWindowWaitForBlock(HostSessionFixture& host, std::int64_t block)
{
    const auto deadline = std::chrono::steady_clock::now() + 30s;
    while (std::cmp_less(host.audioBlock(), block)) {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(2ms);
    }
    return true;
}

// The RMS of one channel over [firstFrame, firstFrame + frames); 1.0 for a window that cannot be read (never "silent").
[[nodiscard]] double presWindowRms(const WavInfo& wav, std::size_t channel, std::int64_t firstFrame,
                                   std::int64_t frames)
{
    const std::size_t channels = wav.channels;
    if (channel >= channels || firstFrame < 0 || frames <= 0)
        return 1.0;
    const auto first = static_cast<std::size_t>(firstFrame);
    const auto count = static_cast<std::size_t>(frames);
    if ((first + count) * channels > wav.interleaved.size())
        return 1.0;
    double sum = 0.0;
    for (std::size_t f = first; f < first + count; ++f) {
        const double x = wav.interleaved[(f * channels) + channel];
        sum += x * x;
    }
    return std::sqrt(sum / static_cast<double>(count));
}

[[nodiscard]] std::set<int> presWindowPitches(const json& released)
{
    std::set<int> pitches;
    for (const json& note : released) {
        CHECK(note.at("channel").get<int>() == 0);
        pitches.insert(note.at("note").get<int>());
    }
    return pitches;
}

// The panic's records (the writer thread drains the audio log, so give them a moment to arrive; 5 s guard).
[[nodiscard]] std::vector<AudioLogRecord> presWindowPanicRecords(HostSessionFixture& host, std::size_t count)
{
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    for (;;) {
        std::vector<AudioLogRecord> out;
        for (const AudioLogRecord& record : HostTestAccess::deliveryRecords(host.app()))
            if (record.kind == Krate::DemoHost::kAudioLogPanic)
                out.push_back(record);
        if (out.size() >= count || std::chrono::steady_clock::now() >= deadline)
            return out;
        std::this_thread::sleep_for(5ms);
    }
}

} // namespace

// ==============================================================================
// SC-003, window part: an operation still unfinished when the window closes ends as editor_closed
// ==============================================================================

// The fixture core with a 60 s apply delay, because without one its operations end at the next 10 ms tick.
TEST_CASE("KrateDemoHostWindow_PresentationEditorClosed", "[.][krate-demo-host-window]")
{
    RedirectedSettings settings;
    // The fixture core draws with this executable's VSTGUI (a bundle initialises its own), as in HeadlessEditor.
    Krate::TestSupport::ensureVstguiInitialized();
    HostSessionFixture host("KrateDemoHostWindow_PresentationEditorClosed");
    (void)host.loadFixtureCore();
    FixtureController* const controller = host.newestController();
    REQUIRE(controller != nullptr);
    REQUIRE(presWindowRunOnUi(host.app(), [controller] { FixtureTestAccess::seams(*controller).applyDelay = 60s; }));

    (void)host.call("editor.open", json{{"title", "krate-demo-c12-editor-closed"}});
    const std::int64_t operation = presWindowPerform(host, "controls.mode_popup", "open");

    bool byUser = false;
    SECTION("editor.close")
    {
        presWindowRequireUnfinished(host, operation);
        CHECK(host.call("editor.close").at("closed").get<bool>());
    }
    SECTION("WM_CLOSE")
    {
        byUser = true;
        presWindowRequireUnfinished(host, operation);
        REQUIRE(presWindowSendClose(host.app()));
    }
    presWindowCheckClosed(host, byUser);

    const json ended = presWindowWait(host, operation, 5000);
    INFO(ended.dump());
    REQUIRE(ended.value("outcome", std::string{}) == "ended");
    const json& record = ended.at("record");
    CHECK(record.at("operationId").get<std::int64_t>() == operation);
    CHECK(record.value("status", std::string{}) == "cancelled");
    REQUIRE(record.contains("error"));
    CHECK(record.at("error").value("code", std::string{}) == "operation_cancelled");
    CHECK(record.at("error").value("reason", std::string{}) == "editor_closed");
}

// ==============================================================================
// SC-028, closed window: WM_CLOSE while a highlight shows and three notes sound
// ==============================================================================

TEST_CASE("KrateDemoHostWindow_CloseDuringHighlight", "[.][krate-demo-host-window]")
{
    RedirectedSettings settings;
    HostSessionFixture host("KrateDemoHostWindow_CloseDuringHighlight");
    const json load = host.loadFixture();
    const std::int64_t tailSamples = presWindowInt(load.at("tailSamples"));
    REQUIRE(tailSamples >= 0);
    REQUIRE(tailSamples <= 10 * kPresWindowSampleRate); // the window one tail after the panic is reachable

    (void)host.call("editor.open", json{{"title", "krate-demo-c12-close-highlight"}});
    (void)host.call("process.configure", json{{"sampleRate", kPresWindowSampleRate},
                                              {"blockSize", kPresWindowBlockSize},
                                              {"pacing", "realtime"},
                                              {"tailBlocks", 0}});

    // Three notes from block 2 on, and no note-off: only the panic ends them.
    const std::set<int> notes{60, 64, 67};
    json entries = json::array();
    for (const int note : notes)
        entries.push_back(json{{"sample", 2 * kPresWindowBlockSize},
                               {"kind", "noteOn"},
                               {"channel", 0},
                               {"note", note},
                               {"velocity", 100}});
    (void)host.call("schedule.upload", json{{"baseSample", 0}, {"entries", entries}});
    const std::filesystem::path wavPath = host.path("close-highlight.wav");
    (void)host.call("process.start", json{{"wavPath", wavPath.string()}});
    REQUIRE(presWindowWaitForBlock(host, 8));

    // A highlight without a duration, applied and reported by the plugin right before the close.
    const std::string element = "controls.gain_control";
    const json highlighted = presWindowWait(host, presWindowPerform(host, element, "highlight"), 10000);
    INFO(highlighted.dump());
    REQUIRE(highlighted.value("outcome", std::string{}) == "ended");
    REQUIRE(highlighted.at("record").value("status", std::string{}) == "completed");
    const json stateRequest{{"elementIds", json::array({element})}};
    const json state = host.call("presentation.getState", json{{"request", stateRequest}});
    INFO(state.dump());
    REQUIRE(state.at("response").at("state").at("elements").at(element).contains("highlighted"));

    REQUIRE(presWindowSendClose(host.app()));
    presWindowCheckClosed(host, true);

    // Processing goes on: more than 100 ms of blocks after the close, so the audible window below lies after it.
    const auto closedBlock = static_cast<std::int64_t>(host.audioBlock());
    const std::int64_t rmsBlocks = (kPresWindowRmsFrames + kPresWindowBlockSize - 1) / kPresWindowBlockSize;
    REQUIRE(presWindowWaitForBlock(host, closedBlock + rmsBlocks + 2));

    // The panic releases the three notes, and none is held after it.
    CHECK(presWindowPitches(host.call("transport.panic").at("released")) == notes);
    CHECK(host.call("transport.panic").at("released").empty());

    const std::vector<AudioLogRecord> panics = presWindowPanicRecords(host, notes.size());
    REQUIRE(panics.size() == notes.size());
    const std::int64_t panicStart = panics.front().a; // the panic block's start sample
    CHECK(std::ranges::all_of(panics, [panicStart](const AudioLogRecord& r) { return r.a == panicStart; }));
    REQUIRE(panicStart >= (closedBlock * kPresWindowBlockSize) + kPresWindowRmsFrames);

    const std::int64_t windowStart = panicStart + tailSamples; // the run starts at sample 0: WAV frame = sample
    const std::int64_t needFrames = windowStart + kPresWindowRmsFrames;
    REQUIRE(presWindowWaitForBlock(host, (needFrames / kPresWindowBlockSize) + 2));
    const json stop = host.call("process.stop", json::object(), 60s);
    CHECK(stop.at("releasedNotes").empty());
    REQUIRE(presWindowInt(stop.at("wavRingOverflows")) == 0); // a dropped block would shift the windows

    const WavInfo wav = Krate::DemoHost::Test::readWav(wavPath);
    REQUIRE(wav.channels == 2);
    REQUIRE(std::cmp_greater_equal(wav.frames, needFrames));
    INFO("panic block start " << panicStart << ", tail " << tailSamples);
    for (std::size_t c = 0; c < wav.channels; ++c) {
        INFO("channel " << c);
        CHECK(presWindowRms(wav, c, panicStart - kPresWindowRmsFrames, kPresWindowRmsFrames) > kPresWindowAudibleRms);
        CHECK(presWindowRms(wav, c, windowStart, kPresWindowRmsFrames) <= kPresWindowSilenceRms);
    }
}
