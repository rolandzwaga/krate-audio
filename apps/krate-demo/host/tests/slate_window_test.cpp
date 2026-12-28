// Krate Demo host tests: the slate on a real editor window (specs/krate-demo-phase9 plan §7.1 "Hidden", PD1, PD3, PD6;
// tasks.md T042; spec SC-009). Tags [.][krate-demo-host-window]: no gate runs them (every gate filter ends ~[.]); lane
// C9 runs them on the unattended desktop (specs/krate-demo-phase9/evidence/lane-c9-capture.mjs) before any take. An
// agent only compiles them (tasks.md rule 3).
//
// Every case holds plan §6 rule 2 for its whole life (SlateWindowSettings, declared before the HostSessionFixture):
// APPDATA and USERPROFILE at one temp directory (window_test.cpp's form). The plugin is the fixture, loaded from the
// build tree by explicit path (HostSessionFixture::loadFixture); its editor is fixed at 600 x 400
// (apps/krate-demo/fixture-plugin/resources/editor.uidesc:23).
//
// Test code only reads the screen: the editor's client rectangle through HostTestAccess::editorHwnd, GetClientRect and
// ClientToScreen on the UI thread (the host reads no position, editor_window.h:6-7), and the primary output's frames
// through DXGI Desktop Duplication (IDXGIOutput1::DuplicateOutput, IDXGIOutputDuplication::AcquireNextFrame; Windows
// SDK 10.0.26100.0 shared/dxgi1_2.h). No message, no input of any kind is sent to any window.
// DXGI_OUTDUPL_FRAME_INFO.LastPresentTime is a QueryPerformanceCounter value (0 = no new image in this frame), mapped
// onto steadyNowNs() by reading both clocks back to back (plan §7.1).
//
// Risk R1 (plan §11): the overlay's visual sits at (0, 0) of the top-level window's target (PD1). The first case decodes
// the client rectangle only, so it fails if that origin is not the client area's corner; lane C9 stops before any take.

#include "host_test_support.h"
#include "scoped_user_profile.h"

#include "fixture_test_optional.h"
#include "host_clock.h"
#include "slate_pattern.h"

#include <catch2/catch_test_macros.hpp>

#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <nlohmann/json.hpp>

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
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
using Krate::DemoHost::Test::HostSessionFixture;
using Microsoft::WRL::ComPtr;
using json = nlohmann::json;
using namespace std::chrono_literals;

constexpr std::int64_t kSampleRate = 48000;
constexpr std::int64_t kBlockSize = 256;
constexpr std::int64_t kHalfSecond = kSampleRate / 2;        // the slate is scheduled 0.5 s ahead (plan §7.1)
constexpr std::int64_t kTenthOfSecond = kSampleRate / 10;    // 0 <= drawnSample - scheduledSample <= 0.1 s
constexpr std::uint32_t kHoldMs = 500;
constexpr std::uint32_t kRepetitions = 5;
constexpr std::int64_t kPresentToleranceNs = 16'700'000;     // one 60 Hz frame (SC-009)
constexpr std::int64_t kNsPerSecond = 1'000'000'000;

// Plan §6 rule 2: APPDATA (tests/test_helpers/scoped_settings_dir.h:65) and USERPROFILE at one temp directory.
class SlateWindowSettings {
public:
    SlateWindowSettings() : profile_(settings_.root()) {}
    SlateWindowSettings(const SlateWindowSettings&) = delete;
    SlateWindowSettings& operator=(const SlateWindowSettings&) = delete;
    SlateWindowSettings(SlateWindowSettings&&) = delete;
    SlateWindowSettings& operator=(SlateWindowSettings&&) = delete;
    ~SlateWindowSettings() = default;

private:
    Krate::TestSupport::ScopedSettingsDirRedirect settings_;
    Krate::DemoHost::Test::ScopedUserProfile profile_;
};

// One posted call's shared state (window_test.cpp's form): fn runs under the mutex unless the waiter gave up first.
struct SlateUiCall {
    std::mutex mutex;
    std::condition_variable ran;
    bool done = false;
    bool cancelled = false;
};

