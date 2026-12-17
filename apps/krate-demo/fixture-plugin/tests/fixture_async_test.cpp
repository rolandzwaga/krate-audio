// Krate Demo fixture tests: asynchronous completion, timeout, cancellation, failure, operation records, the pending
// limit, queries from the snapshot and the nested drain (specs/krate-demo-phase3 tasks.md T066; plan §7.1 rows
// CompletedAfterApplied to NestedDrainDuringApply, §3.3 "Drain and re-entry"; FR-032, FR-041, FR-050, FR-051, FR-093,
// v0 FR-016, v0 FR-034, P3-05). Every case holds FixtureDs7DeltaGuard in the default mode (column DS7 = Δ) and calls
// requireStateEqualsViews after each drain that applied or ended its operations (column FR-052 = S). A case whose
// subject operation is never applied ends with one applied select, so the Δ bar is not vacuous. CompletedAfterApplied,
// FailurePaths, TimeoutPath and CancelPath print P3-05-RESULT lines, copied into
// specs/krate-demo/probes/records/P3-05/results.jsonl (plan §3.12 row P3-05).
// EXPECTED RED until T090 (provider) and T091 (controller) land.

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Presentation::ActionType;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationError;
using Presentation::PresentationEvent;

// The five elements of FR-004.
constexpr std::string_view kAsyncControlsTab = "main.controls_tab";
constexpr std::string_view kAsyncAboutTab = "main.about_tab";
constexpr std::string_view kAsyncModePopup = "controls.mode_popup";
constexpr std::string_view kAsyncGainControl = "controls.gain_control";
constexpr std::string_view kAsyncGainTooltip = "controls.gain_control.tooltip";

constexpr std::chrono::seconds kAsyncHangGuard{10};               // a hang guard, not a timing bar
constexpr std::chrono::milliseconds kAsyncApplyDelay{100};        // DS6 per-action apply delay
// The injected clock's first reading: any fixed point; the cases only ever advance it.
constexpr std::chrono::steady_clock::time_point kAsyncClockStart{std::chrono::hours{1}};

// ------------------------------------------------------------------------------
// Hang guard for UI-thread calls
// ------------------------------------------------------------------------------

// A drain or a query runs on the UI thread (the test thread), so a deadlock there cannot be failed from another thread:
// Catch2 assertions are not thread-safe in this build. The watcher ends the process with a named line when the guarded
// scope has not left within kAsyncHangGuard, so the shard goes red instead of hanging the gate.
class AsyncHangWatchdog {
public:
    explicit AsyncHangWatchdog(std::string what) : what_(std::move(what)), watcher_([this] { watch(); }) {}
    ~AsyncHangWatchdog() {
        {
            const std::scoped_lock lock(mutex_);
            done_ = true;
        }
        wake_.notify_all();
        watcher_.join();
    }
    AsyncHangWatchdog(const AsyncHangWatchdog&) = delete;
    AsyncHangWatchdog& operator=(const AsyncHangWatchdog&) = delete;

private:
    // noexcept: the watcher thread's body; a watchdog that cannot wait stops the run instead of std::terminate.
    void watch() noexcept {
        try {
            std::unique_lock lock(mutex_);
            if (wake_.wait_for(lock, kAsyncHangGuard, [this] { return done_; }))
                return;
            std::cerr << "HANG-GUARD " << what_ << " did not return within " << kAsyncHangGuard.count() << " s"
                      << '\n';
        } catch (...) {
            std::fputs("HANG-GUARD: the watchdog failed\n", stderr);
        }
        std::_Exit(EXIT_FAILURE);
    }

    std::string what_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool done_ = false;
    std::thread watcher_;   // last: starts after every member it reads exists
};

// ------------------------------------------------------------------------------
// Requests, statuses, events
// ------------------------------------------------------------------------------

Presentation::ActionRequest asyncAction(std::string_view elementId, ActionType action,
                                        std::optional<std::int64_t> timeoutMs = std::nullopt) {
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = action;
    request.timeoutMs = timeoutMs;
    return request;
}

bool isQueuedStatus(OperationStatus status) {
    return status == OperationStatus::Accepted || status == OperationStatus::Pending;
}

// The status sequence of one operation as the case saw it: the initial response, then each get_operation_status.
struct AsyncTrace {
    OperationId id = 0;
    std::vector<std::string> statuses;

    void see(OperationStatus status) {
        std::string name(Presentation::toWireName(status));
        if (statuses.empty() || statuses.back() != name)
            statuses.push_back(std::move(name));
    }
};

