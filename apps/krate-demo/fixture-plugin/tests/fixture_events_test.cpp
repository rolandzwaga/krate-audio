// Krate Demo fixture tests: events (specs/krate-demo-phase3 tasks.md T065; plan §7.1 rows
// KrateDemoFixture_NoOpSuccess, KrateDemoFixture_EventEmission, KrateDemoFixture_EventsOnUiThreadOnly; FR-023, FR-033,
// FR-034, FR-019 / P3-02).
// presentation-api.md "Events" (:379-413): every applied change emits its state events, all before the operation's one
// terminal event; a no-op emits no state event and still its terminal event; events reach the sink on the UI thread.
// EXPECTED RED until T090, T091, T092 (and T087 underneath).

#include "fixture_test_optional.h"
#include "fixture_test_support.h"
#include "fixture_test_thread.h"

#include "presentation/presentation_wire_codec.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Presentation::ActionType;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;

constexpr std::chrono::seconds kHangGuard{10};   // a hang guard, not a timing bar

constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kModePopup = "controls.mode_popup";
constexpr std::string_view kGainControl = "controls.gain_control";
constexpr std::string_view kGainTooltip = "controls.gain_control.tooltip";

// The plugin emits events only inside a session whose negotiation agreed (presentation-api.md "Events", PD19).
void negotiate(FixtureSession& session) {
    const Presentation::NegotiateResponse negotiated = session.negotiate();
    REQUIRE(negotiated.result.has_value());
    REQUIRE(requireValue(negotiated.result).major == Presentation::kApiVersion.major);
}

Presentation::ActionRequest action(std::string_view elementId, ActionType type) {
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = type;
    return request;
}

bool isStateEvent(EventType type) {
    return type == EventType::PresentationStateChanged || type == EventType::SelectedTabChanged ||
           type == EventType::ElementVisibilityChanged;
}

bool isTerminalEvent(EventType type) {
    return type == EventType::ActionCompleted || type == EventType::ActionFailed;
}

// The decoded event of a record: the receiver's own decode when it made one, else the codec's.
std::optional<Presentation::PresentationEvent> decodedEvent(const FixtureRecordingReceiver::Record& record) {
    if (record.event.has_value())
        return record.event;
    return Presentation::Wire::decodePresentationEvent(record.document).value;
}

std::vector<FixtureRecordingReceiver::Record> recordsSince(const FixtureRecordingReceiver& receiver,
                                                          std::size_t first) {
    std::vector<FixtureRecordingReceiver::Record> all = receiver.records();
    if (first >= all.size())
        return {};
    return {all.begin() + static_cast<std::ptrdiff_t>(first), all.end()};
}

// ------------------------------------------------------------------------------
// One operation on the UI thread (the calling thread): issue, drain until terminal, collect its events
// ------------------------------------------------------------------------------

struct OperationEvents {
    OperationId operationId = 0;
    Presentation::OperationRecord record;
    std::vector<Presentation::PresentationEvent> events;   // every event delivered from the request to the final drain
};

OperationEvents runOperation(FixtureSession& session, const std::function<OperationId()>& issue) {
    const std::size_t first = session.receiver().count();
    OperationEvents outcome;
    outcome.operationId = issue();
    REQUIRE(outcome.operationId != 0u);
    outcome.record = session.waitTerminal(outcome.operationId);
    session.drain();   // nothing of this operation may still be waiting for a drain
    for (const FixtureRecordingReceiver::Record& record : recordsSince(session.receiver(), first)) {
        const std::optional<Presentation::PresentationEvent> event = decodedEvent(record);
        INFO("event document: " << record.document);
        REQUIRE(event.has_value());
        outcome.events.push_back(*event);
    }
    return outcome;
}

OperationId performId(FixtureSession& session, const Presentation::ActionRequest& request) {
    const Presentation::ActionResponse response = session.perform(request);
    INFO("perform " << request.elementId << " " << Presentation::toWireName(request.action));
    REQUIRE(response.status != OperationStatus::Failed);
    return response.operationId;
}

