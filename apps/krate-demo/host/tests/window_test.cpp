// Krate Demo host tests: the hidden window cases on Profundum (specs/krate-demo-phase5 tasks.md T031; plan §7.1 "Hidden
// and timing cases", §6 rules 1 and 2, PD11, PD12; spec SC-021, SC-050, FR-070 to FR-078, FR-123, FR-150, DS9). Tags
// [.][krate-demo-host-window]: no gate runs them (every gate filter ends ~[.]); lane W5 runs them on the desktop
// (specs/krate-demo-phase5/evidence/lane-w5-window.mjs) with KRATE_DEMO_PROFUNDUM_VST3 naming the build-tree bundle.
//
// Every case holds plan §6 rule 1 for its whole life (WindowSettingsScope, declared before the HostSessionFixture):
// APPDATA and USERPROFILE at one temp directory, the update_state.json seed and the case's ui_state.json zoom seed
// written by seedProductSettings(root, "Profundum", zoom) before plugin.load, and the update seed CHECKed unchanged
// (SHA-256 and last_check_epoch) after the session has shut down.
//
// FR-078's hook is test code only (plan PD12): it reads the editor's HWND through HostTestAccess::editorHwnd and sends
// WM_CLOSE or WM_DPICHANGED with SendMessageW on the UI thread (posted through HostTestAccess::postToUi). Those two
// window-manager messages are the only ones any case sends; no mouse or key message, no SendInput, no input of any
// kind (FR-088). WM_DPICHANGED's suggested rectangle is built from sizes alone (origin 0, 0): the host ignores it
// (FR-150) and no case reads a screen position.
//
// Plugin-specific facts are test data here only (tasks.md rule 6): the plugin's settings folder name and its editor
// sizes at zoom 100 / 150 and content scale 1 / 2 (spec SC-021: 960 x 600, 1440 x 900, 1920 x 1200).

#include "host_test_support.h"
#include "scoped_user_profile.h"

#include "fixture_test_optional.h"
#include "session_env.h"

#include "pluginterfaces/gui/iplugview.h"

#include <catch2/catch_test_macros.hpp>

#include <dwmapi.h>

#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoFixture::Test::requireValue;
using Krate::DemoHost::HostApp;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using json = nlohmann::json;
using namespace std::chrono_literals;

constexpr std::string_view kWindowPluginName = "Profundum"; // test data: the settings folder (plan §6 rule 1)
constexpr int kBaseWidth = 960;                             // spec SC-021, zoom 100, content scale 1
constexpr int kBaseHeight = 600;
constexpr int kZoom150Width = 1440; // spec SC-021, zoom_percent 150
constexpr int kZoom150Height = 900;
constexpr int kScale2Width = 1920; // spec SC-021, content scale 2
constexpr int kScale2Height = 1200;
constexpr double kScaleTolerance = 1e-9;
constexpr std::uint32_t kDpi125 = 120; // 1.25 · 96 (spec SC-050)
constexpr std::uint32_t kDpi150 = 144; // 1.5 · 96

// ------------------------------------------------------------------------------
// Plan §6 rules 1 and 2
// ------------------------------------------------------------------------------

[[nodiscard]] std::string windowFileSha(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open())
        return {};
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return Krate::DemoHost::sha256Hex(std::as_bytes(std::span<const char>(bytes)));
}

// -1 when the seed cannot be read or holds no integer epoch; never throws (the scope's destructor calls it).
[[nodiscard]] std::int64_t windowSeedEpoch(const std::filesystem::path& file) noexcept
{
    try {
        std::ifstream in(file);
        if (!in.is_open())
            return -1;
        const json parsed = json::parse(in, nullptr, false);
        if (parsed.is_discarded() || !parsed.is_object())
            return -1;
        const auto it = parsed.find("last_check_epoch");
        return (it != parsed.end() && it->is_number_integer()) ? it->get<std::int64_t>() : -1;
    } catch (...) { // a read that throws is an unreadable seed: the CHECK against the recorded epoch then fails
        return -1;
    }
}