// get_operation_status for the traced operation; REQUIREs a record.
Presentation::OperationRecord asyncObserve(FixtureSession& session, AsyncTrace& trace) {
    const Presentation::OperationStatusResponse response = session.status(trace.id);
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.result.has_value());
    REQUIRE(requireValue(response.result).operationId == trace.id);
    trace.see(requireValue(response.result).status);
    return *response.result;
}

// Every event the host receiver recorded, decoded (the receiver decodes each document, T087).
std::vector<PresentationEvent> asyncEvents(FixtureSession& session) {
    std::vector<PresentationEvent> events;
    for (const FixtureRecordingReceiver::Record& record : session.receiver().records()) {
        INFO("event document: " << record.document);
        REQUIRE(record.event.has_value());
        events.push_back(*record.event);
    }
    return events;
}

bool asyncIsTerminal(const PresentationEvent& event) {
    return event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed;
}

std::vector<PresentationEvent> asyncEventsOf(const std::vector<PresentationEvent>& events, OperationId id,
                                             bool terminal) {
    std::vector<PresentationEvent> selected;
    for (const PresentationEvent& event : events) {
        if (event.operationId.has_value() && *event.operationId == id && asyncIsTerminal(event) == terminal)
            selected.push_back(event);
    }
    return selected;
}

std::vector<PresentationEvent> asyncTerminalEventsOf(FixtureSession& session, OperationId id) {
    return asyncEventsOf(asyncEvents(session), id, true);
}

const Presentation::ElementState* asyncElement(const Presentation::StateReport& report, std::string_view elementId) {
    for (const Presentation::ElementStateEntry& entry : report.state.elements) {
        if (entry.elementId == elementId)
            return &entry.state;
    }
    return nullptr;
}

// The published state, answered from the snapshot; REQUIREs an answer.
Presentation::StateReport asyncState(FixtureSession& session) {
    const Presentation::StateResponse response = session.state();
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.result.has_value());
    return *response.result;
}

// plan §3.12 row P3-05: case, operation, status sequence seen, terminal status and reason, terminal events counted.
void printAsyncResult(std::string_view caseName, std::string_view operation, const AsyncTrace& trace,
                      OperationStatus terminalStatus, const std::optional<PresentationError>& error,
                      std::size_t terminalEvents) {
    nlohmann::ordered_json row;
    row["case"] = caseName;
    row["operation"] = operation;
    row["operationId"] = trace.id;
    row["statusSequence"] = trace.statuses;
    row["terminalStatus"] = Presentation::toWireName(terminalStatus);
    row["terminalError"] = error.has_value() ? nlohmann::ordered_json(Presentation::toWireName(error->code))
                                             : nlohmann::ordered_json(nullptr);
    row["terminalReason"] = error.has_value() && error->reason.has_value() ? nlohmann::ordered_json(*error->reason)
                                                                          : nlohmann::ordered_json(nullptr);
    row["terminalEvents"] = terminalEvents;
    std::cout << "P3-05-RESULT " << row.dump() << '\n';
}

// Selects main.about_tab and drains it to completion: the applied select that keeps the Δ bar non-vacuous in a case
// whose subject operation is never applied. S after its drain.
void applyOneSelect(FixtureSession& session) {
    const Presentation::ActionResponse response = session.perform(asyncAction(kAsyncAboutTab, ActionType::Select));
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(isQueuedStatus(response.status));
    {
        const AsyncHangWatchdog watchdog("drain of the closing select");
        session.drain();
    }
    AsyncTrace trace{.id = response.operationId, .statuses = {}};
    REQUIRE(asyncObserve(session, trace).status == OperationStatus::Completed);
    REQUIRE(FixtureTestAccess::views(session.controller()).selectedTab == kAsyncAboutTab);
    requireStateEqualsViews(session);
}

} // namespace

