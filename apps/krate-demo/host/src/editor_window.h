// Krate Demo host: the plugin editor's top-level window (plan §3.19, PD11; FR-070 to FR-078, FR-150, DS9, DS12).
// open: createView(kEditor) through PluginUiCalls, Window::make (window.cpp:60), attached(HWND), show. The window gets a
// SetWindowSubclass guard on the UI thread that answers WM_GETDPISCALEDSIZE and WM_DPICHANGED itself (logging the
// offered scale, resizing to the view's getSize), so the monitor scale is never forwarded to the view (FR-150).
// A host-initiated close (editor.close, state.apply / state.reset, the shutdown chain) sets hostClosePending_ first, so
// onClose reports byUser false; a user close emits editor.closed {byUser: true} once. No screen position is read,
// stored or reported anywhere. Every method without an open editor answers editor_unavailable (FR-076). Thread: UI.
//
// The window is the process loop's SlateTarget (specs/krate-demo-phase9 plan PD6, §3.14; FR-031, FR-032): it renders
// each uploaded slate ahead (prepareSlate), shows it through its SlateOverlay when the audio thread reached it, holds
// it with the WM_TIMER kSlateHoldTimerId, removes it and sends one slate.drawn per slate. acceptsSlates() is the one
// member read off the UI thread (an atomic, true while the editor is open).
#pragma once

#include "errors.h"
#include "process_loop.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/gui/iplugview.h"
#include "public.sdk/samples/vst-hosting/editorhost/source/platform/iwindow.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Steinberg::Vst::EditorHost {
class Window; // platform/win32/window.h, included by editor_window.cpp only
} // namespace Steinberg::Vst::EditorHost

namespace Krate::DemoHost {

class HostLog;
class PluginUiCalls;
class RpcServer;
class SlateOverlay; // slate_overlay.h, included by editor_window.cpp only

class EditorWindow final : public Steinberg::Vst::EditorHost::IWindowController,
                           public Steinberg::IPlugFrame,
                           public SlateTarget {
public:
    EditorWindow(PluginUiCalls& ui, RpcServer& server, HostLog& log, HINSTANCE instance);
    ~EditorWindow() noexcept override; // UI thread; an open editor is torn down without editor.closed
    EditorWindow(const EditorWindow&) = delete;
    EditorWindow& operator=(const EditorWindow&) = delete;

    Outcome<nlohmann::json> open(const std::string& title); // {width, height, contentScale}
    Outcome<nlohmann::json> close();                        // byUser false; {closed: true}
    Outcome<nlohmann::json> focus();                        // {visible, foreground}
    Outcome<nlohmann::json> setContentScale(double factor); // {width, height, contentScale}; ScaleOrigin::HostRequest
    Outcome<nlohmann::json> setSize(std::int32_t width, std::int32_t height); // {width, height, accepted} (FR-073)
    [[nodiscard]] nlohmann::json info() const;              // window.info's result (open: false when closed)
    [[nodiscard]] bool isOpen() const noexcept;
    [[nodiscard]] double contentScale() const noexcept;

    // IWindowController (iwindow.h:85-121)
    void onShow(Steinberg::Vst::EditorHost::IWindow& window) override;
    void onClose(Steinberg::Vst::EditorHost::IWindow& window) override; // byUser true when no host close is pending
    void onResize(Steinberg::Vst::EditorHost::IWindow& window, Steinberg::Vst::EditorHost::Size newSize) override;
    void onContentScaleFactorChanged(Steinberg::Vst::EditorHost::IWindow& window, float newScaleFactor) override; // log only
    Steinberg::Vst::EditorHost::Size constrainSize(Steinberg::Vst::EditorHost::IWindow& window,
                                                   Steinberg::Vst::EditorHost::Size requestedSize) override;

    // IPlugFrame: checkSizeConstraint, resize the window, onSize, log resize_view (FR-073)
    Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView* view, Steinberg::ViewRect* newSize) override;

    // FUnknown: the host owns the window; addRef / release return fixed values.
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override;
    Steinberg::uint32 PLUGIN_API addRef() override;
    Steinberg::uint32 PLUGIN_API release() override;

    // UI thread, once, before any run (HostApp::start): the loop a slate report reads its run number, the run's pacing
    // and the run's dropped signals from (PD6, tasks correction 6).
    void bindLoop(const ProcessLoop& loop) noexcept;

