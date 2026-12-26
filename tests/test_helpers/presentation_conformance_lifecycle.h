#pragma once

// ==============================================================================
// Presentation conformance probe: the lifecycle group (Krate Demo Phase 17, FR-033)
// ==============================================================================
// Before, with and after an editor; open operations over a close; a new editor; a second thread over open, close and
// shutdown; no event after shutdown; the reference count. A second thread sends its requests with askTransport() only.
//
// A part of presentation_conformance_probe.h, the only file a caller includes. The signature is frozen by T090; helpers
// go into namespace detail::LifecyclePart.
// ==============================================================================

#include "presentation_conformance_run.h"

#include <atomic>
#include <memory>

namespace Krate::TestSupport::detail {

namespace LifecyclePart {

inline constexpr int kRounds = 20;  // the editor opens and closes this often under the requests of a second thread
inline constexpr int kOperationsPerPhase = 8;  // of the second thread; far below the 256 that may be open at once

// ==============================================================================
// Requests and what must hold at each point of a lifecycle
// ==============================================================================

/// Each of the eleven operations once. The one identifier may be unknown to the plugin, which is an answer too.
[[nodiscard]] inline std::vector<EditorRequest> everyRequest(std::string_view highlightable) {
    const std::string empty = Wire::encodeEmptyRequest();
    std::vector<EditorRequest> requests = editorRequests(highlightable);
    requests.push_back({.operation = PresentationOperation::NegotiatePresentationVersion,
                        .request = Wire::encodePresentationRequest(Presentation::VersionRange{
                            .min = Presentation::kApiVersion, .max = Presentation::kApiVersion})});
    requests.push_back({.operation = PresentationOperation::GetPresentationCapabilities, .request = empty});
    requests.push_back({.operation = PresentationOperation::GetLifecycleStatus, .request = empty});
    requests.push_back({.operation = PresentationOperation::GetPresentationSchema, .request = empty});
    requests.push_back(
        {.operation = PresentationOperation::GetOperationStatus, .request = Wire::encodeOperationIdRequest(1)});
    requests.push_back(
        {.operation = PresentationOperation::CancelOperation, .request = Wire::encodeOperationIdRequest(1)});
    return requests;
}

[[nodiscard]] inline bool beginsOperation(PresentationOperation operation) {
    return operation == PresentationOperation::PerformPresentationAction ||
           operation == PresentationOperation::SetPresentationState ||
           operation == PresentationOperation::ClearAllHighlights ||
           operation == PresentationOperation::ResetPresentationState;
}

/// `when` begins the text of a finding.
inline bool checkStatus(ProbeRun& run, std::string_view when, bool editorOpen, std::int64_t openOperations) {
    const Presentation::LifecycleStatus status = run.client().lifecycle();
    return run.recorder().expect(
        "lifecycle.status", {},
        status.editorExists == editorOpen && status.editorVisible == editorOpen &&
            status.operationsAvailable == editorOpen && status.nonTerminalOperations == openOperations,
        [&] {
            return std::format("{}: editorExists {}, editorVisible {}, operationsAvailable {} and {} open operations; "
                               "expected {} for all three and {}",
                               when, status.editorExists, status.editorVisible, status.operationsAvailable,
                               status.nonTerminalOperations, editorOpen, openOperations);
        });
}

/// Without an editor: the five editor operations are refused, the other six answer.
inline void checkWithoutEditor(ProbeRun& run, std::string_view when, std::string_view highlightable) {
    constexpr std::string_view kCheck = "lifecycle.no_editor";
    CheckRecorder& recorder = run.recorder();
    ConformanceClient& client = run.client();

    checkStatus(run, when, false, 0);
    for (const EditorRequest& row : everyRequest(highlightable)) {
        const std::string_view name = Presentation::toWireName(row.operation);
        if (row.operation == PresentationOperation::GetOperationStatus ||
            row.operation == PresentationOperation::CancelOperation) {
            continue;  // asked below, for an operation that the plugin knows
        }
        const Answer answer = client.ask(row.operation, row.request);
        if (!beginsOperation(row.operation) && row.operation != PresentationOperation::GetPresentationState) {
            recorder.expect(kCheck, {}, !answer.error.has_value(), [&] {
                return std::format("{}: {} answered with {}", when, name, errorText(answer.error));
            });
            continue;
        }
        const bool refused =
            recorder.expect(kCheck, {},
                            answer.error.has_value() &&
                                answer.error->code == Presentation::ErrorCode::EditorUnavailable,
                            [&] {
                                return std::format("{}: {} answered with {}, expected editor_unavailable", when, name,
                                                   errorText(answer.error));
                            });
        if (!refused || !beginsOperation(row.operation)) {
            continue;  // a query is no operation and has no record
        }
        recorder.require(kCheck, {}, answer.operationId != 0,
                         [&] { return std::format("{}: the refused {} has no operation identifier", when, name); });
        const OperationRecord record = client.record(answer.operationId);
        recorder.expect(kCheck, {},
                        record.status == OperationStatus::Failed && record.error.has_value() &&
                            record.error->code == Presentation::ErrorCode::EditorUnavailable,
                        [&] {
                            return std::format("{}: the record of the refused {} says {} with {}", when, name,
                                               Presentation::toWireName(record.status), errorText(record.error));
                        });
        const Presentation::CancelResult cancelled = client.cancel(answer.operationId);
        recorder.expect(kCheck, {}, cancelled.alreadyTerminal && cancelled.status == OperationStatus::Failed, [&] {
            return std::format("{}: a cancel of the refused {} does not say that it had failed", when, name);
        });
    }
    checkStatus(run, when, false, 0);
}

// ==============================================================================
// One editor after another
// ==============================================================================

/// The first editor's default state, and the operations that it left open when it closed.
struct ClosedEditor {
    ReportedState first;
    std::vector<OperationId> open;
};

inline void checkClosedRecords(ProbeRun& run, std::string_view when, const ClosedEditor& closed) {
    for (const OperationId operationId : closed.open) {
        const OperationRecord record = run.client().record(operationId);
        run.recorder().expect(
            "lifecycle.editor_closed", {},
            record.status == OperationStatus::Cancelled && record.error.has_value() &&
                record.error->code == Presentation::ErrorCode::OperationCancelled &&
                record.error->reason == "editor_closed",
            [&] {
                return std::format("{}: an operation that was open when the editor closed is {} with {}, expected "
                                   "cancelled with operation_cancelled (editor_closed)",
                                   when, Presentation::toWireName(record.status), errorText(record.error));
            });
    }
}

inline void checkNoEventOf(ProbeRun& run, std::string_view when, const ClosedEditor& closed) {
    const std::vector<ReceivedEvent> events = run.client().takeEvents();
    const auto eventOfThem = std::find_if(events.begin(), events.end(), [&closed](const ReceivedEvent& received) {
        return received.event.operationId.has_value() &&
               std::find(closed.open.begin(), closed.open.end(), *received.event.operationId) != closed.open.end();
    });
    run.recorder().expect("lifecycle.editor_closed", {}, eventOfThem == events.end(), [&] {
        return std::format("{}: an operation that the closing editor ended sent {}", when,
                           Presentation::toWireName(eventOfThem->event.type));
    });
}

/// Another tab, a highlight and a moved panel. Returns the highlighted element.
[[nodiscard]] inline std::string leaveDefaultState(ProbeRun& run, const PresentationState& first) {
    const PresentationSchema& schema = run.schema();
    ConformanceClient& client = run.client();

    const ElementDefinition* const otherTab = findElement(schema, [&first](const ElementDefinition& element) {
        return offers(element, ActionType::Select) && isAvailable(first, element) &&
               !stateOf(first, element.elementId).selected.value_or(false);
    });
    const ElementDefinition* const panel = findElement(schema, [&first](const ElementDefinition& element) {
        return element.type == ElementType::Panel && offers(element, ActionType::Expand) &&
               offers(element, ActionType::Collapse) && isAvailable(first, element);
    });
    const auto movePanel = [&] {
        const bool expanded = stateOf(first, panel->elementId).expanded.value_or(false);
        client.complete(actionRequest(panel->elementId, expanded ? ActionType::Collapse : ActionType::Expand));
    };
    // The change of tab hides a panel that is on the tab it leaves.
    const bool panelGoesWithTab =
        panel != nullptr && otherTab != nullptr &&
        findElement(schema, [&](const ElementDefinition& element) {
            return offers(element, ActionType::Select) && element.parent == otherTab->parent &&
                   stateOf(first, element.elementId).selected.value_or(false) &&
                   elementsBelow(schema, element.elementId).contains(panel->elementId);
        }) != nullptr;

    if (panelGoesWithTab) {
        movePanel();
    }
    if (otherTab != nullptr) {
        client.complete(actionRequest(otherTab->elementId, ActionType::Select));
    }
    std::string marked = requireHighlightable(schema, client.state().state).elementId;
    client.complete(actionRequest(marked, ActionType::Highlight));
    if (panel != nullptr && !panelGoesWithTab) {
        movePanel();  // after the highlight, because the panel could cover its element
    }
    return marked;
}

/// An open editor in its default state: its status says so, and all five editor operations complete.
[[nodiscard]] inline ReportedState checkOpenEditor(ProbeRun& run) {
    ConformanceClient& client = run.client();
    client.startFreshEditor();
    checkStatus(run, "with an editor", true, 0);
    ReportedState first = client.state();
    const std::string shown = requireHighlightable(run.schema(), first.state).elementId;
    for (const EditorRequest& row : editorRequests(shown)) {
        if (row.operation == PresentationOperation::GetPresentationState) {
            continue;  // answered above
        }
        const std::string failure = client.attempt(row.operation, row.request).failureText();
        run.recorder().expect("lifecycle.status", {}, failure.empty(), [&] {
            return std::format("the status says that operations are available, but {}: {}",
                               Presentation::toWireName(row.operation), failure);
        });
    }
    return first;
}

/// Closes the editor with two operations that no tick has applied yet.
inline void checkClose(ProbeRun& run, ClosedEditor& closed, std::string_view highlightable) {
    ConformanceClient& client = run.client();
    const std::string marked = leaveDefaultState(run, closed.first.state);
    run.recorder().require("lifecycle.new_editor", {}, client.state().document != closed.first.document,
                           "the first editor still reports its default state, so the next one has nothing to forget");

    const std::array requests{
        EditorRequest{.operation = PresentationOperation::PerformPresentationAction,
                      .request =
                          Wire::encodePresentationRequest(actionRequest(marked, ActionType::ClearHighlight))},
        EditorRequest{.operation = PresentationOperation::ResetPresentationState,
                      .request = Wire::encodePresentationRequest(OperationOptions{})}};
    for (const EditorRequest& row : requests) {
        const Answer answer = client.ask(row.operation, row.request);
        run.recorder().require(
            "lifecycle.editor_closed", {},
            !answer.error.has_value() && answer.operationId != 0 && !isTerminal(answer.status), [&] {
                return std::format("{} should wait for the next tick, but is {} with {}",
                                   Presentation::toWireName(row.operation), Presentation::toWireName(answer.status),
                                   errorText(answer.error));
            });
        closed.open.push_back(answer.operationId);
    }
    checkStatus(run, "with open operations", true, static_cast<std::int64_t>(closed.open.size()));

    client.closeEditor();
    checkNoEventOf(run, "after the close", closed);
    checkClosedRecords(run, "after the close", closed);
    checkWithoutEditor(run, "after an editor", highlightable);
}

inline void checkNewEditor(ProbeRun& run, const ClosedEditor& closed) {
    constexpr std::string_view kCheck = "lifecycle.new_editor";
    CheckRecorder& recorder = run.recorder();
    ConformanceClient& client = run.client();

    client.openEditor();
    client.tick();
    checkStatus(run, "with a new editor", true, 0);
    checkNoEventOf(run, "in a new editor", closed);
    checkClosedRecords(run, "in a new editor", closed);

    const ReportedState again = client.state();
    std::vector<StateDifference> differences = differencesFromDefault(run.schema(), again.state);
    for (StateDifference& difference :
         stateDifferences(again.state, recorder.hook("readViews", run.hooks().readViews)())) {
        differences.push_back(std::move(difference));
    }
    recorder.expect(kCheck, {}, differences.empty(),
                    "a new editor does not start in the default state that the schema declares");
    for (const StateDifference& difference : differences) {
        recorder.expect(kCheck, difference.elementId, false, difference.text);
    }
    recorder.expect(kCheck, {}, again.document == closed.first.document,
                    "a new editor reports another state than the first one did when it was new");
}

inline void checkEditors(ProbeRun& run, std::string_view highlightable) {
    CheckRecorder& recorder = run.recorder();
    ClosedEditor closed;
    // Each step needs the one before it.
    const bool opened = recorder.runCheck("lifecycle.status", [&] { closed.first = checkOpenEditor(run); });
    if (opened && recorder.runCheck("lifecycle.editor_closed", [&] { checkClose(run, closed, highlightable); })) {
        recorder.runCheck("lifecycle.new_editor", [&] { checkNewEditor(run, closed); });
    }
}

// ==============================================================================
// A second thread over open, close and shutdown
// ==============================================================================

/// Whether the document is an answer to this operation; a contract error is one.
[[nodiscard]] inline bool isAnswer(PresentationOperation operation, std::string_view document) {
    switch (operation) {
        case PresentationOperation::NegotiatePresentationVersion:
            return Wire::decodeNegotiateResponse(document).value.has_value();
        case PresentationOperation::GetPresentationCapabilities:
            return Wire::decodeCapabilitiesResponse(document).value.has_value();
        case PresentationOperation::GetLifecycleStatus:
            return Wire::decodeLifecycleResponse(document).value.has_value();
        case PresentationOperation::GetPresentationSchema:
            return Wire::decodeSchemaResponse(document).value.has_value();
        case PresentationOperation::GetPresentationState:
            return Wire::decodeStateResponse(document).value.has_value();
        case PresentationOperation::GetOperationStatus:
            return Wire::decodeOperationStatusResponse(document).value.has_value();
        case PresentationOperation::CancelOperation:
            return Wire::decodeCancelResponse(document).value.has_value();
        case PresentationOperation::SetPresentationState:
            return Wire::decodeStateChangeResponse(document).value.has_value();
        case PresentationOperation::PerformPresentationAction:
        case PresentationOperation::ClearAllHighlights:
        case PresentationOperation::ResetPresentationState:
            return Wire::decodeActionResponse(document).value.has_value();
    }
    return false;
}

/// Sends the requests in turn from a second thread and counts what came back. Everything but sendUntil() is for the UI
/// thread.
class RequestTraffic {
public:
    RequestTraffic(Presentation::IPresentationTransport& transport, std::vector<EditorRequest> requests)
        : transport_(&transport), requests_(std::move(requests)) {}

