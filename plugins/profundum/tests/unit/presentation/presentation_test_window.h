#pragma once

// ==============================================================================
// Profundum presentation tests - the never-shown parent window (Krate Demo Phase 11 T010)
// ==============================================================================
// Spec DS12: an editor case needs a real platform frame, so the editor is attached to a real window. The window is
// never visible and lies far outside the desktop, so no test shows anything or meets the user's pointer. The Win32
// header stays in the .cpp, the only presentation test file that includes it; the handle is a void*, as
// IPlugView::attached takes it.
// ==============================================================================

#include <chrono>
#include <functional>

namespace ProfundumPluginTest {

/// A top-level window that is never shown. Create, use and destroy it on one thread.
class NeverShownParentWindow {
public:
    NeverShownParentWindow();  // throws std::runtime_error when Windows refuses the window
    ~NeverShownParentWindow();

    NeverShownParentWindow(const NeverShownParentWindow&) = delete;
    NeverShownParentWindow& operator=(const NeverShownParentWindow&) = delete;
    NeverShownParentWindow(NeverShownParentWindow&&) = delete;
    NeverShownParentWindow& operator=(NeverShownParentWindow&&) = delete;

    /// The window has no border, so its client area is the whole window. Throws std::runtime_error on failure.
    void setClientSize(int width, int height);

    [[nodiscard]] void* handle() const noexcept { return handle_; }

private:
    void* handle_ = nullptr;
};

/// Dispatches this thread's messages until `predicate` holds (true) or `limit` has passed (false). Timers and
/// animations run meanwhile. The predicate is asked first, and again after every message.
[[nodiscard]] bool pumpUntil(const std::function<bool()>& predicate,
                             std::chrono::milliseconds limit = std::chrono::seconds(10));

/// Dispatches the messages that wait now and returns. At most 64, so that a timer that is always due cannot hold it.
void dispatchWaitingMessages();

}  // namespace ProfundumPluginTest
