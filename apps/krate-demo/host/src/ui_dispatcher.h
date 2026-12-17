// Krate Demo host: runs closures on the UI thread (plan §3.7, §3.6 "50 ms pump tick"; FR-004, DS11 `uiPumpNs`).
// A message-only window (HWND_MESSAGE) created on the UI thread; post pushes under sync::Mutex and posts WM_APP + 1;
// a 50 ms SetTimer tick advances lastPumpNs on an idle UI thread and runs TestSeams::onUiTick when set.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

namespace Krate::DemoHost {

class UiDispatcher {
public:
    UiDispatcher();  // any thread; creates no window
    ~UiDispatcher(); // destroys the window only on its own thread (call destroyOnUiThread there first)
    UiDispatcher(const UiDispatcher&) = delete;
    UiDispatcher& operator=(const UiDispatcher&) = delete;

    // Before createOnUiThread: where the dispatcher's diagnostics go (FR-083: the host log, never stderr after
    // host.ready). Called on the thread that hit the condition, never the audio thread; without a sink they are dropped.
    void setDiagnosticSink(std::function<void(std::string_view)> sink);
    // UI thread, once: message-only window, 50 ms pump tick. Closures posted before it run on its first drain.
    // Throws std::runtime_error (with the Win32 error) when the window class, the window or the timer cannot be made.
    void createOnUiThread();
    // ipc / writer / ui; refuses (assert + count, reported at the next pump tick) on the audio thread. Closures run in
    // post order on the UI thread; one
    // that throws is caught and logged. After destroyOnUiThread the closure is dropped and logged.
    void post(std::function<void()> fn);
    [[nodiscard]] std::int64_t lastPumpNs() const noexcept; // steadyNowNs() of the last drain or tick; 0 before create
    // UI thread, idempotent: kills the tick, destroys the window, drops the closures still queued.
    void destroyOnUiThread();

private:
    friend struct HostTestAccess;

    struct State; // the window, the closure queue and the window procedure (ui_dispatcher.cpp)
    std::unique_ptr<State> state_;
};

} // namespace Krate::DemoHost
