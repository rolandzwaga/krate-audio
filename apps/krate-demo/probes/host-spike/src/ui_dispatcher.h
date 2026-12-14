// Krate Demo Phase 1 host spike: runs closures on the UI thread through a message-only window (PD5). Never shipped.
#pragma once

#include <functional>
#include <memory>

namespace KrateDemo::Probe {

class UiDispatcher {
public:
    UiDispatcher(); // constructed on the UI thread
    ~UiDispatcher();
    UiDispatcher(const UiDispatcher&) = delete;
    UiDispatcher& operator=(const UiDispatcher&) = delete;

    // From any thread except the audio thread.
    void post(std::function<void()> fn);
    [[nodiscard]] bool isUiThread() const noexcept;

private:
    struct State; // the window, the closure queue and the window procedure (ui_dispatcher.cpp)
    std::unique_ptr<State> state_;
};

} // namespace KrateDemo::Probe
