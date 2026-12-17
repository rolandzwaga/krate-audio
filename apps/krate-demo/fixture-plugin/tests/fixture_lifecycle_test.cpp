// Krate Demo fixture tests: the lifecycle cases (specs/krate-demo-phase3 tasks.md T068; plan §7.1 rows
// KrateDemoFixture_EditorUnavailable, _EditorDestructionCancels, _OperationIdsAcrossEditors, _ShutdownResolves,
// _StateRestorationRoundTrip, _DestroyDuringRequests; FR-042 to FR-047, FR-057, v0 FR-032, SC-007, FR-019 / P3-13).
// Every case carries [lifecycle], the (L) tag of FR-053 that the ASan lane selects with '[krate-demo][lifecycle]'
// (FR-057, SC-007). DS7 column: every case holds FixtureDs7DeltaGuard in the default mode. FR-052 column (S):
// requireStateEqualsViews after the drain that applied each operation; an operation that editor destruction or
// shutdown ends is never drained, so its comparison is the last one before the close / terminate (plan §7.1, column S).
// EXPECTED RED until T090, T091, T092, T094 (and T087 underneath).

#include "fixture_test_optional.h"
#include "fixture_test_support.h"
#include "fixture_test_thread.h"

#include "fixture_overlays.h"

#include "presentation/presentation_wire_codec.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Presentation::ActionType;
using Presentation::ErrorCode;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationOperation;
using Steinberg::kResultOk;
using Steinberg::uint32;

namespace Wire = Presentation::Wire;

constexpr std::chrono::seconds kHangGuard{10};   // a hang guard per wait / join, not a timing bar
constexpr int kRounds = 200;                       // FR-057
constexpr OperationId kNeverIssued = 1000000000;   // far above any id these cases issue

// The five elements of FR-004.
constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kModePopup = "controls.mode_popup";
constexpr std::string_view kGainControl = "controls.gain_control";
constexpr std::string_view kGainTooltip = "controls.gain_control.tooltip";

// ------------------------------------------------------------------------------
// Requests and typed checks
// ------------------------------------------------------------------------------

Presentation::ActionRequest actionOn(std::string_view elementId, ActionType action) {
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = action;
    return request;
}

Presentation::StateChangeRequest selectionChange(std::string_view tab) {
    Presentation::StateChangeRequest request;
    request.changes.push_back(Presentation::StateChange{.elementId = std::string(tab), .property = Presentation::StateProperty::Selected, .value = true});
    return request;
}

bool isNonTerminal(OperationStatus status) {
    return status == OperationStatus::Accepted || status == OperationStatus::Pending;
}

void requireNegotiated(FixtureSession& session) {
    const Presentation::NegotiateResponse response = session.negotiate();
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.result.has_value());
    REQUIRE(requireValue(response.result).major == Presentation::kApiVersion.major);
    REQUIRE(requireValue(response.result).minor == Presentation::kApiVersion.minor);
}

Presentation::StateReport queryState(FixtureSession& session) {
    const Presentation::StateResponse response = session.state();
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.result.has_value());
    return *response.result;
}

Presentation::LifecycleStatus lifecycleStatus(FixtureSession& session) {
    const Presentation::LifecycleResponse response = session.lifecycle();
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.result.has_value());
    return *response.result;
}

Presentation::OperationRecord requireRecord(FixtureSession& session, OperationId operationId) {
    const Presentation::OperationStatusResponse response = session.status(operationId);
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.result.has_value());
    REQUIRE(requireValue(response.result).operationId == operationId);
    return *response.result;
}

const Presentation::ElementState* findElement(const Presentation::StateReport& report, std::string_view elementId) {
    for (const Presentation::ElementStateEntry& entry : report.state.elements) {
        if (entry.elementId == elementId)
            return &entry.state;
    }
    return nullptr;
}

const Presentation::ElementState& requireElement(const Presentation::StateReport& report, std::string_view elementId) {
    INFO("element " << elementId);
    const Presentation::ElementState* state = findElement(report, elementId);
    REQUIRE(state != nullptr);
    return *state;
}

// A mutating response that must be accepted (or finished at once on the UI thread) and end completed; S after the
// drain that applied it. Returns the terminal record.
template <typename Response>
Presentation::OperationRecord requireCompleted(FixtureSession& session, const Response& response,
                                               std::string_view what) {
    INFO(what);
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE((isNonTerminal(response.status) || response.status == OperationStatus::Completed));
    REQUIRE(response.operationId >= 1u);
    const Presentation::OperationRecord record = session.waitTerminal(response.operationId);
    REQUIRE(record.operationId == response.operationId);
    REQUIRE(record.status == OperationStatus::Completed);
    requireStateEqualsViews(session);
    return record;
}

Presentation::OperationRecord applyAction(FixtureSession& session, std::string_view elementId, ActionType action) {
    const std::string what = "perform " + std::string(Presentation::toWireName(action)) + " on " +
                             std::string(elementId);
    return requireCompleted(session, session.perform(actionOn(elementId, action)), what);
}

void requireEditorUnavailable(const std::optional<Presentation::PresentationError>& error, std::string_view what) {
    INFO(what << " before the editor exists");
    REQUIRE(error.has_value());
    REQUIRE(requireValue(error).code == ErrorCode::EditorUnavailable);
}

void requireCancelledByEditorClose(const Presentation::OperationRecord& record) {
    INFO("operation " << record.operationId);
    REQUIRE(record.status == OperationStatus::Cancelled);
    REQUIRE(record.error.has_value());
    REQUIRE(requireValue(record.error).code == ErrorCode::OperationCancelled);
    REQUIRE(requireValue(record.error).reason.has_value());
    REQUIRE(*requireValue(record.error).reason == "editor_closed");
}

