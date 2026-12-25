// Krate Demo host: the plugin editor's top-level window (plan §3.19, PD11; FR-070 to FR-078, FR-150, DS9, DS12).
//
// The editorhost Window (platform/win32/window.cpp) is used as it is, with two host rules on top:
// - Its procedure answers WM_GETDPISCALEDSIZE by forwarding the offered scale (window.cpp:185-207) and WM_DPICHANGED by
//   applying the suggested rectangle (:208-221). A SetWindowSubclass guard, installed on the UI thread, answers both
//   messages first, so neither reaches that procedure and no monitor scale reaches setContentScaleFactor (FR-150).
//   https://learn.microsoft.com/en-us/windows/win32/api/commctrl/nf-commctrl-setwindowsubclass (subclass on the owning
//   thread; remove the subclass before the window is destroyed, e.g. at WM_NCDESTROY),
//   https://learn.microsoft.com/en-us/windows/win32/hidpi/wm-getdpiscaledsize (wParam = the DPI, lParam = in/out SIZE,
//   TRUE = a size was computed; updated 2025-07-16),
//   https://learn.microsoft.com/en-us/windows/win32/hidpi/wm-dpichanged (wParam LOWORD = the new X DPI, return 0).
// - Window never destroys its HWND: closeImmediately hides it, leaves the platform's window list and calls onClose
//   (window.cpp:227-234). Both closes take that path (the user's WM_CLOSE through window.cpp:180-184, the host's by a
//   direct call), and finishClose then removes the subclass and destroys the HWND on the UI thread.
// Sizes only: no screen position is read, set (SWP_NOMOVE) or reported (DS12). On Windows a view's size is in pixels
// (iplugview.h:99). Every controller / view call goes through PluginUiCalls (plan §3.16).
//
// The slate (specs/krate-demo-phase9 plan PD6, PD3; FR-031, FR-032): the loop posts prepareSlate per uploaded slate
// and slateReached per signal the audio thread published; runEnded follows the stop's final drain. A slate is drawn
// only while the editor is open, by the SlateOverlay (PD1) on this top-level window, at the client size, and held by
// SetTimer(hwnd_, kSlateHoldTimerId, holdMs) (a timer message, never input). Each slate gets exactly one slate.drawn:
// ok: true after its removal (both samples stamped on the run's RunClock, PD3), or ok: false with editor_unavailable
// (reached with no open editor), editor_closed (prepared, not reached when the editor closed), not_reached /
// signal_overflow (prepared, not reached when its run ended; tasks correction 6) or compositor_failed (a D3D11 /
// DirectComposition / DWM call failed; its HRESULT is in the host log line "slate").

#include "editor_window.h"

#include "host_clock.h"
#include "host_log.h"
#include "plugin_ui_calls.h"
#include "rpc_server.h"
#include "slate_overlay.h"

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/win32/window.h"

#include <commctrl.h>
#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace Krate::DemoHost {

