// Krate Demo fixture tests: the test-only definition of FixtureTestAccess (plan §3.3 "Seams compiled for tests only";
// tasks.md "Deviations", fixture_test_access.cpp). The fixture core declares it a friend and never defines it, so no seam
// is reachable from the bundle (DS6).
// It reads the frozen private members of the controller, provider, processor, dispatcher and snapshot (tasks.md T087).
// The controller owns its provider only between initialize and terminate (T091); outside that window seams() and the
// two locks answer process-wide placeholders and lastDrainThread() the default id, so a caller never dereferences null.

#include "fixture_test_support.h"

#include "fixture_overlays.h"
#include "fixture_provider.h"
#include "fixture_ui_thread_check.h"

#include <atomic>
#include <utility>

namespace Krate::DemoFixture {

namespace {

// Placeholders while FixtureController::provider_ is null (before initialize, after terminate).
FixtureTestSeams& placeholderSeams() {
    static FixtureTestSeams seams;
    return seams;
}

FixtureTrackedMutex& placeholderMutex() {
    static FixtureTrackedMutex mutex;
    return mutex;
}

} // namespace

void FixtureTestAccess::drain(FixtureController& controller) {
    controller.onUiTick();
}

// What the views show, as the controller's FixtureViewHost::readViews() reads them (UI thread).
FixtureViewState FixtureTestAccess::views(FixtureController& controller) {
    return static_cast<const FixtureViewHost&>(controller).readViews();
}

void FixtureTestAccess::setUidescPath(FixtureController& controller, std::string path) {
    controller.uidescPath_ = std::move(path);
}

FixtureTestSeams& FixtureTestAccess::seams(FixtureController& controller) {
    if (controller.provider_ == nullptr)
        return placeholderSeams();
    return controller.provider_->seams_;
}

std::thread::id FixtureTestAccess::lastDrainThread(FixtureController& controller) {
    if (controller.provider_ == nullptr)
        return {};
    return controller.provider_->lastDrainThread_;
}

float FixtureTestAccess::appliedGain(FixtureProcessor& processor) {
    return processor.appliedGain_.load(std::memory_order_relaxed);
}

std::uint64_t FixtureTestAccess::processCalls(FixtureProcessor& processor) {
    return processor.processCalls_.load(std::memory_order_relaxed);
}

const FixtureReceivedRecord& FixtureTestAccess::received(FixtureProcessor& processor) {
    return processor.received_;
}

// Only while the processor is not processing (plan §3.23 "stopped only").
void FixtureTestAccess::clearReceived(FixtureProcessor& processor) {
    FixtureReceivedRecord& record = processor.received_;
    record.pointCount.store(0, std::memory_order_relaxed);
    record.eventCount.store(0, std::memory_order_relaxed);
    record.overflow.store(0, std::memory_order_relaxed);
    // fill, not "= {}": the latter builds a ~1 MB temporary array on the stack.
    record.points.fill(FixtureReceivedPoint{});
    record.events.fill(FixtureReceivedEvent{});
}

std::uint64_t FixtureTestAccess::uiThreadViolations() {
    return FixtureUiThreadCheck::violations();
}

std::uint64_t FixtureTestAccess::checkedMutations() {
    return FixtureUiThreadCheck::checkedMutations();
}

// One view mutation on the calling thread, through a real mutation site of the controller's FixtureViewHost, which
// calls FixtureUiThreadCheck::checkMutation first (DS7). hideTooltip is idempotent, so the call changes nothing the
// case compares; the DS7 negative case makes it once on the UI thread and once from a second thread while the UI thread
// waits in join(), so the views are never touched by two threads at once.
void FixtureTestAccess::mutateFromThisThread(FixtureController& controller) {
    static_cast<FixtureViewHost&>(controller).hideTooltip();
}

FixtureTrackedMutex& FixtureTestAccess::snapshotLock(FixtureController& controller) {
    if (controller.provider_ == nullptr)
        return placeholderMutex();
    return controller.provider_->snapshot_.mutexForTests();
}

FixtureTrackedMutex& FixtureTestAccess::dispatcherLock(FixtureController& controller) {
    if (controller.provider_ == nullptr)
        return placeholderMutex();
    return controller.provider_->dispatcher_.mutexForTests();
}

int FixtureTestAccess::liveObjects(FixtureLiveKind kind) {
    return FixtureLiveObjects::count(kind);
}

int FixtureTestAccess::overlayPopupOpens() {
    return FixtureOverlayPopup::openCount();
}

int FixtureTestAccess::overlayPopupCloses() {
    return FixtureOverlayPopup::closeCount();
}

std::thread::id FixtureTestAccess::uiThread(FixtureController& controller) {
    return controller.uiThread_;
}

} // namespace Krate::DemoFixture