// perform_presentation_action issued on a non-UI request thread through the transport. The calling thread (the UI
// thread) only waits for it, so no drain runs: an accepted operation stays non-terminal.
Presentation::ActionResponse performFromRequestThread(FixtureSession& session,
                                                      const Presentation::ActionRequest& request) {
    struct Call {
        std::promise<void> returned;
        FixtureTransportReply reply;
    };
    auto call = std::make_shared<Call>();   // shared, so a thread left behind by the guard never writes to a dead frame
    std::future<void> returned = call->returned.get_future();
    const std::string operation(Presentation::toWireName(PresentationOperation::PerformPresentationAction));
    const std::string document = Wire::encodePresentationRequest(request);
    std::thread thread([call, operation, document, &session] {
        try {
            call->reply = session.call(operation, document);
            call->returned.set_value();
        } catch (...) {
            passExceptionTo(call->returned);
        }
    });
    if (returned.wait_for(kHangGuard) != std::future_status::ready) {
        thread.detach();
        FAIL("perform_presentation_action from a request thread did not return within the 10 s hang guard");
    }
    thread.join();
    returned.get();   // rethrows what the request thread threw
    REQUIRE(call->reply.result == kResultOk);
    const Wire::Decoded<Presentation::ActionResponse> decoded = Wire::decodeActionResponse(call->reply.document);
    REQUIRE(decoded.value.has_value());
    return *decoded.value;
}

// ------------------------------------------------------------------------------
// Reference counts and live objects (FR-044, FR-019 / P3-13)
// ------------------------------------------------------------------------------

// The current count, read from the return value of release() after one addRef() (FR-044).
template <typename Object>
uint32 refCountOf(Object& object) {
    object.addRef();
    return object.release();
}

constexpr std::size_t kLiveKindCount = static_cast<std::size_t>(FixtureLiveKind::Count);
constexpr std::array<std::string_view, kLiveKindCount> kLiveKindNames{
    "Provider", "Dispatcher", "OverlayPopup", "HighlightOverlay", "TooltipView", "Transport", "EventBridge"};

using LiveCounts = std::array<int, kLiveKindCount>;

LiveCounts readLiveCounts() {
    LiveCounts counts{};
    for (std::size_t i = 0; i < kLiveKindCount; ++i)
        counts[i] = FixtureTestAccess::liveObjects(static_cast<FixtureLiveKind>(i));
    return counts;
}

int liveOf(const LiveCounts& counts, FixtureLiveKind kind) {
    return counts[static_cast<std::size_t>(kind)];
}

void requireLiveKind(std::string_view checkpoint, FixtureLiveKind kind, const LiveCounts& now,
                     const LiveCounts& expected) {
    INFO("checkpoint: " << checkpoint << "; live-object kind: " << kLiveKindNames[static_cast<std::size_t>(kind)]);
    REQUIRE(liveOf(now, kind) == liveOf(expected, kind));
}

// One REQUIRE per FixtureLiveKind (plan §7.1 row DestroyDuringRequests).
void requireEachLiveKind(std::string_view checkpoint, const LiveCounts& now, const LiveCounts& expected) {
    requireLiveKind(checkpoint, FixtureLiveKind::Provider, now, expected);
    requireLiveKind(checkpoint, FixtureLiveKind::Dispatcher, now, expected);
    requireLiveKind(checkpoint, FixtureLiveKind::OverlayPopup, now, expected);
    requireLiveKind(checkpoint, FixtureLiveKind::HighlightOverlay, now, expected);
    requireLiveKind(checkpoint, FixtureLiveKind::TooltipView, now, expected);
    requireLiveKind(checkpoint, FixtureLiveKind::Transport, now, expected);
    requireLiveKind(checkpoint, FixtureLiveKind::EventBridge, now, expected);
}

// The three overlay kinds: the views a closed editor must not leave behind (FR-045).
void requireOverlayKinds(std::string_view checkpoint, const LiveCounts& now, const LiveCounts& expected) {
    requireLiveKind(checkpoint, FixtureLiveKind::OverlayPopup, now, expected);
    requireLiveKind(checkpoint, FixtureLiveKind::HighlightOverlay, now, expected);
    requireLiveKind(checkpoint, FixtureLiveKind::TooltipView, now, expected);
}

// ------------------------------------------------------------------------------
// DestroyDuringRequests: two request threads issuing mixed operations through FixtureSession::call
// ------------------------------------------------------------------------------

struct WireRequest {
    std::string operation;
    std::string document;
    bool mutating = false;
};