// ------------------------------------------------------------------------------
// FR-032, FR-050: accepted / pending first, completed only once the views show the change
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_CompletedAfterApplied", "[krate-demo][fixture][async]") {
    FixtureDs7DeltaGuard guard;
    std::chrono::steady_clock::time_point now = kAsyncClockStart;   // outlives the session that reads it
    FixtureSession session;
    FixtureController& controller = session.controller();
    FixtureTestSeams& seams = FixtureTestAccess::seams(controller);
    seams.clock = [&now] { return now; };
    seams.applyDelay = kAsyncApplyDelay;
    session.openEditor();
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncControlsTab);

    const Presentation::ActionResponse response = session.perform(asyncAction(kAsyncAboutTab, ActionType::Select));
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.operationId >= 1u);
    AsyncTrace trace{.id = response.operationId, .statuses = {}};
    trace.see(response.status);
    REQUIRE(isQueuedStatus(response.status));   // through its response (FR-050)

    const Presentation::OperationRecord queued = asyncObserve(session, trace);
    REQUIRE(isQueuedStatus(queued.status));     // and through get_operation_status (FR-050)
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncControlsTab);

    // A drain before the delay has elapsed on the injected clock applies nothing and completes nothing.
    {
        const AsyncHangWatchdog watchdog("drain before the apply delay elapsed");
        session.drain();
    }
    const Presentation::OperationRecord beforeDelay = asyncObserve(session, trace);
    const FixtureViewState viewsBeforeDelay = FixtureTestAccess::views(controller);
    REQUIRE(viewsBeforeDelay.selectedTab == kAsyncControlsTab);
    REQUIRE(beforeDelay.status != OperationStatus::Completed);   // the views do not show the change yet
    REQUIRE(isQueuedStatus(beforeDelay.status));
    REQUIRE(asyncTerminalEventsOf(session, trace.id).empty());
    requireStateEqualsViews(session);

    now += kAsyncApplyDelay;
    {
        const AsyncHangWatchdog watchdog("drain after the apply delay elapsed");
        session.drain();
    }
    const Presentation::OperationRecord terminal = asyncObserve(session, trace);
    const std::vector<PresentationEvent> events = asyncEvents(session);
    const std::vector<PresentationEvent> terminalEvents = asyncEventsOf(events, trace.id, true);
    printAsyncResult("KrateDemoFixture_CompletedAfterApplied", "perform_presentation_action select main.about_tab",
                     trace, terminal.status, terminal.error, terminalEvents.size());

    REQUIRE(terminal.status == OperationStatus::Completed);
    REQUIRE_FALSE(terminal.error.has_value());
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncAboutTab);   // completed => the views show it

    // FR-032: the snapshot was published before completed was recorded, so a query now reports the applied state.
    const Presentation::StateReport report = asyncState(session);
    REQUIRE(report.state.selectedTab == std::optional<std::string>(std::string(kAsyncAboutTab)));
    const Presentation::ElementState* about = asyncElement(report, kAsyncAboutTab);
    REQUIRE(about != nullptr);
    REQUIRE(about->selected == std::optional<bool>(true));

    // One terminal event (action_completed), after every state event of the operation (contract rules 4 and 5).
    REQUIRE(terminalEvents.size() == 1u);
    REQUIRE(terminalEvents.front().type == EventType::ActionCompleted);
    REQUIRE(terminalEvents.front().status == std::optional<OperationStatus>(OperationStatus::Completed));
    const std::vector<PresentationEvent> stateEvents = asyncEventsOf(events, trace.id, false);
    REQUIRE_FALSE(stateEvents.empty());   // a real change emits its state events
    for (const PresentationEvent& event : stateEvents)
        REQUIRE(event.sequence < terminalEvents.front().sequence);
    requireStateEqualsViews(session);

    guard.requireClean();
}

// ------------------------------------------------------------------------------
// FR-041, FR-051: operation_timeout through the injected clock
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_TimeoutPath", "[krate-demo][fixture][async]") {
    constexpr std::int64_t kTimeoutMs = 50;
    FixtureDs7DeltaGuard guard;
    std::chrono::steady_clock::time_point now = kAsyncClockStart;
    FixtureSession session;
    FixtureController& controller = session.controller();
    FixtureTestSeams& seams = FixtureTestAccess::seams(controller);
    seams.clock = [&now] { return now; };
    seams.applyDelay = std::chrono::milliseconds{1000};   // far longer than the timeout: it never applies in time
    session.openEditor();

    const Presentation::ActionResponse response =
        session.perform(asyncAction(kAsyncAboutTab, ActionType::Select, kTimeoutMs));
    REQUIRE_FALSE(response.error.has_value());
    AsyncTrace trace{.id = response.operationId, .statuses = {}};
    trace.see(response.status);
    REQUIRE(isQueuedStatus(response.status));
    REQUIRE(isQueuedStatus(asyncObserve(session, trace).status));

    now += std::chrono::milliseconds{kTimeoutMs * 2};   // past timeoutMs, well before the apply delay
    {
        const AsyncHangWatchdog watchdog("drain past timeoutMs");
        session.drain();
    }
    const Presentation::OperationRecord terminal = asyncObserve(session, trace);
    const std::vector<PresentationEvent> events = asyncEvents(session);
    const std::vector<PresentationEvent> terminalEvents = asyncEventsOf(events, trace.id, true);
    printAsyncResult("KrateDemoFixture_TimeoutPath", "perform_presentation_action select main.about_tab timeoutMs 50",
                     trace, terminal.status, terminal.error, terminalEvents.size());

    REQUIRE(terminal.status == OperationStatus::Failed);
    REQUIRE(terminal.error.has_value());
    REQUIRE(requireValue(terminal.error).code == ErrorCode::OperationTimeout);
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncControlsTab);   // never applied
    REQUIRE(terminalEvents.size() == 1u);
    REQUIRE(terminalEvents.front().type == EventType::ActionFailed);
    REQUIRE(terminalEvents.front().status == std::optional<OperationStatus>(OperationStatus::Failed));
    REQUIRE(terminalEvents.front().error.has_value());
    REQUIRE(requireValue(terminalEvents.front().error).code == ErrorCode::OperationTimeout);
    REQUIRE(asyncEventsOf(events, trace.id, false).empty());   // nothing applied, no state event
    requireStateEqualsViews(session);

    // Once failed it stays failed: past the apply delay a further drain neither applies it nor sends a second event.
    now += std::chrono::milliseconds{2000};
    {
        const AsyncHangWatchdog watchdog("drain past the apply delay of the timed-out operation");
        session.drain();
    }
    REQUIRE(asyncObserve(session, trace).status == OperationStatus::Failed);
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncControlsTab);
    REQUIRE(asyncTerminalEventsOf(session, trace.id).size() == 1u);
    requireStateEqualsViews(session);

    seams.applyDelay = std::chrono::milliseconds{0};
    applyOneSelect(session);

    guard.requireClean();
}