class WindowSettingsScope {
public:
    explicit WindowSettingsScope(int zoomPercent)
        : profile_(settings_.root()), pluginDir_(settings_.root() / "Krate Audio" / std::string(kWindowPluginName))
    {
        Krate::DemoHost::Test::seedProductSettings(settings_.root(), kWindowPluginName, zoomPercent);
        seedSha_ = windowFileSha(updateSeed());
        seedEpoch_ = windowSeedEpoch(updateSeed());
        INFO("seed " << updateSeed().string());
        REQUIRE_FALSE(seedSha_.empty());
        REQUIRE(seedEpoch_ >= 0);
    }

    ~WindowSettingsScope()
    {
        CHECK(windowFileSha(updateSeed()) == seedSha_);
        CHECK(windowSeedEpoch(updateSeed()) == seedEpoch_);
    }

    WindowSettingsScope(const WindowSettingsScope&) = delete;
    WindowSettingsScope& operator=(const WindowSettingsScope&) = delete;
    WindowSettingsScope(WindowSettingsScope&&) = delete;
    WindowSettingsScope& operator=(WindowSettingsScope&&) = delete;

    // A new zoom seed between two editor.open calls (the editor reads it at every createView, spec DS8). Written here,
    // in the case's own redirected directory, never through the plugin's zoom control.
    void writeZoom(int zoomPercent) const
    {
        std::filesystem::create_directories(pluginDir_);
        std::ofstream out(pluginDir_ / "ui_state.json", std::ios::trunc);
        out << json{{"zoom_percent", zoomPercent}}.dump() << '\n';
        REQUIRE(out.good());
    }

private:
    [[nodiscard]] std::filesystem::path updateSeed() const { return pluginDir_ / "update_state.json"; }

    Krate::TestSupport::ScopedSettingsDirRedirect settings_; // APPDATA (tests/test_helpers/scoped_settings_dir.h:65)
    Krate::DemoHost::Test::ScopedUserProfile profile_;       // USERPROFILE, the same directory
    std::filesystem::path pluginDir_;
    std::string seedSha_;
    std::int64_t seedEpoch_ = -1;
};

// ------------------------------------------------------------------------------
// Helpers
// ------------------------------------------------------------------------------

[[nodiscard]] std::string windowErrorName(const HostReply& reply)
{
    if (!reply.error.has_value())
        return "<no error>";
    const json& error = *reply.error;
    const auto data = error.find("data");
    if (data == error.end() || !data->is_object())
        return "<no data>";
    const auto name = data->find("name");
    return (name != data->end() && name->is_string()) ? name->get<std::string>() : std::string("<no name>");
}

[[nodiscard]] json windowParamsOf(const json& notification)
{
    const auto params = notification.find("params");
    return (params != notification.end() && params->is_object()) ? *params : notification;
}

// One posted call's shared state: fn runs under the mutex unless the waiter gave up first, so a closure that runs after
// a timeout never touches the waiter's (by then destroyed) locals.
struct WindowUiCall {
    std::mutex mutex;
    std::condition_variable ran;
    bool done = false;
    bool cancelled = false;
};

// Runs `fn` on the host's UI thread and waits for it (10 s guard). false = it did not run (and now never will).
[[nodiscard]] bool windowRunOnUi(HostApp& app, std::function<void()> fn)
{
    auto call = std::make_shared<WindowUiCall>();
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

// FR-078: WM_CLOSE to the open editor window, from the UI thread. false = no editor window.
[[nodiscard]] bool windowSendClose(HostApp& app)
{
    bool sent = false;
    REQUIRE(windowRunOnUi(app, [&app, &sent] {
        HWND hwnd = HostTestAccess::editorHwnd(app);
        if (hwnd == nullptr)
            return;
        SendMessageW(hwnd, WM_CLOSE, 0, 0);
        sent = true;
    }));
    return sent;
}

// FR-078 / FR-150: WM_DPICHANGED offering `dpi` (monitor scale dpi / 96) to the open editor window, from the UI
// thread. The suggested rectangle is sizes only (origin 0, 0); the host ignores it.
[[nodiscard]] bool windowSendDpiChanged(HostApp& app, std::uint32_t dpi)
{
    bool sent = false;
    REQUIRE(windowRunOnUi(app, [&app, &sent, dpi] {
        HWND hwnd = HostTestAccess::editorHwnd(app);
        if (hwnd == nullptr)
            return;
        RECT suggested{.left = 0,
                       .top = 0,
                       .right = static_cast<LONG>(kBaseWidth * dpi / 96),
                       .bottom = static_cast<LONG>(kBaseHeight * dpi / 96)};
        const auto dpiWord = static_cast<WORD>(dpi);
        SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(dpiWord, dpiWord), reinterpret_cast<LPARAM>(&suggested));
        sent = true;
    }));
    return sent;
}