// Every one of the eleven operations, mutating ones and queries interleaved. Encoded once on the UI thread.
std::vector<WireRequest> mixedRequests() {
    const auto name = [](PresentationOperation operation) { return std::string(Presentation::toWireName(operation)); };
    const auto perform = [&name](std::string_view elementId, ActionType action) {
        return WireRequest{.operation = name(PresentationOperation::PerformPresentationAction),
                           .document = Wire::encodePresentationRequest(actionOn(elementId, action)), .mutating = true};
    };
    const std::string empty = Wire::encodeEmptyRequest();
    const Presentation::VersionRange offered{.min = Presentation::kApiVersion, .max = Presentation::kApiVersion};
    return {
        perform(kAboutTab, ActionType::Select),
        {.operation = name(PresentationOperation::GetPresentationState), .document = Wire::encodePresentationRequest(Presentation::StateQuery{}),
         .mutating = false},
        perform(kModePopup, ActionType::Open),
        {.operation = name(PresentationOperation::GetLifecycleStatus), .document = empty, .mutating = false},
        perform(kGainControl, ActionType::Highlight),
        {.operation = name(PresentationOperation::GetOperationStatus), .document = Wire::encodeOperationIdRequest(1), .mutating = false},
        perform(kGainTooltip, ActionType::ShowTooltip),
        {.operation = name(PresentationOperation::GetPresentationSchema), .document = empty, .mutating = false},
        perform(kControlsTab, ActionType::Select),
        {.operation = name(PresentationOperation::GetPresentationCapabilities), .document = empty, .mutating = false},
        perform(kModePopup, ActionType::Close),
        {.operation = name(PresentationOperation::NegotiatePresentationVersion), .document = Wire::encodePresentationRequest(offered), .mutating = false},
        {.operation = name(PresentationOperation::SetPresentationState), .document = Wire::encodePresentationRequest(selectionChange(kAboutTab)),
         .mutating = true},
        {.operation = name(PresentationOperation::GetPresentationState), .document = Wire::encodePresentationRequest(Presentation::StateQuery{}),
         .mutating = false},
        {.operation = name(PresentationOperation::ClearAllHighlights),
         .document = Wire::encodePresentationRequest(Presentation::OperationOptions{}), .mutating = true},
        {.operation = name(PresentationOperation::GetLifecycleStatus), .document = empty, .mutating = false},
        perform(kGainTooltip, ActionType::HideTooltip),
        {.operation = name(PresentationOperation::CancelOperation), .document = Wire::encodeOperationIdRequest(1), .mutating = true},
        {.operation = name(PresentationOperation::ResetPresentationState),
         .document = Wire::encodePresentationRequest(Presentation::OperationOptions{}), .mutating = true},
        {.operation = name(PresentationOperation::GetOperationStatus), .document = Wire::encodeOperationIdRequest(1), .mutating = false},
    };
}

// Per worker and round, at most this many mutating requests (2 workers: far below the 256 non-terminal cap, so no
// request is refused for capacity) and this many calls in all.
constexpr int kMaxMutatingPerRound = 48;
constexpr int kMaxCallsPerRound = 4096;

struct RoundControl {
    std::atomic<bool> stop{false};
    std::atomic<bool> terminating{false};   // set by the UI thread just before controller terminate
};

struct WorkerState {
    std::promise<void> finished;
    std::atomic<int> issued{0};
    std::atomic<int> mutating{0};
    std::atomic<int> answered{0};               // kResultOk: a response document was written
    std::atomic<int> unansweredWhileLive{0};    // not kResultOk, with terminate neither begun before nor during it
};

struct WorkerTotals {
    std::int64_t issued = 0;
    std::int64_t mutating = 0;
    std::int64_t answered = 0;
    std::int64_t unansweredWhileLive = 0;
};

// The body of one request thread. No Catch2 assertion runs here: the UI thread asserts on the counters.
void runWorker(FixtureSession& session, const std::vector<WireRequest>& requests, std::size_t first,
               const RoundControl& control, WorkerState& state) {
    std::size_t index = first;
    int calls = 0;
    while (!control.stop.load(std::memory_order_acquire)) {
        if (calls >= kMaxCallsPerRound) {
            std::this_thread::yield();
            continue;
        }
        const WireRequest& request = requests[index % requests.size()];
        ++index;
        if (request.mutating && state.mutating.load(std::memory_order_relaxed) >= kMaxMutatingPerRound)
            continue;
        const bool terminatingBefore = control.terminating.load(std::memory_order_acquire);
        const FixtureTransportReply reply = session.call(request.operation, request.document);
        const bool terminatingAfter = control.terminating.load(std::memory_order_acquire);
        ++calls;
        if (request.mutating)
            state.mutating.fetch_add(1, std::memory_order_relaxed);
        if (reply.result == kResultOk)
            state.answered.fetch_add(1, std::memory_order_relaxed);
        else if (!terminatingBefore && !terminatingAfter)
            state.unansweredWhileLive.fetch_add(1, std::memory_order_relaxed);
        state.issued.fetch_add(1, std::memory_order_release);
        std::this_thread::yield();
    }
    state.finished.set_value();
}

// The two request threads of one round. The destructor stops and joins them, so a failed REQUIRE on the UI thread never
// leaves a joinable std::thread behind (which would call std::terminate).
class RoundWorkers {
public:
    RoundWorkers(FixtureSession& session, const std::shared_ptr<const std::vector<WireRequest>>& requests)
        : control_(std::make_shared<RoundControl>()) {
        for (std::size_t i = 0; i < workers_.size(); ++i) {
            Worker& worker = workers_[i];
            worker.state = std::make_shared<WorkerState>();
            worker.finished = worker.state->finished.get_future();
            const std::size_t first = i * (requests->size() / 2);
            worker.thread = std::thread([&session, requests, first, control = control_, state = worker.state] {
                try {
                    runWorker(session, *requests, first, *control, *state);
                } catch (...) {
                    passExceptionTo(state->finished);
                }
            });
        }
    }
    ~RoundWorkers() {
        try {
            static_cast<void>(stopAndJoin());
        } catch (...) {
            // A failed join leaves a joinable std::thread, whose destructor would call std::terminate: stop loudly.
            std::fputs("RoundWorkers: stopping the request threads failed\n", stderr);
            std::_Exit(EXIT_FAILURE);
        }
    }
    RoundWorkers(const RoundWorkers&) = delete;
    RoundWorkers& operator=(const RoundWorkers&) = delete;