// ------------------------------------------------------------------------------
// FR-051: cancel a pending operation; alreadyTerminal on a finished one; an unknown id
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_CancelPath", "[krate-demo][fixture][async]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    FixtureController& controller = session.controller();
    session.openEditor();

    // A pending operation: queued, and no drain has run, so it has not started applying.
    const Presentation::ActionResponse queued = session.perform(asyncAction(kAsyncAboutTab, ActionType::Select));
    REQUIRE_FALSE(queued.error.has_value());
    AsyncTrace cancelled{.id = queued.operationId, .statuses = {}};
    cancelled.see(queued.status);
    REQUIRE(isQueuedStatus(queued.status));

    const Presentation::CancelResponse cancel = session.cancel(cancelled.id);
    REQUIRE_FALSE(cancel.error.has_value());
    REQUIRE(cancel.result.has_value());
    REQUIRE(requireValue(cancel.result).operationId == cancelled.id);
    REQUIRE(requireValue(cancel.result).status == OperationStatus::Cancelled);
    REQUIRE_FALSE(requireValue(cancel.result).alreadyTerminal);
    const Presentation::OperationRecord afterCancel = asyncObserve(session, cancelled);
    REQUIRE(afterCancel.status == OperationStatus::Cancelled);
    REQUIRE(afterCancel.error.has_value());
    REQUIRE(requireValue(afterCancel.error).code == ErrorCode::OperationCancelled);
    // cancel_operation emits nothing itself; the cancelled operation's terminal event comes from the next drain.
    REQUIRE(asyncTerminalEventsOf(session, cancelled.id).empty());

    {
        const AsyncHangWatchdog watchdog("drain after cancel_operation");
        session.drain();
    }
    const std::vector<PresentationEvent> events = asyncEvents(session);
    const std::vector<PresentationEvent> cancelledEvents = asyncEventsOf(events, cancelled.id, true);
    const Presentation::OperationRecord cancelledRecord = asyncObserve(session, cancelled);
    printAsyncResult("KrateDemoFixture_CancelPath", "cancel_operation on a pending select main.about_tab", cancelled,
                     cancelledRecord.status, cancelledRecord.error, cancelledEvents.size());

    REQUIRE(cancelledRecord.status == OperationStatus::Cancelled);
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncControlsTab);   // never applied
    REQUIRE(cancelledEvents.size() == 1u);
    REQUIRE(cancelledEvents.front().type == EventType::ActionFailed);
    REQUIRE(cancelledEvents.front().status == std::optional<OperationStatus>(OperationStatus::Cancelled));
    REQUIRE(cancelledEvents.front().error.has_value());
    REQUIRE(requireValue(cancelledEvents.front().error).code == ErrorCode::OperationCancelled);
    REQUIRE(asyncEventsOf(events, cancelled.id, false).empty());
    requireStateEqualsViews(session);

    // Cancelling it again reports the terminal status it already has.
    const Presentation::CancelResponse again = session.cancel(cancelled.id);
    REQUIRE(again.result.has_value());
    REQUIRE(requireValue(again.result).alreadyTerminal);
    REQUIRE(requireValue(again.result).status == OperationStatus::Cancelled);

    // A finished operation: the applied select, then cancel_operation reports alreadyTerminal and completed.
    const Presentation::ActionResponse finished = session.perform(asyncAction(kAsyncAboutTab, ActionType::Select));
    REQUIRE_FALSE(finished.error.has_value());
    AsyncTrace completed{.id = finished.operationId, .statuses = {}};
    completed.see(finished.status);
    {
        const AsyncHangWatchdog watchdog("drain of the operation cancelled after it finished");
        session.drain();
    }
    REQUIRE(asyncObserve(session, completed).status == OperationStatus::Completed);
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncAboutTab);
    requireStateEqualsViews(session);

    const Presentation::CancelResponse late = session.cancel(completed.id);
    const std::size_t completedTerminalEvents = asyncTerminalEventsOf(session, completed.id).size();
    printAsyncResult("KrateDemoFixture_CancelPath", "cancel_operation on a completed select main.about_tab", completed,
                     late.result.has_value() ? late.result->status : OperationStatus::Accepted, late.error,
                     completedTerminalEvents);
    REQUIRE_FALSE(late.error.has_value());
    REQUIRE(late.result.has_value());
    REQUIRE(requireValue(late.result).operationId == completed.id);
    REQUIRE(requireValue(late.result).alreadyTerminal);
    REQUIRE(requireValue(late.result).status == OperationStatus::Completed);
    REQUIRE(asyncObserve(session, completed).status == OperationStatus::Completed);   // the cancel changed nothing
    REQUIRE(completedTerminalEvents == 1u);
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncAboutTab);
    requireStateEqualsViews(session);

    // An identifier never issued: the unknown-operation error of v0 (presentation-api.md "Records (FR-016)").
    const Presentation::CancelResponse unknown = session.cancel(completed.id + 1000u);
    REQUIRE_FALSE(unknown.result.has_value());
    REQUIRE(unknown.error.has_value());
    REQUIRE(requireValue(unknown.error).code == ErrorCode::InvalidActionArguments);

    guard.requireClean();
}