// Runs `fn` on the host's UI thread and waits for it (10 s guard). false = it did not run (and now never will).
[[nodiscard]] bool slateRunOnUi(HostApp& app, std::function<void()> fn)
{
    auto call = std::make_shared<SlateUiCall>();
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

// Test code reads the editor's client rectangle in screen pixels (the process is per-monitor DPI aware,
// host_test_main.cpp:24-25). Empty when no editor is open.
[[nodiscard]] std::optional<RECT> slateClientOnScreen(HostApp& app)
{
    std::optional<RECT> out;
    REQUIRE(slateRunOnUi(app, [&app, &out] {
        HWND hwnd = HostTestAccess::editorHwnd(app);
        if (hwnd == nullptr)
            return;
        RECT client{};
        POINT origin{.x = 0, .y = 0};
        if (GetClientRect(hwnd, &client) == FALSE || ClientToScreen(hwnd, &origin) == FALSE)
            return;
        out = RECT{.left = origin.x, .top = origin.y, .right = origin.x + client.right, .bottom = origin.y + client.bottom};
    }));
    return out;
}

// A QueryPerformanceCounter value on the steadyNowNs() clock: both clocks read back to back (plan §7.1).
[[nodiscard]] std::int64_t slateQpcToSteadyNs(std::int64_t qpc)
{
    LARGE_INTEGER frequency{};
    LARGE_INTEGER now{};
    (void)QueryPerformanceFrequency(&frequency);
    (void)QueryPerformanceCounter(&now);
    const std::int64_t steadyNow = Krate::DemoHost::steadyNowNs();
    const std::int64_t ticks = qpc - now.QuadPart;
    const std::int64_t rate = frequency.QuadPart;
    return steadyNow + (ticks / rate) * kNsPerSecond + ((ticks % rate) * kNsPerSecond) / rate;
}

// One captured frame of the primary output: its present time and the limited-range luma of the client rectangle.
struct SlateFrame {
    std::int64_t presentQpc = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::vector<std::uint8_t> luma; // width x height, no padding
};

// DXGI Desktop Duplication on the primary output (the monitor holding (0, 0), MONITOR_DEFAULTTOPRIMARY).
class PrimaryDuplication {
public:
    [[nodiscard]] bool open()
    {
        ComPtr<IDXGIFactory1> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))
            return false;
        HMONITOR primary =MonitorFromPoint(POINT{.x = 0, .y = 0}, MONITOR_DEFAULTTOPRIMARY);
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT a = 0; factory->EnumAdapters1(a, adapter.ReleaseAndGetAddressOf()) != DXGI_ERROR_NOT_FOUND; ++a) {
            ComPtr<IDXGIOutput> output;
            for (UINT o = 0; adapter->EnumOutputs(o, output.ReleaseAndGetAddressOf()) != DXGI_ERROR_NOT_FOUND; ++o) {
                DXGI_OUTPUT_DESC desc{};
                if (FAILED(output->GetDesc(&desc)) || desc.Monitor != primary)
                    continue;
                if (FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0,
                                             D3D11_SDK_VERSION, device_.GetAddressOf(), nullptr,
                                             context_.GetAddressOf())))
                    return false;
                ComPtr<IDXGIOutput1> output1;
                if (FAILED(output.As(&output1)))
                    return false;
                if (FAILED(output1->DuplicateOutput(device_.Get(), duplication_.GetAddressOf())))
                    return false;
                desktop_ = desc.DesktopCoordinates;
                return true;
            }
        }
        return false;
    }

    // The next frame with a new image within `timeoutMs`, cut to `region` (screen pixels); empty on a timeout, a
    // pointer-only frame or a region outside the output.
    [[nodiscard]] std::optional<SlateFrame> next(const RECT& region, UINT timeoutMs)
    {
        DXGI_OUTDUPL_FRAME_INFO info{};
        ComPtr<IDXGIResource> resource;
        if (FAILED(duplication_->AcquireNextFrame(timeoutMs, &info, resource.GetAddressOf())))
            return std::nullopt;
        std::optional<SlateFrame> frame;
        if (info.LastPresentTime.QuadPart != 0)
            frame = copyRegion(resource.Get(), region, info.LastPresentTime.QuadPart);
        (void)duplication_->ReleaseFrame();
        return frame;
    }