    // True once each worker has issued at least one request, so the editor's destruction overlaps live requests.
    [[nodiscard]] bool waitUntilEachIssued() const {
        const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
        return std::ranges::all_of(workers_, [deadline](const Worker& worker) {
            while (worker.state->issued.load(std::memory_order_acquire) < 1) {
                if (std::chrono::steady_clock::now() >= deadline)
                    return false;
                std::this_thread::yield();
            }
            return true;
        });
    }

    void markTerminating() { control_->terminating.store(true, std::memory_order_release); }

    // Stops both workers and joins each under its own 10 s hang guard. False when one did not return (it is detached:
    // the case has failed, and the thread keeps its own references to the round's state) or threw.
    [[nodiscard]] bool stopAndJoin() {
        control_->stop.store(true, std::memory_order_release);
        bool allReturned = true;
        for (Worker& worker : workers_) {
            if (!worker.thread.joinable())
                continue;
            if (worker.finished.wait_for(kHangGuard) == std::future_status::ready) {
                worker.thread.join();
                try {
                    worker.finished.get();
                } catch (...) {
                    allReturned = false;   // the worker threw (fixture_test_thread.h)
                }
            } else {
                worker.thread.detach();
                allReturned = false;
            }
        }
        return allReturned;
    }

    [[nodiscard]] WorkerTotals totals() const {
        WorkerTotals sum;
        for (const Worker& worker : workers_) {
            sum.issued += worker.state->issued.load(std::memory_order_acquire);
            sum.mutating += worker.state->mutating.load(std::memory_order_relaxed);
            sum.answered += worker.state->answered.load(std::memory_order_relaxed);
            sum.unansweredWhileLive += worker.state->unansweredWhileLive.load(std::memory_order_relaxed);
        }
        return sum;
    }

private:
    struct Worker {
        std::shared_ptr<WorkerState> state;
        std::future<void> finished;
        std::thread thread;
    };

    std::shared_ptr<RoundControl> control_;
    std::array<Worker, 2> workers_{};
};

} // namespace

// ==============================================================================
// FR-042, FR-043: the five editor-dependent operations fail before createView, the six editor-independent ones answer;
// after the editor opens, all eleven work.
// ==============================================================================

TEST_CASE("KrateDemoFixture_EditorUnavailable", "[krate-demo][fixture][lifecycle]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;

    // The six editor-independent operations answer before any editor exists.
    requireNegotiated(session);
    {
        const Presentation::CapabilitiesResponse capabilities = session.capabilities();
        REQUIRE_FALSE(capabilities.error.has_value());
        REQUIRE(capabilities.result.has_value());
        const std::vector<PresentationOperation>& independent = requireValue(capabilities.result).editorIndependentOperations;
        REQUIRE(independent.size() == 6u);
        for (const PresentationOperation operation :
             {PresentationOperation::NegotiatePresentationVersion, PresentationOperation::GetPresentationCapabilities,
              PresentationOperation::GetLifecycleStatus, PresentationOperation::GetPresentationSchema,
              PresentationOperation::GetOperationStatus, PresentationOperation::CancelOperation}) {
            INFO("editor-independent operation " << Presentation::toWireName(operation));
            REQUIRE(std::find(independent.begin(), independent.end(), operation) != independent.end());
        }
    }
    {
        const Presentation::LifecycleStatus lifecycle = lifecycleStatus(session);
        REQUIRE_FALSE(lifecycle.editorExists);
        REQUIRE_FALSE(lifecycle.operationsAvailable);
        REQUIRE(lifecycle.nonTerminalOperations == 0);
    }
    {
        const Presentation::SchemaResponse schema = session.schema();
        REQUIRE_FALSE(schema.error.has_value());
        REQUIRE(schema.result.has_value());
        REQUIRE_FALSE(requireValue(schema.result).elements.empty());
    }
    {
        // An identifier it never issued is invalid_action_arguments (presentation-api.md "Records"), not
        // editor_unavailable: the query answered without an editor.
        const Presentation::OperationStatusResponse status = session.status(kNeverIssued);
        REQUIRE_FALSE(status.result.has_value());
        REQUIRE(status.error.has_value());
        REQUIRE(requireValue(status.error).code == ErrorCode::InvalidActionArguments);
    }
    {
        const Presentation::CancelResponse cancel = session.cancel(kNeverIssued);
        REQUIRE((cancel.result.has_value() || cancel.error.has_value()));
        if (cancel.error.has_value())
            REQUIRE(cancel.error->code != ErrorCode::EditorUnavailable);
    }

    // The five editor-dependent operations fail with editor_unavailable.
    {
        const Presentation::StateResponse state = session.state();
        REQUIRE_FALSE(state.result.has_value());
        requireEditorUnavailable(state.error, "get_presentation_state");
    }
    {
        const Presentation::ActionResponse perform = session.perform(actionOn(kAboutTab, ActionType::Select));
        REQUIRE(perform.status == OperationStatus::Failed);
        requireEditorUnavailable(perform.error, "perform_presentation_action");
    }
    {
        const Presentation::StateChangeResponse setState = session.setState(selectionChange(kAboutTab));
        REQUIRE(setState.status == OperationStatus::Failed);
        requireEditorUnavailable(setState.error, "set_presentation_state");
    }
    {
        const Presentation::ActionResponse clearAll = session.clearAll();
        REQUIRE(clearAll.status == OperationStatus::Failed);
        requireEditorUnavailable(clearAll.error, "clear_all_highlights");
    }
    {
        const Presentation::ActionResponse reset = session.reset();
        REQUIRE(reset.status == OperationStatus::Failed);
        requireEditorUnavailable(reset.error, "reset_presentation_state");
    }

    // After createView and attached, all eleven work.
    session.openEditor();
    session.drain();
    requireStateEqualsViews(session);
    {
        const Presentation::LifecycleStatus lifecycle = lifecycleStatus(session);
        REQUIRE(lifecycle.editorExists);
        REQUIRE(lifecycle.operationsAvailable);
    }
    {
        const Presentation::StateReport opened = queryState(session);
        const Presentation::ElementState& controls = requireElement(opened, kControlsTab);
        REQUIRE(controls.selected == std::optional<bool>{true});
    }

    const Presentation::OperationRecord selected = applyAction(session, kAboutTab, ActionType::Select);
    requireCompleted(session, session.setState(selectionChange(kControlsTab)), "set_presentation_state");
    applyAction(session, kGainControl, ActionType::Highlight);
    requireCompleted(session, session.clearAll(), "clear_all_highlights");
    requireCompleted(session, session.reset(), "reset_presentation_state");
    {
        const Presentation::OperationRecord record = requireRecord(session, selected.operationId);
        REQUIRE(record.status == OperationStatus::Completed);
    }
    {
        const Presentation::CancelResponse cancel = session.cancel(selected.operationId);
        REQUIRE_FALSE(cancel.error.has_value());
        REQUIRE(cancel.result.has_value());
        REQUIRE(requireValue(cancel.result).alreadyTerminal);
        REQUIRE(requireValue(cancel.result).status == OperationStatus::Completed);
    }
    requireNegotiated(session);
    {
        const Presentation::CapabilitiesResponse capabilities = session.capabilities();
        REQUIRE_FALSE(capabilities.error.has_value());
        REQUIRE(capabilities.result.has_value());
    }
    {
        const Presentation::SchemaResponse schema = session.schema();
        REQUIRE_FALSE(schema.error.has_value());
        REQUIRE(schema.result.has_value());
    }
    requireStateEqualsViews(session);

    guard.requireClean();
}