// ------------------------------------------------------------------------------
// FR-051: action_execution_failed through the DS6 seam; element_unavailable on a hidden element
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_FailurePaths", "[krate-demo][fixture][async]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    FixtureController& controller = session.controller();
    FixtureTestSeams& seams = FixtureTestAccess::seams(controller);
    session.openEditor();

    // action_execution_failed: the seam makes the apply of main.about_tab fail on the UI thread.
    seams.failApplyOn = std::string(kAsyncAboutTab);
    const Presentation::ActionResponse failing = session.perform(asyncAction(kAsyncAboutTab, ActionType::Select));
    REQUIRE_FALSE(failing.error.has_value());
    AsyncTrace failed{.id = failing.operationId, .statuses = {}};
    failed.see(failing.status);
    REQUIRE(isQueuedStatus(failing.status));
    {
        const AsyncHangWatchdog watchdog("drain of the failing apply");
        session.drain();
    }
    const Presentation::OperationRecord failedRecord = asyncObserve(session, failed);
    const std::vector<PresentationEvent> events = asyncEvents(session);
    const std::vector<PresentationEvent> failedEvents = asyncEventsOf(events, failed.id, true);
    printAsyncResult("KrateDemoFixture_FailurePaths", "perform_presentation_action select main.about_tab, apply fails",
                     failed, failedRecord.status, failedRecord.error, failedEvents.size());

    REQUIRE(failedRecord.status == OperationStatus::Failed);
    REQUIRE(failedRecord.error.has_value());
    REQUIRE(requireValue(failedRecord.error).code == ErrorCode::ActionExecutionFailed);
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncControlsTab);
    REQUIRE(failedEvents.size() == 1u);
    REQUIRE(failedEvents.front().type == EventType::ActionFailed);
    REQUIRE(failedEvents.front().status == std::optional<OperationStatus>(OperationStatus::Failed));
    REQUIRE(failedEvents.front().error.has_value());
    REQUIRE(requireValue(failedEvents.front().error).code == ErrorCode::ActionExecutionFailed);
    REQUIRE(asyncEventsOf(events, failed.id, false).empty());
    requireStateEqualsViews(session);

    // element_unavailable: main.about_tab selected hides the controls page, so its gain control is not available.
    seams.failApplyOn.reset();
    applyOneSelect(session);
    const Presentation::ActionResponse hidden =
        session.perform(asyncAction(kAsyncGainControl, ActionType::Highlight));
    AsyncTrace unavailable{.id = hidden.operationId, .statuses = {}};
    unavailable.see(hidden.status);
    {
        const AsyncHangWatchdog watchdog("drain after the element_unavailable request");
        session.drain();
    }
    const std::size_t unavailableEvents =
        hidden.operationId != 0u ? asyncTerminalEventsOf(session, hidden.operationId).size() : 0u;
    printAsyncResult("KrateDemoFixture_FailurePaths",
                     "perform_presentation_action highlight controls.gain_control, hidden", unavailable,
                     hidden.status, hidden.error, unavailableEvents);

    REQUIRE(hidden.status == OperationStatus::Failed);   // returned at once from the snapshot (FR-031 step 7)
    REQUIRE(hidden.error.has_value());
    REQUIRE(requireValue(hidden.error).code == ErrorCode::ElementUnavailable);
    const FixtureViewState views = FixtureTestAccess::views(controller);
    REQUIRE(views.selectedTab == kAsyncAboutTab);
    REQUIRE(views.highlighted.empty());
    requireStateEqualsViews(session);

    guard.requireClean();
}

