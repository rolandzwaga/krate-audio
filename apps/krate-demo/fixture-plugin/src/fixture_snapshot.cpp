// Krate Demo fixture: the published presentation snapshot (plan §3.3 row fixture_snapshot; FR-030; DS9). Readers copy
// the pointer under the lock; a publish builds the new snapshot before it takes the lock and releases the old one after
// it has let the lock go, so the lock is held for the pointer copy or the swap only. The audio thread never calls it.

#include "fixture_snapshot.h"

#include <mutex>
#include <utility>

namespace Krate::DemoFixture {

std::shared_ptr<const FixtureSnapshotData> FixturePresentationSnapshot::current() const noexcept {
    const std::scoped_lock lock(mutex_);
    return data_;
}

void FixturePresentationSnapshot::publish(FixtureSnapshotData data) noexcept {
    std::shared_ptr<const FixtureSnapshotData> next = std::make_shared<FixtureSnapshotData>(std::move(data));
    {
        const std::scoped_lock lock(mutex_);
        data_.swap(next);
    }
    // next now holds the previous snapshot; it is released here, outside the lock.
}

FixtureTrackedMutex& FixturePresentationSnapshot::mutexForTests() noexcept {
    return mutex_;
}

} // namespace Krate::DemoFixture