// Waits until at least `count` notifications of `method` were received; returns their params (10 s guard).
[[nodiscard]] std::vector<json> windowWaitNotifications(HostSessionFixture& host, std::string_view method,
                                                         std::size_t count)
{
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    for (;;) {
        std::vector<json> out;
        for (const json& n : host.notifications(method))
            out.push_back(windowParamsOf(n));
        if (out.size() >= count || std::chrono::steady_clock::now() > deadline)
            return out;
        std::this_thread::sleep_for(10ms);
    }
}

[[nodiscard]] std::vector<json> windowLogFields(HostSessionFixture& host, std::string_view event)
{
    std::vector<json> out;
    for (const std::string& line : host.hostLogEvents(event)) {
        const json parsed = json::parse(line, nullptr, false);
        if (parsed.is_discarded() || !parsed.is_object())
            continue;
        const auto fields = parsed.find("fields");
        out.push_back(fields != parsed.end() ? *fields : json::object());
    }
    return out;
}

void windowCheckSize(const json& reply, int width, int height)
{
    INFO(reply.dump());
    CHECK(reply.at("width").get<int>() == width);
    CHECK(reply.at("height").get<int>() == height);
}

void windowCheckScale(const json& reply, double scale)
{
    INFO(reply.dump());
    CHECK(std::abs(reply.at("contentScale").get<double>() - scale) <= kScaleTolerance);
}

[[nodiscard]] json windowOpen(HostSessionFixture& host, std::string_view caseName)
{
    return host.call("editor.open", {{"title", "krate-demo-w5-" + std::string(caseName)}});
}

void windowConfigureAndStart(HostSessionFixture& host, std::string_view wavName)
{
    (void)host.call("process.configure",
                    {{"sampleRate", 48000}, {"blockSize", 256}, {"pacing", "realtime"}, {"tailBlocks", 0}});
    (void)host.call("process.start", {{"wavPath", host.path(wavName).string()}});
}

// FR-076: every window operation without an open editor answers editor_unavailable, and none opens one.
void windowCheckAllUnavailable(HostSessionFixture& host)
{
    const std::vector<std::pair<std::string_view, json>> operations{
        {"window.focus", json::object()},
        {"window.setContentScale", {{"factor", 1.0}}},
        {"window.setSize", {{"width", kBaseWidth}, {"height", kBaseHeight}}},
        {"window.info", json::object()},
        {"window.setTheme", json::object()},
        {"editor.close", json::object()},
    };
    for (const auto& [method, params] : operations) {
        INFO("method " << method);
        CHECK(windowErrorName(host.request(method, params)) == "editor_unavailable");
    }
}

// The editor window's IPlugFrame and its attached IPlugView, for the plugin-originated resize of
// KrateDemoHostWindow_PluginResizeHonoured (plan §7.1; FR-073), through HostTestAccess::editorFrame / editorView
// (spec B-2). Called on the UI thread; nulls until T058 / T075 land, so the case fails by assertion, never by a crash.
struct WindowEditorParts {
    Steinberg::IPlugFrame* frame = nullptr;
    Steinberg::IPlugView* view = nullptr;
};

[[nodiscard]] WindowEditorParts windowEditorParts(HostApp& app)
{
    return {.frame = HostTestAccess::editorFrame(app), .view = HostTestAccess::editorView(app)};
}

[[nodiscard]] bool windowSameSize(const Steinberg::ViewRect& a, const Steinberg::ViewRect& b)
{
    return a.getWidth() == b.getWidth() && a.getHeight() == b.getHeight();
}

} // namespace

// ==============================================================================
// SC-021: sizes at content scale 1 and 2 and at zoom 150, focus, theme, setSize, close
// ==============================================================================