namespace {

using Steinberg::Vst::EditorHost::IWindow;
using Steinberg::Vst::EditorHost::Size;
using Steinberg::Vst::EditorHost::Window;
using json = nlohmann::json;

constexpr UINT_PTR kSubclassId = 1; // the one subclass this host installs on its editor window
constexpr UINT_PTR kSlateHoldTimerId = 0x534C; // PD6: the shown slate's hold; the only timer on this window
constexpr std::int64_t kNsPerSecond = 1'000'000'000;

// PD3: the sample a steady-clock stamp falls on. Realtime: startSample + floor(d / 1e9) * sr + round((d mod 1e9) * sr
// / 1e9), d = stamp - t0, the inverse of process_loop.cpp's offsetNs in integers (no overflow below 2^63 for runs
// under 13 h at 192 kHz). Unpaced: the end sample of the last block the audio thread had published (PD3).
[[nodiscard]] std::int64_t sampleAt(const RunClock& clock, std::int64_t stampNs) noexcept
{
    if (!clock.paced)
        return clock.lastBlockEndSample;
    const std::int64_t elapsed = std::max<std::int64_t>(stampNs - clock.t0Ns, 0);
    const auto rate = static_cast<std::int64_t>(clock.sampleRate);
    return clock.startSample + (elapsed / kNsPerSecond) * rate +
           ((elapsed % kNsPerSecond) * rate + kNsPerSecond / 2) / kNsPerSecond;
}

// An HRESULT as the host log shows it: "0x8007000E".
[[nodiscard]] std::string hresultText(HRESULT result)
{
    constexpr std::string_view kDigits = "0123456789ABCDEF";
    auto value = static_cast<std::uint32_t>(result);
    std::string text = "0x00000000";
    for (std::size_t i = text.size() - 1; i >= 2; --i) {
        text[i] = kDigits[value & 0xFu];
        value >>= 4u;
    }
    return text;
}

[[nodiscard]] Outcome<json> editorUnavailable()
{
    return Outcome<json>::failure(HostError{.name = HostErrorName::EditorUnavailable, .message = "no editor is open",
                                            .path = ""});
}

[[nodiscard]] Outcome<json> openFailed(std::string message)
{
    return Outcome<json>::failure(HostError{.name = HostErrorName::EditorUnavailable, .message = std::move(message),
                                            .path = ""});
}

[[nodiscard]] bool sameSize(const Steinberg::ViewRect& a, const Steinberg::ViewRect& b) noexcept
{
    return a.getWidth() == b.getWidth() && a.getHeight() == b.getHeight();
}

[[nodiscard]] bool sameSize(const Steinberg::ViewRect& a, std::int32_t width, std::int32_t height) noexcept
{
    return a.getWidth() == width && a.getHeight() == height;
}

// The outer window size for a client area of width x height at `dpi`, in the window's own styles.
[[nodiscard]] SIZE windowSizeFor(HWND hwnd, std::int32_t width, std::int32_t height, UINT dpi) noexcept
{
    RECT frame{.left = 0, .top = 0, .right = width, .bottom = height};
    const auto style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
    const auto exStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
    (void)AdjustWindowRectExForDpi(&frame, style, FALSE, exStyle, dpi);
    return SIZE{.cx = frame.right - frame.left, .cy = frame.bottom - frame.top};
}

} // namespace

EditorWindow::EditorWindow(PluginUiCalls& ui, RpcServer& server, HostLog& log, HINSTANCE instance)
    : ui_(ui), server_(server), log_(log), instance_(instance), overlay_(std::make_unique<SlateOverlay>())
{
}

EditorWindow::~EditorWindow() noexcept
{
    // HostApp::terminate runs the shutdown chain, which closes the editor first; this is the fallback. No editor.closed
    // and no log line: the protocol has ended (host.exiting is the last line, FR-087).
    if (window_ == nullptr)
        return;
    notifyClose_ = false;
    hostClosePending_ = true;
    closeWindow();
}