// ------------------------------------------------------------------------------
// v0 FR-016: the last 256 terminal records are kept, the oldest dropped
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_OperationRecords", "[krate-demo][fixture][async]") {
    constexpr std::size_t kOperations = Presentation::PresentationLimits::kMaxKeptOperationRecords + 1;   // 257
    constexpr std::size_t kBatch = 32;   // well below the 256 non-terminal cap
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    FixtureController& controller = session.controller();
    session.openEditor();

    std::vector<OperationId> ids;
    ids.reserve(kOperations);
    for (std::size_t i = 0; i < kOperations; ++i) {
        // Alternate the tabs, so every operation is a real change.
        const std::string_view tab = (i % 2 == 0) ? kAsyncAboutTab : kAsyncControlsTab;
        const Presentation::ActionResponse response = session.perform(asyncAction(tab, ActionType::Select));
        REQUIRE_FALSE(response.error.has_value());
        REQUIRE(isQueuedStatus(response.status));
        if (!ids.empty()) {
            REQUIRE(response.operationId > ids.back());   // strictly increasing (FR-032 of the contract)
        }
        ids.push_back(response.operationId);
        if (ids.size() % kBatch == 0 || ids.size() == kOperations) {
            {
                const AsyncHangWatchdog watchdog("drain of an operation-records batch");
                session.drain();
            }
            REQUIRE(FixtureTestAccess::views(controller).selectedTab == tab);
            requireStateEqualsViews(session);
        }
    }

    // 257 terminal operations: the first record is gone, the 256 after it are kept.
    const Presentation::OperationStatusResponse oldest = session.status(ids.front());
    REQUIRE_FALSE(oldest.result.has_value());
    REQUIRE(oldest.error.has_value());
    REQUIRE(requireValue(oldest.error).code == ErrorCode::InvalidActionArguments);
    for (std::size_t i = 1; i < ids.size(); ++i) {
        const Presentation::OperationStatusResponse kept = session.status(ids[i]);
        INFO("operation " << ids[i]);
        REQUIRE_FALSE(kept.error.has_value());
        REQUIRE(kept.result.has_value());
        REQUIRE(requireValue(kept.result).operationId == ids[i]);
        REQUIRE(requireValue(kept.result).status == OperationStatus::Completed);
    }
    requireStateEqualsViews(session);

    guard.requireClean();
}