private:
    [[nodiscard]] std::optional<SlateFrame> copyRegion(IDXGIResource* resource, const RECT& region, std::int64_t qpc)
    {
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(resource->QueryInterface(IID_PPV_ARGS(texture.GetAddressOf()))))
            return std::nullopt;
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        if (staging_ == nullptr) {
            D3D11_TEXTURE2D_DESC stagingDesc = desc;
            stagingDesc.Usage = D3D11_USAGE_STAGING;
            stagingDesc.BindFlags = 0;
            stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            stagingDesc.MiscFlags = 0;
            if (FAILED(device_->CreateTexture2D(&stagingDesc, nullptr, staging_.GetAddressOf())))
                return std::nullopt;
        }
        context_->CopyResource(staging_.Get(), texture.Get());

        const LONG x0 = region.left - desktop_.left;
        const LONG y0 = region.top - desktop_.top;
        const LONG width = region.right - region.left;
        const LONG height = region.bottom - region.top;
        if (x0 < 0 || y0 < 0 || width <= 0 || height <= 0 || x0 + width > static_cast<LONG>(desc.Width) ||
            y0 + height > static_cast<LONG>(desc.Height))
            return std::nullopt;

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context_->Map(staging_.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
            return std::nullopt;
        SlateFrame frame{.presentQpc = qpc,
                         .width = static_cast<std::int32_t>(width),
                         .height = static_cast<std::int32_t>(height),
                         .luma = {}};
        frame.luma.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
        const std::span<const std::uint8_t> bytes(static_cast<const std::uint8_t*>(mapped.pData),
                                                  static_cast<std::size_t>(mapped.RowPitch) * desc.Height);
        for (LONG y = 0; y < height; ++y) {
            const std::size_t row = static_cast<std::size_t>(y0 + y) * mapped.RowPitch;
            for (LONG x = 0; x < width; ++x) {
                const std::size_t at = row + static_cast<std::size_t>(x0 + x) * 4; // B8G8R8A8
                const int b = bytes[at];
                const int g = bytes[at + 1];
                const int r = bytes[at + 2];
                // BT.601 limited range, integer form: black -> 16, white -> 235 (PD2's decision threshold is 126).
                const int luma = ((66 * r + 129 * g + 25 * b + 128) >> 8) + 16;
                frame.luma[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] =
                    static_cast<std::uint8_t>(luma);
            }
        }
        context_->Unmap(staging_.Get(), 0);
        return frame;
    }

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGIOutputDuplication> duplication_;
    ComPtr<ID3D11Texture2D> staging_;
    RECT desktop_{};
};

// Waits until a slate.drawn for `slateId` arrived (guard), and returns every one for that slateId.
[[nodiscard]] std::vector<json> slateDrawnFor(const HostSessionFixture& host, std::uint32_t slateId,
                                              std::chrono::milliseconds guard)
{
    const auto deadline = std::chrono::steady_clock::now() + guard;
    for (;;) {
        std::vector<json> out;
        for (const json& n : host.notifications("slate.drawn"))
            if (n.value("slateId", std::uint32_t{0}) == slateId)
                out.push_back(n);
        if (!out.empty() || std::chrono::steady_clock::now() > deadline)
            return out;
        std::this_thread::sleep_for(10ms);
    }
}

// The host's own stamp of a drawn slate (host log line "slate", event "drawn", PD3): steady ns, else -1.
[[nodiscard]] std::int64_t slateStampNs(const HostSessionFixture& host, std::uint32_t run, std::uint32_t slateId)
{
    for (const std::string& line : host.hostLogEvents("slate")) {
        const json parsed = json::parse(line, nullptr, false);
        if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("fields"))
            continue;
        const json& fields = parsed.at("fields");
        if (fields.value("event", std::string{}) == "drawn" && fields.value("run", std::uint32_t{0}) == run &&
            fields.value("slateId", std::uint32_t{0}) == slateId)
            return std::strtoll(fields.value("stampNs", std::string{"-1"}).c_str(), nullptr, 10);
    }
    return -1;
}

[[nodiscard]] json slateEntryAt(std::int64_t sample, std::uint32_t slateId, std::uint32_t token)
{
    // baseSample carries the sample; the entry sits at offset 0 (schedule.cpp: entry.sample = baseSample + sample).
    return json{{"baseSample", sample},
                {"entries", json::array({json{{"sample", 0},
                                              {"kind", "slate"},
                                              {"slateId", slateId},
                                              {"token", token},
                                              {"holdMs", kHoldMs}}})}};
}

// Editor open, realtime run started; the run number.
[[nodiscard]] std::uint32_t slateOpenAndStart(HostSessionFixture& host, std::string_view title, std::string_view wav)
{
    (void)host.loadFixture();
    (void)host.call("editor.open", {{"title", std::string(title)}});
    (void)host.call("process.configure", {{"sampleRate", kSampleRate},
                                          {"blockSize", kBlockSize},
                                          {"pacing", "realtime"},
                                          {"tailBlocks", 0}});
    const json started = host.call("process.start", {{"wavPath", host.path(wav).string()}});
    return started.at("run").get<std::uint32_t>();
}

[[nodiscard]] std::int64_t slateLoopSample(HostSessionFixture& host)
{
    const json stats = host.call("process.stats");
    return stats.at("samples").get<std::int64_t>();
}

} // namespace