Outcome<json> EditorWindow::open(const std::string& title)
{
    if (isOpen())
        return Outcome<json>::failure(HostError{.name = HostErrorName::Unsupported,
                                                .message = "an editor is already open", .path = ""});
    if (!ui_.bound())
        return Outcome<json>::failure(HostError{.name = HostErrorName::NoPluginLoaded, .message = "no plugin is loaded",
                                                .path = ""});

    Steinberg::IPtr<Steinberg::IPlugView> view = Steinberg::owned(ui_.createEditorView());
    if (!view)
        return openFailed("the controller created no editor view");
    if (ui_.isPlatformTypeSupported(view.get(), Steinberg::kPlatformTypeHWND) != Steinberg::kResultTrue)
        return openFailed("the editor view does not support HWND");
    Steinberg::ViewRect initial{};
    if (ui_.getSize(view.get(), &initial) != Steinberg::kResultTrue)
        return openFailed("the editor view reported no size");

    canResize_ = ui_.canResize(view.get()) == Steinberg::kResultTrue;
    contentScaleSupported_ = ui_.supportsContentScale(view.get());
    contentScale_ = 1.0; // a new view starts at its own scale; only setContentScale changes it (FR-072)
    offeredMonitorScale_.reset();

    // The window holds its controller by shared_ptr (iwindow.h:97); HostApp owns this object, so the pointer owns
    // nothing.
    const std::shared_ptr<Steinberg::Vst::EditorHost::IWindowController> controller(
        static_cast<Steinberg::Vst::EditorHost::IWindowController*>(this),
        [](Steinberg::Vst::EditorHost::IWindowController*) noexcept {});
    window_ = std::static_pointer_cast<Window>(
        Window::make(title, Size{.width = initial.getWidth(),
                                 .height = initial.getHeight()}, canResize_, controller, instance_));
    if (window_ == nullptr)
        return openFailed("the editor window could not be created");
    hwnd_ = static_cast<HWND>(window_->getNativePlatformWindow().ptr);

    // PD11: on the UI thread, before anything can send the window a DPI message.
    if (SetWindowSubclass(hwnd_, &EditorWindow::subclassProc, kSubclassId, reinterpret_cast<DWORD_PTR>(this)) ==
        FALSE) {
        closeWindow();
        return openFailed("the editor window could not be subclassed");
    }

    // FR-070: square corners, or Windows 11 rounds the window and the desktop behind shows in the recording's corners.
    // Windows 10 has no such attribute and no round corners, so a failure changes nothing.
    // https://learn.microsoft.com/en-us/windows/win32/api/dwmapi/ne-dwmapi-dwm_window_corner_preference
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_DONOTROUND;
    (void)DwmSetWindowAttribute(hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof corners);

    // view_ is set before attached(), as editorhost.cpp's plugView is: VSTGUI sizes its frame inside attached() through
    // IPlugFrame::resizeView (vst3editor.cpp beforeSizeChange -> requestResize), and resizeView refuses a view it does
    // not know, which left a VSTGUI editor's frame at 0 x 0 (spec B-12).
    view_ = view;
    (void)ui_.setFrame(view.get(), static_cast<Steinberg::IPlugFrame*>(this));
    if (ui_.attached(view.get(), hwnd_, Steinberg::kPlatformTypeHWND) != Steinberg::kResultTrue) {
        (void)ui_.setFrame(view.get(), nullptr); // not attached, so removed() is never called
        view_ = nullptr;
        closeWindow(); // onClose sees no view: no editor.closed for an editor never opened
        return openFailed("the editor view could not be attached");
    }

    // Spec B-13: a host started hidden (the launcher's windowsHide puts SW_HIDE in its STARTUPINFO) has its first
    // ShowWindow call replaced by that command, whatever it asks for (ShowWindow, "nCmdShow": "ignored the first time
    // ShowWindow is called, if the program that launched the application provides a STARTUPINFO structure"). The
    // window is still hidden here, so this hide is a no-op that uses it up; window.focus's ShowWindow then shows.
    (void)ShowWindow(hwnd_, SW_HIDE);

    // window.cpp:255-261: offers the monitor scale to onContentScaleFactorChanged (logged, not forwarded), calls onShow,
    // shows the window.
    window_->show();
    // Spec B-14 (user ruling): topmost while open, so no window covers the editor during a capture. Windows refuses the
    // foreground to a background process while the user is active (ForegroundLockTimeout), so window.focus alone
    // cannot keep it in front. SWP_NOACTIVATE: the z-order only, never a focus change.
    (void)SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    const Steinberg::ViewRect shown = viewSize();
    fitClientTo(shown.getWidth(), shown.getHeight());

    log_.line("editor_open",
              {{"width", shown.getWidth()}, {"height", shown.getHeight()}, {"contentScale", contentScale_}});
    open_.store(true, std::memory_order_release); // PD6: schedule.upload accepts slate entries from here on
    return Outcome<json>::success(
        {{"width", shown.getWidth()}, {"height", shown.getHeight()}, {"contentScale", contentScale_}});
}

Outcome<json> EditorWindow::close()
{
    if (!isOpen())
        return editorUnavailable();
    hostClosePending_ = true; // onClose reports byUser false
    closeWindow();
    hostClosePending_ = false;
    return Outcome<json>::success({{"closed", true}});
}

Outcome<json> EditorWindow::focus()
{
    if (!isOpen())
        return editorUnavailable();
    // FR-071: request, then report what is observed; SetForegroundWindow may be denied.
    (void)ShowWindow(hwnd_, SW_SHOW);
    (void)BringWindowToTop(hwnd_);
    (void)SetForegroundWindow(hwnd_);
    return Outcome<json>::success(
        {{"visible", IsWindowVisible(hwnd_) != FALSE}, {"foreground", GetForegroundWindow() == hwnd_}});
}