// ==============================================================================
// FR-045: editor destruction ends every non-terminal operation cancelled / editor_closed, sends no event for it, keeps
// its record; no overlay of the old editor remains; a new editor starts in the reset default; ids continue.
// ==============================================================================

TEST_CASE("KrateDemoFixture_EditorDestructionCancels", "[krate-demo][fixture][lifecycle]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    requireNegotiated(session);

    const LiveCounts beforeEditor = readLiveCounts();
    session.openEditor();
    session.drain();
    requireStateEqualsViews(session);
    const LiveCounts freshEditor = readLiveCounts();

    // The old editor gets an open popup, a highlight and a shown tooltip, each applied.
    applyAction(session, kModePopup, ActionType::Open);
    applyAction(session, kGainControl, ActionType::Highlight);
    applyAction(session, kGainTooltip, ActionType::ShowTooltip);
    {
        const FixtureViewState views = FixtureTestAccess::views(session.controller());
        REQUIRE(views.modePopupOpen);
        REQUIRE(views.tooltipShown);
        REQUIRE(std::find(views.highlighted.begin(), views.highlighted.end(), std::string(kGainControl)) !=
                views.highlighted.end());
    }

    // Two operations left non-terminal: issued on a request thread and never drained.
    const Presentation::ActionResponse pendingSelect =
        performFromRequestThread(session, actionOn(kAboutTab, ActionType::Select));
    const Presentation::ActionResponse pendingClose =
        performFromRequestThread(session, actionOn(kModePopup, ActionType::Close));
    REQUIRE_FALSE(pendingSelect.error.has_value());
    REQUIRE_FALSE(pendingClose.error.has_value());
    REQUIRE(isNonTerminal(pendingSelect.status));
    REQUIRE(isNonTerminal(pendingClose.status));
    REQUIRE(pendingSelect.operationId >= 1u);
    REQUIRE(pendingClose.operationId > pendingSelect.operationId);
    {
        const Presentation::LifecycleStatus lifecycle = lifecycleStatus(session);
        REQUIRE(lifecycle.nonTerminalOperations == 2);
    }
    requireStateEqualsViews(session);   // nothing applied since: the snapshot still equals the unchanged views

    const std::size_t eventsBeforeClose = session.receiver().count();
    REQUIRE(eventsBeforeClose > 0u);   // the receiver is registered: "no event" below is not vacuous
    session.closeEditor();

    // No event for the cancellations; the records are kept.
    REQUIRE(session.receiver().count() == eventsBeforeClose);
    requireCancelledByEditorClose(requireRecord(session, pendingSelect.operationId));
    requireCancelledByEditorClose(requireRecord(session, pendingClose.operationId));
    {
        const Presentation::LifecycleStatus lifecycle = lifecycleStatus(session);
        REQUIRE_FALSE(lifecycle.editorExists);
        REQUIRE(lifecycle.nonTerminalOperations == 0);
    }
    // No popup, highlight or tooltip view of the old editor is alive.
    requireOverlayKinds("after the editor closed", readLiveCounts(), beforeEditor);

    // The new editor starts in the reset default.
    session.openEditor();
    session.drain();
    requireStateEqualsViews(session);
    requireOverlayKinds("after the editor reopened", readLiveCounts(), freshEditor);
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureOverlayPopup>(session.controller()) == 0);
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureHighlightOverlay>(session.controller()) == 0);
    {
        const Presentation::StateReport fresh = queryState(session);
        REQUIRE(fresh.state.selectedTab.has_value());
        REQUIRE(*fresh.state.selectedTab == kControlsTab);
        const Presentation::ElementState& controls = requireElement(fresh, kControlsTab);
        const Presentation::ElementState& about = requireElement(fresh, kAboutTab);
        const Presentation::ElementState& popup = requireElement(fresh, kModePopup);
        const Presentation::ElementState& gain = requireElement(fresh, kGainControl);
        const Presentation::ElementState& tooltip = requireElement(fresh, kGainTooltip);
        REQUIRE(controls.selected == std::optional<bool>{true});
        REQUIRE(about.selected == std::optional<bool>{false});
        REQUIRE(popup.open == std::optional<bool>{false});
        REQUIRE_FALSE(gain.highlighted.has_value());
        REQUIRE(tooltip.tooltipVisible == std::optional<bool>{false});
    }
    {
        const FixtureViewState views = FixtureTestAccess::views(session.controller());
        REQUIRE(views.selectedTab == kControlsTab);
        REQUIRE_FALSE(views.modePopupOpen);
        REQUIRE(views.highlighted.empty());
        REQUIRE_FALSE(views.tooltipShown);
    }
    {
        const Presentation::LifecycleStatus lifecycle = lifecycleStatus(session);
        REQUIRE(lifecycle.nonTerminalOperations == 0);
    }

    // Operation identifiers continue from the previous editor.
    const Presentation::OperationRecord next = applyAction(session, kAboutTab, ActionType::Select);
    REQUIRE(next.operationId > pendingClose.operationId);

    guard.requireClean();
}