    /// The body of the second thread.
    void sendUntil(const std::stop_token& stop) noexcept {
        try {
            for (std::size_t next = 0; !stop.stop_requested(); ++next) {
                sendOne(requests_[next % requests_.size()]);
                std::this_thread::yield();
            }
        } catch (...) {
            threw_.store(true);
        }
    }

    /// The thread may begin this many more operations. Its queries go on without a limit.
    void allowOperations() { allowed_.store(kOperationsPerPhase); }

    /// Directly before the shutdown: from here on the transport may refuse a call.
    void expectRefusals() { refusalsExpected_.store(true); }

    /// Until every request had its turn again; the tick does not run meanwhile, so accepted operations stay open. The
    /// hang guard ends the check.
    void waitForOneTurn(ProbeRun& run) const {
        // One more, because the call that is under way may have begun before this one.
        const std::size_t target = sent_.load() + requests_.size() + 1;
        const auto deadline = std::chrono::steady_clock::now() + run.hooks().hangGuard;
        const auto isOver = [this, target] { return sent_.load() >= target || threw_.load(); };
        bool reached = isOver();
        while (!reached && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::yield();
            reached = isOver();
        }
        run.recorder().require("wait.guard", {}, reached,
                               "waited for the requests of a second thread until the hang guard ended");
    }

