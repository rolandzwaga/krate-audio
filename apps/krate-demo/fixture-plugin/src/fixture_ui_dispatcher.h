#pragma once
// Krate Demo fixture: the UI dispatcher (specs/krate-demo-phase3 plan §3.3 row fixture_ui_dispatcher, "Drain and
// re-entry"; FR-030). A bounded queue under a FixtureTrackedMutex: push and markCancelled from any non-audio thread,
// takeAll on the UI thread only. Capacity 512 = the non-terminal cap (256) plus up to 256 cancelled entries that keep
// their slot until the drain sends their event. Frozen.

#include "fixture_live_objects.h"
#include "fixture_test_seams.h"

#include "presentation/presentation_contract.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

namespace Krate::DemoFixture {

using Plugins::Presentation::ActionRequest;
using Plugins::Presentation::OperationId;
using Plugins::Presentation::OperationOptions;
using Plugins::Presentation::PresentationOperation;
using Plugins::Presentation::StateChangeRequest;

struct FixtureQueuedOperation {
    OperationId id = 0;
    PresentationOperation operation = PresentationOperation::PerformPresentationAction;
    std::variant<ActionRequest, StateChangeRequest, OperationOptions> request;
    std::chrono::steady_clock::time_point enqueued;
    std::chrono::steady_clock::time_point deadline;
    bool cancelled = false;
};

class FixtureUiDispatcher {
public:
    static constexpr std::size_t kCapacity = 512;
    enum class PushResult : std::uint8_t { Queued, Full };

    PushResult push(FixtureQueuedOperation&& operation) noexcept;   // any non-audio thread
    bool markCancelled(OperationId id) noexcept;                     // any non-audio thread; in place, no new slot
    std::vector<FixtureQueuedOperation> takeAll() noexcept;          // UI thread
    [[nodiscard]] std::size_t size() const noexcept;
    FixtureTrackedMutex& mutexForTests() noexcept;

private:
    mutable FixtureTrackedMutex mutex_;   // locked by the const readers too
    std::vector<FixtureQueuedOperation> entries_;   // guarded by mutex_; at most kCapacity, cancelled ones included
    FixtureLiveToken<FixtureLiveKind::Dispatcher> live_;
};

} // namespace Krate::DemoFixture