Outcome<json> EditorWindow::setContentScale(double factor)
{
    if (!isOpen())
        return editorUnavailable();
    if (!contentScaleSupported_)
        return Outcome<json>::failure(
            HostError{.name = HostErrorName::Unsupported,
                      .message = "the editor view offers no IPlugViewContentScaleSupport", .path = ""});

    // The one route to setContentScaleFactor (FR-072, SC-050).
    const Steinberg::tresult result = ui_.setContentScaleFactor(view_.get(), static_cast<float>(factor),
                                                                PluginUiCalls::ScaleOrigin::HostRequest);
    if (result != Steinberg::kResultOk)
        return Outcome<json>::failure(HostError{.name = HostErrorName::Unsupported,
                                                .message = "setContentScaleFactor returned " + std::to_string(result),
                                                .path = ""});
    contentScale_ = factor;

    const Steinberg::ViewRect size = viewSize();
    fitClientTo(size.getWidth(), size.getHeight());
    return Outcome<json>::success(
        {{"width", size.getWidth()}, {"height", size.getHeight()}, {"contentScale", contentScale_}});
}

Outcome<json> EditorWindow::setSize(std::int32_t width, std::int32_t height)
{
    if (!isOpen())
        return editorUnavailable();

    // FR-073 (iplugview.h:106-121): a view that cannot resize keeps its size; only a request for that size is accepted.
    if (!canResize_) {
        const Steinberg::ViewRect current = viewSize();
        return Outcome<json>::success({{"width", current.getWidth()},
                                       {"height", current.getHeight()},
                                       {"accepted", sameSize(current, width, height)}});
    }

    Steinberg::ViewRect rect{0, 0, width, height};
    (void)ui_.checkSizeConstraint(view_.get(), &rect);
    fitClientTo(rect.getWidth(), rect.getHeight()); // WM_SIZE -> onResize -> onSize when the view's size differs
    Steinberg::ViewRect after = viewSize();
    if (!sameSize(after, rect)) {
        (void)ui_.onSize(view_.get(), &rect);
        after = viewSize();
    }
    if (!sameSize(clientSize(), after))
        fitClientTo(after.getWidth(), after.getHeight()); // the window shows the size the view accepted
    return Outcome<json>::success(
        {{"width", after.getWidth()}, {"height", after.getHeight()}, {"accepted", sameSize(after, width, height)}});
}

json EditorWindow::info() const
{
    const json offered = offeredMonitorScale_ ? json(*offeredMonitorScale_) : json(nullptr);
    if (!isOpen()) {
        return {{"open", false},
                {"visible", false},
                {"width", 0},
                {"height", 0},
                {"contentScale", contentScale_},
                {"contentScaleSupported", false},
                {"canResize", false},
                {"offeredMonitorScale", offered}};
    }
    const Steinberg::ViewRect client = clientSize();
    return {{"open", true},
            {"visible", IsWindowVisible(hwnd_) != FALSE},
            {"width", client.getWidth()},
            {"height", client.getHeight()},
            {"contentScale", contentScale_},
            {"contentScaleSupported", contentScaleSupported_},
            {"canResize", canResize_},
            {"offeredMonitorScale", offered}};
}

bool EditorWindow::isOpen() const noexcept
{
    return (view_ != nullptr) && window_ != nullptr && hwnd_ != nullptr;
}

double EditorWindow::contentScale() const noexcept
{
    return contentScale_;
}

void EditorWindow::onShow(IWindow& /*window*/)
{
    // The view is attached before show (plan §3.19), unlike editorhost.cpp:299-320, which attaches here.
}

void EditorWindow::onClose(IWindow& /*window*/)
{
    // Called by Window::closeImmediately (window.cpp:227-234) for a user's WM_CLOSE and for every host close.
    if (!view_)
        return; // the open failed before the view was attached: no editor was open
    endSlatesOnClose(); // PD6: every path of a close, before the view goes and finishClose destroys the window
    const bool byUser = !hostClosePending_;
    (void)ui_.setFrame(view_.get(), nullptr);
    (void)ui_.removed(view_.get());
    view_ = nullptr; // releases the view on the UI thread
    if (!notifyClose_)
        return;
    log_.line("editor_close", {{"byUser", byUser}});
    server_.notify("editor.closed", {{"byUser", byUser}}); // exactly one per close (FR-070)
}