// ==============================================================================
// v0 FR-032: operation identifiers strictly increase over the whole plugin instance, across editors and across the
// four mutating kinds; an identifier of a closed editor still names its own operation.
// ==============================================================================

TEST_CASE("KrateDemoFixture_OperationIdsAcrossEditors", "[krate-demo][fixture][lifecycle]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    requireNegotiated(session);

    constexpr int kEditors = 3;
    std::vector<OperationId> ids;
    OperationId firstSelect = 0;
    for (int editor = 0; editor < kEditors; ++editor) {
        INFO("editor " << editor);
        session.openEditor();
        session.drain();
        requireStateEqualsViews(session);

        const Presentation::OperationRecord select = applyAction(session, kAboutTab, ActionType::Select);
        if (editor == 0)
            firstSelect = select.operationId;
        ids.push_back(select.operationId);
        ids.push_back(
            requireCompleted(session, session.setState(selectionChange(kControlsTab)), "set_presentation_state")
                .operationId);
        ids.push_back(requireCompleted(session, session.clearAll(), "clear_all_highlights").operationId);
        ids.push_back(requireCompleted(session, session.reset(), "reset_presentation_state").operationId);

        // One operation left non-terminal and ended by the editor's destruction.
        const Presentation::ActionResponse pending =
            performFromRequestThread(session, actionOn(kAboutTab, ActionType::Select));
        REQUIRE_FALSE(pending.error.has_value());
        REQUIRE(isNonTerminal(pending.status));
        ids.push_back(pending.operationId);
        session.closeEditor();
        requireCancelledByEditorClose(requireRecord(session, pending.operationId));
    }

    REQUIRE(ids.size() == static_cast<std::size_t>(kEditors) * 5u);
    REQUIRE(ids.front() >= 1u);
    for (std::size_t i = 1; i < ids.size(); ++i) {
        INFO("id " << i << " = " << ids[i] << ", previous = " << ids[i - 1]);
        REQUIRE(ids[i] > ids[i - 1]);
    }

    // The first editor's identifier names its own operation, never one of a later editor.
    const Presentation::OperationRecord first = requireRecord(session, firstSelect);
    REQUIRE(first.status == OperationStatus::Completed);
    REQUIRE(first.operation == Presentation::OperationKind::PerformPresentationAction);
    REQUIRE(first.action == std::optional<ActionType>{ActionType::Select});
    REQUIRE(first.elementId.has_value());
    REQUIRE(*first.elementId == kAboutTab);

    guard.requireClean();
}

// ==============================================================================
// FR-046: controller terminate resolves every non-terminal operation as editor destruction does (no event) before the
// provider is destroyed; the receiver is released and never called after it is cleared.
// ==============================================================================

TEST_CASE("KrateDemoFixture_ShutdownResolves", "[krate-demo][fixture][lifecycle]") {
    FixtureDs7DeltaGuard guard;
    const LiveCounts beforeSession = readLiveCounts();
    FixtureSession session;
    requireNegotiated(session);
    session.openEditor();
    session.drain();
    requireStateEqualsViews(session);

    applyAction(session, kAboutTab, ActionType::Select);
    REQUIRE(session.receiver().count() > 0u);   // the receiver is registered: "never called" below is not vacuous

    // Two operations non-terminal at shutdown: issued on a request thread and never drained.
    const Presentation::ActionResponse first =
        performFromRequestThread(session, actionOn(kControlsTab, ActionType::Select));
    const Presentation::ActionResponse second =
        performFromRequestThread(session, actionOn(kAboutTab, ActionType::Highlight));
    REQUIRE_FALSE(first.error.has_value());
    REQUIRE_FALSE(second.error.has_value());
    REQUIRE(isNonTerminal(first.status));
    REQUIRE(isNonTerminal(second.status));
    {
        const Presentation::LifecycleStatus lifecycle = lifecycleStatus(session);
        REQUIRE(lifecycle.nonTerminalOperations == 2);
    }
    requireStateEqualsViews(session);   // the last comparison: state is compared up to terminate

    const std::size_t eventsAtShutdown = session.receiver().count();
    REQUIRE(session.controller().terminate() == kResultOk);

    // The resolution sent no event, and the controller released the receiver (only the session's reference is left).
    REQUIRE(session.receiver().count() == eventsAtShutdown);
    REQUIRE(refCountOf(session.receiver()) == 1u);
    // The provider (with its dispatcher) and the event bridge were destroyed by terminate.
    const LiveCounts afterTerminate = readLiveCounts();
    requireLiveKind("after terminate", FixtureLiveKind::Provider, afterTerminate, beforeSession);
    requireLiveKind("after terminate", FixtureLiveKind::Dispatcher, afterTerminate, beforeSession);
    requireLiveKind("after terminate", FixtureLiveKind::EventBridge, afterTerminate, beforeSession);

    // A UI tick and the editor's close after terminate never reach the receiver.
    session.drain();
    session.closeEditor();
    REQUIRE(session.receiver().count() == eventsAtShutdown);
    requireOverlayKinds("after terminate and the editor's close", readLiveCounts(), beforeSession);

    guard.requireClean();
}

