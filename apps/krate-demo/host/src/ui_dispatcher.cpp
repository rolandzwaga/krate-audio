// Krate Demo host: runs closures on the UI thread (plan §3.7, §3.6 "50 ms pump tick"; FR-004, DS11 `uiPumpNs`).
//
// The model is the Phase 1 spike's apps/krate-demo/probes/host-spike/src/ui_dispatcher.cpp (read, never compiled in).
// A message-only window (parent HWND_MESSAGE) "enables you to send and receive messages. It is not visible, has no
// z-order" (https://learn.microsoft.com/en-us/windows/win32/winmsg/window-features, "Message-Only Windows"). The
// editorhost loop dispatches window messages only (extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/
// platform/win32/platform.cpp:126-131, GetMessage(&msg, nullptr, 0, 0) then DispatchMessage), so a PostThreadMessage
// would be dropped; a window message reaches this window's procedure. The posted message is in the WM_APP range and the
// tick is a WM_TIMER, never an input message (FR-088).
//
// The pump tick: SetTimer(hwnd, id, 50, nullptr) posts WM_TIMER with wParam = id to the window's procedure
// (https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-settimer, "Parameters" lpTimerFunc and
// "Remarks", updated 2025-07-01), so an idle UI thread still advances lastPumpNs (DS11's uiPumpNs). Every drain and
// every tick writes it; the tick then runs TestSeams::onUiTick when a test set it (the holdUi hook).
//
// One WM_APP + 1 is in flight at most (drainPosted), so the posted-message quota is never reached however many closures
// the producers queue. A drain takes the whole queue, so a closure that posts again lands in the next drain and the UI
// loop keeps pumping between them. A drain entered again from a nested message loop inside a closure runs nothing: the
// outer drain keeps post order and re-posts for what arrived meanwhile.

#include "ui_dispatcher.h"

#include "host_clock.h"
#include "host_sync.h"
#include "test_seams.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <cassert>
#include <deque>
#include <exception>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace Krate::DemoHost {

namespace {

constexpr UINT kDrainMessage = WM_APP + 1;
constexpr UINT_PTR kPumpTimerId = 1;
constexpr UINT kPumpTickMs = 50; // plan §3.6 "50 ms SetTimer tick"
constexpr wchar_t kWindowClass[] = L"KrateDemoHostUiDispatcher";

} // namespace

struct UiDispatcher::State {
    // Written on the UI thread only.
    DWORD uiThreadId = 0;
    HINSTANCE instance = nullptr;
    bool classRegistered = false;
    bool draining = false;

    std::atomic<std::int64_t> lastPumpNs{0};
    std::atomic<std::uint64_t> refusedOnAudio{0}; // posts refused on the audio thread, reported at the next tick

    // FR-083: diagnostics go to the sink (the host log), never to stderr; set before the window exists.
    std::function<void(std::string_view)> sink;

    // Any thread except audio. A sink that throws loses the line, never the caller.
    void report(std::string_view line) const noexcept
    {
        if (!sink)
            return;
        try {
            sink(line);
        } catch (...) { // NOLINT(bugprone-empty-catch) a diagnostic must not end the drain or the teardown
        }
    }

    sync::Mutex mutex;
    HWND hwnd = nullptr;                      // guarded by mutex (post reads it on other threads)
    bool destroyed = false;                   // guarded by mutex
    bool drainPosted = false;                 // guarded by mutex: one WM_APP + 1 in flight at most
    std::deque<std::function<void()>> queue;  // guarded by mutex

    // Any thread except audio. Posts WM_APP + 1 when the window exists, closures wait and none is in flight. A failed
    // post leaves drainPosted false, so the next post or pump tick tries again.
    void ensureDrainPosted()
    {
        HWND target = nullptr;
        {
            const sync::Lock lock(mutex);
            if (hwnd == nullptr || queue.empty() || drainPosted)
                return;
            drainPosted = true;
            target = hwnd;
        }
        if (PostMessageW(target, kDrainMessage, 0, 0) == 0) {
            const DWORD error = GetLastError();
            {
                const sync::Lock lock(mutex);
                drainPosted = false;
            }
            report("UiDispatcher: PostMessageW(WM_APP + 1) failed, error " + std::to_string(error) +
                   "; the next post or pump tick retries");
        }
    }

    // No C++ exception crosses the window procedure: a closure or hook that throws is logged and the drain goes on.
    void runGuarded(const std::function<void()>& fn) const
    {
        try {
            fn();
        } catch (const std::exception& e) {
            report(std::string("UiDispatcher: closure threw: ") + e.what());
        } catch (...) {
            report("UiDispatcher: closure threw a non-standard exception");
        }
    }

    // UI thread (the window's thread).
    void drain()
    {
        if (draining) {
            // A nested message loop inside a running closure dispatched this message. The outer drain re-posts.
            const sync::Lock lock(mutex);
            drainPosted = false;
            return;
        }
        lastPumpNs.store(steadyNowNs(), std::memory_order_release);
        std::deque<std::function<void()>> batch;
        {
            const sync::Lock lock(mutex);
            batch.swap(queue);
            drainPosted = false;
        }
        draining = true;
        for (const auto& fn : batch)
            runGuarded(fn);
        draining = false;
        batch.clear(); // the closures are destroyed here, on the UI thread, outside the lock
        ensureDrainPosted();
    }

    // UI thread: the 50 ms pump tick.
    void tick()
    {
        lastPumpNs.store(steadyNowNs(), std::memory_order_release);
        if (const std::uint64_t refused = refusedOnAudio.exchange(0, std::memory_order_acq_rel); refused > 0) {
            report("UiDispatcher: " + std::to_string(refused) +
                   " post(s) refused on the audio thread; the closures were dropped");
        }
        if (auto* hook = testSeams().onUiTick.load(std::memory_order_acquire); hook != nullptr)
            runGuarded(hook);
        ensureDrainPosted();
    }

