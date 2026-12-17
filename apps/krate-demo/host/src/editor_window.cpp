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

#include "editor_window.h"

#include "host_log.h"
#include "plugin_ui_calls.h"
#include "rpc_server.h"

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/win32/window.h"

#include <commctrl.h>

#include <cmath>
#include <utility>

namespace Krate::DemoHost {

namespace {

using Steinberg::Vst::EditorHost::IWindow;
using Steinberg::Vst::EditorHost::Size;
using Steinberg::Vst::EditorHost::Window;
using json = nlohmann::json;

constexpr UINT_PTR kSubclassId = 1; // the one subclass this host installs on its editor window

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
    : ui_(ui), server_(server), log_(log), instance_(instance)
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

} // namespace Krate::DemoHost