// ==============================================================================
// FR-047: capture `selected`, destroy the editor, recreate it, restore; the restored selections equal the captured.
// ==============================================================================

TEST_CASE("KrateDemoFixture_StateRestorationRoundTrip", "[krate-demo][fixture][lifecycle]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    requireNegotiated(session);
    session.openEditor();
    session.drain();
    requireStateEqualsViews(session);

    // A state away from the default, plus a transient highlight that a restore never carries.
    applyAction(session, kAboutTab, ActionType::Select);
    applyAction(session, kAboutTab, ActionType::Highlight);

    // Capture: get_presentation_state with no element list.
    const Presentation::StateReport captured = queryState(session);
    {
        const Presentation::ElementState& about = requireElement(captured, kAboutTab);
        const Presentation::ElementState& controls = requireElement(captured, kControlsTab);
        REQUIRE(about.selected == std::optional<bool>{true});
        REQUIRE(controls.selected == std::optional<bool>{false});
    }

    session.closeEditor();
    session.openEditor();
    session.drain();
    requireStateEqualsViews(session);
    {
        // The new editor is in the default, so the restore has something to do.
        const Presentation::StateReport reopened = queryState(session);
        const Presentation::ElementState& controls = requireElement(reopened, kControlsTab);
        REQUIRE(controls.selected == std::optional<bool>{true});
    }

    // Restore: each tab captured as selected (the fixture has no `expanded` property, FR-047).
    Presentation::StateChangeRequest restore;
    for (const Presentation::ElementStateEntry& entry : captured.state.elements) {
        if (entry.state.selected == std::optional<bool>{true})
            restore.changes.push_back(
                Presentation::StateChange{.elementId = entry.elementId, .property = Presentation::StateProperty::Selected, .value = true});
    }
    REQUIRE(restore.changes.size() == 1u);
    const Presentation::OperationRecord restored =
        requireCompleted(session, session.setState(restore), "set_presentation_state (restore)");
    REQUIRE(restored.results.size() == restore.changes.size());
    REQUIRE(restored.results.front().elementId == kAboutTab);
    REQUIRE(restored.results.front().outcome == Presentation::ChangeOutcome::Applied);

    // Every captured `selected` value is back; the transient highlight is not.
    const Presentation::StateReport after = queryState(session);
    for (const Presentation::ElementStateEntry& entry : captured.state.elements) {
        if (!entry.state.selected.has_value())
            continue;
        INFO("element " << entry.elementId);
        const Presentation::ElementState& now = requireElement(after, entry.elementId);
        REQUIRE(now.selected == entry.state.selected);
    }
    const Presentation::ElementState& aboutAfter = requireElement(after, kAboutTab);
    REQUIRE_FALSE(aboutAfter.highlighted.has_value());

    guard.requireClean();
}

// ==============================================================================
// FR-044, FR-057, SC-007, FR-019 (P3-13): 200 rounds of requests from two threads while the UI thread destroys and
// recreates the editor, the last round ending in controller terminate. No crash, no use-after-free (ASan lane), no
// leak (live-object counters and reference counts).
//
// Checkpoints, one REQUIRE per FixtureLiveKind each:
// - after the rounds (199 rounds done, editor closed, controller not yet terminated): every kind equals its pre-round
//   baseline (session constructed, editor closed); the controller's count equals its pre-query value and the sink's
//   its value once registered;
// - after terminate (round 200): the kinds terminate destroys (Provider, Dispatcher, EventBridge) equal their value
//   before the session existed, the others their pre-round baseline (the controller, which carries the Transport
//   token, is still alive); the controller's and the sink's counts equal their pre-query values;
// - after the session released the controller: every kind equals its value before the session existed.
// ==============================================================================

