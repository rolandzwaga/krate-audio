// Krate Demo host: the eight presentation.* methods and the wait (specs/krate-demo-phase12 plan §3.2, §3.4; FR-009 to
// FR-013). A wait is a continuation of RpcServer (addPending / completePending) and blocks no thread. Its deadline is
// noticed on the IPC thread through one atomic and answered on the UI thread, so all waiter data stays on one thread
// (PD4). completePending answers by identifier once, so no waiter answers twice.
#pragma once

#include "errors.h"
#include "presentation_bridge.h"
#include "protocol.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <vector>

namespace Krate::DemoHost {

class RpcServer;
class UiDispatcher;

class PresentationMethods {
public:
    PresentationMethods(PresentationBridge& bridge, UiDispatcher& dispatcher);
    PresentationMethods(const PresentationMethods&) = delete;
    PresentationMethods& operator=(const PresentationMethods&) = delete;

    void bind(RpcServer& server) noexcept;
    // UI thread. nullopt: the request became a continuation (only presentation.waitForOperation).
    [[nodiscard]] std::optional<Outcome<nlohmann::json>> handle(const Request& request);
    void onOperationEnded(Pres::OperationId id); // completes the waiters of id
    void pollOnIpc();                            // IPC thread: reads earliestDeadlineNs_, posts expireWaiters()
    void expireWaiters();                        // UI thread: answers "timed_out" with the last status
    void failWaiters();                          // on detach: `presentation_transport_failed`

private:
    struct Waiter {
        nlohmann::json requestId;
        Pres::OperationId operation;
        std::int64_t deadlineNs;
    };

    std::optional<Outcome<nlohmann::json>> waitForOperation(const Request& request); // FR-011, the four steps of §3.2
    // Removes and returns the waiters `matches` accepts, and sets earliestDeadlineNs_ to the earliest one left.
    std::vector<Waiter> takeWaiters(const std::function<bool(const Waiter&)>& matches);

    PresentationBridge& bridge_;
    UiDispatcher& dispatcher_;
    RpcServer* server_ = nullptr;
    std::vector<Waiter> waiters_;                                                            // UI thread
    std::atomic<std::int64_t> earliestDeadlineNs_{std::numeric_limits<std::int64_t>::max()}; // max: no waiter
    std::atomic<bool> expiryPosted_{false};
};

} // namespace Krate::DemoHost