TEST_CASE("KrateDemoHostWindow_ProfundumSizesAndScales", "[.][krate-demo-host-window]")
{
    WindowSettingsScope settings(100);
    HostSessionFixture host("KrateDemoHostWindow_ProfundumSizesAndScales");
    (void)host.loadProfundum();

    const json opened = windowOpen(host, "sizes");
    windowCheckSize(opened, kBaseWidth, kBaseHeight);
    windowCheckScale(opened, 1.0);

    windowCheckSize(host.call("window.setContentScale", {{"factor", 2.0}}), kScale2Width, kScale2Height);
    windowCheckSize(host.call("window.setContentScale", {{"factor", 1.0}}), kBaseWidth, kBaseHeight);
    const json info = host.call("window.info");
    windowCheckSize(info, kBaseWidth, kBaseHeight);
    windowCheckScale(info, 1.0);
    CHECK(info.at("open").get<bool>());

    // FR-071 (spec B-14): the editor is topmost while open, so nothing covers it whether or not it gets the foreground.
    bool topmost = false;
    REQUIRE(windowRunOnUi(host.app(), [&host, &topmost] {
        const auto exStyle = GetWindowLongPtrW(HostTestAccess::editorHwnd(host.app()), GWL_EXSTYLE);
        topmost = (static_cast<std::uint64_t>(exStyle) & WS_EX_TOPMOST) != 0;
    }));
    CHECK(topmost);

    // FR-070: square corners. Windows 11 rounds a top-level window, and the desktop behind then shows in the recording.
    HRESULT cornerRead = E_FAIL;
    DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_DEFAULT;
    REQUIRE(windowRunOnUi(host.app(), [&host, &cornerRead, &corners] {
        cornerRead = DwmGetWindowAttribute(HostTestAccess::editorHwnd(host.app()), DWMWA_WINDOW_CORNER_PREFERENCE,
                                           &corners, sizeof corners);
    }));
    CHECK(cornerRead == S_OK);
    CHECK(corners == DWMWCP_DONOTROUND);

    // window.focus reports what it observed (FR-071): the foreground window right after the call.
    const json focus = host.call("window.focus");
    CHECK(focus.at("visible").get<bool>());
    bool observedForeground = false;
    REQUIRE(windowRunOnUi(host.app(), [&host, &observedForeground] {
        observedForeground = GetForegroundWindow() == HostTestAccess::editorHwnd(host.app());
    }));
    CHECK(focus.at("foreground").get<bool>() == observedForeground);

    CHECK(windowErrorName(host.request("window.setTheme", {{"theme", "dark"}})) == "unsupported");

    // window.setSize to another size, as FR-073 requires for the view's canResize.
    const bool canResize = info.at("canResize").get<bool>();
    const HostReply resized = host.request("window.setSize", {{"width", 1200}, {"height", 750}});
    const json after = host.call("window.info");
    if (canResize) {
        const json& result = requireValue(resized.result);
        windowCheckSize(after, result.at("width").get<int>(), result.at("height").get<int>());
    } else {
        // Refused (an error, or accepted: false) and the size unchanged.
        const bool refused = resized.error.has_value() ||
                             (resized.result.has_value() && !resized.result->value("accepted", true));
        CHECK(refused);
        windowCheckSize(after, kBaseWidth, kBaseHeight);
    }

    CHECK(host.call("editor.close").at("closed").get<bool>());
    windowCheckAllUnavailable(host);

    // A zoom seed of 150 before the next open: 1440 x 900 at content scale 1.
    settings.writeZoom(150);
    const json zoomed = windowOpen(host, "zoom150");
    windowCheckSize(zoomed, kZoom150Width, kZoom150Height);
    windowCheckScale(zoomed, 1.0);
    (void)host.call("editor.close");
}

// ==============================================================================
// SC-021: a user close (FR-078's WM_CLOSE) keeps processing; a host close reports byUser false
// ==============================================================================

TEST_CASE("KrateDemoHostWindow_UserCloseKeepsProcessing", "[.][krate-demo-host-window]")
{
    WindowSettingsScope settings(100);
    HostSessionFixture host("KrateDemoHostWindow_UserCloseKeepsProcessing");
    (void)host.loadProfundum();
    windowConfigureAndStart(host, "user-close.wav");
    (void)windowOpen(host, "user-close");

    REQUIRE(windowSendClose(host.app()));
    const std::vector<json> closedByUser = windowWaitNotifications(host, "editor.closed", 1);
    REQUIRE(closedByUser.size() == 1);
    CHECK(closedByUser[0].at("byUser").get<bool>());
    std::this_thread::sleep_for(200ms);
    CHECK(host.notifications("editor.closed").size() == 1); // exactly one per close

    // Processing continues: two block counts 500 ms apart differ.
    const auto firstBlocks = host.call("process.stats").at("blocks").get<std::int64_t>();
    std::this_thread::sleep_for(500ms);
    const auto secondBlocks = host.call("process.stats").at("blocks").get<std::int64_t>();
    CHECK(secondBlocks > firstBlocks);

    windowCheckAllUnavailable(host);

    // A reopened editor closed by the host: exactly one more editor.closed, byUser false.
    (void)windowOpen(host, "reopened");
    CHECK(host.call("editor.close").at("closed").get<bool>());
    const std::vector<json> closed = windowWaitNotifications(host, "editor.closed", 2);
    REQUIRE(closed.size() == 2);
    CHECK_FALSE(closed[1].at("byUser").get<bool>());
    std::this_thread::sleep_for(200ms);
    CHECK(host.notifications("editor.closed").size() == 2);

    (void)host.call("process.stop");
}

