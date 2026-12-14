#if defined(_WIN32)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "spike_window_controller.h"

#include "rpc_server.h"
#include "thread_log.h"

#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "public.sdk/samples/vst-hosting/editorhost/source/platform/iplatform.h"

#include <filesystem>
#include <string>

// Plan §3.2.7. Never run by an agent: window mode is a user lane (L1, DS2).

namespace KrateDemo::Probe {

using namespace Steinberg;
using Steinberg::Vst::EditorHost::IPlatform;
using Steinberg::Vst::EditorHost::IWindow;
using Steinberg::Vst::EditorHost::Size;

namespace {

bool operator==(const ViewRect& a, const ViewRect& b)
{
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

nlohmann::json sizeJson(const ViewRect& r)
{
    return {{"w", r.right - r.left}, {"h", r.bottom - r.top}};
}

std::string toUtf8(const std::wstring& wide)
{
    if (wide.empty())
        return {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr,
                                          nullptr);
    std::string out(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), bytes, nullptr, nullptr);
    return out;
}

// GetDpiForWindow / 96 (FR-047, P1-13); null when the window has no DPI (an invalid HWND gives 0).
nlohmann::json monitorScaleOf(HWND hwnd)
{
    const UINT dpi = GetDpiForWindow(hwnd);
    if (dpi == 0)
        return nullptr;
    return static_cast<double>(dpi) / static_cast<double>(USER_DEFAULT_SCREEN_DPI);
}

RpcError vstCallFailed(const char* call, tresult result)
{
    return RpcError{-32012, std::string("VST call failed: ") + call, {{"call", call}, {"tresult", result}}};
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// SpikeWindowController: editorhost.cpp:282-420.

SpikeWindowController::SpikeWindowController(const IPtr<IPlugView>& plugView, ThreadLog& log)
: log_(log), plugView_(plugView)
{
}

SpikeWindowController::~SpikeWindowController() noexcept = default;

void SpikeWindowController::onShow(IWindow& w)
{
    // editorhost.cpp:299-320, with the kill calls replaced by a recorded result (PD4).
    window_ = &w;
    if (!plugView_)
        return;

    const auto platformWindow = window_->getNativePlatformWindow();
    const tresult supported = plugView_->isPlatformTypeSupported(platformWindow.type);
    if (supported != kResultTrue) {
        attachResult_ = supported;
        attachCall_ = "isPlatformTypeSupported";
        log_.line("window_on_show", {{"attached", false}, {"call", attachCall_}, {"tresult", supported}});
        plugView_ = nullptr;
        return;
    }

    plugView_->setFrame(this);

    attachResult_ = plugView_->attached(platformWindow.ptr, platformWindow.type);
    attachCall_ = "attached";
    log_.line("window_on_show", {{"attached", attachResult_ == kResultTrue}, {"tresult", attachResult_}});
    if (attachResult_ != kResultTrue) {
        // Not attached: removed() must not be called, so the view is only unhooked.
        plugView_->setFrame(nullptr);
        plugView_ = nullptr;
    }
}

void SpikeWindowController::closePlugView()
{
    // editorhost.cpp:323-335; a failing removed() is logged, never IPlatform::kill (PD4).
    if (plugView_) {
        plugView_->setFrame(nullptr);
        const tresult removed = plugView_->removed();
        log_.line("plug_view_removed", {{"tresult", removed}});
        plugView_ = nullptr;
    }
    window_ = nullptr;
}

void SpikeWindowController::onClose(IWindow& /*w*/)
{
    // editorhost.cpp:338-346 closes the plug view and quits. The spike keeps its loop running (edge case "Editor closed
    // during a run"; quitting is stop's last step, plan §3.3).
    closePlugView();
    windowClosed_ = true;
    log_.line("window_on_close", nlohmann::json::object());
}

void SpikeWindowController::onResize(IWindow& /*w*/, Size newSize)
{
    // editorhost.cpp:349-362.
    if (plugView_) {
        ViewRect r{};
        r.right = newSize.width;
        r.bottom = newSize.height;
        ViewRect r2{};
        if (plugView_->getSize(&r2) == kResultTrue && !(r == r2))
            plugView_->onSize(&r);
    }
}

Size SpikeWindowController::constrainSize(IWindow& /*w*/, Size requestedSize)
{
    // editorhost.cpp:365-381.
    if (plugView_) {
        ViewRect r{};
        r.right = requestedSize.width;
        r.bottom = requestedSize.height;
        if (plugView_->checkSizeConstraint(&r) != kResultTrue) {
            requestedSize.width = r.right - r.left;
            requestedSize.height = r.bottom - r.top;
        }
    }
    return requestedSize;
}

void SpikeWindowController::onContentScaleFactorChanged(IWindow& /*window*/, float newScaleFactor)
{
    // editorhost.cpp:384-392 forwards this to setContentScaleFactor. The spike records it and does NOT forward it
    // (FR-047): the content scale stays 1.0 for every capture; the only scale calls are FR-044's explicit ones.
    offeredScale_ = newScaleFactor;
    log_.line("content_scale_offered", {{"value", newScaleFactor}, {"forwarded", false}});
}

tresult PLUGIN_API SpikeWindowController::resizeView(IPlugView* view, ViewRect* newSize)
{
    // editorhost.cpp:395-418, logged.
    const auto run = [&]() -> tresult {
        if (newSize == nullptr || view == nullptr || view != plugView_.get())
            return kInvalidArgument;
        if (!window_)
            return kInternalError;
        if (resizeViewRecursionGuard_)
            return kResultFalse;
        ViewRect r{};
        if (plugView_->getSize(&r) != kResultTrue)
            return kInternalError;
        if (r == *newSize)
            return kResultTrue;

        resizeViewRecursionGuard_ = true;
        const Size size{newSize->right - newSize->left, newSize->bottom - newSize->top};
        window_->resize(size);
        resizeViewRecursionGuard_ = false;
        if (plugView_->getSize(&r) != kResultTrue)
            return kInternalError;
        if (!(r == *newSize))
            plugView_->onSize(newSize);
        return kResultTrue;
    };
    const tresult result = run();
    log_.line("resize_view", {{"requested", newSize != nullptr ? sizeJson(*newSize) : nlohmann::json(nullptr)},
                              {"tresult", result}});
    return result;
}

std::optional<float> SpikeWindowController::offeredContentScale() const noexcept
{
    return offeredScale_;
}

const IPtr<IPlugView>& SpikeWindowController::plugView() const noexcept
{
    return plugView_;
}

tresult SpikeWindowController::attachResult() const noexcept
{
    return attachResult_;
}

const char* SpikeWindowController::attachCall() const noexcept
{
    return attachCall_;
}

bool SpikeWindowController::windowClosed() const noexcept
{
    return windowClosed_;
}

tresult PLUGIN_API SpikeWindowController::queryInterface(const TUID _iid, void** obj)
{
    // editorhost.cpp:69-80 (WindowController::queryInterface). The editorhost writes `this`, the address of its first
    // base (IWindowController); the IPlugFrame subobject is what the caller asked for, so it is cast explicitly.
    if (FUnknownPrivate::iidEqual(_iid, IPlugFrame::iid) || FUnknownPrivate::iidEqual(_iid, FUnknown::iid)) {
        *obj = static_cast<IPlugFrame*>(this);
        addRef();
        return kResultTrue;
    }
    if (window_)
        return window_->queryInterface(_iid, obj);
    *obj = nullptr;
    return kNoInterface;
}

uint32 PLUGIN_API SpikeWindowController::addRef()
{
    return 1000;
}

uint32 PLUGIN_API SpikeWindowController::release()
{
    return 1000;
}

// ---------------------------------------------------------------------------------------------------------------------
// EditorSession: editorhost.cpp:204-231 (App::createViewAndShow), on the UI thread.

EditorSession::EditorSession(ThreadLog& log) : log_(log) {}

nlohmann::json EditorSession::open(Vst::IEditController& controller, const std::string& title)
{
    if (window_)
        throw RpcError{-32010, "editor already open", nlohmann::json::object()};

    auto view = owned(controller.createView(Vst::ViewType::kEditor));
    if (!view)
        throw vstCallFailed("createView", kResultFalse);

    ViewRect initial{};
    const tresult sizeResult = view->getSize(&initial);
    if (sizeResult != kResultTrue)
        throw vstCallFailed("getSize", sizeResult);

    const bool canResize = view->canResize() == kResultTrue;
    const bool scaleSupportOffered = static_cast<bool>(U::cast<IPlugViewContentScaleSupport>(view));
    const auto viewRect = Vst::EditorHost::ViewRectToRect(initial);

    auto windowController = std::make_shared<SpikeWindowController>(view, log_);
    auto window = IPlatform::instance().createWindow(title, viewRect.size, canResize, windowController);
    if (!window)
        throw vstCallFailed("createWindow", kResultFalse);

    controller_ = windowController;
    window_ = window;
    // win32/window.cpp:255-261: show() offers the monitor scale (recorded, not forwarded), then onShow attaches the
    // view.
    window_->show();

    if (controller_->attachResult() != kResultTrue) {
        const char* call = controller_->attachCall();
        const tresult result = controller_->attachResult();
        destroyWindow();
        throw vstCallFailed(call, result);
    }

    ViewRect shown{};
    view->getSize(&shown);
    const auto hwndValue = static_cast<HWND>(hwnd());
    const auto monitorScale = monitorScaleOf(hwndValue);
    const auto offered = controller_->offeredContentScale();

    log_.line("editor_open", {{"title", title},
                              {"initialSize", sizeJson(initial)},
                              {"size", sizeJson(shown)},
                              {"canResize", canResize},
                              {"contentScaleOffered", scaleSupportOffered},
                              {"platformScaleOffered", offered ? nlohmann::json(*offered) : nlohmann::json(nullptr)},
                              {"monitorScale", monitorScale}});

    return {{"size", sizeJson(shown)},
            {"contentScaleOffered", scaleSupportOffered},
            {"monitorScale", monitorScale},
            {"forwardedScale", nullptr}}; // FR-047: the spike never forwards a scale
}

void EditorSession::destroyWindow()
{
    if (!window_)
        return;
    const auto hwndValue = static_cast<HWND>(window_->getNativePlatformWindow().ptr);
    if (controller_)
        controller_->closePlugView();
    // WM_CLOSE runs the SDK window's own close path (win32/window.cpp:180-184 -> closeImmediately, :227-234): hide,
    // leave the platform's window list (so IPlatform::quit no longer visits it) and onClose. That path never destroys
    // the HWND, so DestroyWindow follows.
    if (controller_ && !controller_->windowClosed())
        SendMessageW(hwndValue, WM_CLOSE, 0, 0);
    if (IsWindow(hwndValue))
        DestroyWindow(hwndValue);
    window_.reset();
    controller_.reset();
}

nlohmann::json EditorSession::close()
{
    if (!window_)
        throw RpcError{-32010, "editor not open", nlohmann::json::object()};
    const bool closedByWindowBefore = controller_ && controller_->windowClosed();
    destroyWindow();
    log_.line("editor_close", {{"closedByWindowBefore", closedByWindowBefore}});
    return {{"closed", true}, {"closedByWindowBefore", closedByWindowBefore}};
}

nlohmann::json EditorSession::info() const
{
    if (!isOpen())
        throw RpcError{-32010, "editor not open", nlohmann::json::object()};
    const auto hwndValue = static_cast<HWND>(hwnd());

    std::wstring title(static_cast<size_t>(GetWindowTextLengthW(hwndValue)) + 1, L'\0');
    title.resize(static_cast<size_t>(GetWindowTextW(hwndValue, title.data(), static_cast<int>(title.size()))));

    std::wstring className(256, L'\0'); // the longest class name is 256 characters (WNDCLASSEXW docs)
    className.resize(
        static_cast<size_t>(GetClassNameW(hwndValue, className.data(), static_cast<int>(className.size()))));

    std::wstring exePath(32768, L'\0');
    exePath.resize(GetModuleFileNameW(nullptr, exePath.data(), static_cast<DWORD>(exePath.size())));

    RECT client{};
    GetClientRect(hwndValue, &client);

    // No screen coordinates (Cross-Cutting "Semantic, never positional"): the client size only.
    return {{"title", toUtf8(title)},
            {"className", toUtf8(className)},
            {"exe", toUtf8(std::filesystem::path(exePath).filename().wstring())},
            {"clientSize", {{"w", client.right - client.left}, {"h", client.bottom - client.top}}},
            {"monitorScale", monitorScaleOf(hwndValue)}};
}

nlohmann::json EditorSession::contentScale(float factor)
{
    if (!isOpen())
        throw RpcError{-32010, "editor not open", nlohmann::json::object()};
    const auto& view = controller_->plugView();

    ViewRect before{};
    view->getSize(&before);

    // As editorhost.cpp:384-391, but only on an explicit request (FR-044, FR-047).
    const auto scaleSupport = U::cast<IPlugViewContentScaleSupport>(view);
    nlohmann::json result = nullptr;
    ViewRect after = before;
    if (scaleSupport) {
        const tresult tr = scaleSupport->setContentScaleFactor(factor);
        view->getSize(&after);
        scaleCalls_.push_back(ScaleCall{factor, tr, before.right - before.left, before.bottom - before.top,
                                        after.right - after.left, after.bottom - after.top});
        result = tr;
    }

    log_.line("content_scale", {{"factor", factor},
                                {"offered", static_cast<bool>(scaleSupport)},
                                {"tresult", result},
                                {"sizeBefore", sizeJson(before)},
                                {"sizeAfter", sizeJson(after)}});

    return {{"offered", static_cast<bool>(scaleSupport)},
            {"tresult", result},
            {"sizeBefore", sizeJson(before)},
            {"sizeAfter", sizeJson(after)}};
}

void* EditorSession::hwnd() const noexcept
{
    if (!isOpen())
        return nullptr;
    return window_->getNativePlatformWindow().ptr;
}

bool EditorSession::isOpen() const noexcept
{
    return window_ && controller_ && !controller_->windowClosed();
}

const std::vector<ScaleCall>& EditorSession::scaleCalls() const
{
    return scaleCalls_;
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