    // SlateTarget (process_loop.h, PD6)
    [[nodiscard]] bool acceptsSlates() const noexcept override;
    void prepareSlate(const SlateRequest& request) override;
    void slateReached(const SlateSignal& signal, const RunClock& clock) override;
    void runEnded(std::uint32_t run) override;

private:
    // A slate uploaded and not yet reached. `run` is the run it was uploaded for: the processing run, else the next.
    struct PreparedSlate {
        SlateRequest request{};
        std::uint32_t run = 0;
        std::int32_t width = 0;  // the client size it was rendered at (rendered only)
        std::int32_t height = 0;
        bool rendered = false;
    };
    // The slate on screen, until its hold ends (WM_TIMER), the next slate is reached or the editor closes.
    struct ShownSlate {
        SlateSignal signal{};
        RunClock clock{};
        std::int64_t drawnSample = 0;
    };

    void endShownSlate();    // remove, stamp, KillTimer, slate.drawn ok: true
    void endSlatesOnClose(); // PD6 "Editor closes": the shown slate ok, every prepared one editor_closed, release
    bool renderSlate(PreparedSlate& slate); // the overlay's surface at the current client size
    void reportSlate(std::uint32_t slateId, std::uint32_t run, std::int64_t scheduledSample,
                     std::optional<std::int64_t> drawnSample, std::optional<std::int64_t> removedSample, bool paced,
                     const char* reason); // reason nullptr = ok: true
    void logSlate(nlohmann::json fields);                           // host log line "slate", while notifyClose_
    void logCompositorFailure(std::uint32_t slateId, const char* step); // the overlay's HRESULT
    [[nodiscard]] std::uint32_t runForNewSlate() const;
    [[nodiscard]] bool loopPaced() const;

    friend struct HostTestAccess; // FR-078: the HWND for the test hook

    static LRESULT CALLBACK subclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                         DWORD_PTR refData); // PD11
    [[nodiscard]] HWND hwnd() const noexcept;                 // the open editor's top-level window, else nullptr
    [[nodiscard]] Steinberg::IPlugView* view() const noexcept; // the attached view, else nullptr (spec B-2, tests)

    void closeWindow();                 // Window::closeImmediately (-> onClose), then finishClose
    void finishClose();                 // after closeImmediately returned: remove the subclass, destroy the HWND
    void fitClientTo(std::int32_t width, std::int32_t height); // client area = width x height (SWP_NOMOVE)
    [[nodiscard]] Steinberg::ViewRect viewSize();              // the view's getSize (0 x 0 when it fails)
    [[nodiscard]] Steinberg::ViewRect clientSize() const;      // GetClientRect: a size, origin always 0, 0
    BOOL onGetDpiScaledSize(UINT dpi, SIZE* proposed);         // WM_GETDPISCALEDSIZE
    void onDpiChanged(UINT dpi);                               // WM_DPICHANGED: log, store, keep the view's size
    void recordOffer(UINT dpi, double scale);                  // monitor_scale_offer {offeredDpi, offeredScale}

    PluginUiCalls& ui_;
    RpcServer& server_;
    HostLog& log_;
    HINSTANCE instance_;
    std::shared_ptr<Steinberg::Vst::EditorHost::Window> window_; // from Window::make until finishClose
    HWND hwnd_ = nullptr;                                        // window_'s HWND, subclassed while open
    Steinberg::IPtr<Steinberg::IPlugView> view_;                 // attached while the editor is open
    double contentScale_ = 1.0;                                  // the scale the host set (FR-072)
    bool contentScaleSupported_ = false;                         // the view offers IPlugViewContentScaleSupport
    bool canResize_ = false;                                     // the view's canResize at open
    std::optional<double> offeredMonitorScale_;                  // the last OS offer, never applied (FR-074, FR-150)
    bool hostClosePending_ = false;
    bool notifyClose_ = true;      // false in the destructor: no editor.closed after the host is gone
    bool resizeViewGuard_ = false; // editorhost.cpp:409-412's recursion guard

    // The slate (PD6)
    const ProcessLoop* loop_ = nullptr;
    std::unique_ptr<SlateOverlay> overlay_;
    std::vector<PreparedSlate> preparedSlates_; // in upload order
    std::optional<ShownSlate> shownSlate_;
    std::atomic<bool> open_{false}; // acceptsSlates(): set at the end of a successful open, cleared first in onClose
};

} // namespace Krate::DemoHost