TEST_CASE("KrateDemoFixture_DestroyDuringRequests", "[krate-demo][fixture][lifecycle]") {
    FixtureDs7DeltaGuard guard;
    const LiveCounts liveBeforeSession = readLiveCounts();
    std::optional<FixtureSession> session;
    session.emplace();

    // Pre-query values: before the first queryInterface on the controller (FixtureSession::call) and on the sink
    // (the adapter's, at registration).
    const LiveCounts livePreRound = readLiveCounts();
    const uint32 controllerRefPreQuery = refCountOf(session->controller());
    const Steinberg::IPtr<FixtureRecordingReceiver> sink = Steinberg::owned(new FixtureRecordingReceiver());
    const uint32 sinkRefPreQuery = refCountOf(*sink);
    REQUIRE(session->controller().setPresentationEventReceiver(
                static_cast<Presentation::IPresentationEventReceiver*>(sink.get())) == kResultOk);
    const uint32 sinkRefRegistered = refCountOf(*sink);
    REQUIRE(sinkRefRegistered == sinkRefPreQuery + 1u);   // the adapter's one addRef (plan §3.2)
    requireNegotiated(*session);

    const auto requests = std::make_shared<const std::vector<WireRequest>>(mixedRequests());
    WorkerTotals totals;
    LiveCounts liveAfterRounds{};
    uint32 controllerRefAfterRounds = 0;
    uint32 sinkRefAfterRounds = 0;
    std::size_t sinkCallsAtTerminate = 0;

    for (int round = 1; round <= kRounds; ++round) {
        INFO("round " << round);
        const bool lastRound = round == kRounds;
        if (!session->editorOpen()) {
            session->openEditor();
            session->drain();
        }
        sink->clear();

        RoundWorkers workers(*session, requests);
        REQUIRE(workers.waitUntilEachIssued());
        // The editor is destroyed (removed(), release) and recreated while both request threads run.
        session->closeEditor();
        session->openEditor();
        session->drain();
        requireStateEqualsViews(*session);
        // One applied select per round: the reopened editor takes operations, and DS7's bar is not vacuous (the reopen
        // leaves the controls tab selected, so the select is a real change unless a worker's select came first).
        applyAction(*session, kAboutTab, ActionType::Select);
        if (lastRound) {
            session->closeEditor();
            workers.markTerminating();
            REQUIRE(session->controller().terminate() == kResultOk);
            sinkCallsAtTerminate = sink->count();
        }
        REQUIRE(workers.stopAndJoin());   // every request returned (10 s guard per join)

        const WorkerTotals roundTotals = workers.totals();
        REQUIRE(roundTotals.issued >= 2);
        totals.issued += roundTotals.issued;
        totals.mutating += roundTotals.mutating;
        totals.answered += roundTotals.answered;
        totals.unansweredWhileLive += roundTotals.unansweredWhileLive;

        if (round == kRounds - 1) {
            session->closeEditor();
            liveAfterRounds = readLiveCounts();
            controllerRefAfterRounds = refCountOf(session->controller());
            sinkRefAfterRounds = refCountOf(*sink);
        }
    }

    const std::size_t sinkCallsAfterTerminate = sink->count() - sinkCallsAtTerminate;
    const LiveCounts liveAfterTerminate = readLiveCounts();
    const uint32 controllerRefAfterTerminate = refCountOf(session->controller());
    const uint32 sinkRefAfterTerminate = refCountOf(*sink);
    session.reset();   // releases the controller and the processor
    const LiveCounts liveAfterRelease = readLiveCounts();

    LiveCounts expectedAfterTerminate = livePreRound;
    for (const FixtureLiveKind destroyed :
         {FixtureLiveKind::Provider, FixtureLiveKind::Dispatcher, FixtureLiveKind::EventBridge}) {
        const auto index = static_cast<std::size_t>(destroyed);
        expectedAfterTerminate[index] = liveBeforeSession[index];
    }

    std::ostringstream row;
    row << R"(P3-13-ROW {"case":"KrateDemoFixture_DestroyDuringRequests","rounds":)" << kRounds
        << R"(,"controllerRef":{"preQuery":)" << controllerRefPreQuery << ",\"afterRounds\":"
        << controllerRefAfterRounds << ",\"afterTerminate\":" << controllerRefAfterTerminate << "}"
        << R"(,"sinkRef":{"preQuery":)" << sinkRefPreQuery << ",\"registered\":" << sinkRefRegistered
        << ",\"afterRounds\":" << sinkRefAfterRounds << ",\"afterTerminate\":" << sinkRefAfterTerminate << "}"
        << ",\"sinkCallsAfterTerminate\":" << sinkCallsAfterTerminate << R"(,"requests":{"issued":)" << totals.issued
        << ",\"mutating\":" << totals.mutating << ",\"answered\":" << totals.answered
        << ",\"unansweredWhileLive\":" << totals.unansweredWhileLive << "},\"live\":{";
    for (std::size_t i = 0; i < kLiveKindCount; ++i) {
        row << (i == 0 ? "" : ",") << '"' << kLiveKindNames[i] << R"(":{"beforeSession":)" << liveBeforeSession[i]
            << ",\"preRound\":" << livePreRound[i] << ",\"afterRounds\":" << liveAfterRounds[i]
            << ",\"afterTerminate\":" << liveAfterTerminate[i] << ",\"afterRelease\":" << liveAfterRelease[i] << '}';
    }
    row << "}}";
    std::cout << row.str() << '\n';

    // Every request was answered with a document while the controller was alive (FR-044: the request ends cancelled /
    // editor_closed or fails editor_unavailable, never without an answer).
    REQUIRE(totals.issued >= std::int64_t{2} * kRounds);
    REQUIRE(totals.unansweredWhileLive == 0);

    requireEachLiveKind("after the rounds", liveAfterRounds, livePreRound);
    REQUIRE(controllerRefAfterRounds == controllerRefPreQuery);
    REQUIRE(sinkRefAfterRounds == sinkRefRegistered);

    requireEachLiveKind("after terminate", liveAfterTerminate, expectedAfterTerminate);
    REQUIRE(controllerRefAfterTerminate == controllerRefPreQuery);
    REQUIRE(sinkRefAfterTerminate == sinkRefPreQuery);
    REQUIRE(sinkCallsAfterTerminate == 0u);

    requireEachLiveKind("after the session released the controller", liveAfterRelease, liveBeforeSession);

    guard.requireClean();
}

} // namespace Krate::DemoFixture::Test