    /// Call it after the thread has ended.
    void report(CheckRecorder& recorder) const {
        constexpr std::string_view kCheck = "lifecycle.concurrent";
        recorder.expect(kCheck, {}, !threw_.load(), "a request from a second thread threw");
        recorder.expect(kCheck, {}, noAnswer_.load() == 0, [this] {
            return std::format("{} of {} requests from a second thread got a document that is no answer to them",
                               noAnswer_.load(), sent_.load());
        });
        recorder.expect(kCheck, {}, refusedAlive_.load() == 0, [this] {
            return std::format("the transport refused {} of {} requests from a second thread before the shutdown",
                               refusedAlive_.load(), sent_.load());
        });
        recorder.expect(kCheck, {}, writtenRefusals_.load() == 0, [this] {
            return std::format("the transport refused {} requests from a second thread and still wrote a document",
                               writtenRefusals_.load());
        });
    }

private:
    void sendOne(const EditorRequest& row) {
        if (beginsOperation(row.operation)) {
            if (allowed_.load() <= 0) {
                return;
            }
            allowed_.fetch_sub(1);
        }
        const RawAnswer answer = askTransport(*transport_, Presentation::toWireName(row.operation), row.request);
        if (answer.result == Steinberg::kResultOk) {
            if (!isAnswer(row.operation, answer.document)) {
                noAnswer_.fetch_add(1);
            }
        } else {
            if (!refusalsExpected_.load()) {
                refusedAlive_.fetch_add(1);
            }
            if (!answer.document.empty()) {
                writtenRefusals_.fetch_add(1);
            }
        }
        sent_.fetch_add(1);
    }