// FR-033 and FR-034 for one operation: every event carries its id, exactly one terminal event and it is the last, its
// status is the record's, and state events exactly when the operation changed something.
void requireEventsOfOperation(const OperationEvents& outcome, bool changes, OperationStatus terminal,
                              std::string_view what) {
    INFO("operation " << what << " (id " << outcome.operationId << ")");
    REQUIRE(outcome.record.status == terminal);
    std::size_t stateEvents = 0;
    std::size_t terminalEvents = 0;
    for (const Presentation::PresentationEvent& event : outcome.events) {
        INFO("event " << Presentation::toWireName(event.type) << " sequence " << event.sequence);
        REQUIRE(event.operationId.has_value());
        REQUIRE(*event.operationId == outcome.operationId);
        if (isStateEvent(event.type)) {
            REQUIRE(terminalEvents == 0u);   // every state event comes before the terminal event
            ++stateEvents;
        } else if (isTerminalEvent(event.type)) {
            ++terminalEvents;
        }
    }
    REQUIRE(terminalEvents == 1u);
    const Presentation::PresentationEvent& last = outcome.events.back();
    REQUIRE(isTerminalEvent(last.type));
    REQUIRE(last.status.has_value());
    REQUIRE(*last.status == terminal);
    REQUIRE((last.type == EventType::ActionCompleted) == (terminal == OperationStatus::Completed));
    if (changes)
        REQUIRE(stateEvents >= 1u);
    else
        REQUIRE(stateEvents == 0u);
}

// The sequence number rises by one per event of the plugin session (presentation-api.md "Events").
void requireConsecutiveSequences(const FixtureRecordingReceiver& receiver) {
    std::optional<std::uint64_t> previous;
    for (const FixtureRecordingReceiver::Record& record : receiver.records()) {
        const std::optional<Presentation::PresentationEvent> event = decodedEvent(record);
        REQUIRE(event.has_value());
        if (previous.has_value())
            REQUIRE(requireValue(event).sequence == *previous + 1u);
        previous = requireValue(event).sequence;
    }
}

// ------------------------------------------------------------------------------
// Calls from a non-UI request thread (EventsOnUiThreadOnly)
// ------------------------------------------------------------------------------

// Shared with the request thread, so a thread left behind by the hang guard never writes to a dead frame. The session
// itself is a stack object: after a hang the case has already failed.
struct RequestThreadCall {
    std::string operation;
    std::string request;
    FixtureTransportReply reply;
    std::promise<void> returned;
};

FixtureTransportReply callOnRequestThread(FixtureSession& session, Presentation::PresentationOperation operation,
                                          std::string request) {
    auto call = std::make_shared<RequestThreadCall>();
    call->operation = std::string(Presentation::toWireName(operation));
    call->request = std::move(request);
    std::future<void> returned = call->returned.get_future();
    std::thread thread([call, &session] {
        try {
            call->reply = session.call(call->operation, call->request);
            call->returned.set_value();
        } catch (...) {
            passExceptionTo(call->returned);
        }
    });
    if (returned.wait_for(kHangGuard) != std::future_status::ready) {
        thread.detach();   // it holds its own reference to the shared state
        FAIL("a request from the request thread did not return within the 10 s hang guard");
    }
    thread.join();
    returned.get();   // rethrows what the request thread threw
    INFO(call->operation << " " << call->request << " -> " << call->reply.document);
    REQUIRE(call->reply.result == Steinberg::kResultOk);
    return call->reply;
}

// A mutating request off the UI thread returns accepted or pending (never completed: only a UI-thread call ends at
// once).
OperationId performOnRequestThread(FixtureSession& session, const Presentation::ActionRequest& request) {
    const FixtureTransportReply reply =
        callOnRequestThread(session, Presentation::PresentationOperation::PerformPresentationAction,
                            Presentation::Wire::encodePresentationRequest(request));
    const auto decoded = Presentation::Wire::decodeActionResponse(reply.document);
    INFO("perform reply " << reply.document);
    REQUIRE(decoded.value.has_value());
    REQUIRE((requireValue(decoded.value).status == OperationStatus::Accepted || requireValue(decoded.value).status == OperationStatus::Pending));
    REQUIRE(requireValue(decoded.value).operationId != 0u);
    return requireValue(decoded.value).operationId;
}