// ==============================================================================
// SC-021: state.reset with the editor open at content scale 2 closes and reopens it at scale 2
// ==============================================================================

TEST_CASE("KrateDemoHostWindow_ResetReopensAtScale", "[.][krate-demo-host-window]")
{
    WindowSettingsScope settings(100);
    HostSessionFixture host("KrateDemoHostWindow_ResetReopensAtScale");
    (void)host.loadProfundum();
    (void)windowOpen(host, "reset");
    windowCheckSize(host.call("window.setContentScale", {{"factor", 2.0}}), kScale2Width, kScale2Height);

    windowConfigureAndStart(host, "reset.wav");
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (host.audioBlock() < 10 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(5ms);
    REQUIRE(host.audioBlock() >= 10);
    (void)host.call("process.stop");

    const json reset = host.call("state.reset");
    CHECK(reset.at("editorReopened").get<bool>());
    const std::vector<json> closed = windowWaitNotifications(host, "editor.closed", 1);
    REQUIRE(closed.size() == 1);
    CHECK_FALSE(closed[0].at("byUser").get<bool>());
    std::this_thread::sleep_for(200ms);
    CHECK(host.notifications("editor.closed").size() == 1);

    const json info = host.call("window.info");
    CHECK(info.at("open").get<bool>());
    windowCheckScale(info, 2.0);
    windowCheckSize(info, kScale2Width, kScale2Height);
    (void)host.call("editor.close");
}

// ==============================================================================
// SC-050: a monitor scale offered by WM_DPICHANGED is never forwarded to setContentScaleFactor
// ==============================================================================

TEST_CASE("KrateDemoHostWindow_MonitorScaleNeverForwarded", "[.][krate-demo-host-window]")
{
    WindowSettingsScope settings(100);
    HostSessionFixture host("KrateDemoHostWindow_MonitorScaleNeverForwarded");
    (void)host.loadProfundum();
    const json opened = windowOpen(host, "monitor-scale");
    windowCheckSize(opened, kBaseWidth, kBaseHeight);
    const std::size_t offersBefore = windowLogFields(host, "monitor_scale_offer").size();

    const std::array<std::pair<std::uint32_t, double>, 2> offered{{{kDpi125, 1.25}, {kDpi150, 1.5}}};
    for (const auto& [dpi, scale] : offered) {
        INFO("offered dpi " << dpi);
        REQUIRE(windowSendDpiChanged(host.app(), dpi));
        CHECK(HostTestAccess::scaleCalls(host.app()).other == 0);
        const json info = host.call("window.info");
        windowCheckSize(info, kBaseWidth, kBaseHeight); // the view's getSize at the content scale the host set
        windowCheckScale(info, 1.0);
        REQUIRE(info.at("offeredMonitorScale").is_number());
        CHECK(std::abs(info.at("offeredMonitorScale").get<double>() - scale) <= kScaleTolerance);
    }
    const std::vector<json> offers = windowLogFields(host, "monitor_scale_offer");
    CHECK(offers.size() == offersBefore + 2); // one offer line per offer
    if (offers.size() >= 2) {
        CHECK(std::abs(offers[offers.size() - 2].at("offeredScale").get<double>() - 1.25) <= kScaleTolerance);
        CHECK(std::abs(offers.back().at("offeredScale").get<double>() - 1.5) <= kScaleTolerance);
    }

    // The host's own request is the one route to setContentScaleFactor.
    windowCheckSize(host.call("window.setContentScale", {{"factor", 2.0}}), kScale2Width, kScale2Height);
    const auto calls = HostTestAccess::scaleCalls(host.app());
    CHECK(calls.hostRequest == 1);
    CHECK(calls.other == 0);
    const json info = host.call("window.info");
    windowCheckSize(info, kScale2Width, kScale2Height);
    windowCheckScale(info, 2.0);
    REQUIRE(info.at("offeredMonitorScale").is_number());
    CHECK(std::abs(info.at("offeredMonitorScale").get<double>() - 1.5) <= kScaleTolerance);
    (void)host.call("editor.close");
}

// ==============================================================================
// SC-021 / FR-073: a plugin-originated IPlugFrame::resizeView is honoured and logged
// ==============================================================================

TEST_CASE("KrateDemoHostWindow_PluginResizeHonoured", "[.][krate-demo-host-window]")
{
    WindowSettingsScope settings(100);
    HostSessionFixture host("KrateDemoHostWindow_PluginResizeHonoured");
    (void)host.loadProfundum();
    windowCheckSize(windowOpen(host, "plugin-resize"), kBaseWidth, kBaseHeight);

    WindowEditorParts parts;
    REQUIRE(windowRunOnUi(host.app(), [&host, &parts] { parts = windowEditorParts(host.app()); }));
    INFO("the editor window's IPlugFrame and IPlugView need a HostTestAccess accessor (surfaced by T031)");
    REQUIRE(parts.frame != nullptr);
    REQUIRE(parts.view != nullptr);

    // (1) A rect the view's checkSizeConstraint accepts (as a zoom step change sends): 1200 x 750, constrained to the
    // view's own answer. The window's client size, onSize's argument (the log line) and window.info all equal it.
    const std::size_t linesBefore = windowLogFields(host, "resize_view").size();
    Steinberg::ViewRect accepted{0, 0, 1200, 750};
    Steinberg::tresult resizeResult = Steinberg::kResultFalse;
    REQUIRE(windowRunOnUi(host.app(), [&parts, &accepted, &resizeResult] {
        (void)parts.view->checkSizeConstraint(&accepted);
        Steinberg::ViewRect request = accepted;
        resizeResult = parts.frame->resizeView(parts.view, &request);
    }));
    CHECK(resizeResult == Steinberg::kResultTrue);
    windowCheckSize(host.call("window.info"), accepted.getWidth(), accepted.getHeight());
    RECT client{};
    REQUIRE(windowRunOnUi(host.app(), [&host, &client] {
        HWND hwnd = HostTestAccess::editorHwnd(host.app());
        if (hwnd != nullptr)
            (void)GetClientRect(hwnd, &client); // a size: GetClientRect's origin is always 0, 0
    }));
    CHECK(client.right - client.left == accepted.getWidth());
    CHECK(client.bottom - client.top == accepted.getHeight());
    std::vector<json> lines = windowLogFields(host, "resize_view");
    REQUIRE(lines.size() == linesBefore + 1);
    CHECK(lines.back().at("accepted").get<bool>());
    CHECK(lines.back().at("width").get<int>() == accepted.getWidth());
    CHECK(lines.back().at("height").get<int>() == accepted.getHeight());

    // (2) A rect checkSizeConstraint changes: applied as changed, and logged so.
    const Steinberg::ViewRect requested{0, 0, 1001, 707};
    Steinberg::ViewRect constrained = requested;
    REQUIRE(windowRunOnUi(host.app(), [&parts, &requested, &constrained, &resizeResult] {
        (void)parts.view->checkSizeConstraint(&constrained);
        Steinberg::ViewRect request = requested;
        resizeResult = parts.frame->resizeView(parts.view, &request);
    }));
    if (windowSameSize(constrained, requested)) {
        WARN("the view's checkSizeConstraint accepted 1001 x 707 unchanged; the changed-rect half has nothing to show");
    } else {
        CHECK(resizeResult == Steinberg::kResultTrue);
        windowCheckSize(host.call("window.info"), constrained.getWidth(), constrained.getHeight());
        lines = windowLogFields(host, "resize_view");
        REQUIRE(lines.size() == linesBefore + 2);
        CHECK(lines.back().at("width").get<int>() == constrained.getWidth());
        CHECK(lines.back().at("height").get<int>() == constrained.getHeight());
    }
    (void)host.call("editor.close");
}