// ------------------------------------------------------------------------------
// v0 FR-034: at most 256 non-terminal operations; the 257th is too_many_pending_operations
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_PendingLimit", "[krate-demo][fixture][async]") {
    constexpr std::size_t kLimit = Presentation::PresentationLimits::kMaxNonTerminalOperations;   // 256
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    FixtureController& controller = session.controller();
    session.openEditor();

    // No drain may run while the 256 are queued.
    std::vector<OperationId> ids;
    ids.reserve(kLimit);
    for (std::size_t i = 0; i < kLimit; ++i) {
        const std::string_view tab = (i % 2 == 0) ? kAsyncAboutTab : kAsyncControlsTab;
        const Presentation::ActionResponse response = session.perform(asyncAction(tab, ActionType::Select));
        INFO("request " << i);
        REQUIRE_FALSE(response.error.has_value());
        REQUIRE(isQueuedStatus(response.status));
        ids.push_back(response.operationId);
    }

    const Presentation::ActionResponse rejected = session.perform(asyncAction(kAsyncAboutTab, ActionType::Select));
    REQUIRE(rejected.status == OperationStatus::Failed);
    REQUIRE(rejected.error.has_value());
    REQUIRE(requireValue(rejected.error).code == ErrorCode::ActionExecutionFailed);
    REQUIRE(requireValue(rejected.error).reason.has_value());
    REQUIRE(*requireValue(rejected.error).reason == "too_many_pending_operations");

    const Presentation::LifecycleResponse lifecycle = session.lifecycle();
    REQUIRE(lifecycle.result.has_value());
    REQUIRE(std::cmp_equal(requireValue(lifecycle.result).nonTerminalOperations, kLimit));
    // Nothing applied: the snapshot still equals the unchanged views.
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncControlsTab);
    requireStateEqualsViews(session);

    {
        const AsyncHangWatchdog watchdog("drain of the 256 queued operations");
        session.drain();
    }
    AsyncTrace first{.id = ids.front(), .statuses = {}};
    AsyncTrace last{.id = ids.back(), .statuses = {}};
    REQUIRE(asyncObserve(session, first).status == OperationStatus::Completed);
    REQUIRE(asyncObserve(session, last).status == OperationStatus::Completed);
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncControlsTab);   // the 256th selected it
    requireStateEqualsViews(session);

    // The limit counts non-terminal operations only: with the queue drained, a new request is accepted again.
    const Presentation::ActionResponse accepted = session.perform(asyncAction(kAsyncAboutTab, ActionType::Select));
    REQUIRE_FALSE(accepted.error.has_value());
    REQUIRE(isQueuedStatus(accepted.status));
    {
        const AsyncHangWatchdog watchdog("final drain of the pending-limit case");
        session.drain();
    }
    AsyncTrace after{.id = accepted.operationId, .statuses = {}};
    REQUIRE(asyncObserve(session, after).status == OperationStatus::Completed);
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncAboutTab);
    requireStateEqualsViews(session);

    guard.requireClean();
}

// ------------------------------------------------------------------------------
// FR-093: queries answer at once from the snapshot while a mutation is queued
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_QueriesFromSnapshot", "[krate-demo][fixture][async]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    FixtureController& controller = session.controller();
    session.openEditor();

    const Presentation::ActionResponse queued = session.perform(asyncAction(kAsyncAboutTab, ActionType::Select));
    REQUIRE_FALSE(queued.error.has_value());
    REQUIRE(isQueuedStatus(queued.status));
    AsyncTrace trace{.id = queued.operationId, .statuses = {}};

    // The test thread is the UI thread and no drain runs: a query that waited for the queue would never return.
    Presentation::StateReport before;
    Presentation::OperationRecord record;
    FixtureTransportReply wire;
    {
        const AsyncHangWatchdog watchdog("queries while a mutation is queued");
        before = asyncState(session);
        record = asyncObserve(session, trace);
        wire = session.call("get_presentation_state", "{}");
    }
    // The snapshot equals the not-yet-changed views.
    REQUIRE(before.state.selectedTab == std::optional<std::string>(std::string(kAsyncControlsTab)));
    const Presentation::ElementState* about = asyncElement(before, kAsyncAboutTab);
    REQUIRE(about != nullptr);
    REQUIRE(about->selected == std::optional<bool>(false));
    REQUIRE(isQueuedStatus(record.status));   // the queued mutation is still queued, not completed
    // A query answers with its payload, never with an operation status or an operation identifier.
    REQUIRE(wire.result == Steinberg::kResultOk);
    const nlohmann::json document = nlohmann::json::parse(wire.document, nullptr, false);
    INFO("get_presentation_state document: " << wire.document);
    REQUIRE(document.is_object());
    REQUIRE(document.contains("state"));
    REQUIRE_FALSE(document.contains("status"));
    REQUIRE_FALSE(document.contains("operationId"));
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncControlsTab);
    requireStateEqualsViews(session);

    {
        const AsyncHangWatchdog watchdog("drain after the snapshot queries");
        session.drain();
    }
    REQUIRE(asyncObserve(session, trace).status == OperationStatus::Completed);
    const Presentation::StateReport after = asyncState(session);
    REQUIRE(after.state.selectedTab == std::optional<std::string>(std::string(kAsyncAboutTab)));
    REQUIRE(FixtureTestAccess::views(controller).selectedTab == kAsyncAboutTab);
    requireStateEqualsViews(session);

    guard.requireClean();
}