OperationId resetOnRequestThread(FixtureSession& session) {
    const FixtureTransportReply reply =
        callOnRequestThread(session, Presentation::PresentationOperation::ResetPresentationState,
                            Presentation::Wire::encodePresentationRequest(Presentation::OperationOptions{}));
    const auto decoded = Presentation::Wire::decodeActionResponse(reply.document);
    INFO("reset reply " << reply.document);
    REQUIRE(decoded.value.has_value());
    REQUIRE((requireValue(decoded.value).status == OperationStatus::Accepted || requireValue(decoded.value).status == OperationStatus::Pending));
    return requireValue(decoded.value).operationId;
}

// One row of the P3-02 record: the events one operation produced and the threads they arrived on.
struct UiThreadRow {
    std::string operation;
    OperationId operationId = 0;
    std::size_t eventsBeforeDrain = 0;
    std::vector<std::string> eventTypes;
    std::vector<std::string> threads;
};

UiThreadRow collectRow(FixtureSession& session, std::string operation, OperationId operationId, std::size_t first,
                       std::size_t eventsBeforeDrain, std::thread::id uiThread) {
    UiThreadRow row;
    row.operation = std::move(operation);
    row.operationId = operationId;
    row.eventsBeforeDrain = eventsBeforeDrain;
    for (const FixtureRecordingReceiver::Record& record : recordsSince(session.receiver(), first)) {
        const std::optional<Presentation::PresentationEvent> event = decodedEvent(record);
        row.eventTypes.emplace_back(event.has_value() ? Presentation::toWireName(event->type) : "undecoded");
        row.threads.emplace_back(record.thread == uiThread ? "ui" : "other");
    }
    return row;
}

bool allOnUiThread(const UiThreadRow& row) {
    return std::ranges::all_of(row.threads, [](const std::string& thread) { return thread == "ui"; });
}

} // namespace

TEST_CASE("KrateDemoFixture_NoOpSuccess", "[krate-demo][fixture][events]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    negotiate(session);
    session.openEditor();

    // One real change first: the about tab replaces the controls page.
    const OperationEvents change =
        runOperation(session, [&] { return performId(session, action(kAboutTab, ActionType::Select)); });
    requireEventsOfOperation(change, true, OperationStatus::Completed, "select main.about_tab");
    bool tabChanged = false;
    for (const Presentation::PresentationEvent& event : change.events)
        if (event.type == EventType::SelectedTabChanged && event.elementId == std::string(kAboutTab))
            tabChanged = true;
    REQUIRE(tabChanged);

    // Then the no-op: the same tab again. It completes, makes no state change and emits only its terminal event.
    const OperationEvents noOp =
        runOperation(session, [&] { return performId(session, action(kAboutTab, ActionType::Select)); });
    requireEventsOfOperation(noOp, false, OperationStatus::Completed, "select main.about_tab again (no-op)");
    REQUIRE(noOp.events.size() == 1u);
    REQUIRE(noOp.events.front().type == EventType::ActionCompleted);
    REQUIRE_FALSE(noOp.record.error.has_value());

    guard.requireClean();
}

