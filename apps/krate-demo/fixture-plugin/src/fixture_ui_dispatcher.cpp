// Krate Demo fixture: the UI dispatcher (plan §3.3 row fixture_ui_dispatcher, "Drain and re-entry"; FR-030).
// The lock is held for the queue update only: takeAll hands the batch back with the lock released, so the provider
// applies with no fixture lock held and a nested drain on the UI thread never re-locks a mutex its thread holds.

#include "fixture_ui_dispatcher.h"

#include <mutex>
#include <utility>

namespace Krate::DemoFixture {

FixtureUiDispatcher::PushResult FixtureUiDispatcher::push(FixtureQueuedOperation&& operation) noexcept {
    const std::scoped_lock lock(mutex_);
    // A cancelled entry keeps its slot until the drain sends its event, so it counts here (plan §3.3 capacity rule).
    if (entries_.size() >= kCapacity)
        return PushResult::Full;
    entries_.push_back(std::move(operation));
    return PushResult::Queued;
}

bool FixtureUiDispatcher::markCancelled(OperationId id) noexcept {
    const std::scoped_lock lock(mutex_);
    for (FixtureQueuedOperation& entry : entries_) {
        if (entry.id != id)
            continue;
        if (entry.cancelled)
            return false;
        entry.cancelled = true;   // in place: no new slot
        return true;
    }
    return false;   // never queued, or already taken by a drain
}

std::vector<FixtureQueuedOperation> FixtureUiDispatcher::takeAll() noexcept {
    std::vector<FixtureQueuedOperation> batch;
    {
        const std::scoped_lock lock(mutex_);
        batch.swap(entries_);
    }
    return batch;
}

std::size_t FixtureUiDispatcher::size() const noexcept {
    const std::scoped_lock lock(mutex_);
    return entries_.size();
}

FixtureTrackedMutex& FixtureUiDispatcher::mutexForTests() noexcept {
    return mutex_;
}

} // namespace Krate::DemoFixture