void EditorWindow::onResize(IWindow& /*window*/, Size newSize)
{
    // editorhost.cpp:349-362.
    if (!view_)
        return;
    Steinberg::ViewRect requested{0, 0, newSize.width, newSize.height};
    Steinberg::ViewRect current{};
    if (ui_.getSize(view_.get(), &current) == Steinberg::kResultTrue && !sameSize(current, requested))
        (void)ui_.onSize(view_.get(), &requested);
}

void EditorWindow::onContentScaleFactorChanged(IWindow& /*window*/, float newScaleFactor)
{
    // Only Window::show calls this now (window.cpp:257): the subclass keeps both DPI messages from the window's own
    // procedure. The offer is logged and kept for window.info, never forwarded (PD11, FR-150).
    const double scale = newScaleFactor;
    recordOffer(static_cast<UINT>(std::lround(scale * USER_DEFAULT_SCREEN_DPI)), scale);
}

Size EditorWindow::constrainSize(IWindow& /*window*/, Size requestedSize)
{
    // editorhost.cpp:365-381 (a user's drag of a resizable window's border, window.cpp:154-179).
    if (!view_)
        return requestedSize;
    Steinberg::ViewRect rect{0, 0, requestedSize.width, requestedSize.height};
    if (ui_.checkSizeConstraint(view_.get(), &rect) != Steinberg::kResultTrue)
        return requestedSize;
    return Size{.width = rect.getWidth(), .height = rect.getHeight()};
}

Steinberg::tresult PLUGIN_API EditorWindow::resizeView(Steinberg::IPlugView* view, Steinberg::ViewRect* newSize)
{
    // FR-073: honoured as window.setSize is (checkSizeConstraint, the window, onSize), and logged. Checks as
    // editorhost.cpp:395-404.
    if (newSize == nullptr || view == nullptr || view != view_.get())
        return Steinberg::kInvalidArgument;
    if (hwnd_ == nullptr)
        return Steinberg::kInternalError;
    if (resizeViewGuard_)
        return Steinberg::kResultFalse;

    Steinberg::ViewRect rect = *newSize;
    (void)ui_.checkSizeConstraint(view_.get(), &rect);
    resizeViewGuard_ = true;
    fitClientTo(rect.getWidth(), rect.getHeight()); // WM_SIZE -> onResize -> onSize when the view's size differs
    resizeViewGuard_ = false;
    Steinberg::ViewRect after = viewSize();
    if (!sameSize(after, rect)) {
        (void)ui_.onSize(view_.get(), &rect);
        after = viewSize();
    }
    const bool accepted = sameSize(after, rect) && sameSize(clientSize(), rect);
    log_.line("resize_view", {{"width", rect.getWidth()}, {"height", rect.getHeight()}, {"accepted", accepted}});
    return accepted ? Steinberg::kResultTrue : Steinberg::kResultFalse;
}

Steinberg::tresult PLUGIN_API EditorWindow::queryInterface(const Steinberg::TUID iid, void** obj)
{
    // editorhost.cpp:69-81, with the IPlugFrame subobject written explicitly.
    if (obj == nullptr)
        return Steinberg::kInvalidArgument;
    if (Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::IPlugFrame::iid) ||
        Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::FUnknown::iid)) {
        *obj = static_cast<Steinberg::IPlugFrame*>(this);
        addRef();
        return Steinberg::kResultTrue;
    }
    *obj = nullptr;
    return Steinberg::kNoInterface;
}

Steinberg::uint32 PLUGIN_API EditorWindow::addRef()
{
    return 1;
}

Steinberg::uint32 PLUGIN_API EditorWindow::release()
{
    return 1;
}