TEST_CASE("KrateDemoFixture_EventEmission", "[krate-demo][fixture][events]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    negotiate(session);
    session.openEditor();

    // Starts in the default state: controls tab selected, popup closed, nothing highlighted, tooltip hidden.
    struct Step {
        std::string_view what;
        std::function<OperationId()> issue;
        bool changes;
    };
    const Presentation::StateChangeRequest selectAboutByState{
        .changes = {Presentation::StateChange{.elementId = std::string(kAboutTab), .property = Presentation::StateProperty::Selected, .value = true}},
        .schemaRevision = std::nullopt,
        .schemaGeneration = std::nullopt,
        .timeoutMs = std::nullopt};
    const std::vector<Step> steps{
        {.what = "select main.about_tab", .issue = [&] { return performId(session, action(kAboutTab, ActionType::Select)); }, .changes = true},
        {.what = "select main.about_tab (no-op)", .issue = [&] { return performId(session, action(kAboutTab, ActionType::Select)); },
         .changes = false},
        {.what = "select main.controls_tab", .issue = [&] { return performId(session, action(kControlsTab, ActionType::Select)); },
         .changes = true},
        {.what = "highlight controls.gain_control",
         .issue = [&] { return performId(session, action(kGainControl, ActionType::Highlight)); }, .changes = true},
        {.what = "highlight controls.gain_control (no-op: same style and persistence)",
         .issue = [&] { return performId(session, action(kGainControl, ActionType::Highlight)); }, .changes = false},
        {.what = "clear_highlight controls.gain_control",
         .issue = [&] { return performId(session, action(kGainControl, ActionType::ClearHighlight)); }, .changes = true},
        {.what = "clear_highlight controls.gain_control (no-op)",
         .issue = [&] { return performId(session, action(kGainControl, ActionType::ClearHighlight)); }, .changes = false},
        {.what = "open controls.mode_popup", .issue = [&] { return performId(session, action(kModePopup, ActionType::Open)); }, .changes = true},
        {.what = "open controls.mode_popup (no-op)", .issue = [&] { return performId(session, action(kModePopup, ActionType::Open)); },
         .changes = false},
        {.what = "close controls.mode_popup", .issue = [&] { return performId(session, action(kModePopup, ActionType::Close)); },
         .changes = true},
        {.what = "show_tooltip controls.gain_control.tooltip",
         .issue = [&] { return performId(session, action(kGainTooltip, ActionType::ShowTooltip)); }, .changes = true},
        {.what = "hide_tooltip controls.gain_control.tooltip",
         .issue = [&] { return performId(session, action(kGainTooltip, ActionType::HideTooltip)); }, .changes = true},
        {.what = "hide_tooltip controls.gain_control.tooltip (no-op)",
         .issue = [&] { return performId(session, action(kGainTooltip, ActionType::HideTooltip)); }, .changes = false},
        {.what = "set_presentation_state main.about_tab selected",
         .issue = [&] {
             const Presentation::StateChangeResponse response = session.setState(selectAboutByState);
             REQUIRE(response.status != OperationStatus::Failed);
             return response.operationId;
         },
         .changes = true},
        {.what = "clear_all_highlights (no-op: none drawn)",
         .issue = [&] {
             const Presentation::ActionResponse response = session.clearAll();
             REQUIRE(response.status != OperationStatus::Failed);
             return response.operationId;
         },
         .changes = false},
        {.what = "reset_presentation_state",
         .issue = [&] {
             const Presentation::ActionResponse response = session.reset();
             REQUIRE(response.status != OperationStatus::Failed);
             return response.operationId;
         },
         .changes = true},
        {.what = "reset_presentation_state (no-op: already default)",
         .issue = [&] {
             const Presentation::ActionResponse response = session.reset();
             REQUIRE(response.status != OperationStatus::Failed);
             return response.operationId;
         },
         .changes = false},
    };
    for (const Step& step : steps)
        requireEventsOfOperation(runOperation(session, step.issue), step.changes, OperationStatus::Completed,
                                 step.what);

    // A failed apply (seam): exactly one terminal event, action_failed, and no state event (nothing changed).
    FixtureTestAccess::seams(session.controller()).failApplyOn = std::string(kGainControl);
    const OperationEvents failed =
        runOperation(session, [&] { return performId(session, action(kGainControl, ActionType::Highlight)); });
    FixtureTestAccess::seams(session.controller()).failApplyOn.reset();
    requireEventsOfOperation(failed, false, OperationStatus::Failed, "highlight controls.gain_control (apply fails)");
    REQUIRE(failed.events.back().error.has_value());
    REQUIRE(requireValue(failed.events.back().error).code == Presentation::ErrorCode::ActionExecutionFailed);

    requireConsecutiveSequences(session.receiver());

    guard.requireClean();
}