// SC-009: five slates on the real editor window; each is drawn on time (0..0.1 s after its sample), is on the composed
// screen inside the client rectangle with its token, and its first present lies within one frame of the host's stamp.
TEST_CASE("KrateDemoHostWindow_SlateOnComposedScreen", "[.][krate-demo-host-window]")
{
    SlateWindowSettings settings;
    HostSessionFixture host("KrateDemoHostWindow_SlateOnComposedScreen");
    const std::uint32_t run = slateOpenAndStart(host, "krate-demo-c9-slate-composed", "slate-composed.wav");

    PrimaryDuplication duplication;
    REQUIRE(duplication.open());

    for (std::uint32_t slateId = 1; slateId <= kRepetitions; ++slateId) {
        INFO("repetition " << slateId);
        const std::optional<RECT> client = slateClientOnScreen(host.app());
        const RECT& region = requireValue(client);
        const std::uint32_t token = 0x00C90000u + slateId;
        const std::int64_t scheduled = slateLoopSample(host) + kHalfSecond;
        (void)host.call("schedule.upload", slateEntryAt(scheduled, slateId, token));

        // The first frame whose client rectangle decodes to this token.
        std::optional<std::int64_t> firstPresentNs;
        const auto deadline = std::chrono::steady_clock::now() + 4s;
        while (!firstPresentNs.has_value() && std::chrono::steady_clock::now() < deadline) {
            const std::optional<SlateFrame> frame = duplication.next(region, 50);
            if (!frame.has_value())
                continue;
            const std::optional<std::uint32_t> decoded =
                Krate::DemoHost::SlatePattern::decodeLuma(frame->luma, frame->width, frame->height, frame->width);
            if (decoded.has_value() && *decoded == token)
                firstPresentNs = slateQpcToSteadyNs(frame->presentQpc);
        }

        const std::vector<json> drawn = slateDrawnFor(host, slateId, 5s);
        REQUIRE(drawn.size() == 1u);
        const json& params = drawn.front();
        INFO(params.dump());
        REQUIRE(params.value("ok", false));
        CHECK(params.value("run", std::uint32_t{0}) == run);
        CHECK(params.value("paced", false));
        const std::int64_t drawnSample = params.value("drawnSample", std::int64_t{-1});
        CHECK(drawnSample - scheduled >= 0);
        CHECK(drawnSample - scheduled <= kTenthOfSecond);
        CHECK(params.value("removedSample", std::int64_t{-1}) > drawnSample);

        REQUIRE(firstPresentNs.has_value()); // R1: the token was seen inside the client rectangle
        const std::int64_t stampNs = slateStampNs(host, run, slateId);
        REQUIRE(stampNs > 0);
        const std::int64_t delta = *firstPresentNs - stampNs;
        INFO("present - stamp = " << delta << " ns");
        CHECK(std::llabs(delta) <= kPresentToleranceNs);
    }

    (void)host.call("process.stop", json::object(), 60s);
}

// SC-009, PD6 "Editor closes": a slate still pending when the editor closes is reported once, editor_closed, and its
// later signal (the audio thread still reaches its sample) sends nothing more.
TEST_CASE("KrateDemoHostWindow_SlateEditorClosedPending", "[.][krate-demo-host-window]")
{
    SlateWindowSettings settings;
    HostSessionFixture host("KrateDemoHostWindow_SlateEditorClosedPending");
    const std::uint32_t run = slateOpenAndStart(host, "krate-demo-c9-slate-closed", "slate-closed.wav");

    const std::int64_t scheduled = slateLoopSample(host) + 2 * kSampleRate; // 2 s ahead
    (void)host.call("schedule.upload", slateEntryAt(scheduled, 1, 0x00C9C105u));
    (void)host.call("editor.close");

    const std::vector<json> drawn = slateDrawnFor(host, 1, 5s);
    REQUIRE(drawn.size() == 1u);
    const json& params = drawn.front();
    INFO(params.dump());
    CHECK_FALSE(params.value("ok", true));
    CHECK(params.value("reason", std::string{}) == "editor_closed");
    CHECK(params.value("run", std::uint32_t{0}) == run);
    CHECK(params.value("scheduledSample", std::int64_t{-1}) == scheduled);
    REQUIRE(params.contains("drawnSample"));
    CHECK(params.at("drawnSample").is_null());

    // Past the slate's sample and its hold, then the stop: still exactly one report.
    std::this_thread::sleep_for(3s);
    (void)host.call("process.stop", json::object(), 60s);
    std::this_thread::sleep_for(200ms);
    CHECK(slateDrawnFor(host, 1, 0ms).size() == 1u);
}