    static LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE) {
            // NOLINTNEXTLINE(performance-no-int-to-ptr): Win32 hands the pointer back as an integer (LPARAM / LONG_PTR / DWORD_PTR)
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        } else if (message == kDrainMessage) {
            // NOLINTNEXTLINE(performance-no-int-to-ptr): Win32 hands the pointer back as an integer (LPARAM / LONG_PTR / DWORD_PTR)
            if (auto* self = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA)); self != nullptr)
                self->drain();
            return 0;
        } else if (message == WM_TIMER && wParam == kPumpTimerId) {
            // NOLINTNEXTLINE(performance-no-int-to-ptr): Win32 hands the pointer back as an integer (LPARAM / LONG_PTR / DWORD_PTR)
            if (auto* self = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA)); self != nullptr)
                self->tick();
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
};

UiDispatcher::UiDispatcher() : state_(std::make_unique<State>()) {}

UiDispatcher::~UiDispatcher()
{
    try {
        if (state_->uiThreadId == GetCurrentThreadId()) {
            destroyOnUiThread();
            return;
        }
        // Off the window's thread DestroyWindow cannot destroy it
        // (https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-destroywindow, "Remarks"): detach
        // the state, so a late WM_APP + 1 or WM_TIMER finds no dispatcher; the window goes with its thread.
        const sync::Lock lock(state_->mutex);
        if (state_->hwnd != nullptr) {
            SetWindowLongPtrW(state_->hwnd, GWLP_USERDATA, 0);
            state_->report("UiDispatcher: destroyed off its UI thread before destroyOnUiThread");
        }
    } catch (...) {
        state_->report("UiDispatcher: teardown threw");
    }
}

void UiDispatcher::setDiagnosticSink(std::function<void(std::string_view)> sink)
{
    state_->sink = std::move(sink);
}

void UiDispatcher::createOnUiThread()
{
    State& state = *state_;
    {
        const sync::Lock lock(state.mutex);
        if (state.hwnd != nullptr || state.destroyed)
            return;
    }
    state.uiThreadId = GetCurrentThreadId();
    state.instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &State::windowProc;
    wc.hInstance = state.instance;
    wc.lpszClassName = kWindowClass;
    if (RegisterClassExW(&wc) != 0)
        state.classRegistered = true;
    else if (const DWORD error = GetLastError(); error != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("UiDispatcher: RegisterClassExW failed, error " + std::to_string(error));

    HWND window = CreateWindowExW(0, kWindowClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, state.instance, &state);
    if (window == nullptr || SetTimer(window, kPumpTimerId, kPumpTickMs, nullptr) == 0) {
        const DWORD error = GetLastError();
        const char* what = window == nullptr ? "CreateWindowExW(HWND_MESSAGE)" : "SetTimer";
        if (window != nullptr) {
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            DestroyWindow(window);
        }
        if (state.classRegistered) {
            UnregisterClassW(kWindowClass, state.instance);
            state.classRegistered = false;
        }
        throw std::runtime_error(std::string("UiDispatcher: ") + what + " failed, error " + std::to_string(error));
    }

    state.lastPumpNs.store(steadyNowNs(), std::memory_order_release);
    {
        const sync::Lock lock(state.mutex);
        state.hwnd = window;
    }
    state.ensureDrainPosted(); // closures posted before the window existed
}

void UiDispatcher::post(std::function<void()> fn)
{
    // FR-004: no presentation or UI operation is started from, or waits for, the audio thread. The refusal is counted
    // (no allocation there) and reported by the next pump tick on the UI thread (FR-083).
    const bool onAudioThread = sync::thisThreadRole() == sync::ThreadRole::Audio;
    assert(!onAudioThread && "UiDispatcher::post on the audio thread");
    if (onAudioThread) {
        state_->refusedOnAudio.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    bool dropped = false;
    {
        const sync::Lock lock(state_->mutex);
        if (state_->destroyed)
            dropped = true;
        else
            state_->queue.push_back(std::move(fn));
    }
    if (dropped) {
        state_->report("UiDispatcher: post after destroyOnUiThread; the closure is dropped");
        return;
    }
    state_->ensureDrainPosted();
}

std::int64_t UiDispatcher::lastPumpNs() const noexcept
{
    return state_->lastPumpNs.load(std::memory_order_acquire);
}

void UiDispatcher::destroyOnUiThread()
{
    State& state = *state_;
    HWND window = nullptr;
    std::deque<std::function<void()>> dropped;
    {
        const sync::Lock lock(state.mutex);
        if (state.destroyed)
            return;
        state.destroyed = true;
        window = state.hwnd;
        state.hwnd = nullptr;
        state.drainPosted = false;
        dropped.swap(state.queue);
    }
    if (window != nullptr) {
        KillTimer(window, kPumpTimerId);
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        DestroyWindow(window);
    }
    if (state.classRegistered) {
        // Fails while another dispatcher's window of the class exists; the class then stays registered, which is
        // harmless (the next RegisterClassExW reports ERROR_CLASS_ALREADY_EXISTS).
        UnregisterClassW(kWindowClass, state.instance);
        state.classRegistered = false;
    }
    if (!dropped.empty()) {
        state.report("UiDispatcher: " + std::to_string(dropped.size()) +
                     " queued closure(s) dropped at destroyOnUiThread");
    }
}

} // namespace Krate::DemoHost