LRESULT CALLBACK EditorWindow::subclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                            DWORD_PTR refData)
{
    // NOLINTNEXTLINE(performance-no-int-to-ptr): Win32 hands the pointer back as an integer (LPARAM / LONG_PTR / DWORD_PTR)
    auto* self = reinterpret_cast<EditorWindow*>(refData);
    switch (message) {
    case WM_GETDPISCALEDSIZE:
        // NOLINTNEXTLINE(performance-no-int-to-ptr): Win32 hands the pointer back as an integer (LPARAM / LONG_PTR / DWORD_PTR)
        return self->onGetDpiScaledSize(static_cast<UINT>(wParam), reinterpret_cast<SIZE*>(lParam));
    case WM_DPICHANGED:
        self->onDpiChanged(LOWORD(wParam)); // the suggested rectangle (lParam) is ignored and never reported
        return 0;
    case WM_CLOSE: {
        // The window manager's close (FR-070, FR-078): the editorhost procedure runs closeImmediately -> onClose
        // (window.cpp:180-184), then the HWND goes.
        const LRESULT result = DefSubclassProc(hwnd, message, wParam, lParam);
        if (self->hwnd_ == hwnd)
            self->finishClose();
        return result;
    }
    case WM_TIMER:
        if (wParam != kSlateHoldTimerId)
            break;
        // PD6: the shown slate's hold has ended (a timer message, never an input message).
        if (self->hwnd_ == hwnd)
            self->endShownSlate();
        else
            (void)KillTimer(hwnd, kSlateHoldTimerId);
        return 0;
    case WM_NCDESTROY:
        (void)RemoveWindowSubclass(hwnd, &EditorWindow::subclassProc, id);
        break;
    default:
        break;
    }
    return DefSubclassProc(hwnd, message, wParam, lParam);
}

HWND EditorWindow::hwnd() const noexcept
{
    return isOpen() ? hwnd_ : nullptr;
}

Steinberg::IPlugView* EditorWindow::view() const noexcept
{
    return view_.get();
}

void EditorWindow::closeWindow()
{
    const std::shared_ptr<Window> window = window_; // kept alive across closeImmediately
    if (window != nullptr)
        window->closeImmediately(); // hide, leave the platform's window list, onClose (window.cpp:227-234)
    finishClose();
}

void EditorWindow::finishClose()
{
    HWND hwnd = hwnd_;
    hwnd_ = nullptr;
    window_.reset(); // closeImmediately cleared the window's self reference and its GWLP_USERDATA
    if (hwnd == nullptr)
        return;
    (void)RemoveWindowSubclass(hwnd, &EditorWindow::subclassProc, kSubclassId);
    if (IsWindow(hwnd) != FALSE)
        (void)DestroyWindow(hwnd);
}