TEST_CASE("KrateDemoFixture_EventsOnUiThreadOnly", "[krate-demo][fixture][events]") {
    // The injected clock outlives the session, whose provider reads it until terminate.
    const std::chrono::steady_clock::time_point clockBase = std::chrono::steady_clock::now();
    std::atomic<std::int64_t> clockOffsetMs{0};

    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    FixtureController& controller = session.controller();
    const std::thread::id uiThread = std::this_thread::get_id();
    REQUIRE(FixtureTestAccess::uiThread(controller) == uiThread);
    negotiate(session);
    FixtureTestAccess::seams(controller).clock = [&clockBase, &clockOffsetMs] {
        return clockBase + std::chrono::milliseconds(clockOffsetMs.load(std::memory_order_relaxed));
    };
    session.openEditor();
    FixtureRecordingReceiver& receiver = session.receiver();
    std::vector<UiThreadRow> rows;

    // select, open, highlight: each issued on a request thread, applied and reported by the UI thread's drain.
    const auto applyFromRequestThread = [&](std::string_view what, const Presentation::ActionRequest& request) {
        const std::size_t first = receiver.count();
        const OperationId id = performOnRequestThread(session, request);
        const std::size_t beforeDrain = receiver.count() - first;
        REQUIRE(beforeDrain == 0u);   // no event is sent from a request thread
        REQUIRE(session.waitTerminal(id).status == OperationStatus::Completed);
        session.drain();
        requireStateEqualsViews(session);
        rows.push_back(collectRow(session, std::string(what), id, first, beforeDrain, uiThread));
        REQUIRE_FALSE(rows.back().eventTypes.empty());
    };
    applyFromRequestThread("select main.about_tab", action(kAboutTab, ActionType::Select));
    applyFromRequestThread("select main.controls_tab", action(kControlsTab, ActionType::Select));
    applyFromRequestThread("open controls.mode_popup", action(kModePopup, ActionType::Open));
    applyFromRequestThread("highlight controls.gain_control", action(kGainControl, ActionType::Highlight));

    // cancel_operation from a request thread on a pending operation: its terminal event arrives only after the next
    // drain, on the UI thread.
    bool cancelTerminalAfterDrain = false;
    {
        const std::size_t first = receiver.count();
        const OperationId pending = performOnRequestThread(session, action(kGainTooltip, ActionType::ShowTooltip));
        const FixtureTransportReply reply =
            callOnRequestThread(session, Presentation::PresentationOperation::CancelOperation,
                                Presentation::Wire::encodeOperationIdRequest(pending));
        const auto cancelled = Presentation::Wire::decodeCancelResponse(reply.document);
        INFO("cancel reply " << reply.document);
        REQUIRE(cancelled.value.has_value());
        REQUIRE(requireValue(cancelled.value).result.has_value());
        REQUIRE(requireValue(requireValue(cancelled.value).result).status == OperationStatus::Cancelled);
        REQUIRE_FALSE(requireValue(requireValue(cancelled.value).result).alreadyTerminal);
        const std::size_t beforeDrain = receiver.count() - first;
        REQUIRE(beforeDrain == 0u);

        session.drain();
        UiThreadRow row = collectRow(session, "cancel_operation (pending show_tooltip)", pending, first, beforeDrain,
                                     uiThread);
        const std::vector<FixtureRecordingReceiver::Record> records = recordsSince(receiver, first);
        REQUIRE(records.size() == 1u);
        const std::optional<Presentation::PresentationEvent> terminal = decodedEvent(records.front());
        REQUIRE(terminal.has_value());
        REQUIRE(requireValue(terminal).type == EventType::ActionFailed);
        REQUIRE(requireValue(terminal).operationId == pending);
        REQUIRE(requireValue(terminal).status == OperationStatus::Cancelled);
        REQUIRE(requireValue(terminal).error.has_value());
        REQUIRE(requireValue(requireValue(terminal).error).code == Presentation::ErrorCode::OperationCancelled);
        cancelTerminalAfterDrain = true;
        requireStateEqualsViews(session);
        rows.push_back(std::move(row));
    }

    // A timeout through the injected clock: an apply delay longer than timeoutMs keeps the close pending; the clock is
    // moved past timeoutMs and the drain ends it failed with operation_timeout.
    {
        constexpr std::int64_t kTimeoutMs = 50;
        FixtureTestAccess::seams(controller).applyDelay = std::chrono::milliseconds{1000};
        Presentation::ActionRequest closeRequest = action(kModePopup, ActionType::Close);
        closeRequest.timeoutMs = kTimeoutMs;
        const std::size_t first = receiver.count();
        const OperationId id = performOnRequestThread(session, closeRequest);
        const std::size_t beforeDrain = receiver.count() - first;
        REQUIRE(beforeDrain == 0u);
        session.drain();   // starts it; the apply delay has not elapsed on the injected clock
        clockOffsetMs.fetch_add(kTimeoutMs * 2, std::memory_order_relaxed);
        session.drain();   // finds it past its timeout
        FixtureTestAccess::seams(controller).applyDelay = std::chrono::milliseconds{0};

        const Presentation::OperationStatusResponse status = session.status(id);
        REQUIRE(status.result.has_value());
        REQUIRE(requireValue(status.result).status == OperationStatus::Failed);
        REQUIRE(requireValue(status.result).error.has_value());
        REQUIRE(requireValue(requireValue(status.result).error).code == Presentation::ErrorCode::OperationTimeout);
        requireStateEqualsViews(session);
        UiThreadRow row = collectRow(session, "timeout (close controls.mode_popup, timeoutMs 50)", id, first,
                                     beforeDrain, uiThread);
        bool timeoutEvent = false;
        for (const FixtureRecordingReceiver::Record& record : recordsSince(receiver, first)) {
            const std::optional<Presentation::PresentationEvent> event = decodedEvent(record);
            if (event.has_value() && event->type == EventType::ActionFailed && event->operationId == id &&
                event->error.has_value() && event->error->code == Presentation::ErrorCode::OperationTimeout)
                timeoutEvent = true;
        }
        REQUIRE(timeoutEvent);
        rows.push_back(std::move(row));
    }

    // reset_presentation_state: closes the popup and clears the highlight the timed-out close left.
    {
        const std::size_t first = receiver.count();
        const OperationId id = resetOnRequestThread(session);
        const std::size_t beforeDrain = receiver.count() - first;
        REQUIRE(beforeDrain == 0u);
        REQUIRE(session.waitTerminal(id).status == OperationStatus::Completed);
        session.drain();
        requireStateEqualsViews(session);
        rows.push_back(collectRow(session, "reset_presentation_state", id, first, beforeDrain, uiThread));
        REQUIRE(rows.back().eventTypes.size() >= 2u);   // its state events and its terminal event
    }

    // Every event of the case, whatever operation produced it, arrived on the UI thread.
    bool everyEventOnUi = true;
    std::size_t eventCount = 0;
    for (const FixtureRecordingReceiver::Record& record : receiver.records()) {
        ++eventCount;
        if (record.thread != uiThread)
            everyEventOnUi = false;
    }

    nlohmann::ordered_json result;
    result["case"] = "KrateDemoFixture_EventsOnUiThreadOnly";
    result["events"] = eventCount;
    result["allOnUiThread"] = everyEventOnUi;
    result["cancelTerminalAfterDrain"] = cancelTerminalAfterDrain;
    nlohmann::ordered_json operations = nlohmann::ordered_json::array();
    for (const UiThreadRow& row : rows) {
        nlohmann::ordered_json entry;
        entry["operation"] = row.operation;
        entry["operationId"] = row.operationId;
        entry["eventsBeforeDrain"] = row.eventsBeforeDrain;
        entry["eventTypes"] = row.eventTypes;
        entry["threads"] = row.threads;
        operations.push_back(std::move(entry));
    }
    result["operations"] = std::move(operations);
    std::cout << "P3-02-RESULT " << result.dump() << '\n';

    for (const UiThreadRow& row : rows) {
        INFO("operation " << row.operation);
        REQUIRE(allOnUiThread(row));
    }
    REQUIRE(everyEventOnUi);
    REQUIRE(eventCount > 0u);

    guard.requireClean();
}

} // namespace Krate::DemoFixture::Test