// ------------------------------------------------------------------------------
// plan §3.3 "Drain and re-entry": a nested drain inside an apply
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_NestedDrainDuringApply", "[krate-demo][fixture][async]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    FixtureController& controller = session.controller();
    FixtureTestSeams& seams = FixtureTestAccess::seams(controller);
    session.openEditor();

    // A and B queued; A's apply (the first apply of the outer drain) queues C and drains re-entrantly.
    const Presentation::ActionResponse a = session.perform(asyncAction(kAsyncGainControl, ActionType::Highlight));
    const Presentation::ActionResponse b = session.perform(asyncAction(kAsyncModePopup, ActionType::Open));
    REQUIRE_FALSE(a.error.has_value());
    REQUIRE_FALSE(b.error.has_value());
    REQUIRE(isQueuedStatus(a.status));
    REQUIRE(isQueuedStatus(b.status));

    struct NestedObservation {
        bool fired = false;
        int applies = 0;
        bool threw = false;
        Presentation::ActionResponse c;
        bool tooltipShownAfterNestedDrain = false;
        bool popupOpenAfterNestedDrain = false;
        std::thread::id thread;
    } nested;

    seams.onApply = [&session, &controller, &nested] {
        ++nested.applies;
        if (nested.fired)
            return;
        nested.fired = true;
        nested.thread = std::this_thread::get_id();
        // onUiTick is noexcept: an assertion that throws here would terminate the process, so the hook only records.
        try {
            nested.c = session.perform(asyncAction(kAsyncGainTooltip, ActionType::ShowTooltip));
            FixtureTestAccess::drain(controller);   // re-entrant, on the UI thread
            const FixtureViewState views = FixtureTestAccess::views(controller);
            nested.tooltipShownAfterNestedDrain = views.tooltipShown;
            nested.popupOpenAfterNestedDrain = views.modePopupOpen;
        } catch (...) {
            nested.threw = true;
        }
    };

    {
        const AsyncHangWatchdog watchdog("outer drain with a nested drain inside the apply");
        session.drain();
    }
    seams.onApply = nullptr;

    REQUIRE_FALSE(nested.threw);
    REQUIRE(nested.fired);
    REQUIRE(nested.thread == std::this_thread::get_id());
    REQUIRE(nested.applies == 3);   // A, then C inside the nested drain, then B
    REQUIRE_FALSE(nested.c.error.has_value());
    REQUIRE(isQueuedStatus(nested.c.status));
    // The nested tick drained C in full; B, moved out by the outer drain, waited for the outer batch.
    REQUIRE(nested.tooltipShownAfterNestedDrain);
    REQUIRE_FALSE(nested.popupOpenAfterNestedDrain);

    requireStateEqualsViews(session);

    // The published snapshot includes C's change (and A's and B's).
    const Presentation::StateReport report = asyncState(session);
    const Presentation::ElementState* tooltip = asyncElement(report, kAsyncGainTooltip);
    const Presentation::ElementState* gain = asyncElement(report, kAsyncGainControl);
    const Presentation::ElementState* popup = asyncElement(report, kAsyncModePopup);
    REQUIRE(tooltip != nullptr);
    REQUIRE(gain != nullptr);
    REQUIRE(popup != nullptr);
    REQUIRE(tooltip->tooltipVisible == std::optional<bool>(true));
    REQUIRE(gain->highlighted.has_value());
    REQUIRE(popup->open == std::optional<bool>(true));

    const std::array<OperationId, 3> ids = {a.operationId, b.operationId, nested.c.operationId};
    for (const OperationId id : ids) {
        AsyncTrace trace{.id = id, .statuses = {}};
        INFO("operation " << id);
        REQUIRE(asyncObserve(session, trace).status == OperationStatus::Completed);
    }

    // Exactly one terminal event per operation; C's events (state and terminal) precede A's terminal event, in record
    // order and in sequence numbers.
    const std::vector<PresentationEvent> events = asyncEvents(session);
    for (const OperationId id : ids) {
        INFO("operation " << id);
        REQUIRE(asyncEventsOf(events, id, true).size() == 1u);
    }
    std::optional<std::size_t> aTerminalIndex;
    std::optional<std::size_t> lastCIndex;
    for (std::size_t i = 0; i < events.size(); ++i) {
        const PresentationEvent& event = events[i];
        if (!event.operationId.has_value())
            continue;
        if (*event.operationId == a.operationId && asyncIsTerminal(event))
            aTerminalIndex = i;
        if (*event.operationId == nested.c.operationId)
            lastCIndex = i;
    }
    REQUIRE(aTerminalIndex.has_value());
    REQUIRE(lastCIndex.has_value());
    REQUIRE(*lastCIndex < *aTerminalIndex);
    REQUIRE(events[*lastCIndex].sequence < events[*aTerminalIndex].sequence);

    guard.requireClean();
}

} // namespace Krate::DemoFixture::Test
