#pragma once
// Krate Demo fixture: the published presentation snapshot (specs/krate-demo-phase3 plan §3.3 row fixture_snapshot; DS9).
// An immutable snapshot swapped under a FixtureTrackedMutex held for the swap only. It holds only elementState fields
// and no parameter value: gain and bypass live only in the host's parameter path (one parameter path). Frozen.

#include "fixture_test_seams.h"

#include "presentation/presentation_contract.h"

#include <memory>

namespace Krate::DemoFixture {

using Plugins::Presentation::PresentationState;

struct FixtureSnapshotData {
    PresentationState state;
    bool editorOpen = false;
};

class FixturePresentationSnapshot {
public:
    [[nodiscard]] std::shared_ptr<const FixtureSnapshotData> current() const noexcept;
    void publish(FixtureSnapshotData data) noexcept;
    FixtureTrackedMutex& mutexForTests() noexcept;

private:
    mutable FixtureTrackedMutex mutex_;   // locked by the const readers too
    std::shared_ptr<const FixtureSnapshotData> data_;   // guarded by mutex_; null until the first publish
};

} // namespace Krate::DemoFixture
