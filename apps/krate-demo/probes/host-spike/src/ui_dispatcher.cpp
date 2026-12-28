#if defined(_WIN32)

#include "ui_dispatcher.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#include <deque>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

// The UI-thread hop of plan PD5. A message-only window (parent HWND_MESSAGE) "enables you to send and receive messages.
// It is not visible, has no z-order" (https://learn.microsoft.com/en-us/windows/win32/winmsg/window-features,
// "Message-Only Windows"). The editorhost loop (win32/platform.cpp:127-132) dispatches window messages only, so a
// PostThreadMessage would be dropped; a window message reaches this window's procedure. The posted message is in the
// WM_APP range, never an input message (FR-014, FR-064).

namespace KrateDemo::Probe {

namespace {

constexpr UINT kDrainMessage = WM_APP + 1;
constexpr wchar_t kWindowClass[] = L"KrateDemoProbeUiDispatcher";

} // namespace

struct UiDispatcher::State {
    DWORD uiThreadId = 0;
    HWND hwnd = nullptr;
    HINSTANCE instance = nullptr;
    bool classRegistered = false;

    std::mutex mutex;
    std::deque<std::function<void()>> queue; // guarded by mutex
    bool drainPosted = false;                // guarded by mutex: one WM_APP + 1 in flight at most

    // Runs on the UI thread only (the window's thread). Takes the whole queue, so a closure that posts again lands in
    // the next drain, and only one message is ever pending: the posted-message quota cannot be reached however many
    // closures the producers queue.
    void drain()
    {
        std::deque<std::function<void()>> batch;
        {
            std::lock_guard lock(mutex);
            batch.swap(queue);
            drainPosted = false;
        }
        for (auto& fn : batch) {
            // No C++ exception crosses the window procedure (plan §3.2.9). The RPC server wraps its own handlers; this
            // catches anything else a closure lets through.
            try {
                fn();
            } catch (const std::exception& e) {
                std::fprintf(stderr, "UiDispatcher: closure threw: %s\n", e.what());
                std::fflush(stderr);
            } catch (...) {
                std::fprintf(stderr, "UiDispatcher: closure threw a non-standard exception\n");
                std::fflush(stderr);
            }
        }
    }

    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        } else if (message == kDrainMessage) {
            if (auto* self = reinterpret_cast<State*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)))
                self->drain();
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
};

UiDispatcher::UiDispatcher() : state_(std::make_unique<State>())
{
    state_->uiThreadId = GetCurrentThreadId();
    state_->instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &State::windowProc;
    wc.hInstance = state_->instance;
    wc.lpszClassName = kWindowClass;
    if (RegisterClassExW(&wc) != 0)
        state_->classRegistered = true;
    else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("UiDispatcher: RegisterClassExW failed, error " + std::to_string(GetLastError()));

    state_->hwnd = CreateWindowExW(0, kWindowClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, state_->instance,
                                   state_.get());
    if (state_->hwnd == nullptr) {
        const DWORD error = GetLastError();
        if (state_->classRegistered)
            UnregisterClassW(kWindowClass, state_->instance);
        throw std::runtime_error("UiDispatcher: CreateWindowExW(HWND_MESSAGE) failed, error " + std::to_string(error));
    }
}

UiDispatcher::~UiDispatcher()
{
    // On the UI thread, after the producers (ipc, writer) have stopped. Closures still queued are dropped.
    if (state_->hwnd != nullptr) {
        SetWindowLongPtrW(state_->hwnd, GWLP_USERDATA, 0);
        DestroyWindow(state_->hwnd);
    }
    if (state_->classRegistered)
        UnregisterClassW(kWindowClass, state_->instance);
}

void UiDispatcher::post(std::function<void()> fn)
{
    bool needPost = false;
    {
        std::lock_guard lock(state_->mutex);
        state_->queue.push_back(std::move(fn));
        if (!state_->drainPosted) {
            state_->drainPosted = true;
            needPost = true;
        }
    }
    if (needPost && PostMessageW(state_->hwnd, kDrainMessage, 0, 0) == 0) {
        const DWORD error = GetLastError();
        {
            std::lock_guard lock(state_->mutex);
            state_->drainPosted = false; // the next post tries again
        }
        throw std::runtime_error("UiDispatcher: PostMessageW(WM_APP + 1) failed, error " + std::to_string(error));
    }
}

bool UiDispatcher::isUiThread() const noexcept
{
    return GetCurrentThreadId() == state_->uiThreadId;
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