void EditorWindow::fitClientTo(std::int32_t width, std::int32_t height)
{
    if (hwnd_ == nullptr)
        return;
    UINT dpi = GetDpiForWindow(hwnd_);
    if (dpi == 0)
        dpi = USER_DEFAULT_SCREEN_DPI;
    const SIZE outer = windowSizeFor(hwnd_, width, height, dpi);
    (void)SetWindowPos(hwnd_, nullptr, 0, 0, outer.cx, outer.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

Steinberg::ViewRect EditorWindow::viewSize()
{
    Steinberg::ViewRect size{};
    if (!view_ || ui_.getSize(view_.get(), &size) != Steinberg::kResultTrue)
        return Steinberg::ViewRect{};
    return size;
}

Steinberg::ViewRect EditorWindow::clientSize() const
{
    RECT client{};
    if (hwnd_ == nullptr || GetClientRect(hwnd_, &client) == FALSE)
        return Steinberg::ViewRect{};
    return Steinberg::ViewRect{0, 0, client.right - client.left, client.bottom - client.top};
}

BOOL EditorWindow::onGetDpiScaledSize(UINT dpi, SIZE* proposed)
{
    // The window size that keeps the client area at the view's getSize at the new DPI: the view's size does not follow
    // the monitor (FR-150). FALSE (linear scaling) only when there is no view to measure.
    if (!view_ || proposed == nullptr || hwnd_ == nullptr)
        return FALSE;
    const Steinberg::ViewRect size = viewSize();
    *proposed = windowSizeFor(hwnd_, size.getWidth(), size.getHeight(), dpi);
    return TRUE;
}

void EditorWindow::onDpiChanged(UINT dpi)
{
    recordOffer(dpi, static_cast<double>(dpi) / static_cast<double>(USER_DEFAULT_SCREEN_DPI));
    if (!view_)
        return;
    // The content scale the host set stays; the client area returns to the view's size (DS9, FR-150).
    const Steinberg::ViewRect size = viewSize();
    fitClientTo(size.getWidth(), size.getHeight());
}

void EditorWindow::recordOffer(UINT dpi, double scale)
{
    offeredMonitorScale_ = scale;
    log_.line("monitor_scale_offer", {{"offeredDpi", dpi}, {"offeredScale", scale}});
}

// ==============================================================================================================
// The slate (PD6)
// ==============================================================================================================

void EditorWindow::bindLoop(const ProcessLoop& loop) noexcept
{
    loop_ = &loop;
}

bool EditorWindow::acceptsSlates() const noexcept
{
    return open_.load(std::memory_order_acquire);
}

void EditorWindow::prepareSlate(const SlateRequest& request)
{
    PreparedSlate slate{.request = request, .run = runForNewSlate()};
    if (open_.load(std::memory_order_relaxed) && hwnd_ != nullptr && !renderSlate(slate)) {
        // Reported now; the entry's later signal finds nothing prepared and is only logged (one report per slate).
        logCompositorFailure(request.slateId, "prepare");
        reportSlate(request.slateId, slate.run, request.scheduledSample, std::nullopt, std::nullopt, loopPaced(),
                    "compositor_failed");
        return;
    }
    preparedSlates_.push_back(slate);
}

void EditorWindow::slateReached(const SlateSignal& signal, const RunClock& clock)
{
    const auto found = std::find_if(preparedSlates_.begin(), preparedSlates_.end(), [&signal](const PreparedSlate& s) {
        return s.request.slateId == signal.slateId;
    });
    if (found == preparedSlates_.end()) {
        // Already reported (compositor_failed at prepare, or its run ended first): nothing more to send.
        logSlate({{"event", "unprepared"},
                  {"slateId", signal.slateId},
                  {"run", signal.run},
                  {"scheduledSample", signal.scheduledSample}});
        return;
    }
    PreparedSlate slate = *found;
    preparedSlates_.erase(found);

    endShownSlate(); // holds never overlap (PD3), but a late UI thread can see the next slate first

    if (!open_.load(std::memory_order_relaxed) || hwnd_ == nullptr) {
        reportSlate(signal.slateId, signal.run, signal.scheduledSample, std::nullopt, std::nullopt, clock.paced,
                    "editor_unavailable");
        return;
    }

    // Re-render when the client size changed since prepare (PD6 "Reached").
    const Steinberg::ViewRect client = clientSize();
    if (!slate.rendered || slate.width != client.getWidth() || slate.height != client.getHeight()) {
        if (!renderSlate(slate)) {
            logCompositorFailure(signal.slateId, "prepare");
            reportSlate(signal.slateId, signal.run, signal.scheduledSample, std::nullopt, std::nullopt, clock.paced,
                        "compositor_failed");
            return;
        }
    }

    const std::optional<std::int64_t> stamp = overlay_->show(signal.slateId);
    if (!stamp.has_value()) {
        logCompositorFailure(signal.slateId, "show");
        (void)overlay_->hide(); // leaves nothing in the tree; its own result does not change the report
        reportSlate(signal.slateId, signal.run, signal.scheduledSample, std::nullopt, std::nullopt, clock.paced,
                    "compositor_failed");
        return;
    }

    const std::int64_t drawnSample = sampleAt(clock, *stamp);
    logSlate({{"event", "drawn"},
              {"slateId", signal.slateId},
              {"run", signal.run},
              {"scheduledSample", signal.scheduledSample},
              {"appliedSample", signal.appliedSample},
              {"drawnSample", drawnSample},
              {"stampNs", std::to_string(*stamp)}});
    shownSlate_ = ShownSlate{.signal = signal, .clock = clock, .drawnSample = drawnSample};
    if (SetTimer(hwnd_, kSlateHoldTimerId, slate.request.holdMs, nullptr) == 0) {
        logSlate({{"event", "hold_timer_failed"},
                  {"slateId", signal.slateId},
                  {"error", static_cast<std::uint32_t>(GetLastError())}});
        endShownSlate(); // removed at once: still drawn, so still ok: true
    }
}

void EditorWindow::runEnded(std::uint32_t run)
{
    // PD6 "Run ends", after the stop's final drain: every slate prepared for this run (or an earlier one) and never
    // reached. A slate whose signal the full ring did not take is signal_overflow (tasks correction 6).
    const std::vector<std::uint32_t> dropped = loop_ != nullptr ? loop_->droppedSlateIds()
                                                                : std::vector<std::uint32_t>{};
    const bool paced = loopPaced();
    std::vector<PreparedSlate> kept;
    for (const PreparedSlate& slate : preparedSlates_) {
        if (slate.run > run) {
            kept.push_back(slate); // uploaded for the next run
            continue;
        }
        const bool overflowed = std::find(dropped.begin(), dropped.end(), slate.request.slateId) != dropped.end();
        reportSlate(slate.request.slateId, run, slate.request.scheduledSample, std::nullopt, std::nullopt, paced,
                    overflowed ? "signal_overflow" : "not_reached");
    }
    preparedSlates_ = std::move(kept);
}

void EditorWindow::endShownSlate()
{
    if (!shownSlate_.has_value())
        return;
    const ShownSlate shown = *shownSlate_;
    shownSlate_.reset();

    // PD6 timer order: remove, stamp, KillTimer, then slate.drawn.
    std::optional<std::int64_t> stamp = overlay_->hide();
    if (!stamp.has_value()) {
        logCompositorFailure(shown.signal.slateId, "hide");
        stamp = steadyNowNs(); // drawn, so ok: true (PD3); the removal is stamped when the failure was seen
    }
    if (hwnd_ != nullptr)
        (void)KillTimer(hwnd_, kSlateHoldTimerId);
    reportSlate(shown.signal.slateId, shown.signal.run, shown.signal.scheduledSample, shown.drawnSample,
                sampleAt(shown.clock, *stamp), shown.clock.paced, nullptr);
}

void EditorWindow::endSlatesOnClose()
{
    open_.store(false, std::memory_order_release); // first: schedule.upload refuses slate entries from here on
    endShownSlate();                               // ok: true, removed at the close (PD3)
    const bool paced = loopPaced();
    for (const PreparedSlate& slate : preparedSlates_)
        reportSlate(slate.request.slateId, slate.run, slate.request.scheduledSample, std::nullopt, std::nullopt, paced,
                    "editor_closed");
    preparedSlates_.clear();
    overlay_->release(); // target, visual, surfaces and devices, before finishClose destroys the window
}

bool EditorWindow::renderSlate(PreparedSlate& slate)
{
    const Steinberg::ViewRect client = clientSize();
    slate.width = client.getWidth();
    slate.height = client.getHeight();
    slate.rendered = overlay_->prepare(hwnd_, slate.request.slateId, slate.request.token, slate.width, slate.height);
    return slate.rendered;
}

void EditorWindow::reportSlate(std::uint32_t slateId, std::uint32_t run, std::int64_t scheduledSample,
                               std::optional<std::int64_t> drawnSample, std::optional<std::int64_t> removedSample,
                               bool paced, const char* reason)
{
    // PD3's members, closed; no screen position (DS9).
    const json params{{"slateId", slateId},
                      {"run", run},
                      {"scheduledSample", scheduledSample},
                      {"drawnSample", drawnSample.has_value() ? json(*drawnSample) : json(nullptr)},
                      {"removedSample", removedSample.has_value() ? json(*removedSample) : json(nullptr)},
                      {"paced", paced},
                      {"ok", reason == nullptr},
                      {"reason", reason != nullptr ? json(reason) : json(nullptr)}};
    if (!notifyClose_)
        return; // the destructor's close: the protocol has ended
    logSlate({{"event", "reported"}, {"params", params}});
    server_.notify("slate.drawn", params);
}

void EditorWindow::logSlate(json fields)
{
    if (notifyClose_)
        log_.line("slate", std::move(fields));
}

void EditorWindow::logCompositorFailure(std::uint32_t slateId, const char* step)
{
    logSlate({{"event", "compositor_failed"},
              {"slateId", slateId},
              {"step", step},
              {"hresult", hresultText(overlay_->lastError())}});
}

std::uint32_t EditorWindow::runForNewSlate() const
{
    // On the UI thread, where a run starts (beginStart) and ends (finishStopOnUi): an upload made while a run processes
    // is that run's, one made while stopped is the next start's.
    if (loop_ == nullptr)
        return 0;
    const auto run = loop_->stats().value("run", std::uint32_t{0});
    return loop_->processing() ? run : run + 1;
}

bool EditorWindow::loopPaced() const
{
    return loop_ != nullptr && loop_->config().pacing == ProcessConfig::Pacing::Realtime;
}

} // namespace Krate::DemoHost
