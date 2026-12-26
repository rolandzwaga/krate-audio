// The never-shown parent window (presentation_test_window.h). Not wrapped for the unity build: the macros of the Win32
// header must not reach another test file.

#include "presentation_test_window.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <objbase.h>

#include <stdexcept>
#include <string>

namespace ProfundumPluginTest {

namespace {

constexpr const wchar_t* kWindowClass = L"KrateProfundumPresentationTestParent";
constexpr int kOffDesktop = -32000;

/// COM on the main thread, as in a real host. VSTGUI creates its WIC factory once, when it is initialised, and an in-frame
/// menu needs it for its offscreen text context. An earlier case of the same process can initialise VSTGUI, so this runs
/// before main(). Never uninitialised: VSTGUI keeps the factory until the process exits (editor_screenshot.h,
/// initPlatformForShots).
[[maybe_unused]] const HRESULT kComReady = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

[[noreturn]] void failWithLastError(const char* call) {
    const DWORD error = GetLastError();
    throw std::runtime_error(std::string("NeverShownParentWindow: ") + call + " failed, error " +
                             std::to_string(error));
}

/// Registers the window class once per process.
void registerWindowClass() {
    static const bool registered = [] {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = DefWindowProcW;
        windowClass.hInstance = GetModuleHandleW(nullptr);
        windowClass.lpszClassName = kWindowClass;
        if (RegisterClassExW(&windowClass) == 0) {
            failWithLastError("RegisterClassExW");
        }
        return true;
    }();
    (void)registered;
}

[[nodiscard]] HWND createParentWindow() {
    registerWindowClass();
    HWND window = CreateWindowExW(0, kWindowClass, L"", WS_POPUP, kOffDesktop, kOffDesktop, 1, 1, nullptr, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
    if (window == nullptr) {
        failWithLastError("CreateWindowExW");
    }
    return window;
}

}  // namespace

NeverShownParentWindow::NeverShownParentWindow() : handle_(createParentWindow()) {}

NeverShownParentWindow::~NeverShownParentWindow() { DestroyWindow(static_cast<HWND>(handle_)); }

void NeverShownParentWindow::setClientSize(int width, int height) {
    if (SetWindowPos(static_cast<HWND>(handle_), nullptr, 0, 0, width, height,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) == 0) {
        failWithLastError("SetWindowPos");
    }
}

bool pumpUntil(const std::function<bool()>& predicate, std::chrono::milliseconds limit) {
    const auto deadline = std::chrono::steady_clock::now() + limit;
    for (;;) {
        if (predicate()) {
            return true;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        MSG message{};
        if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        } else {
            // Nothing waiting: sleep 1 ms, or less when a message arrives.
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 1, QS_ALLINPUT);
        }
    }
}

void dispatchWaitingMessages() {
    constexpr int kMost = 64;
    MSG message{};
    for (int i = 0; i < kMost && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != 0; ++i) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

}  // namespace ProfundumPluginTest