    Presentation::IPresentationTransport* transport_;
    std::vector<EditorRequest> requests_;
    std::atomic<int> allowed_{0};
    std::atomic<bool> refusalsExpected_{false};
    std::atomic<bool> threw_{false};
    std::atomic<std::size_t> sent_{0};
    std::atomic<std::size_t> noAnswer_{0};
    std::atomic<std::size_t> refusedAlive_{0};
    std::atomic<std::size_t> writtenRefusals_{0};
};

inline void openAndCloseUnderRequests(ProbeRun& run, RequestTraffic& traffic) {
    ConformanceClient& client = run.client();
    client.closeEditor();
    for (int round = 0; round < kRounds; ++round) {
        traffic.allowOperations();
        client.openEditor();
        traffic.allowOperations();  // the thread can have used up the others before the editor was open
        traffic.waitForOneTurn(run);
        client.tick();
        traffic.allowOperations();
        traffic.waitForOneTurn(run);  // these operations are open when the editor closes
        client.closeEditor();
        traffic.waitForOneTurn(run);
        static_cast<void>(client.takeEvents());
        if (!checkStatus(run, "after a close under the requests of a second thread", false, 0)) {
            return;  // one finding is enough
        }
    }
}

/// Terminates the controller with an editor and operations open, while the second thread goes on.
inline void shutDownUnderRequests(ProbeRun& run, RequestTraffic& traffic) {
    constexpr std::string_view kCheck = "lifecycle.after_shutdown";
    CheckRecorder& recorder = run.recorder();
    ConformanceClient& client = run.client();
    const auto& terminate = recorder.hook("terminateController", run.hooks().terminateController);
    // Asked for here, so that a controller which nobody can initialise again is not terminated.
    static_cast<void>(recorder.hook("reinitializeController", run.hooks().reinitializeController));
    const auto expectNoEvent = [&](std::string_view when) {
        const std::size_t events = client.takeEvents().size();
        recorder.expect(kCheck, {}, events == 0, [&] { return std::format("{} events arrived {}", events, when); });
    };

    client.startFreshEditor();
    traffic.allowOperations();
    traffic.waitForOneTurn(run);
    static_cast<void>(client.takeEvents());  // events are sent by a tick only, and none follows
    traffic.expectRefusals();
    terminate();
    expectNoEvent("with the shutdown");
    traffic.waitForOneTurn(run);
    client.closeEditor();
    expectNoEvent("after the shutdown");
}

/// After shutdown each of the eleven operations is refused by the transport, and nothing is written.
inline void checkRefusedAfterShutdown(ProbeRun& run, const std::vector<EditorRequest>& requests) {
    for (const EditorRequest& row : requests) {
        const std::string_view name = Presentation::toWireName(row.operation);
        const RawAnswer answer = run.client().callRaw(name, row.request);
        run.recorder().expect("lifecycle.after_shutdown", {},
                              answer.result != Steinberg::kResultOk && answer.document.empty(),
                              [name] { return std::format("{} is still answered after the shutdown", name); });
    }
}

/// Leaves the controller terminated, unless a hook is missing or no editor opens.
inline void checkSecondThread(ProbeRun& run, std::string_view highlightable) {
    CheckRecorder& recorder = run.recorder();
    const std::vector<EditorRequest> requests = everyRequest(highlightable);
    const auto traffic = std::make_shared<RequestTraffic>(run.client().transport(), requests);
    run.startThread([traffic](const std::stop_token& stop) { traffic->sendUntil(stop); });

    recorder.runCheck("lifecycle.concurrent", [&] { openAndCloseUnderRequests(run, *traffic); });
    const bool isShutDown =
        recorder.runCheck("lifecycle.after_shutdown", [&] { shutDownUnderRequests(run, *traffic); });
    run.joinThreads();
    traffic->report(recorder);
    if (isShutDown) {
        checkRefusedAfterShutdown(run, requests);
    }
}

}  // namespace LifecyclePart

/// The seven checks of the group. Opens and closes the editor itself, and leaves the controller initialised.
inline void lifecycleChecks(ProbeRun& run) {
    CheckRecorder& recorder = run.recorder();
    const std::string highlightable =
        requireElement(run.schema(), "an element that can be highlighted", [](const ElementDefinition& element) {
            return offers(element, ActionType::Highlight);
        }).elementId;

    std::optional<std::uint32_t> referencesAtStart;
    const auto checkReferences = [&](std::string_view when) {
        recorder.runCheck("lifecycle.references", [&] {
            run.client().closeEditor();
            const std::uint32_t references = recorder.hook("referenceCount", run.hooks().referenceCount)();
            if (!referencesAtStart.has_value()) {
                referencesAtStart = references;
                return;
            }
            recorder.expect("lifecycle.references", {}, references == *referencesAtStart, [&] {
                return std::format("{} the controller has {} references, at the start it had {}", when, references,
                                   *referencesAtStart);
            });
        });
    };

    checkReferences("at the start");
    recorder.runCheck("lifecycle.no_editor", [&] {
        run.client().closeEditor();
        LifecyclePart::checkWithoutEditor(run, "before an editor", highlightable);
    });
    LifecyclePart::checkEditors(run, highlightable);
    checkReferences("after two editors");
    recorder.runCheck("lifecycle.concurrent", [&] { LifecyclePart::checkSecondThread(run, highlightable); });
    checkReferences("after the shutdown");

    // The complete function has had editors before this group. A new initialisation has had none.
    recorder.runCheck("lifecycle.no_editor", [&] {
        const auto& terminate = recorder.hook("terminateController", run.hooks().terminateController);
        const auto& reinitialize = recorder.hook("reinitializeController", run.hooks().reinitializeController);
        run.client().closeEditor();
        terminate();
        reinitialize();
        LifecyclePart::checkWithoutEditor(run, "before the first editor", highlightable);
    });
}

}  // namespace Krate::TestSupport::detail
